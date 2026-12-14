# 8. Under the hood

The chapters before this one are about using beeros. This one is a map
of how it is built, pointing into the design notes: they explain why
things are the way they are, with the measurements and the plans.

## The layers

```
  programs        Home, Files, beermacs, help, your projects   (/lib/beer, /pkg, ~/projects)
  windows         beer.ui widgets, themes, the window managers  (/lib/beer)
  system          file systems, packages, users, network, input (lib/ → /lib/beer)
  beerlang        the VM, compiler, reader, core library        (beerlang/, a submodule)
  kernel          boot, interrupts, timer, a few C natives      (kernel/, platform/)
  hardware        QEMU's virt machines (RISC-V, ARM)
```

Only the bottom two are C. The kernel starts the beerlang VM; from
there on everything is beerlang, down to the disk driver: the C
natives that remain are for speed (filling pixels, checksums) or
because they touch the hardware directly (memory-mapped registers).

## Where the source is

| directory | holds |
|---|---|
| `platform/<board>/` | per-board start-up code: UART, timer, interrupt controller |
| `kernel/` | the C layer: the REPL's start, interrupts and task waiting (`reactor.c`), the framebuffer, the natives |
| `lib/*.beer` | the libraries built into the kernel image: drivers, ext2, `beer.fs`, packages, the line editor, the network stack |
| `rootfs/` | the disk: `/etc`, `/lib/beer` (window managers, widgets, help, users), fonts, `/home/beer` |
| `packages/` | programs that become `/pkg/*.tar`: beermacs, files, bounce, hello |
| `docs/` | the design notes; `docs/guide/` is this guide |
| `scripts/` | the toolchain set-up, font conversion, QEMU test driving |

The libraries in `lib/` are compiled into the kernel image, and their
source is also copied to `/lib/beer/` on the disk: you can read them in
beeros, change them and reload them.

## The design notes

**Booting and the machine**

- `docs/beerproc.md` in the beerlang repository: the longer-term idea
  behind beeros.
- [framebuffer-scale.md](../framebuffer-scale.md): why pixel work is
  done in C and the rest in beerlang.
- [beerlang-bytebuffer.md](../beerlang-bytebuffer.md): the byte buffers
  drivers and file systems use.

**Storage**

- [block-device.md](../block-device.md): what a disk looks like to the
  rest of the system; the virtio-blk drivers (C and beerlang).
- [filesystem.md](../filesystem.md): why ext2, how reads and writes
  work, the mount table, `/tmp`, `/srv`, reading inside tar files.
- [packages.md](../packages.md): packages, `/pkg`, running programs.

**People and their things**

- [home.md](../home.md): users, homes, profiles, projects, history,
  the Home window.

**Keyboard, screen and windows**

- [input.md](../input.md): keyboards, mice and tablets; the event
  queue.
- [console.md](../console.md): ttys, the line editor, the terminal
  emulator, the window managers, canvases, compositing.
- [ui.md](../ui.md): themes, fonts, the widget libraries, search and
  the help window.
- [beermacs.md](../beermacs.md): the editor.

**Network**

- [network.md](../network.md): the network stack from Ethernet frames
  to TCP and DNS, with timings.

**Other machines**

- [phone.md](../phone.md): the 32-bit ARM port, aimed at an old
  phone.
- [raspi.md](../raspi.md): notes on a Raspberry Pi.

## Working on beeros itself

- **Build and run**: `make run-gfx BOARD=virt-riscv`. `make disk`
  rebuilds the disk image from `rootfs/` and `packages/` (your old one
  is kept as `build/disk.img.bak`).
- **Change it live**: edit a file in `/lib/beer` from beeros and
  `(beer.reload/ns! 'the.namespace)`. Libraries keep their state across
  a reload when it is defined with `defonce`.
- **Test it**: `scripts/qemu-drive.py` runs QEMU with a script of REPL
  lines, key presses, mouse moves and screenshots, so a change can be
  checked without anyone at the keyboard.
- **Docstrings**: the help window and search show them, so give every
  new public function one.
- **What's next**: `TODO.md` at the top of the source tree.
