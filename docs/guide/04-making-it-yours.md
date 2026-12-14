# 4. Making it yours

Your settings are two files in your home, both plain text you can open
in the editor:

- **`~/profile.edn`**: settings, as data.
- **`~/init.beer`**: code that runs when you log in.

## Settings: `~/profile.edn`

The system's settings are in `/etc/beeros.edn`. Your profile is laid
over them: a key you set wins, the rest stay the system's. A new
profile is just your name:

```clojure
{:name "beer"}
```

These are the keys a profile may set:

```clojure
{:name    "Nikos"                          ; shown in Home and the user picker
 :ui      {:theme beer.themes.paper}       ; the look
 :console {:wm {:ns beer.wm.classic        ; the window manager
                :clock-offset 120}}        ; the bar's clock: minutes from UTC
 :home    false                            ; don't open Home at login
 :beermacs {:addons [beermacs.dired]}      ; the editor's addons (chapter 3)
 :shadow  true}                            ; ~/src ahead of /lib (below)
```

Maps merge key by key: `{:console {:wm {:clock-offset 120}}}` changes
the clock and keeps the rest of the system's `:console` settings.

**Home's Settings** writes the common ones for you: the theme (it
changes at once), the window manager and the clock (both from the next
login). From a REPL:

```clojure
(beer.user/set-profile! [:ui :theme] 'beer.themes.paper)   ; write one setting
(beer.user/profile)                                        ; the settings in force
```

`set-profile!` keeps the comments at the top of the file.

## The look

Three themes come with beeros: `beer.themes.classic` (dark), `paper`
(light) and `bevel` (raised buttons and frames). Switch from Home, the
beer menu, or a REPL:

```clojure
(beer.ui.theme/use! 'beer.themes.bevel)
```

Every window repaints at once. A theme is a map of colours, fonts and
sizes in `/lib/beer/themes/<name>.beer`; copy one into `~/src` to make
your own ([ui.md](../ui.md) lists the keys).

## The window manager

`:console {:wm {:ns ...}}` picks it:

- `beer.wm.bar` (the default): the menu bar, search and clock from
  chapter 1.
- `beer.wm.classic`: no bar; a click on the desktop opens a terminal.

Home's Settings switches between them from the next login.

## Code at login: `~/init.beer`

`~/init.beer` runs after the window manager has started. Anything you
can type at a REPL can go in it:

```clojure
;; my tools, ready in every REPL
(require 'my.tools)

;; start the file browser
(beer.pkg/start "files")

;; a helper of my own
(defn notes [] (beer.fs/ls "~/notes"))
```

If it fails, the error is printed and the rest of the login goes on.

## Your libraries: `~/src`

`~/src` is on the load path, so `~/src/my/tools.beer` is the namespace
`my.tools` (chapter 2). It comes after the system's `/lib/`, so a file
of yours can't replace a system namespace by accident. With `:shadow
true` in your profile it comes first: then `~/src/beer/wm/bar.beer`
would replace the bar, for you only.

**Changing the system itself.** The system's source in `/lib/beer` can
be edited too (by anyone: users here are not security). To make a
changed built-in library load at every boot, list its namespace under
`:reload` in `/etc/beeros.edn`:

```clojure
 :reload [beer.lineedit]
```

## Users

beeros can have several users, each with a home, settings and history.
They are **profiles, not security**: there are no passwords, and
anyone can read anyone's files. They are for sharing one machine
tidily.

- **Switch user...** (in Home and the beer menu) shows the user picker:
  a button per user, and **New user...**. Choosing someone closes this
  session's windows and logs them in: their theme, their `~/init.beer`,
  their Home.
- From a REPL:

```clojure
(beer.user/users)                      ; => {"beer" {:name "beer" :uid 1000}}
(beer.user/add! "nikos" {:name "Nikos"})   ; a user and their home
(beer.user/current)                    ; => "beer"
```

- **At boot** `/etc/beeros.edn` logs in its `:user` (`"beer"`). Leave
  `:user` out, and boot shows the picker instead.

The serial console shares the session: after a switch, its `~` is the
new user's home too.

## For programmers

- `beer.user` (`/lib/beer/user.beer`): `login!`, `logout!`, `profile`,
  `set-profile!`, `add!`, `recent`, `path`. The system keys
  (`:net`, `:reload`, `:hostname`) can't be set from a profile.
- Boot order: `/etc/init.beer` logs the user in, applies the theme,
  starts the window manager, opens Home, then runs `~/init.beer`.
- New files get the user's uid in ext2 (`beer.fs/stat` shows `:uid`);
  nothing checks it.

The design notes: [home.md](../home.md), [ui.md](../ui.md) (themes),
[console.md](../console.md) (the window managers).

Next: [5. Your first program](05-first-program.md).
