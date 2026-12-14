# Home: users, their files, their projects

Status: steps 1-4 built (2026-12-12/13: `beer.user`, `~` paths,
`/home/beer`, login at boot, owners, `~/history`, projects, the home
window and the user picker); step 5, the "use" docs: the guide,
chapters 1-5 (docs/guide/, 2026-12-13). Step 10 of docs/ui.md "Order of work".

Someone sits down at beeros to write something. They need a place for
it: their own namespaces, programs in progress, notes, their settings
and history. Sometimes it's more than one person on the same machine,
a family computer or a classroom one, taking turns.

## Decisions

- **`/home/<name>`.** The layout is Unix already (`/bin /etc /lib
  /share /var`); `/home` is where people will look.
- **Users are profiles, not security.** Logging in says who you are: it
  picks your home, settings, init file and history. Nothing stops one
  user reading another's files. That is the Lisp Machine's model (you
  logged in to load your init file and find your files) and the right
  weight for a shared teaching machine. ext2 records an owner on every
  inode, so files are stamped with the user's id now, and permissions
  can be enforced later if networking makes it matter.
- **Both ways in:** `:user "beer"` in `/etc/beeros.edn` logs that user
  in at boot; without it, the WM asks who you are (a picker). "Switch
  user" in the beer menu either way.
- **The disk ships one user, `beer`,** with `/home/beer` set up, and
  logs it in at boot.

## A home

```
/home/beer/
  profile.edn     settings, layered over /etc/beeros.edn
  init.beer       run when you log in, after /etc/init.beer
  src/            your namespaces, on *load-path*: (require 'my.tools)
  projects/<p>/   programs in progress: beer.edn + src/, a package as a
                  directory, runnable as is; packed into /pkg/<p>.tar to
                  install it for everyone
  notes/          text files for the editor
  history         REPL history, one form per entry
  desktop.edn     later: what the desktop shows (GEM-style icons)
```

Only `profile.edn` and the directories are made for a new user; the
rest appears when used.

### profile.edn

The keys of `/etc/beeros.edn` that are about a person, merged over it
(maps merge one level deep: `{:ui {:theme ...}}` keeps the system's
other `:ui` keys):

```clojure
{:name     "Nikos"                       ; shown in the bar and the picker
 :ui       {:theme beer.themes.paper}
 :console  {:wm {:clock-offset 120}}     ; minutes from UTC
 :keyboard {:layout :us}
 :beermacs {:addons [beermacs.dired]}}  ; editor addons (docs/beermacs.md)
```

System keys (`:net`, `:reload`, `:hostname`) stay the system's. Some
settings only take effect when the session starts (the WM), others at
once (`:ui :theme`, through `beer.ui.theme/use!`).

## Users (`beer.user`)

`/lib/beer/user.beer`. Who exists is `/etc/users.edn`:

```clojure
{"beer"  {:uid 1000 :name "beer"}
 "nikos" {:uid 1001 :name "Nikos"}}
```

(home is `/home/<login>` unless `:home` says otherwise; uid 0 is the
system.)

```clojure
(beer.user/current)        ; => "beer", or nil (the system)
(beer.user/home)           ; => "/home/beer/"
(beer.user/path "notes")   ; => "/home/beer/notes"; ~ in paths, see below
(beer.user/users)          ; => the map in /etc/users.edn
(beer.user/add! "nikos" {:name "Nikos"})   ; users.edn + /home/nikos
(beer.user/login! "nikos") ; end this session, start nikos's
(beer.user/profile)        ; /etc/beeros.edn merged with the profile
```

- **One session at a time** for the whole machine. A session is: the
  user, the merged config, `*load-path*` with `~/src/`, the WM and its
  windows, the history. `*load-path*` is global in beerlang, which fits:
  one person at the keyboard. Switching user closes the session's
  windows (asking first if a window says it has unsaved work, later) and
  starts the next.
- **The serial REPL shares the session** (decided while building:
  keeping it the system's would need a user per task, for no gain with
  one person at the machine). `(beer.user/logout!)` makes nobody logged
  in: `~` is `/` again.
- **`~`** in `beer.fs` paths means the current user's home (`beer.fs`
  expands a leading `~/`; with no user, `/`). Programs that store
  things per person write under `~`.
- **Ownership:** while a user is logged in, `beer.ext2` stamps new
  inodes with their uid (and gid = uid). `beer.fs/stat` shows it. No
  checks.

## Session start

`/etc/init.beer` today: config, `/srv`, reloads, network, then the WM
(or a full-screen terminal) with a REPL in it. With users:

1. Read `/etc/beeros.edn` (system part: `/srv`, `:reload`, network) as
   now.
2. `:user` set → `beer.user/login!` it; else the WM starts with no user
   and shows the picker (a beer.ui window: one button per user, "New
   user..."). The serial REPL never waits for it.
3. `login!`: set the current user, merge the profile, put `~/src/` on
   `*load-path*` (ahead of `/lib/`? after: a user can't shadow system
   namespaces by accident; `:shadow true` in the profile to allow it),
   add `~/projects/` to the package path, load `~/history` into the
   line editor, apply `:ui`, then run `~/init.beer` (errors printed,
   not fatal), then open the home window.

## Projects: packages as directories

`beer.pkg` runs a package from its tar (`/pkg/files.tar`). `beer.fs`
reads directories and tars alike, so `run` works on a directory
already: only `installed` and `rescan!` look for tars alone. Changes:

- **The package path** becomes `/pkg` plus `~/projects`; in
  `~/projects` every directory with a `beer.edn` is a package, and its
  directory goes on `*load-path*` (its `:paths`, e.g. `src/`). A
  project with the same name as an installed package wins while you
  work on it (the bar's Programs menu marks it).
- **`(beer.pkg/new! "game")`** makes `~/projects/game/` with a
  `beer.edn` (`:name :version :description :main game.core :paths
  ["src"]`), `src/game/core.beer` with a `-main` that opens a window
  saying hello, and a `README`.
- **`(beer.pkg/pack! "game")`** writes `/pkg/game.tar` from the
  project (and `rescan!`s): everyone on the machine gets it. With
  `beer.ustar/archive`/`write!` (written 2026-12-12: byte contents,
  directories, prefix and pax long names; checked with the host's
  `tar`). beerlang's `beer.tar/create` writes through `fopen`, past
  `*fs*`, and cuts contents at a zero byte: beerlang TODO.md request
  18.
- Reloading while working: `beer.pkg/run` (so Run, `start`) loads
  again the project's namespaces whose files changed since the last
  run (`refresh!`, mtime and size; 2026-12-13). By hand:
  `(beer.reload/ns! 'game.core)`, and later the editor's `C-c C-k`.

## History

Like bash with `histappend`. Each REPL keeps its own history, loaded
from `~/history` when it starts (or the user changes); every entry is
appended to the file at once, a multi-line form as one line. So a new
REPL sees everything typed so far, and REPLs already open don't see
each other's new entries (Up in one REPL is that REPL's past). The file
is cut to the newest `history-max` (500) when it doubles. Details:
docs/console.md "History file".

## The home window

Opened at login (and from the beer menu, "Home"). A beer.ui window:

```
┌ beer ─────────────────────────────────────────────────────────────┐
│ Projects                 [New]  │ Recent                          │
│  game       Run  Edit  Pack     │  ~/notes/todo.txt               │
│  tools      Run  Edit  Pack     │  ~/projects/game/src/game/...   │
│                                 │                                 │
│ Notes                    [New]  │ Programs                        │
│  todo.txt                       │  beermacs  bounce  files  hello │
│  ideas.txt                      │                                 │
│                                                                   │
│ [REPL]  [Help]  [Files]  [Settings]          logged in as beer    │
└───────────────────────────────────────────────────────────────────┘
```

- **Run** is `beer.pkg/start` on the project; **Edit** opens its main
  file in the editor (beermacs today); **Pack** is `pack!`.
- **Recent**: files opened by the editor and the files browser
  (`~/recent.edn`, the last 20).
- **Settings**: a small form over `profile.edn` (theme, clock offset,
  keyboard), saved with `spit`.
- Later, the editor shows the same as a `*home*` buffer, and the
  desktop shows `desktop.edn`'s icons.

## Built (step 1, 2026-12-12)

- `/lib/beer/user.beer`: `users`, `info`, `current`, `home`, `path`,
  `uid`, `display-name`, `profile` (only `:name :ui :console :keyboard :home :beermacs`
  from the profile; maps merge at every depth), `add!` (valid logins:
  a-z first, then a-z 0-9 - _; uids from 1000), `make-home!`, `login!`
  (`{:boot? true}` leaves the theme and `~/init.beer` to
  `/etc/init.beer`), `logout!`, `run-init!`, `apply-ui!`.
- `beer.fs/expand`: a leading `~` or `~/` is `(beer.user/home)`
  (`beer.fs/home-dir`, a fn; `/` with nobody logged in), in every
  `beer.fs` call and so in beerlang's `slurp`, `spit`, `load-file` and
  `require`.
- `beer.pkg/user-paths`: the user's `~/src/` stays on `*load-path*`
  through `rescan!` (after the system's paths, or first with `:shadow
  true` in the profile).
- `/etc/init.beer` logs `:user` in before the theme and WM start, takes
  `:ui` and `:console` from the merged profile, and runs `~/init.beer`
  last. The disk has `/etc/users.edn` with `beer` (uid 1000) and
  `/home/beer` (profile, an init file with examples, `src/`,
  `projects/`, `notes/welcome.txt`); `/etc/beeros.edn` has `:user
  "beer"`.

## Built (step 2, 2026-12-12)

- Owners: `beer.ext2/owner` (a fn → `[uid gid]`) stamps new inodes;
  beer.user sets it to the current user's uid (gid = uid), or the new
  user's while `make-home!` runs (`beer.user/*owner*`). `beer.fs/stat`
  shows `:uid :gid`. `make disk` runs `scripts/disk-owners.sh`: the
  image is the system's (0), each `/home/<login>` its user's (from
  `/etc/users.edn`), since `mke2fs -d` copies the host's uids.
- History: above; `beer.lineedit/history-file`, `load-history!`, per-tty
  `:history` atoms (beer.term gives each terminal one).
- Session start (`/etc/init.beer`) was done in step 1.

## Built (step 3, 2026-12-12)

- `beer.pkg/project-path` (beer.user sets `[~/projects]` at login, `[]`
  at logout); `projects`, `roots` (projects, then tars), `load-paths`
  (a project's `:paths`, default `src`); `installed` lists projects
  first, with `:project? true`; `rescan!` puts their paths after `/lib/`
  and before the tars, so a project shadows its installed tar.
- `(beer.pkg/new! "game")`: `beer.edn` (`:main game.core`, `:paths
  ["src"]`, `:terminal false`), `src/game/core.beer` (a beer.ui window
  saying hello, or a println without the WM), `README`. Names: a-z
  first, then a-z 0-9 -; `-` becomes `_` in the file path.
- `(beer.pkg/pack! "game")`: `/pkg/game.tar` with `beer.edn`, `assets/`
  and the `:paths` trees at the top (the layout `make disk` gives
  `packages/`), dot files left out; `beer.ustar/write!`; drops the
  tar's cache entry and rescans.
- The bar's Programs menu marks projects; beer.search's package source
  watches `roots`.
- Found on the way: the beerlang virtio-blk driver had no lock, so two
  tasks reading at once (the bar's search warm-up and `~/init.beer` at
  boot) overwrote each other's request: io-errors. One request per
  device now (`with-lock`, `lib/virtio_blk.beer`).

## Built (step 4, 2026-12-13)

`/lib/beer/home.beer` (`beer.home`), a beer.ui window:

- **Projects** (`~/projects`): Run, Edit (the `:main` file in
  beermacs), Pack (a dialog says where the tar went), New... (a
  `beer.ui/prompt!` for the name, then `beer.pkg/new!`). Enter or a
  double click runs one.
- **Notes** (`~/notes`): Open in beermacs, New... (`.txt` added when the
  name has no extension).
- **Recent**: `~/recent.edn` through `beer.user/recent` and `recent!`
  (beermacs calls it for every file it opens; any program may).
- **Settings**: theme (applied at once), WM and clock offset (from the
  next login), written with `beer.user/set-profile!`, which keeps the
  profile's leading comment lines and writes one key per line.
- REPL, Files, Help, Refresh; "Switch user..." opens the picker.
- Not in it (decided 2026-12-13): a Programs list, since the bar's
  Programs menu has them.

Opening: at login (`/etc/init.beer`, unless the profile has `:home
false`), the beer menu's "Home", Ctrl-Alt-Home. With no `:user` in
`/etc/beeros.edn` the WM shows the picker instead: one button per user,
"New user..." (`beer.user/add!`). Choosing someone is
`beer.home/switch!`: this session's normal windows close, `login!`
(their theme, `~/init.beer`), their Home opens. The WM keeps running;
a different WM in their profile starts at the next boot.

## Order of work

1. (done, above) `beer.user` (users.edn, current, home, `~` in
   `beer.fs`, login!, profile merge) and `/home/beer` on the disk image;
   `:user "beer"` in `/etc/beeros.edn`.
2. (done) `/etc/init.beer` session start; ext2 owner stamping; history
   in `~/history`.
3. (done) Projects: directory packages in `beer.pkg`, `new!`, a ustar
   writer and `pack!`.
4. (done) The home window; the picker and "Switch user" in the bar WM.
5. (done) The "use" docs: docs/guide/ chapters 1-5 (getting started,
   files and notes, making it yours, a first program).

## Open questions

- `~/src/` before or after `/lib/` on `*load-path*` (after, above;
  shadowing system namespaces is how you'd patch your own copy of
  one).
- Should switching user keep the WM running (close the windows only),
  or restart it (the profile may name another WM)? Restart is simpler
  and honest.
- A user's own themes: `~/src/my/theme.beer` works already if `~/src`
  is on `*load-path*`; the picker for themes could list them.
- Per-user packages that aren't projects (installed for one person
  only): `~/pkg/`? Not until someone needs it.
