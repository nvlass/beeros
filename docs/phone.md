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
