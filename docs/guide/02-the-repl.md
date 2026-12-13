# 2. The REPL

The REPL (read, eval, print, loop) is where you talk to beeros. You type
an expression, it runs it and prints the value. There is one in every
terminal window, and one on the serial console (the terminal you
started QEMU from). They all run in the same system: a function you
define in one can be called from the others.

```
user:1> (+ 1 2)
=> 3
user:2> (defn hello [nm] (str "hello, " nm))
=> #<fn hello>
user:3> (hello "you")
=> "hello, you"
```

The prompt says which namespace you are in (`user`) and counts the
inputs. The language is beerlang, a Clojure dialect: if you know
Clojure, most of it is what you expect.

## Editing a line

The line editor uses Emacs keys:

| keys | do |
|---|---|
| Left, Right, C-b, C-f | move a character |
| C-Left, C-Right, M-b, M-f | move a word |
| Home, End, C-a, C-e | start, end of the line |
| Backspace, Delete, C-d | delete a character |
| C-k, C-u | delete to the end, to the start |
| C-w, M-d | delete a word back, forward |
| C-y | put back what you deleted |
| Up, Down | earlier and later inputs |
| Tab | complete a name; Tab again lists the choices |
| C-l | clear the screen |
| C-c | throw away what you are typing |

When you type a closing bracket, its opening one is highlighted.
**Enter** runs the input when its brackets balance; otherwise it goes
on to a new line, with `...` as the prompt, so a long form can be typed
over several lines:

```
user:4> (defn twice [x]
...       (* 2 x))
=> #<fn twice>
```

Tab completes from the namespace you are in and from `beer.core`;
`beer.fs/` followed by Tab lists what `beer.fs` has.

**History.** What you type is kept in `~/history` (the newest 500
inputs), so Up finds it again after a reboot. Each REPL has its own
list while it runs, like bash: a new terminal sees everything typed so
far.

## Stopping something

**Ctrl-C** stops the expression that is running (at the prompt it
throws away the line instead). If a program uses Ctrl-C itself, the
editor for one, `Ctrl-\` always stops it. The REPL then prints a
new prompt.

## When something goes wrong

An error prints a line starting with `Error:` and the REPL carries on:

```
user:5> (/ 1 0)
Error: /: division by zero
user:6> (nth [1 2] 5)
Error: nth: index out of bounds
user:7> (undefined-thing 3)
Error: LOAD_VAR: undefined var 'undefined-thing'
```

The last one means there is no such name in the namespace you are in:
a typo, or a namespace that hasn't been loaded (`require` it).

## Finding things

Everything in beeros has a name you can look up, and most names say
what they do.

- **F1** opens the help window: type a word, and it searches names,
  their documentation, programs, commands and these pages. Enter opens
  the first result.
- **The search box** in the bar does the same from anywhere.
- At the REPL:

```clojure
(doc map)                               ; a beer.core function
(beer.help/describe 'beer.fs/ls)        ; any name: arguments, docstring
(beer.help/apropos "directory")         ; names whose name or docs match
(beer.help/namespaces)                  ; every loaded namespace
(beer.help/browse)                      ; the help browser, in this terminal
```

`apropos` gives pairs of a name and the first line of its
documentation:

```
user:8> (take 3 (beer.help/apropos "directory"))
=> (["beer.fs/mv!" "Rename or move a file or directory (both paths on the same file system)."]
    ["beer.ext2/ls" "Names in the directory at path, without . and .."]
    ...)
```

In `browse` (also Ctrl-Alt-H) the arrows move, Space and `b` page,
Enter follows a name or a page, `/` searches, Backspace goes back, `g`
goes to the start and `q` quits.

## Namespaces

Names live in namespaces: `beer.fs/ls` is `ls` in `beer.fs`. You are
in `user` at the start.

```clojure
(require 'beer.image)        ; load a namespace from its file
(in-ns 'scratch)             ; move to (or make) another namespace
(in-ns 'user)                ; and back
```

`require` finds `beer.image` in `/lib/beer/image.beer`: a namespace's
name is its path, dots for slashes. It looks in each directory of
`*load-path*` in turn: `/lib/`, your projects, the installed packages
and your `~/src/`.

## For programmers

**Your own library.** Files in `~/src` can be required like the
system's:

```clojure
(beer.fs/mkdir! "~/src/my")
(spit "~/src/my/tools.beer" "(ns my.tools)\n(defn twice [x] (* 2 x))\n")
(require 'my.tools)
(my.tools/twice 21)          ; => 42
```

**Changing code while it runs.** `(beer.reload/ns! 'my.tools)` loads a
namespace's file again. Code that calls a function by name uses the new
definition at once; nothing needs restarting. This works for the
system's own namespaces too: their source is in `/lib/beer/` (the bar
you see is `/lib/beer/wm/bar.beer`). Chapter 4 shows how to keep such a
change across reboots.

**The REPL is code too.** It reads every input with
`(beer.lineedit/read-form beer.lineedit/prompt)`; `beer.lineedit` is
`/lib/beer/lineedit.beer`. The design notes: [console.md](../console.md).

Next: [3. Files and notes](03-files-and-notes.md).
