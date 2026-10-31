# beeros on a Raspberry Pi

Status: plan only, no board yet. An easier first real hardware than the
phone (`docs/phone.md`): no flashing, firmware hands over a framebuffer,
serial on the header at 3.3 V, QEMU has the machine.

**Use a dedicated board.** The Pis already at home (`rascam`: backup
drive and office camera; `rasdev`: dev computer) are never used for
beeros — not as targets, not as serial consoles, no SD-card swaps.

## Which board

**Raspberry Pi Zero 2 W** (BCM2710A1, 4× Cortex-A53, 512 MiB), run in
32-bit mode. A53 in AArch32 is ARMv7-compatible with the ARM generic
timer, so `platform/virt-armv7` carries over: same compiler flags,
`start.S`, MMU setup, timer (`CNTPCT`; CNTFRQ 19.2 MHz) and VFP
save/restore. The **Zero 2 WH** has the header soldered on.

(The original Zero / Zero W is ARMv6, BCM2835: older VFP, no generic
timer, a separate port. Not worth it when buying.)

Shopping list:
- Pi Zero 2 WH, microSD card (any size), micro-USB power supply.
- 3.3 V USB-serial adapter (CP2102, FT232 or CH340) and three
  female-female jumper wires.
- Mini-HDMI to HDMI adapter (for the screen stage).
- Later: USB OTG adapter and a USB keyboard.

## How it boots

The GPU firmware on the SD card's FAT partition (`bootcode.bin`,
`start.elf`, `fixup.dat`) reads `config.txt`, loads the kernel image at
`0x8000` and starts core 0; the other cores wait in the firmware's
stub. Nothing is flashed: a different card (or file) undoes everything.

```
# config.txt
arm_64bit=0
kernel=beeros.img       # raw binary (objcopy -O binary), loaded at 0x8000
enable_uart=1
dtoverlay=disable-bt    # PL011 on GPIO 14/15 instead of Bluetooth
gpu_mem=64
initramfs disk.img followkernel   # stage 3
```

Core 0 starts in **HYP** mode (QEMU's virt starts in SVC): `start.S`
drops to SVC first.

## Board facts (32-bit, BCM2837 layout)

| What | Where |
|---|---|
| Peripherals | `0x3F000000` (ARM physical; bus `0x7E000000`) |
| UART0 (PL011, as on virt) | `0x3F201000`, 48 MHz clock, GPIO 14/15 = header pins 8/10, GND pin 6 |
| Interrupts | BCM2835 controller `0x3F00B200` (UART0 = GPU IRQ 57) + per-core controller `0x40000000` |
| Timer | ARM generic timer (`CNTPCT`), as virt-armv7 |
| Mailbox (framebuffer, clocks) | `0x3F00B880`, property channel 8 |
| SD card | sdhost `0x3F202000` / Arasan SDHCI `0x3F300000` |
| USB | DWC2 OTG `0x3F980000` |
| RAM | 512 MiB from 0, minus `gpu_mem` at the top |

QEMU `-M raspi2b` (Cortex-A7, BCM2836) has the same peripheral layout at
`0x3F000000`, PL011, mailbox framebuffer, SD and DWC2: most stages can
be tried there first. Serial wiring: adapter TX → Pi RX (pin 10), RX →
TX (pin 8), GND → GND; don't connect the adapter's power pin.

## Stages

1. **QEMU `raspi2b`, serial REPL.** `platform/raspi-zero2/`: `board.mk`
   (`QEMU_MACHINE = -M raspi2b`), `start.S` from virt-armv7 plus the HYP
   → SVC drop, linker script at `0x8000`, `hal/uart.c` (PL011 at the new
   base), `hal/timer.c` (generic timer), `hal/irq.h` over the BCM2835
   controller. No disk: boots to the serial REPL.
2. **The real board, serial REPL.** Same image as `beeros.img` on the
   card. Only differences expected: HYP mode, UART clock, cache/MMU
   attributes for peripherals.
3. **Screen.** `kernel/gfx_mailbox.c` (the board's `GFX_SRCS`): one
   property-mailbox request allocates a 32-bit framebuffer; the address
   comes back as a bus address (`& 0x3FFFFFFF`). Map it non-cacheable or
   flush after drawing. Then the WM, terminals and help as on virt.
4. **Disk without an SD driver.** The firmware loads `disk.img` into RAM
   (`initramfs ... followkernel`; its address comes from the device tree
   it passes in `r2`, `/chosen/linux,initrd-start`); a RAM block device
   in `beer.blk` serves it, so `beer.fs` mounts `/` as on virt. Writes
   are lost at power-off.
5. **SD card driver** (sdhost or SDHCI) in beerlang on `beer.mem`, the
   ext2 root as a partition on the boot card. Writes persist.
6. **USB keyboard** (DWC2 host, hub, HID boot protocol) feeding
   `beer.input`. The biggest piece; until then the serial tty is the
   keyboard (`beer.tty` already decodes VT100 keys).
7. Later: GPIO buttons, a small SPI/DSI screen and battery for a
   handheld.

Board code stays in `platform/raspi-zero2/` (and `kernel/gfx_mailbox.c`,
used only by boards that list it), as in "Keeping the core generic and
hackable" in `docs/phone.md`.
