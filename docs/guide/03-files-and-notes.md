# 3. Files and notes

## Where things are

beeros has one tree of files, like Unix:

| path | holds |
|---|---|
| `/home/beer` | your home (`~`): notes, projects, settings, history |
| `/etc` | the system's settings: `beeros.edn`, `init.beer`, `users.edn` |
| `/lib/beer` | the system's source: every library, the window manager, help |
| `/pkg` | installed programs, one `.tar` file each |
| `/share/doc` | these pages and the design notes; `/share/fonts` the fonts |
| `/tmp` | scratch space in memory, empty after every boot |
| `/srv` | named channels between programs, as files |

Everything but `/tmp` and `/srv` is on the disk and stays across
reboots. `~` means your home everywhere a path is taken: `~/notes` is
`/home/beer/notes`.

Your home starts with:

```
history        what you typed at REPLs
init.beer      code run when you log in (chapter 4)
notes/         your notes
profile.edn    your settings (chapter 4)
projects/      the programs you are writing (chapter 5)
src/           your own libraries (chapter 2)
```

## Files, the program

**Files** (Home's Files button, the beer menu, or `(beer.pkg/start
"files")`) shows a directory, starting at your home. Click an entry to
select it; click it again, or press Enter, to open it: a directory
opens in place, a file opens in the editor. `..` goes up; type a path in
the box at the top and press Enter to go there. The File menu has Up,
Home, Root, Info... (a file's size and first line) and Close.

## Notes

Home's **Notes** list is `~/notes`. **New...** asks for a name (`.txt`
is added if you give none), makes the file and opens it in the editor;
**Open** opens the one selected. **Recent** lists the files you opened
lately, from any program; Enter or a double click opens one.

## The editor

beermacs is a small Emacs. It opens in its own window, and there is
only one: opening another file while it runs adds the file to it.
Closing the window keeps your open files until the next boot. To edit
in the terminal you are typing in instead:
`(beer.pkg/run "beermacs" "-nw" "~/notes/todo.txt")`. The keys you need
first:

| keys | do |
|---|---|
| arrows, C-f C-b C-n C-p | move |
| C-a C-e | start, end of the line |
| M-f M-b | a word forward, back |
| M-< M-> | start, end of the file |
| C-v M-v | a page down, up |
| C-d, Backspace | delete a character |
| C-k | delete to the end of the line |
| C-SPC, then C-w or M-w | mark, then cut or copy the region |
| C-y | paste |
| C-/ | undo |
| C-s | search (C-s again: the next one; Enter stops) |
| C-x C-s | save |
| C-x C-f | open another file |
| C-x b | switch between open files |
| C-x d | a directory: RET opens, ^ goes up, d marks, x deletes |
| C-x 2, C-x 3 | split the window: one above the other, side by side |
| C-x o, C-x 1 | the next window, only this one |
| C-g | cancel the command you are typing |
| C-x C-c | leave |

M is Alt. If Alt doesn't reach beeros, press Escape and then the key
(Escape f is M-f). The mouse works too: click to move the cursor,
drag to mark a region, the wheel to scroll. When it asks for a file
name, **Tab** completes it.

It knows Lisp too: **C-x C-e** runs the expression before the cursor
and shows its value at the bottom, and **C-h f** explains the name at
the cursor. All the keys: [beermacs.md](../beermacs.md).

## Files from the REPL

```clojure
(beer.fs/ls "~")                          ; names in a directory
(spit "~/notes/todo.txt" "buy beer\n")    ; write a file
(spit "~/notes/todo.txt" "drink it\n" :append true)
(slurp "~/notes/todo.txt")                ; read it back
(beer.fs/exists? "~/notes/todo.txt")      ; => true
(beer.fs/stat "~/notes/todo.txt")         ; :size, :mtime, :type ...
(beer.fs/mkdir! "~/notes/old")            ; a directory (its parent must exist)
(beer.fs/mv! "~/notes/todo.txt" "~/notes/old/todo.txt")
(beer.fs/rm! "~/notes/old/todo.txt")
(beer.fs/rmdir! "~/notes/old")            ; only when empty
```

`slurp` and `spit` are the language's own; they go through `beer.fs`
like everything else, so `~` works there too.

**Inside a package.** A `.tar` file in a path reads like a directory:

```clojure
(beer.fs/ls "/pkg/hello.tar/")
(slurp "/pkg/hello.tar/beer.edn")
```

## For programmers

- `beer.fs` (`/lib/beer/fs.beer`) keeps a table of mounted file
  systems: `(beer.fs/mounts)`. `/` is ext2 on the disk, `/tmp` a RAM file
  system, `/srv` the named channels. New kinds plug in with
  `beer.fs/register-type!`.
- The ext2 code has no journal. If beeros stops in the middle of a
  write, check the image on the host with `e2fsck -f build/disk.img`.
- Programs that open files call `(beer.user/recent! path)`, so the file
  shows in Home's Recent list.

The design notes: [filesystem.md](../filesystem.md) (ext2, the write
path, the tar reader) and [home.md](../home.md) (homes, users).

Next: [4. Making it yours](04-making-it-yours.md).
