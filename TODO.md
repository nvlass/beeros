# beeros TODO

## Soon-ish

### Documentation: the guide

Decided 2026-12-13: docs come before the editor. The design notes stay
in `docs/*.md` (links to them are everywhere); a guide for users and
programmers goes in `docs/guide/` (copied to `/share/doc/guide`; the
help browsers list it first and follow `[..](x.md)` links). Chapters,
each with a part for programmers:

1. Getting started — written (2026-12-13).
2. The REPL — written (2026-12-13).
3. Files and notes — written (2026-12-13; Files now opens files in
   beermacs and starts at `~`).
4. Making it yours — written (2026-12-13). `:keyboard {:layout ...}` is
   read by nothing yet: only the US layout (`beer.input/layout`).
5. Your first program — written (2026-12-13).
6. Windows of widgets — written (2026-12-13): a todo list, step by step.
7. Drawing — written (2026-12-13; `beer.gfx/line-on!`, `rect-on!`,
   `circle-on!` added: the shape helpers drew only on the screen).
8. Under the hood — written (2026-12-13).

Every example is run in QEMU while writing. Found on the way: a
`beer.ui.objects` frame opens with no widget focused (the first Tab
reaches the first field); a beer.ui window takes `:focus`. Then: trim the "how to
use" parts out of the design notes; images in the help window
(`beer.image` reads BMP; the guide's PNGs are for GitHub readers).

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

### Updating a disk without losing what's on it

`make disk` rebuilds `build/disk.img` from scratch (the old one kept as
`.bak`), so new system files (`/lib/beer`, `/pkg`, `/share`) and your own
(`~`, `/etc` edits) can't both be had without copying by hand. Want a
`make disk-update` that writes only the system directories into the
existing image (debugfs `rm` + `write`, as the tests do), leaving `/home`
and changed `/etc` files alone; or a split: a system image and a home
image, mounted at `/home`.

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

Seen again 2026-12-11 (beer.ui tests): a ~250-character `r` line lost
bytes, a closing paren among them, so the REPL sat at the continuation
prompt with no error. Cheap help before the real fix: count overflowed
bytes in `console_rx` and have the editor say so (`[console] N bytes
dropped`) instead of failing silently; a bigger ring only moves the
limit.

### WM and widgets

Plan (2026-12-12), docs/ui.md "Order of work" 7-11: `beer.search`
(names, docstrings, packages, docs) → a graphical help window → a
second WM with a top bar (search, launcher) → a home window → the
graphics editor. Fonts done (2026-12-12): `/share/fonts` (Terminus,
Helvetica), `beer.font/font` by name with a fallback, proportional text
in `beer.ui.core` and WM titles, `:font`/`:mono` in themes. Later: a
`text-width` native, TrueType (stb_truetype) for big text, per-widget
fonts. Other WMs: tiling, one-window full screen (phone, Pi on a TV).

The contract a WM keeps is in docs/console.md "Writing another WM".
Design for themes, the widget libraries (data and object models)
and a swappable WM: docs/ui.md.

Done (2026-12-11): step 1 of docs/ui.md — `beer.ui.theme` (themes in
`/lib/beer/themes/`, `:ui {:theme ...}`), `beer.wm` a front over
`beer.wm.classic`, `:console {:wm {:ns ...}}`. Step 2: `beer.ui.core`
(layout, hit testing, focus, `step`, painting; label, button, text).
Step 3: `beer.ui` (`window!`, view fns, `reg-event`/`reg-sub`, `watch`,
`dispatch!`) and the `files` package. Step 4 (2026-12-12): checkbox,
list, menus and popups, dialogs (`dialog!`, `ask`), the `bevel` theme
(painters). Left from step 4: a general `:scroll` container (needs
clipping or off-screen painting). Step 5: `beer.ui.objects` (handles,
setters, listeners as a beer.ui app) and `files-obj`. Step 6: fonts. Step 7: `beer.search` (docs/ui.md
"Search"). Step 8: the help window (`beer.help.window`, F1). Step 9:
`beer.wm.bar` (menus, search, clock; docs/console.md "The menu-bar
WM"); the configured WM since 2026-12-12. To do: document how to
switch WMs (a "use" page) and make it switchable without editing
`/etc/beeros.edn` by hand: `beer.wm/stop!` (no WM has one yet: give
the input queue, the keyboard hooks and the screen back), then
`start!` the other, perhaps a menu item and `(beer.wm/switch! 'ns)`;
windows don't survive (their programs could, later). Step 10, home
(docs/home.md): steps 1-2 done (`beer.user`, `~` paths, `/home/beer`,
login at boot, file owners, `~/history`). History appends rewrite the
file (~20 ms at 400 lines): a real append in beer.ext2 would fix it.
Steps 3-4 done: projects (directory packages, `new!`, `pack!`), the
home window (`beer.home`) and the user picker. Next: the guide
("Documentation: the guide"), then step 11, the graphics editor.

Menus as data (2026-12-13, the user's idea): the bar's menus (and
Home's sections) read from EDN, `/etc/menus.edn` merged with
`~/menus.edn` (`{:menu "Tools" :items [{:label "Notes" :run [beer.pkg/start "notes"]} ...]}`),
so everyone can build their own menu without code. Bar later: the focused program's
menus in the bar, desk accessories, desktop icons.

- A widget library as a package (`beer.ui`?): buttons, lists, text
  fields, layout, drawing on a canvas surface and turning its `:events`
  into widget events. Not part of the WM, so it works under any WM and
  full screen. The graphics editor would be its first user.

### A graphics editor for serious work

Next to beermacs (which stays the small, hackable one): draws straight
into a `beer.wm` surface — fonts, colours, split views, mouse — on the
same text model (`beermacs.buffer`). Fonts are there (Terminus for
code, Helvetica for UI text; `beer.font`).

Plan (2026-12-13): one editor instance, Zmacs-style (opening a file
brings it to the front); plain click opens it, beermacs stays the
console editor, sharing `beermacs.buffer` only (no live shared buffers
between the two). Spike measured in QEMU (960x608, Terminus 16): a full
redraw 44 ms, a line 1.5 ms, a one-line scroll (`copy-rect-on!`) 5.7 ms,
`show!` 7.6 ms (it copies the whole canvas twice: a `show-rect!` of the
changed rows would take keystrokes to ~2 ms). No native text call
needed.

Step 1 done (2026-12-14), waiting for feedback: `beermacs.gfx`, the
graphical frontend of beermacs (`-nw` for the tty), one instance
(`open!` sends files to it), buffers kept across closing it; split
windows (`C-x 2/3/o/0/1`, also as editor state), mouse (click, drag a
region, wheel), theme changes, `beer.wm/show-rect!`,
`beer.font/draw-cells-on!` (a glyph-offset table per font: one lookup
and one blit a character). A keystroke ~10 ms, a page down ~30 ms
(docs/beermacs.md "Speed"; mind QEMU's slow-after-idle). Faster: build
only the changed lines' maps (the screen model is ~3 ms), scroll with
`copy-rect-on!`. Next, after feedback: syntax colours, paren matching,
Lisp indentation, M-x, resizing.

Step 2 done (2026-12-14): TAB completion in the minibuffer (files,
buffers; `//` and `/~/` as in Emacs), addons (`:beermacs {:addons
[...]}` in /etc/beeros.edn or the profile; packages in /pkg or
~/projects, files in ~/src), read-only buffers, `beermacs.dired` (the
first addon: C-x d, C-x C-j).

Step 3 done (2026-12-14): Lisp mode (`beermacs.lisp`): clojure-mode
indentation on TAB/RET (TAB on a region), colours and matching
brackets in the graphical editor. Next: colours on the tty, faster
keystrokes with colours (17 ms; cache the window's scans by buffer
version), an indent spec per form (`(if 1)`-style, from metadata?),
M-q / C-M-q, M-x. Dired could later: copy (`C`), mark by
regexp, sort by size/time (`:mtime` needs a date formatter).
Also ask beerlang for backtraces inspectable after an error (the
Lisp-machine feel is more the debugger than the editor).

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
- Port beerlang's `beer.nrepl` (and `beer.http`) onto beeros's
  `beer.tcp`, for a REPL into beeros from the host. They are written
  against beerlang's POSIX streams (`accept` gives a stream used with
  `read-line`, `read-bytes`, `write`, `flush`, `close`); beeros's
  `beer.tcp` gives a connection with `send!`/`recv!` of bytes. Needs a
  small buffered line reader/writer over a connection, and a beeros copy
  of the two files (the submodule stays untouched), or a stream hook from
  beerlang so core's `read-line`/`write` work on any object. ~500 lines to
  adapt, mostly mechanical; then a QEMU port forward (`hostfwd`) and a
  client on the Mac.
- More Plan 9-ish files: `/srv` entries for actors (post a mailbox),
  `/dev/cons`-style windows, `/proc`-like task listing.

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
- `M-x`, `C-r`, query-replace, Lisp indentation, colours (windows: done in the graphical editor).
- Long code lines: an edit near the start of a 6000-character line full
  of brackets still costs ~80 ms, moving thousands of old spans and
  brackets along. Keeping them per mark, relative to it, would make
  that a few dozen moves (readers then go through the marks).
  docs/beermacs.md "Long lines".
