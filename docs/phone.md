# beeros on a phone

Status: notes only, not started. QEMU first (`platform/virt-armv7`).

Candidate in hand: Turbo-X e3. `/proc/cpuinfo`: ARMv7 rev 5 (v7l),
Hardware `sc7731c`, platform `sc8830` — Spreadtrum (Unisoc) SC7731C,
4× Cortex-A7, Mali-400, PMIC SC2723. Other devices may be easier (see
the end).

## Order of work

1. `platform/virt-armv7` in QEMU (`-M virt -cpu cortex-a7`): ARMv7
   `start.S` (vectors, stacks, VFP, MMU identity map for caches), GIC,
   generic timer, PL011. Shares GIC/timer work with virt-aarch64, which
   has never been booted either. beerlang's `Value` is a tagged-union
   struct, so 32-bit pointers fit. Toolchain: `scripts/setup-toolchain.sh
   armv7` (arm-none-eabi-gcc + picolibc for Cortex-A7, hard float);
   a printf/libm test ran under `qemu-system-arm -M virt -cpu cortex-a7`
   (2026-10-26). Remember: with the MMU off all memory is strongly
   ordered and unaligned accesses fault.
   Step 1 done (2026-10-27): `platform/virt-armv7` boots to the serial
   REPL, mounts the disk, runs tasks, bigints, sha256; fatal exceptions
   are reported. Step 2 done (2026-10-27): GICv2, PL011 receive by
   interrupt; Ctrl-C, Ctrl-\ and BREAK interrupt a form; VFP state
   survives interrupts. Step 3 done (2026-10-27): ramfb (shared
   `kernel/gfx_ramfb.c`) and virtio keyboard/mouse; the WM, terminals,
   help, beermacs and `bounce` run on ARMv7. QEMU part finished; next
   is the phone itself (stage 2 below).
2. Boot on the phone: UART, timer, GIC, framebuffer, watchdog. A REPL on
   serial, drawing on the screen.
3. A handheld: touch, keys, eMMC, backlight, charging.
4. A phone: modem, AT commands, call audio.
5. One to carry: WFI idle, suspend, proximity, data. Open-ended.

## What the SC7731C means

| Area | Notes |
|---|---|
| Getting code on | BROM USB download mode runs a loader from RAM. `spd_dump` (Ilya Kurdyukov, `spreadtrum_flash`) speaks it; may run our code on non-secure-boot SC77xx — unverified for SC7731C. His `fpdoom` runs Doom bare-metal on Spreadtrum feature phones: prior art. |
| Bootloader | Spreadtrum U-Boot, usually with fastboot. If `fastboot boot beeros.img` works, iterating is one cable. |
| UART | Not a 16550: Spreadtrum's own (TX/RX regs, status with FIFO counts; Linux `drivers/tty/serial/sprd_serial.c`). ~30 lines. Usually 115200. Needs soldering to test pads. |
| IRQ / timer | GIC + ARM generic timer. |
| Watchdog | In the PMIC (SC2723), over Spreadtrum's ADI bus. Must be stopped early or the phone resets. |
| Display | U-Boot lit the LCD for the logo: reuse its framebuffer (address from the DISPC layer registers). |
| eMMC | Close to SDHCI (mainline `sdhci-sprd`). Before that: rootfs as a RAM block device from the boot.img ramdisk. |
| Touch / keys | I2C + touch chip (FocalTech/Goodix-style); volume keys via GPIO/keypad; power key via PMIC. |
| Charging | PMIC charger + fuel gauge. Dangerous to get wrong (Li-ion): copy the vendor kernel's settings exactly. |
| Modem | Separate processor (CP) with its own firmware. Load it from its partition, release reset, talk over SIPC (shared memory: sblock/sbuf/spipe; vendor kernel `drivers/sipc`, GPL), then AT commands (`ATD`, `ATA`, `AT+CMGS`). The vendor init sequence lives in the closed RIL: recover it from radio logs. |
| Call audio | Voice is processed modem-side; we route the codec (mic, earpiece, speaker) in the PMIC. Playback (ringtones) needs a real audio driver: later. |
| Docs | The weak spot: no public TRM, little mainline. References: vendor GPL kernels, e.g. Samsung phones on SC7730/SC7727 (Galaxy J1 mini, Core Prime VE). |

Rough proportions (hobby evenings): if stage 2 is N, stage 3 is 2–3N,
stage 4 another 2–3N, stage 5 never ends. One driver per chip on this
phone, no framework; the modem being an AT-command black box keeps
telephony small.

## Keeping the core generic and hackable

Phone code lives in `platform/<phone>/` or in a package; core `lib/` and
`kernel/` never mention the phone, and deleting the board directory
removes the experiment. Phone drivers plug into interfaces the core
already has: `beer.blk/register-device!` (RAM disk, eMMC),
`beer.input/emit!` (touch, keys), `GFX_SRCS`/`gfx_init` (display), the
HAL `uart_*`; the dialer and SMS are a package. When the phone needs a
core change, it must be a generic mechanism ("a board picks its boot
libraries"), not a phone feature ("load the modem driver" goes in the
board's `init.beer`); a missing interface is added generically.

Hackability rule: the running system stays "the code you see is the code
that runs", and every build-time indirection ships with a way to see it.
A learner should be able to ask where a file came from and get an answer
from a command or the REPL, not only from a doc.

Build each hook when a stage needs it, not before:

| Stage | Hook | Notes |
|---|---|---|
| 2 (first boot) | per-board `BEER_LIBS` in `board.mk` | The virtio probe pokes `0x0a000000`, which is not virtio on the SC7731C. Default reproduces today's list. |
| 2 | `platform/<board>/lib/*.beer` embedded | Boot-critical drivers (display, keys, RAM disk) before any file system. Generate the loader table from `BEER_LIBS` instead of the hand-kept `kernel/beer_libs.c`. |
| 3 (own rootfs) | `platform/<board>/rootfs/` overlay | `make disk` copies `rootfs/` then the board's tree on top. Replacing files allowed only under `etc/`; the build fails if an overlay shadows anything else (no quiet forks of `wm.beer`; ship `/lib/beer/board/...` and select it in `/etc/beeros.edn`). |
| 3, with the overlay | `make board-info BOARD=...` | Prints HAL sources, embedded libs in load order, overlay files and what they replace. |
| 3, with the overlay | `/etc/board.edn` written by `make disk` | `{:board "..." :overlay [...]}`, readable from the REPL and `beer.help`. |
| 3 | "anatomy of a board" in `platform/README.md` | One QEMU board (virt-armv7) walked from `board.mk` to the prompt. |

Namespaces: `beer.sprd.*` for the chip, `beer.board` for the device's
wiring; promote chip drivers to `lib/sprd/` only when a second device
uses them.

## To check (read-only, no risk)

```
adb shell cat /proc/cmdline          # console=ttyS?,baud; memory, LCD
adb shell dmesg | grep -i -E "uart|serial|gic|dispc|lcd|wdt|mem"   # may need root
adb shell getprop | grep -i -E "boot|secure|verified"
adb reboot bootloader && fastboot getvar all
```

- UART number and base address; RAM layout; kernel load address.
- Secure boot on or off; does `fastboot boot` take an unsigned image.
- Developer options: is there "OEM unlocking".
- Radio logs on the stock ROM while calling and sending an SMS:
  `adb logcat -b radio -v time`. The one stage-4 input the GPL kernel
  can't give.
- **Before writing anything**: full flash dump with `spd_dump`,
  including calibration/IMEI partitions (can't be recreated).

## Findings (2026-10-28)

- getprop: `ro.boot.hardware` `sp7731c_fs280` (ODM board code), Android
  6.0 MRA58K, boot image built 2017-03-28, `user/release-keys`,
  `ro.secure=1` (normal retail build: no root shell; says nothing about
  secure boot). No `ro.boot.verifiedbootstate`. `/proc/cmdline` is
  permission denied (SELinux) on this build.
- Fastboot mode shows "fastboot mode" over the logo; the phone enumerates
  as `18d1:0fff` "Spreadtrum fastboot Gadget", interface ff/42/03, bulk
  0x85 in / 0x06 out, USB 2.0 high speed.
- **macOS (Apple Silicon) never sets a configuration** on this gadget
  (device class 0xff), so no interface is published and `fastboot
  devices` stays empty. Fix: set configuration 1 once through libusb
  (`/opt/homebrew/lib/libusb-1.0.dylib`, ctypes); after that the
  stock `fastboot` sees it. Needed again after each re-enumeration.
- The bootloader's fastboot is a minimal "1.0": `getvar version` = 1.0,
  every other variable (`product`, `unlocked`, `secure`, `all`,
  `max-download-size`, ...) answers an empty `OKAY`. So the lock state
  can't be read: whether an unsigned `fastboot boot` runs (RAM only,
  nothing written) has to be tried.
- Security patch 2017-02-05: Dirty COW and the easy temporary roots are
  closed, so no reading partitions from Android.
- FDLs: from the VIWA i6 firmware (same ODM project), `VIWA-i6-V11-20170918.pac`
  (sha256 `99dba8f5...d3579561`, PAC CRCs check out), unpacked with
  `spreadtrum_flash/unpac` into `~/work/turbo-x-e3/fdl/`. FDL1 28 KB at
  `0x50000000` (iRAM, "DDR init"), FDL2 517 KB at `0x9f000000`,
  byte-identical to the PAC's `u-boot.bin`. Its kernel says
  `androidboot.hardware=sp7731c_fs280_32v4`; the Turbo-X says
  `sp7731c_fs280`: same board project, maybe not the same variant, so use
  them read-only.
- Device tree (VIWA boot.img, model "Spreadtrum SP8835EB board"; to be
  confirmed against the Turbo-X's own boot partition once dumped):
  RAM `0x80000000`, 512 MiB. GIC (cortex-a15/a9-gic) distributor
  `0x12001000`, CPU interface `0x12002000`. UARTs `sprd,serial` at
  `0x70000000`/`0x70100000`/`0x70200000` (SPI 2/3/4); console is ttyS1 =
  `0x70100000`, 115200. No `arm,armv7-timer` node: Spreadtrum's own
  timers (`sprd,scx35-timer`, `0x40230000`, ...), so check CNTFRQ/CNTPCT
  before relying on the generic timer. Display `sprd,sprdfb` at
  `0x20800000`. eMMC/SD `sprd,sdhost-3.0` at `0x20600000`/`0x20300000`.
  Watchdog `sprd,sprd-wdt` `0x40290000` (plus one in the PMIC over ADI).
  I2C at `0x70500000`–`0x70800000`.
- spd_dump from macOS (2026-10-29): the phone shows up as `1782:4d00`,
  one interface, bulk 0x85/0x06 (512), no configuration selected (same
  macOS problem as fastboot; a local patch sets configuration 1 when
  none is active and clears both endpoints). The first `CHECK_BAUD`
  (`7e`) is accepted but never answered; after a few seconds the phone
  boots Android. The volume key was let go when the screen came on: in
  boot ROM download mode the screen stays black, so keep holding ~10 s.
  Next: the stock spd_dump on Linux, read-only, irreplaceable partitions
  first (`prodnv`, `miscdata`, `w*nv*`, `wcn*nv*`, `persist`, `sysinfo`),
  then `boot`, `recovery`, `splloader`, `uboot`; `partition_list` last
  (old FDL2s may not support it, and spd_dump stops at the first error).
  ```
  spd_dump --wait 300 fdl fdl1.bin 0x50000000 fdl fdl2.bin 0x9f000000 \
    read_part prodnv 0 5M prodnv.img read_part miscdata 0 1M miscdata.img \
    ... partition_list partition.xml power_off
  ```
- **Boot ROM: hold volume UP** while plugging in (volume down does
  nothing; every plug-in shows `1782:4d00` for a moment, which is what
  the attempts above caught). The screen stays black. The run that
  worked used a patched spd_dump (`~/work/turbo-x-e3/spd_dump-macos.patch`:
  set configuration if none, clear endpoints, retry the first
  `CHECK_BAUD`); whether stock works on macOS is untested (later stock
  runs hit a phone still in FDL2). **Always pass `keep_charge 1` and end
  with `power_off`**: a run that stops on an error leaves FDL2 running,
  not charging, and the phone stays on USB as `4d00` until the battery
  comes out; about an hour of that drained it from 100% to 0%. BROM answers `SPRD3`: **no secure boot**, it runs unsigned
  code we send. So beeros can be loaded over USB from the boot ROM
  (after FDL1-style DDR init), no flashing.
- Backup (2026-10-29), `~/work/turbo-x-e3/dump/` with `SHA256SUMS`:
  prodnv, miscdata (starts with the serial), wfixnv1/2, wruntimenv2,
  wcnfixnv1/2, wcnruntimenv2, persist, sysinfo, boot, recovery, misc,
  logo, fbootlogo, splloader, uboot; modem firmware wmodem (`SCI1`),
  wdsp, wcnmodem (second run, `keep_charge 1`, ended with `power_off`). Not found by those names:
  `wruntimenv1`, `wcnruntimenv1`. `partition_list` is unsupported by this
  FDL2 (0xffffffff). `system` (2100 MiB, sha256 `c93b1bca...b33e90fd`) streamed
  through a named pipe, `gzip -1` and ssh to an external drive
  (`system.img.gz`, 1.06 GB); `userdata` and `cache` skipped (wiped
  company phone). Copies on an external drive and an SD card.
- The Turbo-X's own device tree (its boot.img) matches the VIWA one
  except: **RAM 1 GiB** (`0x80000000`–`0xC0000000`), reserved regions
  shifted, touch is FocalTech (`0x38`) or Goodix on I2C. Its `uboot`
  differs from VIWA's build.
- **`fastboot boot` can't work** (2026-10-29, read from the dumped
  `uboot`, loaded at `0x9f000000`). The command table has `getvar:`,
  `download:`, `flash:`, `erase:`, `boot`, `reboot`, `powerdown`,
  `continue`, `reboot-bootloader`. `download:` stores at `0x80000000`
  (up to `0x1f000000` bytes), but the `boot` handler (`0x9f015ad4`)
  checks `ANDROID!` in a fixed buffer at `0x9f1aa904` that only the
  eMMC boot path fills, so in fastboot mode it always answers `bad boot
  image header` (tried with the stock `boot.img`: download OKAY, boot
  FAILED, nothing written). It would also copy the kernel to the
  header's `kernel_addr` as an absolute address (the stock image says
  `0x8000`, base 0). So no free display from the bootloader: beeros goes
  in through the boot ROM, in FDL2's place, with the screen black.
- First signs of life without a serial adapter (its UART is probably
  1.8 V; a 3.3 V adapter can damage the SoC): a breadcrumb log at a fixed
  RAM address read back after a reset, and the vibrator as a status
  signal. Never write PMIC regulator voltages.
- **Nothing reads memory back** (2026-10-30): `read_mem`
  (`BSL_CMD_READ_FLASH` with an address) gets no answer from FDL2, from
  FDL1, or from the boot ROM itself (after a clean `SPRD3` handshake and
  `CONNECT`; spd_dump only handshakes inside `fdl`, so the local copy has
  a `brom` command for that). FDL1 does load data anywhere in RAM
  (`write_data`, every block ACKed). So a RAM log needs our own code
  answering on USB; until then: serial (FDL1 already prints `DDR init
  begin...` on the UART, a check for the right pads) or the vibrator.
  `reset` from FDL2 went on to Android with volume up held.
- Still to read from Android without root: `ls /sys/bus/platform/devices`
  (base addresses), `ls -l /dev/block/platform/*/by-name` (partitions),
  `/sys/firmware/devicetree/base/model`.

## Other devices

Pick phones with mainline Linux support (device trees and drivers serve
as documentation; bootloaders understood).

- **PinePhone / PinePhone Pro** (Allwinner A64, aarch64): easiest. Open
  docs, U-Boot, linux-sunxi wiki, UART through the headphone jack, sunxi
  UART is 16550-compatible, same vendor family as the MangoPi D1.
  Keyboard case.
- **Nokia N900** (OMAP3, Cortex-A8, 32-bit): hardware QWERTY (TWL4030
  keypad, documented), public TI TRM, no locked bootloader. Best fit for
  the LISP-machine idea.
- **Snapdragon 410 (MSM8916)** phones (Galaxy A3/A5/J5 2015, Wileyfox
  Swift, Moto G4 Play): cheap, best-supported in postmarketOS, lk2nd
  gives framebuffer and fastboot. aarch64.
- **Motorola Droid 4** (OMAP4, keyboard): locked bootloader, chain-load.
