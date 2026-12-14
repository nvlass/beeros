# beeros

Bare-metal OS layer for running the Beerlang REPL directly on embedded hardware — no Linux.

## Relationship to beerlang

- Parent project: `/Users/nvlass/work/beerlang` (the language runtime, compiler, VM)
- beerlang is included here as a git submodule (`beerlang/`)
- beeros provides the platform layer that replaces beerlang's POSIX-specific components

## Architecture

beerlang is built from its own `beerlang.mk` (sources, flags, feature
switches; `beerlang/docs/EMBEDDING.md`) with `BEER_PLATFORM := embedder`:
beerlang's fd-wait layer on beeros's `kernel/reactor.c` (beerlang's
`include/reactor.h`), no `beer.tcp`/`beer.udp`/`beer.shell`. beeros adds
`kernel/repl_uart.c` (the REPL, instead of `src/repl/main.c`), the reactor
and the libc stubs in `kernel/syscall_stubs.c` (`usleep`, `poll`, `_write`,
...). The reactor's "fds" are IRQs (`REACTOR_IRQ_FD(n)`,
`kernel/reactor_fds.h`): ready while `mem_irq_raise` has the bit set, never
cleared by the poll. When no task is ready the scheduler waits there: mask
interrupts, check, arm the one-shot timer for its next timer
(`timer_arm_us`: CLINT `mtimecmp` on virt-riscv, the EL1 physical timer,
GIC PPI 30, on virt-armv7), `wfi`, unmask. The timer interrupt only ends
the `wfi`. Rule
from EMBEDDING.md: configure, don't patch — if a hook is missing, ask in
beerlang's `TODO.md`.

**Embedded `.beer` libraries.** `beerlang/lib/core.beer` and `lib/*.beer`
are embedded with `xxd`. Boot uses `namespace_init_bare()` (no
`lib/core.beer` search), then `beer_load_lib()` (`kernel/blob_loader.c`)
runs each through beerlang's `core_load_source_ns` (home namespaces,
`*ns*` restore, compiled code kept alive) and records the namespace in
`*loaded-libs*`, so `require` doesn't look for a file. There is no `defn-`
or Java interop (`Math/abs`) — keep `lib/*.beer` to plain beerlang.

## Directory structure

```
beeros/
├── beerlang/          ← git submodule (VM, compiler, stdlib — never modified here)
├── platform/
│   └── <board>/
│       ├── boot/      ← start.S (+ mtvec/MIE setup), linker script
│       └── hal/       ← uart.c, timer.c, plic.c/h or gic.c/h, trap*, irq.h, fw_cfg.h, virtio_mmio.h
├── kernel/            ← board-agnostic bare-metal layer
│   ├── mem_natives.h / .c    ← beer.mem namespace (always loaded at boot)
│   ├── gfx.h / gfx.c         ← framebuffer HAL
│   ├── gfx_ramfb.h / .c      ← QEMU ramfb via fw-cfg (FW_CFG_BASE from the board's hal/fw_cfg.h)
│   ├── gfx_natives.h / .c    ← beer.gfx namespace + lib/gfx.beer loader
│   ├── blob_loader.h / .c    ← shared read→compile→run loader for embedded .beer libs
│   ├── virtio_blk.h / .c     ← C virtio-blk driver (virtio-mmio, modern transport)
│   ├── blk_natives.h / .c    ← beer.blk.native namespace + lib/blk.beer loader
│   ├── net_natives.h / .c    ← beer.net.native: checksum (docs/network.md)
│   ├── beer_libs.h / .c      ← loads the pure-beerlang libs (BEER_LIBS in the Makefile)
│   ├── console.h / .c        ← UART receive ring, interrupt keys, beer.tty natives
│   ├── reactor.c / reactor_fds.h ← beerlang's reactor.h: tasks park on IRQs, idle wfi
│   └── repl_uart.c            ← REPL entry; boots core.beer, mem, blk, then optional gfx
├── lib/
│   ├── mem.beer       ← MMIO helpers + named MMIO constants
│   ├── blk.beer       ← beer.blk: block-device maps, registry, error policy
│   ├── virtio.beer    ← beer.virtio: virtio-mmio transport + split virtqueues
│   ├── virtio_blk.beer ← beer.virtio-blk: virtio-blk driver in beerlang (boot default)
│   ├── ext2.beer      ← beer.ext2: read-only ext2 over a block-device map
│   ├── fs.beer        ← beer.fs: mount table, path ops (also inside .tar files), *fs* hook; mounts /
│   ├── ustar.beer     ← beer.ustar: tar index/entries from a ByteBuffer; archive/write! (bytes, pax long names)
│   ├── pkg.beer       ← beer.pkg: /pkg tars on *load-path*, run/exec/resource
│   ├── input.beer     ← beer.input: event queue, held keys, key->char
│   ├── virtio_input.beer ← beer.virtio-input: keyboard/mouse/tablet driver
│   ├── net.beer       ← beer.net: interfaces, addresses, receiver tasks, EtherType handlers
│   ├── virtio_net.beer ← beer.virtio-net: virtio-net driver, eth0...
│   ├── arp.beer       ← beer.arp: ARP cache, replies, resolve
│   ├── checksum.beer  ← beer.net.checksum: Internet checksum, pure or native
│   ├── ipv4.beer      ← beer.ipv4: input checks, route, send!, reply!
│   ├── icmp.beer      ← beer.icmp: echo replies, ping, port unreachable
│   ├── udp.beer       ← beer.udp: sockets (open, send!, recv!, close!), echo-server!
│   ├── tcp.beer       ← beer.tcp: connect, listen/accept, send!, recv!, close!, retransmission
│   ├── dns.beer       ← beer.dns: stub resolver (A records, cache); host names in beer.net/ip
│   ├── tty.beer       ← beer.tty: ttys (keystroke source + ANSI sink); serial tty
│   ├── lineedit.beer  ← beer.lineedit: REPL line editor (history, completion)
│   └── gfx.beer       ← beerlang drawing library
├── rootfs/            ← root filesystem contents (etc/init.beer, etc/beeros.edn, lib/, bin/)
│   ├── share/fonts/   ← .bfnt bitmap fonts (Terminus, Adobe Helvetica; licences beside them)
│   └── lib/beer/      ← term.beer (beer.term: VT100 emulator + REPL), font.beer (beer.font:
│                         .bfnt/PSF fonts by name, measuring, proportional text; docs/ui.md "Fonts"),
│                         wm.beer (beer.wm: front over the running WM), wm/classic.beer (the WM),
│                         wm/bar.beer (beer.wm.bar: classic + a menu bar with search, top layer),
│                         ui.beer (beer.ui: windows of widgets, re-frame style),
│                         ui/objects.beer (beer.ui.objects: handles, setters, listeners over beer.ui),
│                         ui/theme.beer (beer.ui.theme), ui/core.beer (beer.ui.core: widgets,
│                         layout, events, painting; docs/ui.md), themes/ (classic, paper, bevel),
│                         user.beer (beer.user: users as profiles, ~, login!; docs/home.md),
│                         home.beer (beer.home: the home window at login, the user picker),
│                         help.beer (beer.help: docs browser), help/window.beer (beer.help.window:
│                         the graphical one, F1), search.beer (beer.search: ranked
│                         search over names, docstrings, namespaces, packages, commands, docs),
│                         image.beer (beer.image: BMP), srv.beer (beer.srv: /srv named channels)
├── packages/<name>/   ← packages (beer.edn, src/, assets/) → /pkg/<name>.tar:
│                         hello (sample), beermacs (editor, docs/beermacs.md: graphical `beermacs.gfx`
│                         by default, `-nw` on the tty; addons such as `beermacs.dired` from
│                         `:beermacs {:addons [...]}` in the settings), bounce (canvas demo),
│                         files (file browser on beer.ui: menus, list, dialog),
│                         files-obj (the same in beer.ui.objects)
├── scripts/qemu-drive.py ← scripted REPL + monitor/QMP input for QEMU tests
├── scripts/bdf2font.py ← BDF → .bfnt (beer.font), for /share/fonts
├── scripts/net-bench.beer ← network stack hot-path costs, host and QEMU
├── scripts/net-smoke.beer ← raw-frame ARP + ping over virtio-net (make run NET=1)
├── scripts/net-arp.beer ← receivers + beer.arp against slirp
├── scripts/net-ip.beer ← IPv4/ICMP: pings, a fake interface for echo replies
├── scripts/net-udp.beer ← UDP, with scripts/udp-peer.py on the host
├── scripts/net-dns.beer ← DNS against slirp's 10.0.2.3 (real names)
├── scripts/net-tcp.beer ← TCP, with scripts/tcp-peer.py on the host
└── Makefile
```

Embedded libraries: `lib/foo.beer` becomes `kernel/foo_beer_blob.h` (array
`lib_foo_beer`) by a pattern rule. Pure-beerlang libs go in `BEER_LIBS`
(Makefile) and `kernel/beer_libs.c`, in load order. Their sources are
also copied to `/lib/beer/` on the disk, so they can be read, edited and
reloaded.

**Reloading (`lib/reload.beer`, loaded right after core.beer).**
`(beer.reload/ns! 'beer.wm)` re-runs a namespace's file. So that's safe,
library state that must survive is defined with `(defonce x (atom
...))` (beerlang's) and boot side effects (probing, mounting, spawning) are
guarded with `(when (not (beer.reload/reloading?)) ...)` — keep doing
both in new libraries. `on-reload!` registers hooks; `:reload [ns ...]`
in `/etc/beeros.edn` reloads patched built-in libs at boot.

## Board HAL contract

Every board HAL must implement (see `platform/README.md` for the full header spec):

```c
void     uart_init(uint32_t baud);
void     uart_putc(char c);
void     uart_puts(const char *s);
char     uart_getc(void);            // blocking
int      uart_getc_nonblock(char*);  // returns 1 if char ready, 0 if not
uint64_t timer_read_us(void);        // microseconds since boot
```

Optional for graphics:
```c
void gfx_init_ramfb(void);   // configure hardware framebuffer; calls gfx_init()
```

Interrupts: `hal/irq.h` gives `irq_enable(irq, prio)` (PLIC on virt-riscv,
GICv2 on virt-armv7, a no-op stub on virt-aarch64); the board's trap handler
calls `mem_irq_raise(irq)` (kernel/mem_natives.c, IDs below 128) for
beer.mem/irq-wait!.
Board constants reach the beerlang libs through `beer.mem/board` and
`beer.mem/virtio-mmio-base`/`-stride`/`-slots`/`-irq0` (from `hal/virtio_mmio.h`; `beer.virtio/irq` gives a device's, and the drivers' device maps carry it as `:irq`).

Each board also provides `board.mk` exporting `CROSS`, `ARCH_CFLAGS`, `QEMU`,
`QEMU_MACHINE` (`-M ... -m ...`, also used by `run-gfx`), `QEMU_FLAGS`,
and `HAL_SRCS` (its files in `hal/`; `boot/start.S` is always built);
optionally `GFX_SRCS` (default `kernel/gfx_ramfb.c`, which needs `hal/fw_cfg.h`).

## C library: picolibc

beeros uses [picolibc](https://github.com/picolibc/picolibc) as its C library.
picolibc is a maintained bare-metal libc (successor to newlib) that provides
`printf`, `malloc`, `memcpy`, etc. We only supply ~10 syscall stubs in
`kernel/syscall_stubs.c` (`_write` → UART, `_sbrk` → static heap, `_exit` → halt, etc.).

**One-time setup** (run on every new machine, takes ~10 min for picolibc build):
```bash
scripts/setup-toolchain.sh
```

picolibc is installed to `/opt/picolibc-rv64` by default. Override with:
```bash
make BOARD=virt-riscv PICOLIBC_PREFIX=/your/path
```

## Build & run

```bash
# QEMU targets (no hardware needed)
make BOARD=virt-riscv              # build for RISC-V virt machine
make run  BOARD=virt-riscv         # build + launch in QEMU (Ctrl+A X to quit)

make BOARD=virt-armv7              # build for 32-bit ARM (Cortex-A7) virt machine
make run  BOARD=virt-armv7

make BOARD=virt-aarch64            # build for AArch64 virt machine
make run  BOARD=virt-aarch64       # build + launch in QEMU

# Graphics build (virt-riscv and virt-armv7 — opens Cocoa window + REPL on stdio)
make BOARD=virt-riscv BEEROS_GFX=1          # build with beer.gfx
make run-gfx BOARD=virt-riscv               # macOS (Cocoa)
make run-gfx BOARD=virt-riscv DISPLAY_BACKEND=gtk   # Linux (GTK)

# Real hardware (once sourced)
make BOARD=<name>                  # cross-compile for a physical board
```

Toolchain requirements (all installed by `scripts/setup-toolchain.sh`):
- `riscv64-elf-gcc` — RISC-V cross compiler
- `qemu` — system emulator
- `picolibc` at `/opt/picolibc-rv64` — bare-metal C library
- For AArch64: `aarch64-none-elf-gcc` from developer.arm.com (not in Homebrew)

## MMIO driver layer (`beer.mem`)

Always loaded at boot (no build flag). Lets drivers be written entirely in beerlang.

**Natives (20):**
```
read8/16/32/64    (addr) → fixnum          volatile MMIO reads
write8!/16!/32!/64! (addr val) → nil       volatile MMIO writes
fence / fence-i   () → nil                 rw barrier / I-cache flush (arch-guarded)
addr-of           (str-val|bytebuffer) → fixnum  physical address of data — DMA buffers
irq-register!     (n fn) → nil             store beerlang fn as IRQ n handler
irq-handler       (n) → fn|nil             retrieve stored handler
irq-enable!       (n prio) → nil           enable IRQ n (PLIC/GIC); held off each time it fires
irq-pending?      (n) → bool               non-blocking pending check
irq-wait!         (n) → nil                park the task until IRQ n fires
irq-done!         (n) → nil                let IRQ n through again (after telling the device)
irq-raise!        (n) → nil                set IRQ n's bit from a task: wakes its irq-wait!er
soft-irq / soft-irq-free! () / (n)         a software IRQ number (128-191): a doorbell between tasks
```

**`lib/mem.beer` helpers (embedded, compiled at boot):**
```
rmw32!            (addr mask val)           read-modify-write register field
poll-set32        (addr bit)                spin until bit set
poll-clear32      (addr bit)                spin until bit clear
irq-listen!       (n)                       irq-wait! + call handler once + irq-done!
irq-loop!         (n)                       irq-listen! forever (for spawned tasks)
```
Also defines named MMIO constants: `uart0-*`, `fw-cfg-*`, `plic-base`, `ramfb-base`
(board-aware through `beer.mem/board`: `riscv?`; `pl011-base`, `gicd-base`, `pl031-base` on ARM).

**Interrupt model (cooperative):**
- `trap.S` trap vector: saves all 31 GPRs → claims PLIC → sets `irq_pending` bit → completes PLIC → `mret`
- `irq-wait!` native: parks the task on `REACTOR_IRQ_FD(n)` (`kernel/reactor.c`) until the bit is set, then clears it; outside a task it waits in place (wfi)
- IRQs enabled with `irq-enable!` are held off when they fire (`mem_irq_raise` → the board's `irq_mask`: PLIC priority 0, since a completion for a disabled source is ignored; GIC `ICENABLER`) until `irq-done!` (`irq_unmask`). The line is level-triggered, raised until the driver's task tells the device (virtio `InterruptACK`, in `beer.virtio/take-used!`), so the loop is `irq-wait!` → drain/acknowledge → `irq-done!`. Still raised at `irq-done!`, the GIC delivers it again at once; QEMU's PLIC only on a new rising edge
- Handler calls happen in normal task context — scheduler is never entered from interrupt context
- `start.S` sets `mtvec` and enables `mstatus.MIE` + `mie.MEIE` before `call beeros_main`

**PLIC on QEMU virt-riscv:** base `0x0C000000`, hart 0 M-mode context (context 0).
`plic_enable(irq, priority)` → sets priority register, enable bit, threshold=0, `csrs mie`.

**`addr-of`:** dispatches on type. For a `ByteBuffer` (from `beer.bytes/alloc` — the preferred DMA buffer: mutable, not UTF-8-validated, not NUL-padded), returns `bytebuffer_data(v)`. For a `String`, returns `string_cstr(v)` — i.e. `&data[0]` of its inline byte buffer, computed by beerlang's own accessor (do *not* re-mirror the private `String` struct; it has a cached-`hash` field before `data[]`). Other values return 0.

## Block devices (`beer.blk`)

Interface and design: `docs/block-device.md`. A block device is a map with
`:read!`/`:write!` `(lba n buf off)` over ByteBuffers, `:flush!`, and
geometry; filesystems only ever see the map. Always built (no flag).

- `kernel/virtio_blk.c` — C driver: probes all virtio-mmio slots (board
  constants in `platform/<board>/hal/virtio_mmio.h`), needs the modern
  transport (`-global virtio-mmio.force-legacy=false`, in `board.mk`), one
  request in flight, polls for completion.
- `beer.blk.native` — its natives; return `nil` or an error keyword.
- `lib/blk.beer` — wraps them into device maps (throwing `ex-info`),
  registry (`devices`, `device`, `register-device!`), `read-sectors`,
  `write-sectors!`, `flush!`, `use-native-driver!`.
- `lib/virtio_blk.beer` — the same driver in beerlang on `beer.virtio`
  (`lib/virtio.beer`, shared with virtio-input) + `beer.bytes`; the **boot default** (`boot-driver` at the end of the file).
  `(beer.virtio-blk/attach!)` / `(beer.blk/use-native-driver!)` switch at
  the REPL; one driver owns a device at a time.

Attach a disk: `make run BOARD=virt-riscv DISK=disk.img` (raw image), or
`make run-disk` to build `build/disk.img` from `rootfs/` (`make run-gfx`
attaches it by default; `DISK=` for none) (+ beerlang's
`string`/`json`/`test`/`digest`/`crypto`/`tar` libs in `/lib/beer`) and boot with it.

## Filesystem (`beer.ext2`)

ext2, chosen over FAT32/littlefs/etc. — comparison and staged plan in
`docs/filesystem.md`. `lib/ext2.beer` reads (`(beer.ext2/mount dev)`, `ls`,
`slurp`, `read-bytes`, `stat`/`lstat`, `readlink`) and writes
(`write-file!`, `mkdir!`, `rm!`, `rmdir!`, `mv!`, `symlink!`: bitmaps,
group/superblock counts, up to double-indirect files and directories, one
lock; no journal; checked with `e2fsck -fn`). `lib/fs.beer` (`beer.fs`) mounts the first ext2 device at `/`
at boot and offers `ls`/`slurp`/`stat`/`mount!` on absolute paths. It
installs beerlang's file hook `beer.core/*fs*` and sets `*load-path*` to
`["/lib/"]`, so beerlang's own `require`/`load-file`/`slurp` read from it
(see `docs/filesystem.md`). `/` (ext2) and `/tmp` (a RAM file system, `:type :ram`) are writable:
`beer.fs/spit!` (and beerlang's `spit`), `mkdir!`, `rm!`, `rmdir!`, `mv!`,
`symlink!` (ext2). `/srv` is `beer.srv` (`/lib/beer/srv.beer`): channels
posted by name, write = send, read = take; file system types plug in
with `beer.fs/register-type!`.
Because of that, `make run-gfx`/`run-disk` never rebuild an existing
`build/disk.img` (they note when `rootfs/` is newer); `make disk`
rebuilds it and keeps the old one as `build/disk.img.bak`. `/etc/init.beer` runs last at boot
(`beer_run_init()`, after gfx) and starts the terminal REPL. Refuses incompat features other than `filetype` (so ext3/4
images are rejected, not misread). Build images with e2fsprogs
(`brew install e2fsprogs`, keg-only in `/opt/homebrew/opt/e2fsprogs/sbin`):
`mke2fs -t ext2 -d rootdir/ disk.img 8M`. QEMU needs `-m 256M` (from
`board.mk`) when invoked by hand.

## Packages (`beer.pkg`)

Design and API: `docs/packages.md`. A package is a tar with `beer.edn`
at the top (`:name :main :args ...`) and namespaces below it. `beer.fs`
reads paths through tar files (`/pkg/hello.tar/hello/core.beer`), and
`beer.pkg/rescan!` (at boot) puts `/lib/` and every `/pkg/*.tar/` on
`beer.core/*load-path*`; so do the projects in `~/projects` (directories
with a `beer.edn`; `new!`, `pack!` → `/pkg/<name>.tar`; docs/home.md).
`(beer.pkg/run "hello" & args)` requires
`:main` and calls `-main`; `(beer.pkg/exec "hello" & args)` loads
`/bin/hello.beer` with `beer.pkg/*args*` bound.

## Input (`beer.input`)

Interface and backends: `docs/input.md` (networking plans: `docs/network.md`).
Backends call `beer.input/emit!`; consumers use `poll-event` (non-blocking),
`wait-event` (yields), `down?`, `key->char`. `lib/virtio_input.beer` probes
virtio-input devices at boot, names them `kbd0`/`mouse0`/`tablet0`, and
spawns one task each, sleeping on the device IRQ between reports.
`make run-gfx` attaches a virtio keyboard + mouse. For headless tests use
`scripts/qemu-drive.py` (monitor `sendkey`/`mouse_move`, QMP
`input-send-event`); `-monitor unix:` paths in the scratchpad are too long
for macOS, hence TCP.

## Network (`beer.net`)

Design, measurements and plan: `docs/network.md`. `beer.net` keeps
frame interfaces (`{:name "eth0" :mac [...] :mtu 1500 :send-frame!
:recv-frame!}`, ByteBuffers, copied in and out); `lib/virtio_net.beer`
registers each virtio-net device at boot, no offloads; its receiver sleeps on the device IRQ (`:wait!` in the interface map). `make run
NET=1` attaches one on QEMU's user network (gateway 10.0.2.2).
`beer.net` also keeps addresses (`configure!`, from `:net` in
`/etc/beeros.edn` at boot), one receiver task per interface (`start!`)
and handlers by EtherType (`handle!`); `beer.arp` (`resolve`) and
`beer.ipv4` (packets read in place, `send!`, `reply!`, handlers by
protocol) on it, `beer.icmp` (`ping`), `beer.udp` (sockets over
channels) and `beer.tcp` (`connect`, `listen`/`accept`, `send!`,
`recv!`; a lock per connection, a timer task) on that, `beer.dns` on
UDP (it makes `beer.net/ip` accept host names). `beer.net.checksum` uses
`beer.net.native/checksum` (`kernel/net_natives.c`, the stack's one
native) unless `:net {:native false}`. Handlers run in the receiver task:
never `beer.arp/resolve` there. Update big maps (the TCB) with `assoc`,
not `merge`: beerlang's `merge` walks the whole first map.

## Console (`beer.tty`, `beer.lineedit`)

Design and keys: `docs/console.md`. The REPL reads every form through
`(beer.lineedit/read-form beer.lineedit/prompt)` (compiled once in
`repl_uart.c`); on an error it disables the editor
(`beer.lineedit/enabled?` false) and uses its C reader, `(beer.lineedit/enable!)`
re-enables. Editor forms skip the C bracket check (the editor knows `\(`
char literals, the C check doesn't). The serial tty decodes VT100/xterm
input and also accepts `beer.input` keyboards; with neither it parks on
the UART IRQ (`beer.mem/uart-irq`, raised by every received byte), and
`beer.input/notify` rings the same bit (`irq-raise!`) for keyboard events.
The C fallback reader (`uart_readline`) sleeps in `wfi` for up to 10 ms.

**Interrupts.** UART receive is interrupt-driven (`kernel/console.c`: ring
buffer, `uart_rx_isr` in the board HAL; PLIC IRQ 10, GIC ID 33 on virt-armv7). `Ctrl-\`, a serial
BREAK and Ctrl-Alt-Esc always call `vm_request_interrupt()`; `Ctrl-C` does
while a form runs (`beer.tty/ctrl-c-interrupts!` turns that off). beerlang
unwinds the REPL's form (finally yes, catch no); the REPL then calls
`beer.tty/recover!`. Test BREAK with QMP `chardev-send-break` (id
`serial0`). `trap_handler` (virt-riscv `hal/trap_handler.c`) halts with mcause/mepc on an
exception; virt-armv7's vectors report through `exception_fatal` (`hal/exceptions.c`).

**Linker script.** `.tbss` is NOBITS and takes no address space, but `tp`
points at the one TLS copy, so `virt-riscv.ld` reserves it
(`.tbss_space`); without that `.bss` can start on top of it and `errno`
writes land in the first `.bss` variable.

**Terminal.** `beer.term` (`rootfs/lib/beer/term.beer`, on the disk) is a
VT100-subset emulator on the framebuffer; `/etc/init.beer` starts a REPL
on it (`:console {:term ...}` in `/etc/beeros.edn`) as a background task
next to the serial REPL, independent of it: it binds `*ns*`, `*out*`/`*err*`
(a `beer.tty/capture-stream`, drained by the renderer; `kernel/console.c`
buffers writes to its fd and raises the terminal's soft IRQ, on which the
renderer parks) and `beer.tty/*tty*`, takes the keyboard and its
interrupt keys (`beer.tty/keyboard-interrupt` → `(interrupt! repl-task)`,
survived by `(catch :interrupt e ...)`). docs/console.md "Two REPLs".

**Window manager.** `beer.wm` (`rootfs/lib/beer/wm.beer`) is a front that
forwards to the WM named by `:console {:wm {:ns ...}}`; the one there is
`beer.wm.bar` (below), built on `beer.wm.classic` (`wm/classic.beer`, colours and frames from
`beer.ui.theme`, `:ui {:theme ...}`; docs/ui.md). It puts each REPL in a window: its own `beer.gfx` surface,
composited through a C owner map (`own!`, `present!`, `fill-owned!`;
`kernel/gfx.c`), a software cursor (`cursor!`). The WM task alone reads
`beer.input/queue` and feeds keys to the focused window's channel.
docs/console.md "Window manager". `beer.wm.bar` (`wm/bar.beer`) is the
classic WM started with `:top`/`:on-key`/`:on-desktop` plus a menu bar
(a beer.ui window in the top layer: menus as drop-down windows, search
over beer.search, clock); docs/console.md "The menu-bar WM".

**Help.** `beer.help` (`rootfs/lib/beer/help.beer`): `describe`, `apropos`,
`namespaces`, `available` (files on `*load-path*` not loaded yet; RET in
the browser requires them), `browse` (a tty app: namespaces → names → docstrings and
values, `docs/*.md` copied to `/share/doc` with `ns/name` links).
Ctrl-Alt-H in the WM opens it in a terminal window (`beer.wm/open! {:run f}`);
F1 opens `beer.help.window` (`/lib/beer/help/window.beer`, a beer.ui app:
search box, results, pages; docs/ui.md "Help window").
Searching is `beer.search` (`rootfs/lib/beer/search.beer`, docs/ui.md
"Search"): `apropos` and the browser's `/` go through it. Docstrings are what there is to browse: give new public fns one, and
new C natives a row in their file's `NativeDoc` table (`docs_register`,
beerlang's `include/docs.h`: name, arglists, doc).

**Canvases.** `beer.wm/canvas!` is a window you draw in (games): its own
surface, `show!` scales it to the screen, `show-rect!` shows a part of it; an `:events` channel with keys,
buttons, pointer, `:close`; `:fullscreen true`. `beer.image` loads BMP.
`beer.pkg/start` runs a package as a program (own task; a terminal window,
or none with `:terminal false` in `beer.edn`). Example: `packages/bounce`.

## Graphics driver (`beer.gfx`)

Two-layer architecture, no beerlang submodule changes:

**Layer 1 — C HAL** (`kernel/gfx.h`, `kernel/gfx.c`, `kernel/gfx_ramfb.c`):
- `gfx_init(width, height, fb_addr)` — called by platform once the framebuffer address is known
- `gfx_set_pixel(x, y, color)` / `gfx_fill_rect(x, y, w, h, color)` — XRGB8888 format
- the QEMU boards use the `ramfb` device: one fw-cfg DMA handshake at boot maps the buffer to `__fb_start` (`0x8FBC0000` on virt-riscv, `0x4FBC0000` on virt-armv7; 4 MiB reserved below the stack by the linker script, outside the heap). All fw-cfg registers are big-endian — including the DMA address register, so both halves are written through `be32()`.

**Layer 2 — `beer.gfx` namespace** (`kernel/gfx_natives.c`, `lib/gfx.beer`):
- Natives registered at boot: `set-pixel!`, `fill-rect!`, `width`, `height`, `rgb`, `clear!`,
  `blit-bits!` (1-bit bitmap from a ByteBuffer, scaled; font glyphs), `copy-rect!` (scrolling);
  off-screen surfaces (`surface`, `surface-free!`, `*-on!` variants), compositing
  (`own!`, `owner-at`, `present!`, `fill-owned!`, `cursor!`), colour images
  (`blit-pixels!`: XRGB from a ByteBuffer, colour key) and `blit-surface!` (scaled copy)
- `lib/gfx.beer` embedded at build time via `xxd -i` → `kernel/gfx_beer_blob.h`, then compiled and run using the same reader→compiler→scheduler pattern as the REPL
- Higher-level functions in `lib/gfx.beer`: `line!` (Bresenham), `circle!` (midpoint), `rect!` (outlined), each with an `-on!` variant taking a surface first (`line-on!` ...), `text!` (8×8 bitmap font), `color`, `clear!`

The blob generation rule: `make kernel/gfx_beer_blob.h` (runs automatically as part of `run-gfx`).

## QEMU virt targets

| Board | QEMU command | UART | Timer |
|---|---|---|---|
| `virt-riscv` | `qemu-system-riscv64 -M virt` | NS16550A @ `0x10000000` | `rdtime` CSR (10 MHz) |
| `virt-armv7` | `qemu-system-arm -M virt -cpu cortex-a7` | PL011 @ `0x09000000` | CNTPCT via `mrrc` (62.5 MHz) |
| `virt-aarch64` | `qemu-system-aarch64 -M virt -cpu cortex-a53` | PL011 @ `0x09000000` | `CNTPCT_EL0` (62.5 MHz) |

virt-armv7 (32-bit, the phone path: `docs/phone.md`) boots to the serial
REPL with the disk; UART receive by interrupt (GICv2, `hal/gic.c`; the
interrupt keys work); `make run-gfx BOARD=virt-armv7` runs the WM,
terminals, help, beermacs and packages as on virt-riscv. Its `start.S` turns the MMU on
(identity map, RAM cacheable) because unaligned accesses fault with it off;
its IRQ entry saves the caller-saved integer and VFP registers. Toolchain: `scripts/setup-toolchain.sh armv7`.

All load the ELF via `-kernel beeros.elf` and map UART0 to stdio (`-serial mon:stdio -nographic`).

## Roadmap

The guide for users and programmers: `docs/guide/` (chapters; on the disk in
`/share/doc/guide`, first in help). Design notes: `docs/*.md`.

Near-term work items: `TODO.md` (browsable docs, ext2 writes, a graphics editor).

1. **Filesystem support** — block device driver (virtio-blk under QEMU) + a filesystem
   layer so beeros can load code/assets from storage instead of embedded blobs.
2. **"Does it run Doom?"** — after filesystem *and* a keyboard/mouse input driver
   (PS/2 or virtio-input under QEMU) land. Goal is a full engine rewrite in
   idiomatic beerlang (pure functions, Clojure-style data), not a thin C-shim
   port — using id Software's original `linuxdoom-1.10` release as the
   reference implementation and `ozkl/doomgeneric` as the map of where the
   platform boundary sits (5 callback functions: init, draw-frame, sleep,
   get-ticks, get-key).

   **Scope split** (based on file-size analysis of `linuxdoom-1.10`):
   - `p_*` (playsim) + `r_*` (renderer) ≈ 35% of the whole codebase by bytes,
     but ≈ 53% of the code that's actually algorithmic logic once you exclude
     generated data tables (`info.c`/`tables.c`, ~27% of the codebase — those
     translate near-mechanically into beerlang data literals), the platform
     layer (`i_*`, replaced outright by `beer.gfx`/`beer.mem`/input driver),
     and the zone allocator (`z_*`, dropped entirely — beerlang's refcounted
     GC replaces it). **Nikolaos is doing `p_*` and `r_*` personally.**
   - Rough function count in `p_*`+`r_*`: ~250-320 C functions (order of
     magnitude ~280). `p_enemy.c` (monster AI) alone is ~60, mostly
     near-mechanical per-monster-action transliteration. The renderer
     (`r_bsp.c`/`r_segs.c`/`r_things.c`) is fewer, denser, hot-loop-heavy
     functions — that's where idiomatic-pure-functional-without-wrecking-
     performance is the real design problem.
   - Still needed beyond p_*/r_* for a first playable milestone: `w_wad.c`
     (WAD loader), a `g_game.c`-equivalent state machine (level load, game
     state transitions, input→ticcmd), minimal HUD. Menu, automap,
     intermission/finale screens, sound are post-milestone polish.
   - Known hard part: Doom's playsim/renderer lean on mutable state that
     resists naive pure-functional translation — mobjs are a doubly-linked
     list mutated *during* traversal (spawn/remove mid-iteration), the BSP
     walk accumulates into global arrays as it recurses, collision detection
     collects into a shared mutable buffer mid-walk. Expect real per-
     subsystem redesign, not transliteration, in those spots.
   - Bonus: doubles as a real-world compiler/VM benchmark — real-time
     software rasterization with allocation churn stresses tail-call
     handling, GC/refcount overhead, and arithmetic throughput in ways no
     microbenchmark does.

## Target hardware (TBD)

Physical board not yet sourced. RISC-V candidates under consideration:
- MangoPi MQ-Pro (Allwinner D1, RV64GCV, 512MB DDR3)
- Milk-V Mars (JH7110, 4× SiFive U74, better availability)

The `virt-riscv` HAL (NS16550A UART, `rdtime`) transfers to real RISC-V boards with only
base-address and baud-divisor changes. Add `platform/<board>/` when hardware arrives.

See `docs/beerproc.md` in the beerlang repo for the longer-term BeerProc vision.
