# 1. Getting started

beeros is a small computer that boots straight into Lisp. There is no
Linux under it: the kernel starts the beerlang VM, and everything after
that is beerlang code — the file system, the window manager, the
programs, this help. All of it is on the disk as source
(`/lib/beer/...`), and all of it can be read, changed and reloaded
while it runs.

This chapter gets you to the desktop and shows you around. Chapter 5,
[Your first program](05-first-program.md), writes a program.

## Starting it

beeros runs in QEMU, so you need no hardware. Once per machine, set up
the cross compiler and its C library (about ten minutes):

```
scripts/setup-toolchain.sh
```

Then build and start it with graphics:

```
make run-gfx BOARD=virt-riscv
```

Two things open:

- **The QEMU window** is the screen, keyboard and mouse.
- **The terminal you typed the command in** is the serial console. It
  has a REPL too, in the same running system: a value you define in
  one is there in the other.

When QEMU's window has taken the mouse, Ctrl-Alt-G gives it back. To
stop beeros, close the QEMU window.

**Your files are kept.** The disk is `build/disk.img`, and `make
run-gfx` never rebuilds an existing one, so what you save is there
next time. `make disk` does build a new one from `rootfs/` (the old one
is kept as `build/disk.img.bak`): it starts your home over.

## What you see

![The desktop after boot](img/desktop.png)

- **The bar** across the top: menus on the left, a search box and a
  clock on the right.
- **A terminal** with a REPL (`user:1>`).
- **Home**: your projects, notes, recent files and settings.

You are logged in as `beer`, whose home is `/home/beer` (`~` for
short). Users here are profiles, not security: each has a home, a
history and settings, and anyone at the keyboard can switch.

## The bar

- **beer**: About, Home, Help, New terminal, Files, the themes, and
  Switch user.
- **Programs**: the installed programs, and your projects (marked
  "(project)"). Choosing one starts it.
- **Windows**: the open windows; choosing one brings it to the front.
- **The search box** searches everything at once as you type: function
  names and their documentation, programs, commands and these pages.
  Enter opens the first result; Down goes into the list. A program
  starts, a command runs in a terminal, anything else opens in the
  help window.

## Windows

Click a window to bring it to the front and give it the keyboard. Drag
its title to move it; the box at the right of the title closes it.

| key | does |
|---|---|
| F1 | the help window: search, results, pages with links |
| F10 | open the beer menu (then arrows, Enter, Escape) |
| Ctrl-Alt-Space | go to the search box |
| Ctrl-Alt-Home | Home |
| Ctrl-Alt-Enter | a new terminal |
| Ctrl-Alt-Tab | the next window |
| Ctrl-Alt-W | close the window in front |
| Ctrl-Alt-H | help in a terminal window |
| Ctrl-C, Ctrl-\ | stop what the REPL in front is running |

The Ctrl-Alt keys are there for when QEMU has taken the mouse.

## Home

Home opens when you log in (the beer menu or Ctrl-Alt-Home brings it
back).

- **Projects** are the programs you are writing, in `~/projects`:
  Run, Edit, Pack and New... ([chapter 5](05-first-program.md)).
- **Notes** are text files in `~/notes`: Open, New....
- **Recent** lists the files you opened lately.
- **Settings**: the theme (it changes at once; try "paper"), the
  window manager and the clock's offset from UTC (both from the next
  login). They are saved in `~/profile.edn`.
- **REPL**, **Files**, **Help**: a new terminal, the file browser, the
  help window. **Refresh** reads the lists again.

## The REPL

Type an expression and press Enter:

```
user:1> (+ 1 2)
3
user:2> (beer.fs/ls "~")
("history" "init.beer" "notes" "profile.edn" "projects" "src")
```

Up and Down go through what you typed before (kept in `~/history`), Tab
completes a name. `(beer.help/describe 'beer.fs/ls)` tells you what a
function does, and F1 finds anything. A long form can be stopped with
Ctrl-C.

## For programmers: what happened at boot

1. The kernel starts the beerlang VM and loads the built-in libraries:
   drivers, the file system, packages, the line editor.
2. It mounts the disk at `/` and runs `/etc/init.beer`.
3. `/etc/init.beer` reads `/etc/beeros.edn`, logs in its `:user`
   (`beer.user/login!`), applies the theme, starts the window manager
   (`beer.wm`, here `beer.wm.bar`), opens Home, and runs your
   `~/init.beer`.

Each step is a file you can read: `/etc/init.beer`, `/etc/beeros.edn`,
`/lib/beer/user.beer`, `/lib/beer/wm/bar.beer`. The design notes behind
them: [home.md](../home.md) (users, homes, projects) and
[console.md](../console.md) (terminals, the window managers).

Next: [2. The REPL](02-the-repl.md).
