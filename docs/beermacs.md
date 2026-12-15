# beermacs

A small Emacs for beeros: a package (`packages/beermacs` →
`/pkg/beermacs.tar`) with two displays over the same commands, keymaps
and buffers.

- **The graphical editor** (`beermacs.gfx`): its own window under the
  window manager, in the theme's fonts and colours, with the mouse and
  split windows. One for the whole machine: opening a file while it
  runs sends the file to it. Closing the window keeps the buffers until
  a reboot; opening the editor again brings them back.
- **The terminal editor**, in the spirit of `emacs -nw`: runs on the tty
  it is started from (a terminal window, the full-screen terminal, the
  serial console).

```clojure
(beer.pkg/start "beermacs" "~/notes/todo.txt")   ; graphical (Home's Edit, Files)
(beer.pkg/run "beermacs" "-nw" "/tmp/x.beer")    ; on this tty
(beermacs.core/terminal! "/tmp/x.beer")          ; in a new terminal window
```

Without a window manager `-main` always runs on the tty. Files save
anywhere: on the ext2 disk (kept across reboots) or under `/tmp` (RAM,
gone at reboot).

## Keys

| | |
|---|---|
| C-f C-b C-n C-p, arrows | move |
| C-a C-e, M-f M-b, M-< M->, C-v M-v | line, word, buffer, page |
| C-d DEL, C-k, M-d M-DEL | delete, kill line, kill word |
| C-SPC, C-w M-w, C-y | mark, kill / copy region, yank |
| C-/ (C-_, C-x u) | undo |
| C-s | incremental search (C-s next, DEL back, RET stop, C-g return) |
| RET, C-o, TAB | newline and indent, open line, indent the line (every line of an active region); in a Text buffer RET copies the line's indentation and TAB inserts two spaces |
| C-x C-e, C-u C-x C-e, C-j, M-: | eval the form before point: value in the echo area / inserted at point / inserted on a new line; eval a typed expression. In the namespace of the buffer's `(ns ...)` form if it is loaded, else `user` |
| C-u | universal argument for the next command |
| C-x C-f, C-x C-s, C-x C-w | find file, save, write to another file |
| C-x b, C-x k, C-x C-b | switch to / kill / list buffers |
| C-h f, C-h a, C-h k | describe a name (default: the one at point), apropos, describe a key — into `*Help*` (RET on a name follows it, q goes back); same data as F1 / `beer.help` |
| C-l, C-g, C-x C-c | recenter, quit the current command, exit |
| C-x d, C-x C-j | dired: a directory (below), the current file's directory |
| C-x 2, C-x 3 | split the window: one above the other, side by side (graphical) |
| C-x o, C-x 0, C-x 1 | the next window, close this one, close the others |

**Mouse** (graphical): a click moves point and selects the window it is
in, a drag marks a region (shown while it is active: after C-SPC or a
drag, until the next edit or C-g), the wheel scrolls the selected
window.

**The minibuffer.** TAB completes file names (C-x C-f, C-x C-w, C-x d)
and buffer names (C-x b): as far as the choices agree, and the choices
are listed after the cursor, `{a | b}`. As in Emacs, `//` in a typed
path starts again at `/` and `/~/` at your home, so you don't have to
delete the default directory first.

ESC works as Meta (ESC f = M-f), for when Alt doesn't reach the guest.
Ctrl-C is a key while beermacs runs (`beer.tty/ctrl-c-key!`); Ctrl-\
still interrupts it, and the terminal is restored on the way out.

## Dired

`beermacs.dired`, an addon: a directory as a read-only buffer, a line
per entry (size or `dir`, then the name; `..` first, then directories,
then files).

| key | does |
|---|---|
| RET, f | open the file, or the directory in its own dired buffer |
| ^ | the parent directory |
| n, p, SPC | next, previous line |
| d, u | mark for deletion (`D`), unmark |
| x | delete the marked ones, after asking (directories must be empty) |
| R | rename or move (a target ending in `/` keeps the name) |
| + | make a directory |
| g | read the directory again |
| q | close the buffer |

## Addons

An addon is a namespace that defines commands and binds keys, as
`beermacs.dired` does at its end:

```clojure
(swap! beermacs.core/ctl-x-map assoc "d" #'dired "C-j" #'dired-jump)
```

The editor requires the namespaces listed under `:beermacs {:addons
[...]}` when it starts; a missing or broken one is reported in the echo
area and the rest load. The system's list is in `/etc/beeros.edn`
(`[beermacs.dired]`); one in `~/profile.edn` replaces it for you
(vectors don't merge, so list dired too if you want it):

```clojure
{:beermacs {:addons [beermacs.dired my.wordcount]}}
```

Where an addon lives:

- **Shared**: a package in `/pkg` (beermacs's own addons are in its
  package, `/pkg/beermacs.tar`). Installing is copying the tar,
  removing is deleting it.
- **Yours**: a project in `~/projects` (`beer.pkg/new!`; `pack!` makes
  the tar to share), or a file in `~/src` for something small.

A buffer can have its own keymap (`:keymap`, an atom; looked up before
the global keys) and be `:read-only?` (commands that would change its
text say so instead); dired is both. Its own code sets `:lines`
directly. `read-minibuffer` takes a completion function
(`complete-file`, `(complete-from names)`, or any fn from the input to
`{:base :names}`).

## Inside

- `beermacs.buffer` — the text as data: a buffer is a map (`:lines`, a
  vector of strings; point `:row`/`:col`; `:mark`, `:active?`; `:undo`,
  a list of earlier states). Every function takes a buffer and returns
  the new one, so it can be tried at a REPL; undo is just keeping old
  values.
- `beermacs.core` — the commands, the minibuffer, isearch, files,
  evaluation (output captured with a `with-out-str`), windows, and the
  keymaps: atoms holding maps from key names to commands — vars
  (`#'forward-char`) of fns from editor state to editor state, so
  redefining a command with `defn` takes effect at once. Rebind from a
  REPL: `(swap! beermacs.core/global-map assoc "C-z" #'beermacs.core/undo)`.
  The terminal display (only rows that changed are rewritten) is here
  too. Commands reach the display and keyboard through `redisplay!` and
  `read-key`, which go to `*frontend*` when one is bound.
  `@beermacs.core/last-state` holds the state at exit.
- **Windows** are editor state: `{:windows {id view} :layout tree
  :selected id}`, the tree an id or `[:below a b]` / `[:right a b]`. The
  selected window's point and scroll live in its buffer, as with one
  window; the others keep theirs in `:windows`, so two windows can show
  one buffer at different places (Emacs's window-point).
- `beermacs.gfx` — the graphical frontend: a `beer.wm` canvas, a screen
  model (a map per screen line: text, cursor, region, mode line), and a
  redraw of the lines whose maps changed, each shown with
  `beer.wm/show-rect!`. Text goes through `beer.font/draw-cells-on!`, a
  per-font table of glyph offsets (one lookup and one blit a
  character).

## Customizing

Everything is beerlang values, so there's nothing to learn beyond
`swap!` and `defn`. From an addon, `~/init.beer` or a REPL:

| what | how |
|---|---|
| keys | `(swap! beermacs.core/global-map assoc "C-z" #'beermacs.core/undo)`; also `ctl-x-map`, `help-map`, a buffer's `:keymap` (dired's is `beermacs.dired/dired-map`) |
| modes by file name | `(swap! beermacs.core/auto-mode assoc ".fnl" :lisp)`; the mode line's names: `beermacs.core/mode-names` |
| Lisp indentation | `(swap! beermacs.lisp/body-forms conj "defwidget")`: its body goes 2 in (names starting `def` or `with-` already do) |
| Lisp colours | `beermacs.lisp/specials` (coloured at a list's head, with the body forms), `beermacs.lisp/constants`; the colours themselves are the theme's `:code-*` keys |
| addons | `:beermacs {:addons [...]}` in the profile (above) |
| a command, a rule | redefine the function (`defn` in its namespace, or C-x C-e in its file): calls look it up each time |

The colouring cache notices changed rules and starts again. These
atoms are `defonce`, so reloading a beermacs namespace keeps your
changes.

## Lisp buffers

Files ending `.beer` `.clj` `.cljs` `.cljc` `.edn`, and `*scratch*`, are
in Lisp mode (the mode line says `(Lisp)`; `:mode` in the buffer):

- **Indentation** as Emacs's clojure-mode does it: the body of `fn`,
  `let`, `when`, `def...`, `with-...` and the like 2 under the open
  paren; other calls line up with their first argument (or 1 in when
  the head is alone on its line); `[` and `{` 1 in. Inside a string
  that spans lines, TAB leaves the line alone.
- **Colours** (graphical): comments, strings and characters, keywords
  and `nil`/`true`/`false`, numbers, special forms at the head of a
  list, and the name after a `def...`. Themes may set `:code-comment`
  `:code-string` `:code-char` `:code-keyword` `:code-constant`
  `:code-number` `:code-special` `:code-def` `:code-match` in their
  `:colors`; without them a dark or a light set is picked by how light
  `:field-bg` is.
- **Matching brackets** (graphical): with point after a closer or on an
  opener, both brackets are highlighted.

`beermacs.lisp` does the reading: a line at a time, starting in code or
inside a string, giving spans, brackets and the state for the next
line; cached by line. Like Emacs it takes a `(` in column 0 to start a
top-level form, so it only reads back to there, never from the top of
the file. The terminal editor indents but has no colours yet.

**Speed** (QEMU on an Apple Silicon Mac, 2026-12-14): a keystroke costs
about 10 ms (building the screen model ~3 ms, drawing the two or three
changed lines and showing them the rest); a page down ~30 ms. Measured
with keys spaced 0.4 s or more apart it looks 2.5x worse: after the
guest idles that long, the host runs QEMU slower for a while (a CPU
benchmark alone goes from 85 to 125 ms), so time beeros with the CPU
busy, or the numbers mislead. The first version drew text with
`beer.font/draw-on!` (several calls per character, ~75 us each): 35 ms
a keystroke. With Lisp colours a keystroke is ~17 ms (36 cached line
lookups and the bracket match each time); a page down onto lines not
read yet ~75 ms (colouring 36 new lines ~45 ms).

**Long lines.** Reading costs a few microseconds a character (a bare
beerlang loop is ~2.6 us an iteration in QEMU), so a 6000-character
line took ~45-200 ms to read again after every key. Now a line of 512
characters or more keeps marks every 256 (where the reader was, and
what it had found); the next version of the line starts from the last
mark before the change and, once past it, takes the old results over
(moved by the change in length) where it meets an old mark in the same
state. Long strings are read in pieces ending at marks so that this
works inside them too. The last four long lines are kept; one is used
for a new line that is mostly the same. Matching brackets walk out from
the bracket and stop at its partner, and drawing finds a window's
colour spans by halving. Measured keystrokes (with the display) on
6000-character lines, before and after: end of a long string 83 -> 27
ms, near its start 86 -> 36 ms; end of a long code line (2400
brackets) 160 -> 35 ms, near its start 178 -> 79 ms (moving the old
results along); a short line is ~24 ms.

Not yet: colours on the terminal, M-x,
reverse search, query-replace, a *Messages* buffer, resizing the window,
`C-c C-k` (save and reload the namespace), a REPL buffer.
