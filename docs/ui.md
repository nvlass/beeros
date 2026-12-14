# UI: themes, widget libraries, swappable WMs

Design; steps 1 to 5 of "Order of work" are built (2026-12-12). It builds on what
exists: `beer.gfx` surfaces, `beer.input` events, `beer.font`, and the
WM contract and canvases in docs/console.md.

Goals:

- A **look and feel** that is data you can swap: colours, fonts,
  metrics, and painter functions where data isn't enough. The WM and
  the widgets read the same theme.
- **Widget libraries** that work under any WM and full screen, as
  libraries (packages), not part of the WM.
- More than one **programming model** over the same widgets: a data one
  (re-frame / Elm: state is a value, handlers are pure) and an object
  one (Swing-style: components you hold and mutate, listeners). Same look,
  same behaviour; they differ only in how a program holds state.
- A **swappable WM**, chosen in `/etc/beeros.edn`.

## Layers

| layer | gives | status |
|---|---|---|
| `beer.gfx`, `beer.input` | surfaces, owner map, events | exists |
| `beer.wm` (any WM) | windows, canvases (`canvas!`: a surface and an `:events` channel), focus | exists; becomes a front (below) |
| `beer.ui.theme` | the look: colours, fonts, metrics, painters | new |
| `beer.ui.core` | geometry, layout, hit testing, focus order, painting, damage, text editing | new |
| `beer.ui` (A) | the data model: one value per window, pure handlers, messages | new |
| `beer.ui.objects` (B) | the object model: component handles, setters, listeners, as an A app | new, after A |
| apps | | |

Nothing below `beer.ui.core` knows about widgets; nothing in A or B
paints or lays out by itself.

## A window is a canvas

A UI window is a `beer.wm/canvas!`: `{:id :surface :w :h :scale
:events}`. The WM routes input to it (keys while it has the focus,
pointer events over it, in its coordinates) and sends `{:type :close}`.
So routing between windows is the WM's; routing inside a window is the
library's. A full-screen canvas gives a program the whole screen with
the same code.

**One task per window owns its state.** It takes events from `:events`,
dispatches, paints, and `show!`s. Other tasks don't touch the state; they
put messages on the window's `:inbox` channel, which the window task
reads like events. That is the rule `beer.term` already keeps (the
renderer owns the term atom): painting and updating never race, and no
`swap!` retries halfway through a paint.

## Look and feel: the theme

A theme is a map:

```clojure
{:name    "classic"
 :font    {:name "helvetica-12" :fallback "terminus-12"}  ; widgets, titles
 :mono    "terminus-16"                    ; the WM's terminals; nil = 8x8
 :colors  {:bg 0x303540 :fg 0xE0E0E0 :accent 0xE8B860
           :field-bg 0x101418 :frame 0x606878 :frame-active 0xE8B860
           :selection 0x405880 :disabled 0x808080}
 :metrics {:border 2 :padding 4 :spacing 4 :title-h 18 :scrollbar 10}
 :paint   {:button (fn [surf rect w state theme] ...)    ; optional, per kind
           :frame  (fn [surf rect title active? theme] ...)}}
```

- **Data first.** Most themes change only `:colors`, `:metrics` and
  `:font`. The default painters read those.
- **Painters for real changes.** `:paint` maps a widget kind (and WM
  parts: `:frame`, `:desktop`, `:cursor`) to a fn. Lookup: the widget's
  own `:paint`, then the theme's, then the default. A painter draws only
  inside its rect, on the surface it gets, from the widget and its
  visual `state` (`#{:focused :hover :pressed :disabled}`).
- **Themes are files.** `/lib/beer/themes/*.beer` or packages; each
  defines a map. `/etc/beeros.edn` picks one: `{:ui {:theme
  beer.themes.classic}}`. `(beer.ui.theme/use! t)` switches at runtime
  and asks every window to repaint (a message on each `:inbox`, and the
  WM redraws its frames).
- **Metrics feed layout.** A widget's preferred size comes from the
  theme (font height, padding, border), so a bigger font makes bigger
  buttons without touching the app.

### Fonts (built, 2026-12-12)

Bitmap fonts in `/share/fonts`, loaded by name with
`(beer.font/font spec)` (once; cached):

| spec | font |
|---|---|
| `nil` | the built-in 8x8 (ASCII) |
| `"terminus-16"` | `/share/fonts/terminus-16.bfnt` |
| `"/some/file.psf"` | a path: `.bfnt`, PSF2 or PSF1 |
| `{:name "helvetica-12" :fallback "terminus-12"}` | characters Helvetica lacks (Greek, most symbols) come from Terminus, on the same baseline |

Shipped (772 KB): **Terminus** 12/14/16/20/24 and 12/16 bold
(monospaced, Latin, Greek, Cyrillic, box drawing; OFL) and **Adobe
Helvetica** 10/12/14/18/24 and 10/12/14/18 bold (proportional, Latin;
the X11 75 dpi BDFs, permissive licence). Licences next to them.
`(beer.font/available)` lists them.

- **`.bfnt`** is ours (`scripts/bdf2font.py` converts a BDF): each glyph
  in a fixed cell, so the one native `beer.gfx/blit-bits-on!` draws it,
  plus per-glyph advances, the pen's place in the cell (`:x-off`), the
  baseline (`:cell-ascent`) and the line height (`:line-h`), apart from
  the cell, so accented capitals may overhang the line. Sources:
  `terminus-font-4.49.1` (sourceforge) and xorg `font-adobe-75dpi-1.0.4`.
- **Measuring:** `text-width`, `char-width`, `fit` (characters that fit
  in n pixels), `index-at` (the boundary nearest a pixel offset),
  `line-height`, `ascent`. `draw-on!` puts a string's line top-left at
  (x,y) and returns the x after it.
- **In the theme:** `:font` (widgets, WM titles) and `:mono` (WM
  terminals; `:font` in the WM's options overrides it). The default
  theme has Helvetica 12 + Terminus 12 and Terminus 16; paper Helvetica
  14. A font that fails to load falls back to the 8x8. `beer.ui`
  windows default to `:scale 1` (2 with the 8x8 font).
- **Cost** (QEMU): loading a font ~50 ms; measuring ~23 µs a
  character; a full paint of the core test window 10.6 ms (8.1 with the
  8x8). A `text-width` native would be the first optimisation.
- **Not done:** outline fonts (TrueType: stb_truetype as a native, for
  big text in the graphics editor), anti-aliasing (needs an alpha blit),
  kerning, per-widget fonts (`:font` on a widget).

## The shared core (`beer.ui.core`)

Everything here is pure functions over plain data, shared by A and B:

- **Layout.** `(layout tree rect theme)` → `{id rect}`. Containers:
  `:row`, `:column` (with `:grow` weights), `:stack` (overlays),
  `:grid`, `:scroll` (a viewport with an offset). Leaves report a
  preferred size from the theme. Recomputed when the tree or the window
  size changes, not on every event.
- **Hit testing.** `(hit tree layout [x y])` → the deepest widget whose
  rect contains the point, children before parents, later siblings
  first (they're drawn on top). A `:scroll` container subtracts its
  offset when it descends: a "window inside a widget" is just a
  container with a coordinate transform, not a new routing level.
- **Focus order.** `(next-focus tree id)` / `(prev-focus tree id)`:
  tree order over widgets whose kind is focusable and that aren't
  disabled; Tab and Shift-Tab use them.
- **Painting.** `(paint! surf tree layout ids theme)` paints the given
  widgets with the theme's painters.
- **Damage.** Updates report the ids that changed; only their rects are
  repainted and shown. A layout change repaints everything.
- **Text editing.** A single-line model (text, cursor, selection) for
  text fields, kept close to `beermacs.buffer` so a multi-line text
  area can be that buffer later.

### Built (step 2)

`beer.ui.core` (`/lib/beer/ui/core.beer`):

| call | does |
|---|---|
| `(state tree app)` | the window state from a hiccup-like tree; missing ids are `[:auto n]` |
| `(layout st [x y w h])` | `:layout` for every widget: `:row`, `:column`, `:panel` (`:layout :row`), `:window`; `:grow`, `:padding`, `:spacing`, `:width`, `:height` |
| `(hit st x y)`, `(next-focus st id d)`, `(visual st id)` | hit testing, Tab order, the painter's state set |
| `(step st ev)` | one canvas event → `{:state :msgs :dirty}`: the widget events of the table below, bubbling, `:on-enter`-style hooks, Tab, and the built-in `[:ui/set path v]` / `[:ui/focus id]` |
| `(paint! surf st ids)` | paints those widgets and what they contain |
| `(reg-kind! k m)` | kinds `:label`, `:button`, `:text` (one-line field: `:bind` or `:text`, `:cursor`, `:on-change`, `:on-submit`) are registered this way |

Measured under QEMU (virt-riscv, the demo window above with 8 widgets):
`step` about 2 ms per event, a full `paint!` 6.5 ms, `show!` of a
300x110 canvas at scale 2 about 2 ms. `show!` still copies the whole
canvas; showing only the dirty rects is for later.

## Library A: the data model (`beer.ui`)

Re-frame / Elm shaped: the UI is described as hiccup-like data, each
window's state is one value, widget handlers are pure, and what the app
does is in registered event handlers.

A running window keeps the `view` it was given; pass the var,
`(ui/window! #'view ...)`, and redefining `view` shows at the next
repaint (vars can be called). beer.ui repaints when the app state
changes.

### What you write

A window with a button, and a panel holding three buttons and a text
box:

```clojure
(def ui
  [:window {:title "Demo" :w 300 :h 160}
   [:button {:id :save :label "Save" :on-click [:save-form]}]
   [:panel {:id :tools :layout :row}
    [:button {:id :b1 :label "One"   :on-click [:pick 1]}]
    [:button {:id :b2 :label "Two"   :on-click [:pick 2]}]
    [:button {:id :b3 :label "Three" :on-click [:pick 3] :disabled? true}]
    [:text {:id :name :bind [:form :name]}]]])

(beer.ui/window! ui {:app {:form {:name "bob"} :picked nil}})
```

- **Actions are data:** `:on-click` is an event vector, dispatched when
  the click happens, not a fn. The tree stays printable, comparable and
  reloadable.
- **`:bind` ties a widget's value to a path in the app state** (a
  "controlled" input): the text box shows and edits `[:form :name]` of
  `:app`; the widget itself keeps only its cursor, selection and scroll.

### What is stored

`window!` flattens the tree; the window task owns this value:

```clojure
{:root  :w
 :focus :name
 :hover :b2                ; the widget under the pointer
 :press :b2                ; the widget the mouse went down on, until it goes up
 :widgets
 {:w     {:kind :window :children [:save :tools]}
  :save  {:kind :button :parent :w     :label "Save"  :on-click [:save-form]}
  :tools {:kind :panel  :parent :w     :layout :row :children [:b1 :b2 :b3 :name]}
  :b1    {:kind :button :parent :tools :label "One"   :on-click [:pick 1]}
  :b2    {:kind :button :parent :tools :label "Two"   :on-click [:pick 2]}
  :b3    {:kind :button :parent :tools :label "Three" :on-click [:pick 3] :disabled? true}
  :name  {:kind :text   :parent :tools :bind [:form :name] :cursor 3 :sel nil :scroll 0}}
 :layout {:save [8 8 80 20] :b1 [8 36 50 20] ...}
 :app   {:form {:name "bob"} :picked nil}}
```

- **Flat, by id.** The tree is the `:children` vectors and `:parent`
  links. A widget's address is its id: updating one is `(update-in st
  [:widgets id] ...)`, moving one doesn't change its address, bubbling
  follows `:parent`. Ids are any values, unique in the window; generated
  rows can use `[:row 17]`.
- **Hover and press are per window, not per widget:** only one widget is
  hovered or pressed at a time. Painters get them as a visual state set
  (`#{:hover :pressed :focused :disabled}`), so entering or leaving a
  button changes no widget.
- **Two kinds of state:** widget-local (cursor, scroll, `:on?` of a
  toggle) in the widget; what the UI is about in `:app`. Nothing hides
  in closures or atoms: a window's state can be printed, saved, diffed,
  or replayed from its events.

### Events

The canvas delivers raw `beer.input` events (in window coordinates);
`beer.ui.core` turns them into widget events:

| raw | becomes | goes to |
|---|---|---|
| `:pointer` x y | `:enter` / `:leave` when the hit widget changes, `:move` | the old and new `:hover` widgets |
| `:button` down | `:mouse-down`; sets `:press`, and `:focus` if focusable | the widget under the pointer |
| `:button` up | `:mouse-up`; `:click` if still over the `:press` widget; clears `:press` | the `:press` widget |
| `:key` down | `:key-down`, then `:char "a"` if `beer.input/key->char` gives one | `:focus` |
| `:key` up | `:key-up` | `:focus` |
| `:wheel` | `:wheel` | the widget under the pointer |

(`:key-down` + `:char` as in the browser's keydown/keypress, Swing's
keyPressed/keyTyped.)

**Routing:** an event goes to its widget's `:on-event`; if the widget
doesn't take it, to the `:parent`, and so on up (Tab in a panel, Esc in
a dialog). Then every event vector the handlers returned is dispatched.

### Widget kinds

A kind is a map of data and pure fns, registered by keyword:

```clojure
(def button
  {:focusable? true
   :on-event
   (fn [w ev app]                                ; -> [w' events], or [w nil]: not mine
     (cond (:disabled? w)                     [w []]
           (= (:type ev) :click)              [w [(:on-click w)]]
           (and (= (:type ev) :key-down)
                (#{:enter :space} (:key ev))) [w [(:on-click w)]]
           :else                              [w nil]))
   :size  (fn [w theme] ...)                     ; preferred size, from the font and metrics
   :paint :button})                              ; painter looked up in the theme

(def text
  {:focusable? true
   :on-event
   (fn [w ev app]
     (let [s (get-in app (:bind w) "")]
       (case (:type ev)
         :char     [(update w :cursor inc)
                    [[:ui/set (:bind w) (insert-at s (:cursor w) (:char ev))]]]
         :key-down (case (:key ev)
                     :left      [(update w :cursor dec-to-0) []]
                     :backspace [(update w :cursor dec-to-0)
                                 [[:ui/set (:bind w) (delete-before s (:cursor w))]]]
                     [w nil])                    ; Tab etc. bubble to the panel
         [w nil])))
   :paint :text})

(reg-kind :button button)
(reg-kind :text text)
```

Every kind also takes `:on-enter`, `:on-leave`, `:on-focus` and
`:on-blur` event vectors on the instance, so most customisation is data:

```clojure
[:button {:id :save :label "Save" :on-click [:save-form]
          :on-enter [:show-hint "Saves the form"] :on-leave [:hide-hint]}]
```

**Extending a kind** is building a new map from the old one; calling the
old `:on-event` is what "super" was:

```clojure
(reg-kind :hint-button
  (assoc button
    :on-event (fn [w ev app]
                (case (:type ev)
                  :enter [w [[:show-hint (:hint w)]]]
                  :leave [w [[:hide-hint]]]
                  ((:on-event button) w ev app)))))
```

A widget that behaves differently but looks the same is a new kind that
reuses `:paint` and `:size` (a toggle: `:click` flips `:on?`, its painter
adds `:pressed` to the visual state while it's on, then calls the
button's). Rule of thumb: a different reaction is an option on the
instance; the same widget plus a little is a wrapped kind; a different
widget with the same look is a new kind reusing the painter.
`reg-kind` at the REPL replaces a kind everywhere: every open window uses
it from its next event.

### App events and subscriptions

```clojure
(reg-event :save-form (fn [app _] (spit "/tmp/form.edn" (pr-str (:form app))) app))
(reg-event :pick      (fn [app [_ n]] (assoc app :picked n)))
;; built in: [:ui/set path v] = (assoc-in app path v), [:ui/close], [:ui/focus id]
```

An event handler takes the app state and the event vector and returns
the new app state. Side effects (files, the network) are allowed for
now; re-frame's separate effects (`reg-fx`) can come later if testing
wants them pure.

**Reading values back.** The state is one value, so a one-off read is
just a lookup, from any task:

```clojure
(get-in (beer.ui/state w) [:app :form :name])      ; "bob"
```

**Subscriptions** are named views of the app state, for derived values:

```clojure
(reg-sub :name-length (fn [app] (count (get-in app [:form :name]))))
[:label {:id :len :text (sub :name-length)}]       ; a label showing a derived value
(beer.ui/watch w :name-length (fn [old new] ...))  ; another task, told on change
```

After an update the window task re-runs the subscriptions, compares, and
repaints only the widgets that use the ones that changed. Our trees are
small enough that re-running a sub fn is cheap; re-frame's signal graph
and caching layers aren't needed.

### Built (step 3)

`beer.ui` (`/lib/beer/ui.beer`):

| call | does |
|---|---|
| `(window! view opts)` | opens a canvas and starts the window's task; `view` is a tree or `(fn [app] tree)`; opts `:app :events :on-close :title :x :y :scale :fullscreen :w :h` (size defaults to the view's preferred size) |
| `(reg-event k f)`, `:events {k f}` | handlers `(f app ev) → app`; a window's own map first |
| `(reg-sub k f)`, `(sub k & args)` | named views of the app state, read inside a view fn |
| `(dispatch! w ev)`, `(close! w)` | from any task, through the window's channel |
| `(state w)`, `(watch w k f)`, `(window id)` | read the state; `(f old new)` when sub k changes |

The view fn is how the tree changes: after every event that changed
`:app` it runs again (with `*app*` bound for `sub`); if the tree
differs, widgets are rebuilt by id, keeping what a widget changed itself
(its cursor; options it wasn't given) and taking the tree's options, and
the window is laid out and painted again. Otherwise only the dirty
widgets and the ones bound to `:app` are repainted. Built-in events:
`[:ui/set path v]`, `[:ui/focus id]`, `[:ui/close]`. A theme change
re-lays out and repaints every window.

The canvas has a fixed size, so a theme with bigger metrics can leave
too little room: `:grow` children then shrink, and children that still
don't fit get no rect (not painted, not hit).

Demo: the `files` package (`(beer.pkg/run "files")`, or `start`), a
file browser: `..`, a path field (Enter goes there), a page of entries,
Prev/Next.

### Built (step 4)

More kinds in `beer.ui.core`:

| kind | value | input | sends |
|---|---|---|---|
| `:checkbox` | `:checked?` or `:bind` | click, Space | `[:ui/set path v]`, `:on-change` + v |
| `:list` | `:items` (strings, or maps shown by `:label`, coloured by `:color`: a theme key like `:link`, or a number); selected index `:sel` or `:bind`; initial `:scroll`; its own `:font` | click selects, click on the selected item or Enter activates; Up/Down/PgUp/PgDn/Home/End, wheel, scroll bar (click above/below the thumb) | `[:ui/set path i]`, `:on-select` / `:on-activate` + item |
| `:menu-bar`, `:menu` | `:items [{:label :event}]` (no `:event`: disabled) | click, Enter, Space, Down open a popup | the chosen item's `:event` |

**Popups** are part of the window state (`:popup {:owner :items :sel
:rect}`), opened by the built-in `[:ui/popup owner items]` (below the
owner, above it when there's no room), painted last, and while open they
take all input: the pointer picks, a click chooses, a click outside or
Escape closes. Closing repaints the whole window. A theme can replace
their painter (`:paint :popup`).

A list keeps its scroll position as widget state; to start a list at the
top again, give it a new id (`[:list path]` in `files`), like a React
key. When the focused widget disappears in a rebuild, the focus goes to
the widget now in its place (same parent and position) if it can take
it, so the keyboard stays on the new list.

**Dialogs** (`beer.ui`): `(dialog! {:title :text :buttons [[label value]
...] :on-choose f})` opens a small window in the middle of the screen,
focus on the first button; `f` gets the value (nil if closed) in the
dialog's task. `(ask opts)` waits for it instead: from a REPL or another
task, never from a window's own handler. `window!` gained `:focus` and
`:center`.

**A painter theme:** `beer.themes.bevel` replaces the painters of
buttons, menus, panels, fields, lists and the WM frame (raised and
sunken edges), reusing the default painters where it only adds an edge.
`files` has View → Classic / Paper / Bevel.

Not done: a general `:scroll` container (a viewport over any widgets).
Without clipping in `beer.gfx`, it would paint each child into an
off-screen surface and blit the visible part; the list covers the common
case.

### One click, end to end

1. Mouse down over "Two": the hit test gives `:b2`; `:press :b2`; `:b2`
   repaints pressed.
2. Mouse up over `:b2`: `:click` to `:b2`, which returns `[w [[:pick 2]]]`.
3. The window task runs the `:pick` handler: `:app :picked` is 2.
4. Subscriptions reading `:picked` re-run; widgets using them repaint,
   and `:b2` repaints released.
5. Listeners (library B) run last, after the state is committed.

## Library B: the object model (`beer.ui.objects`)

The same widgets, held and changed like objects: an API in the style of
Swing (handles, setters, listeners) over library A. Named for what it
is rather than after Java's toolkit, whose API it doesn't copy.

```clojure
(def f  (frame "Hello"))
(def tf (text-field {:cols 16}))
(def ok (button "OK"))
(add! f (column tf (row ok (button "Cancel"))))
(on-action! ok (fn [e] (println "hello" (text tf))))
(show! f)
```

**A frame is an A window; B is an A app.** Its app state holds the
components as data, and its view fn turns them into the usual tree:

```clojure
{:objects/root :c1
 :objects/components {:c1 {:kind :column :children [:c2 :c3]}
                      :c2 {:kind :text}
                      :c3 {:kind :button :label "OK" :on-click [:objects/action :c3]}}
 :objects/values {:c2 "bob"}}       ; text fields, checkboxes, lists bind here
```

- A component is a handle `{:frame f :id :c3}`. Getters (`text`,
  `checked?`, `selected`) read the frame's committed state.
- Setters (`set-text!`, `set-enabled!`, `set-label!`, `add!`, `remove!`)
  are B's own events, `dispatch!`ed to the frame; its handlers change
  the component data and A redraws the view.
- Listeners (`on-action!`, `on-change!`, `on-select!`) are plain fns in
  an atom beside the state (so the state stays printable); B's event
  handlers call them, in the frame's task.

**Setters and tasks.** One task owns a frame's state, so a setter called
from another task (the REPL) sends the change and waits until the frame
has applied it: `(set-text! tf "x") (text tf)` gives "x", as in Swing.
A setter called from a listener, already in the frame's task, only
queues the change (waiting there would deadlock); it is applied right
after the listener's event. Swing's "only on the event thread" rule,
turned around: anywhere, but changes from inside are applied in order.

Consequences:

- Same widget kinds, behaviour and themes as A: B adds no kinds, only
  names and holds them.
- A's tools work on B frames: `beer.ui/state`, `dispatch!`, `watch`; a
  B program can be inspected as data.
- Mixing is one way: a B frame can hold plain hiccup (`(hiccup [...])`),
  an A window can't hold B components (there would be no handles).

### Built (step 5)

`beer.ui.objects` (`/lib/beer/ui/objects.beer`):

| | |
|---|---|
| components | `frame`, `column`, `row`, `panel` (first arg may be options), `label`, `button`, `text-field`, `checkbox`, `list-box`, `menu-bar`, `menu`, `menu-item` (optional listener), `hiccup` (plain beer.ui widgets) |
| structure | `add!`, `remove!`, `show!`, `close!` |
| getters | `text`, `checked?`, `items`, `selected`, `selected-index`, `enabled?`, `data` |
| setters | `set-text!`, `set-checked!`, `set-items!` (fresh list: new `:key`), `select!`, `set-enabled!`, `set-prop!` (any widget option), `focus!` |
| listeners | `on-action!`, `on-change!`, `on-select!`, `on-close!`: `(f {:source :type :value})` |

Components made before `show!` live in a loose table; `show!` moves a
frame's tree into its window's app state, `add!` on a shown frame moves
the new ones in. Listeners run one event after the change they report,
so they see it committed. Two things were added to A for B: windows
record their task (`beer.ui/in-window?`, to tell a listener's setter
from the REPL's), and a widget's `:key` (a new one drops its local
state, as when its id changes).

Demo: the `files-obj` package, the same browser in the object style
(it uses the `files` package's fs helpers, so only the UI code
differs): `(beer.pkg/run "files-obj")`.

## A swappable WM

- **`beer.wm` becomes a front.** Programs keep calling `beer.wm/open!`,
  `canvas!`, `show!`, `close!`, `focus!` (the contract in
  docs/console.md); `beer.wm` forwards them to the WM that is running.
  The current one moves to `beer.wm.classic`.
- **Chosen in config:** `{:console {:wm {:ns beer.wm.classic ...}}}` in
  `/etc/beeros.edn`; `/etc/init.beer` starts it. Switching at runtime is
  stop one, start the other (windows don't survive; their programs could
  later).
- **The WM reads the theme** for its frames, title bars, desktop and
  cursor (`:paint :frame` etc.), so a theme restyles the WM and the
  widgets together.
- Candidates once the front exists: a WM with a top bar (search,
  launcher; next, see Order of work), a tiling WM, and a full-screen
  one-window-at-a-time WM for small screens (the phone, the Pi on a TV).

## Order of work

1. Theme map and `beer.ui.theme`; the classic WM reads its colours and
   frame painter from it. `beer.wm` front + `:wm` in `/etc/beeros.edn`.
2. `beer.ui.core`: layout (row, column), hit testing, focus order,
   painting with damage. Widgets: label, button, text field.
3. `beer.ui` (A) on it, and a demo package (a file browser over
   `beer.fs`: list, scroll, buttons) to shake out the model.
4. More widgets: list, scroll, checkbox, menu, dialog; a second theme to
   prove the look really swaps.
5. `beer.ui.objects` (B) as an A app, with the same demo rewritten in
   it.
6. Fonts (done): bitmap fonts in `/share/fonts`, proportional text.

Next (planned 2026-12-12), each feeding the following:

7. `beer.search` (done, below): one index over names and docstrings
   (natives' too), namespaces, packages, commands and `/share/doc` pages.
8. (done, "Help window" below) A graphical help window (a beer.ui app: search field, results, the
   doc), next to the terminal `beer.help/browse`.
9. (done: `beer.wm.bar`, docs/console.md "The menu-bar WM") A second WM: a top bar with a search field (help, packages, files),
   clock, window list. `:console {:wm {:ns ...}}` picks it.
10. (done 2026-12-13, docs/home.md) Home: users as profiles,
    `/home/<name>`, projects as directory packages, a home window at
    login; later the editor's `*home*` buffer.
11. The graphics editor (TODO.md) on whichever model fits it better.

## Prior art

Library A is the Elm architecture / re-frame shape, not FRP proper
(time-varying values composed as signals); subscriptions are the
FRP-flavoured part. Worth reading before building:

- **re-frame** (ClojureScript) and **the Elm architecture**: events,
  pure updates, subscriptions. Elm itself had FRP signals until 0.17 and
  dropped them for this simpler model.
- **cljfx** (Clojure, JavaFX): the UI as maps, events as data, a
  re-frame-like state; the closest to "hiccup for a desktop toolkit".
- **Membrane** (Clojure): a pure functional UI library that does its own
  drawing, platform-agnostic; handlers return "intents" (effects as
  data), like our `[w' events]`. The nearest model for a system that
  paints its own widgets, as beeros does.
- **HumbleUI** (Clojure, on Skia): a desktop UI toolkit in Clojure.
- **Fulcro** (ClojureScript): a normalised client database keyed by
  idents, the same idea as storing widgets flat by id.
- **Iced** (Rust) and **Bubble Tea** (Go, terminals): the Elm
  architecture for native and terminal UIs; Bubble Tea is small enough
  to read in an evening and maps onto `beer.term` apps.
- **FRP proper**: Fran (Elliott and Hudak, 1997), Yampa, Reflex
  (Haskell), Flapjax and Cycle.js (JavaScript): behaviours and event
  streams as first-class values.
- **CLIM / Symbolics Dynamic Windows**: a different idea, from Lisp
  machines: *presentations*, output that remembers the object it shows,
  so anything printed can be clicked and acted on. A natural fit for a
  REPL-centred OS, later, on top of either library.

## Search (`beer.search`, built 2026-12-12)

`/lib/beer/search.beer`. One ranked search over everything the help
browser knows, for help windows and WM search boxes:

```clojure
(beer.search/search "tcp send")                 ; best first, at most 50
(beer.search/search "font" {:kinds #{:name :ns} :limit 10})
;; => [{:kind :ns :title "beer.font" :summary "27 public names"
;;      :target [:ns "beer.font"] :score 1020} ...]
```

- **Sources:** `:name` (public names of loaded namespaces, with
  docstrings), `:ns` (loaded, and on `*load-path*` but not loaded:
  target `[:load ns]`), `:package` (`beer.pkg/installed`, description),
  `:command` (`/bin/*.beer`, first comment line), `:doc` (`/share/doc`
  pages; a hit gives the first matching line and `[:doc file line]`).
  `register-source!` adds more (`{:entries f :stamp g}`): open windows,
  files, settings.
- **Index:** per source, built on first use (about 1.5 s in QEMU, 1300
  names), kept while the source's `:stamp` is the same; stamps are
  looked at at most every 5 s, so a new `def` shows up within 5 s
  (`refresh!` for at once).
- **Matching:** every word of the query in the title or the text, any
  case. Rank: whole name (the part after `/`, a namespace's last
  segment) 1000, prefix 600/500, title contains the query 400, all
  words in the title 300, text only 0; plus a little by kind (commands
  and packages first) and shorter titles first. About 40 ms a search
  (QEMU), 100 ms for a one-letter query.
- **Targets** are beer.help's: its browser's `/` searches every source
  and opens packages, commands and doc pages at the line;
  `beer.help/apropos` is the `:name` part of it.

## Help window (`beer.help.window`, built 2026-12-12)

`/lib/beer/help/window.beer`, a beer.ui app; F1 in the WM opens it (or
brings it to the front), `(beer.help.window/open! target)` from code.
The terminal browser (`beer.help/browse`) stays: Ctrl-Alt-H, ttys.

```
[ < ][Home][ search box ......................................... ]
[ results (beer.search,  ][ the page (beer.help/page), Terminus;    ]
[ as you type)           ][ links in the theme's :link colour       ]
 status: page title, lines
```

- **Search as you type** (`:on-change`); Enter opens the first result
  and moves to the page. Enter or a click on the selected line opens a
  result or follows a link; Tab moves between the box, the results and
  the page; Backspace on the page (or `<`) goes back, Escape closes.
- **Pages are beer.help's**, so both browsers show the same thing:
  namespaces, names, doc pages (opened at a search hit's line),
  packages (with a "Run it" link, `[:start name]`), commands, search.
- **The page is the list kind with two keys added** (`:help-page`:
  `(assoc core/list-box :on-event ...)` handling Backspace and Escape,
  then the list's own) — the "override a widget" pattern.
- New in beer.ui for it: `beer.ui/*window*`, bound in a window's task (a
  handler can `dispatch!` to its own window, e.g. `[:ui/focus id]`);
  lists take `:font`, `:scroll`, and item `:color`; themes a `:link`
  colour.
- Costs (QEMU): the 666-line ui.md page ~400 ms to build (wrapping and
  resolving backticked names), a namespace page ~40 ms.

## Open questions

- Where themes live: `beer.themes.*` now; maybe `beer.ui.themes.*`
  (they style widgets and the WM alike, and `beer.ui.theme` reads them).

- Window resizing: canvases have a fixed size today. Layout handles any
  rect; the WM would need a resize event (`{:type :resize :w :h}`) and a
  new surface.
- Fonts per widget, or one theme font? One `:font` plus `:mono` now;
  a widget's own `:font` would be easy (core/font looks at the theme).
- Animations (a blinking text cursor, smooth scrolling) need a timer
  event into the window task; `(beer.ui/after! ms msg)` putting a
  message on `:inbox` later would do.
- Keyboard shortcuts and menus: a keymap per window, looked up before
  the focused widget (like beermacs's keymaps).
- Accessibility of the data model from the REPL: `(beer.ui/state w)`
  for reading, but changes only through the `:inbox`.
