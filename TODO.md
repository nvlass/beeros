# beeros TODO

## Soon-ish

### Browsable documentation: next steps

Done (2026-10-19): `beer.help` (`describe`, `apropos`, `namespaces`,
`browse`), F1 / Ctrl-Alt-H in the WM, docs pages in `/share/doc`;
`:arglists` and docs on natives (beerlang 4a58848: beer.core and the
beerlang libs; beeros's own `beer.mem`/`beer.gfx`/`beer.tty`/
`beer.blk.native` through `docs_register` tables). Next:

- beermacs `C-h f` / `C-h a` / `C-h k`: done (2026-10-20; F1 itself stays
  the WM's help window).
- Docstrings for the `lib/*.beer` and `/lib/beer/*.beer` fns that lack one.

### Live patching: next steps

Done (2026-10-20): `beer.reload` (`ns!`, `reloading?`,
`on-reload!`), state in the libraries kept across reloads, boot side
effects guarded, built-in lib sources on the disk, `:reload` in
`/etc/beeros.edn`, beermacs keymaps as vars; state uses beerlang's
`defonce` (2026-11-06). Next:

- beermacs `C-c C-k`: reload the buffer's namespace (save, then `ns!`).
- Hooks where an old fn value is held: none needed so far (the WM loop,
  renderers and the editor call by name), but watch for `spawn` of
  closures.

### ext2: what's left

Done: writing files, mkdir, rm, rmdir (2026-10-19); mv (rename and move,
`..` fixed), symlinks, directories past 12 blocks (2026-10-20). Left:
triple-indirect files (> ~64 MiB with 1 KiB blocks), hard links, a
write-back cache (every write goes to the device), and a journal-less
crash story beyond "run e2fsck on the host".

### Games: next steps

Done (2026-10-19): `beer.wm/canvas!` (own surface, scaled `show!`, events
with keys up/down, buttons, pointer, wheel, close; `:fullscreen`),
`beer.gfx/blit-pixels!` and `blit-surface!`, `beer.image` (BMP),
`beer.pkg/start`, the `bounce` demo. Next:

- Sound (virtio-sound); vsync-ish pacing (ramfb has no vblank: sleep).
- QOI and PNG-less sprite sheets; `beer.image/sub` for sheet cells.
- Pointer grab / hide for full-screen games; relative mouse motion
  events for mouse-look.
- Speed: `show!` copies the whole canvas each frame (fine at 320x200);
  dirty rectangles if needed.

### Line editor: incremental redraw

Every key redraws the whole line (docs/console.md), so typing gets
slower as a line grows, and a long line pasted over serial drops
characters: the redraws fall behind and the 256-byte UART ring
(`kernel/console.c`) fills. Same fix as `beer.help`'s `render!` (writes
only the rows that changed): echo a character typed at the end of the
line, redraw only from the first changed column otherwise. Until then
`scripts/qemu-drive.py` scripts keep lines short.

### WM and widgets

The contract a WM keeps is in docs/console.md "Writing another WM".

- Maybe: `:console {:wm {:ns my.wm ...}}` in `/etc/beeros.edn` to pick
  the WM namespace (its `start!`), so switching is a config edit.
- A widget library as a package (`beer.ui`?): buttons, lists, text
  fields, layout, drawing on a canvas surface and turning its `:events`
  into widget events. Not part of the WM, so it works under any WM and
  full screen. The graphics editor would be its first user.

### A graphics editor for serious work

Next to beermacs (which stays the small, hackable one): draws straight
into a `beer.wm` surface — fonts, colours, split views, mouse — on the
same text model (`beermacs.buffer`). Wants a PSF font in `/share/fonts`
(e.g. Terminus) chosen in `/etc/beeros.edn`.

### Actors and named channels

Done (2026-10-20): `beer.hive` works on beeros (local actors, ask,
register/whereis); `beer.srv` posts channels under names and mounts
`/srv` (write = send, read = take, ls, rm), after Plan 9; `beer.fs`
file system types are pluggable (`register-type!`). Next:

- Real sockets come with networking (virtio-net, ARP, IPv4, ICMP, UDP,
  DNS, TCP done, docs/network.md); then hive's distribution works between
  machines. TCP is ~0.5 MB/s in QEMU: next costs are in docs/network.md.
- Once networking is up: a small network game on `beer.hive` (two
  beeros machines, or QEMU instances, playing `bounce`-style over remote
  actors) — a demo of distribution and a good test of hive on beeros.
- More Plan 9-ish files: `/srv` entries for actors (post a mailbox),
  `/dev/cons`-style windows, `/proc`-like task listing.

### virt-armv7: burst serial input hangs the REPL

`scripts/qemu-drive.py` "r" lines (a whole line written at once) hang
virt-armv7 in most runs (5 of 6 at a5bcea7, without any network code):
the echo stops partway through the line and nothing after it is
handled, not even Enter; no fault is reported. Typed a character at a
time ("k" lines, 20 ms apart) it works. Timing-dependent, so suspect
the IRQ path (`hal/gic.c`, the IRQ entry's register saves, PL011 RX
interrupt clearing) or the line editor's redraw racing the UART ring.
virt-riscv doesn't do it. Seen also with "k" lines (2026-12-11): one run in
four of a 6-line script with ~110-character lines, no device IRQ enabled.

### Terminal renderer: idle wakeups

Input waits on interrupts (2026-12-11), but `beer.term`'s renderer checks
for output every 10 ms (`render-idle-ms`), ~2-6% host CPU on an idle
desktop. A channel or a doorbell from the capture stream's writes would
let it park instead.

### beeros on a phone

Not started. Notes, checklist and candidate devices: `docs/phone.md`
(Turbo-X e3 in hand: Spreadtrum SC7731C, 4× Cortex-A7). QEMU first:
`platform/virt-armv7`. Parked; the Raspberry Pi comes first.

### beeros on a Raspberry Pi

Plan only, no board yet: `docs/raspi.md` (Pi Zero 2 W in 32-bit mode,
QEMU `raspi2b` first). A dedicated board — never rascam or rasdev.

## beermacs

- Undo: redo (undo as an edit, like Emacs), smaller groups of
  self-inserts, `modified?` back to false when undo reaches the saved state.
- `C-x 2` windows, `M-x`, `C-r`, query-replace, Lisp indentation, colours.
