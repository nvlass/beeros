# 6. Windows of widgets

Chapter 5 made a window with a label and buttons. This chapter builds
a bigger one, a todo list, one piece at a time: a text field, a list,
buttons that turn on and off, saving to a file, a dialog and a menu.
The library is `beer.ui`.

Make a project for it as in chapter 5 (Home → New..., `todo`), then
Edit.

## The idea, again

A `beer.ui` window has three parts:

- **The app state**: one value, here `{:draft "" :items []}`.
- **The view**: a function from the state to a tree of widgets.
- **The events**: handlers from the state and an event to the next
  state.

You never change a widget. You change the state, and the window draws
the view of the new state. Every widget has an `:id`, unique in the
window.

## Step 1: a field, a button, a list

```clojure
(ns todo.core
  (:require [beer.ui :as ui]))

(defn view [app]
  [:column {:id :root}
   [:row {:id :entry}
    [:text {:id :draft :bind [:draft] :cols 24 :grow 1 :on-submit [:todo/add]}]
    [:button {:id :add :label "Add" :on-click [:todo/add]}]]
   [:list {:id :items :items (vec (map :text (:items app))) :rows 8}]])

(def events
  {:todo/add (fn [app _]
               (if (= "" (:draft app))
                 app
                 (assoc app :items (conj (:items app) {:text (:draft app) :done? false})
                            :draft "")))})

(defn -main [& args]
  (ui/window! view {:title "todo" :center true :focus :draft :events events
                    :app {:draft "" :items []}}))
```

Save and Run. Type something, press Enter or Add, and it joins the
list.

- **`:column` and `:row`** lay their children out top to bottom and
  left to right. `:grow 1` gives a child the room left over: the field
  stretches, the button keeps its size.
- **`:bind [:draft]`** ties the field to `(:draft app)`. Typing changes
  the state, and the field shows the state, so when `:todo/add` sets
  `:draft` back to `""` the field empties.
- **`:on-submit`** is the event Enter sends; `:on-click` the one a click
  sends. They are vectors: data, not functions.
- **`:list`** shows `:items`, strings or maps with a `:label`.
- **`:focus :draft`** puts the keyboard in the field when the window
  opens. Tab moves between widgets.

## Step 2: selecting, and buttons that switch off

Give the list `:bind [:sel]`: the selected line's number goes to
`(:sel app)`. Then add two buttons that are disabled while nothing is
selected, and a label counting what is left:

```clojure
(defn label-of [it] (str (if (:done? it) "[x] " "[ ] ") (:text it)))

;; in view, after the :entry row:
   [:list {:id :items :items (vec (map label-of items)) :bind [:sel] :rows 8
           :grow 1 :on-activate [:todo/toggle]}]
   [:row {:id :actions}
    [:button {:id :toggle :label "Done" :on-click [:todo/toggle] :disabled? none?}]
    [:button {:id :remove :label "Remove" :on-click [:todo/remove] :disabled? none?}]]
   [:label {:id :status :text (str left " to do, " (count items) " in all")}]
```

where the view starts with

```clojure
  (let [items (:items app)
        none? (nil? (:sel app))
        left (count (filter (fn [it] (not (:done? it))) items))]
```

and the handlers are

```clojure
(defn without [v i] (vec (concat (subvec v 0 i) (subvec v (inc i)))))

   :todo/toggle (fn [app _]
                  (if (:sel app) (update-in app [:items (:sel app) :done?] not) app))
   :todo/remove (fn [app _]
                  (assoc app :items (without (:items app) (:sel app)) :sel nil))
```

A click on the selected line, or Enter in the list, sends
`:on-activate`: here it ticks the item off. The label is just computed
in the view: there is nothing to keep in step.

## Step 3: saving

A handler may do things besides returning the new state. Save the list
after every change, and read it when the window opens:

```clojure
(def file "~/notes/todo.edn")

(defn load-items []
  (try (read-string (slurp file)) (catch e [])))

(defn save! [app]
  (spit file (pr-str (:items app)))
  app)
```

Wrap each handler's result in `save!`, and start with `:items
(load-items)`. The file is plain data:

```clojure
[{:done? true, :text "buy beer"} {:done? false, :text "drink it"}]
```

## Step 4: asking first

Removing should ask. `ui/dialog!` opens a small window with buttons and
calls `:on-choose` with the value of the one pressed. It runs in the
dialog's own task, so it tells our window with `ui/dispatch!`;
`ui/*window*` is our window while a handler runs:

```clojure
   :todo/ask-remove
   (fn [app _]
     (let [w ui/*window* i (:sel app)]
       (ui/dialog! {:title "Remove"
                    :text (str "Remove \"" (:text (get (:items app) i)) "\"?")
                    :buttons [["Remove" true] ["Keep" false]]
                    :on-choose (fn [yes?] (when yes? (ui/dispatch! w [:todo/remove i])))})
       app))
   :todo/remove (fn [app [_ i]]
                  (save! (assoc app :items (without (:items app) i) :sel nil)))
```

and the Remove button sends `[:todo/ask-remove]`. Note how the event
carries its argument: `[:todo/remove i]` arrives as the handler's
second parameter.

## Step 5: a menu

A menu bar goes at the top of a `:window` (a column without padding,
so the bar reaches the edges):

```clojure
    [:window {:id :root :padding 0 :spacing 0}
     [:menu-bar {:id :menus}
      [:menu {:id :file :label "File"
              :items [{:label "Remove done" :event [:todo/clear]}
                      {:label "Close" :event [:ui/close]}]}]]
     [:column {:id :body :grow 1}
      ...the rest of the view...]]
```

`[:ui/close]` is built in, like `[:ui/set path value]` and
`[:ui/focus id]`.

![The todo list](img/todo.png)

## The whole program

```clojure
(ns todo.core
  (:require [beer.ui :as ui]))

(def file "~/notes/todo.edn")

(defn load-items []
  (try (read-string (slurp file)) (catch e [])))

(defn save! [app]
  (spit file (pr-str (:items app)))
  app)

(defn label-of [it] (str (if (:done? it) "[x] " "[ ] ") (:text it)))

(defn view [app]
  (let [items (:items app)
        none? (nil? (:sel app))
        left (count (filter (fn [it] (not (:done? it))) items))]
    [:window {:id :root :padding 0 :spacing 0}
     [:menu-bar {:id :menus}
      [:menu {:id :file :label "File"
              :items [{:label "Remove done" :event [:todo/clear]}
                      {:label "Close" :event [:ui/close]}]}]]
     [:column {:id :body :grow 1}
      [:row {:id :entry}
       [:text {:id :draft :bind [:draft] :cols 24 :grow 1 :on-submit [:todo/add]}]
       [:button {:id :add :label "Add" :on-click [:todo/add]}]]
      [:list {:id :items :items (vec (map label-of items)) :bind [:sel] :rows 8
              :grow 1 :on-activate [:todo/toggle]}]
      [:row {:id :actions}
       [:button {:id :toggle :label "Done" :on-click [:todo/toggle] :disabled? none?}]
       [:button {:id :remove :label "Remove" :on-click [:todo/ask-remove] :disabled? none?}]]
      [:label {:id :status :text (str left " to do, " (count items) " in all")}]]]))

(defn without [v i] (vec (concat (subvec v 0 i) (subvec v (inc i)))))

(def events
  {:todo/add    (fn [app _]
                  (if (= "" (:draft app))
                    app
                    (save! (assoc app :items (conj (:items app) {:text (:draft app) :done? false})
                                      :draft ""))))
   :todo/toggle (fn [app _]
                  (if (:sel app)
                    (save! (update-in app [:items (:sel app) :done?] not))
                    app))
   :todo/ask-remove
   (fn [app _]
     (let [w ui/*window* i (:sel app)]
       (ui/dialog! {:title "Remove"
                    :text (str "Remove \"" (:text (get (:items app) i)) "\"?")
                    :buttons [["Remove" true] ["Keep" false]]
                    :on-choose (fn [yes?] (when yes? (ui/dispatch! w [:todo/remove i])))})
       app))
   :todo/remove (fn [app [_ i]]
                  (save! (assoc app :items (without (:items app) i) :sel nil)))
   :todo/clear  (fn [app _]
                  (save! (assoc app :items (vec (filter (fn [it] (not (:done? it))) (:items app)))
                                    :sel nil)))})

(defn -main [& args]
  (ui/window! view {:title "todo" :center true :focus :draft :events events
                    :app {:draft "" :sel nil :items (load-items)}}))
```

## Poking at it from a REPL

A running window can be driven and read from any REPL, because its
state is a value and its events are data:

```clojure
(require 'todo.core)                  ; loaded already if you pressed Run
(def w (todo.core/-main))
(beer.ui/dispatch! w [:ui/set [:draft] "call home"])
(beer.ui/dispatch! w [:todo/add])
(:app (beer.ui/state w))
;; => {:sel nil, :draft "", :items [... {:done? false, :text "call home"}]}
```

## The widgets

| kind | shows | main options |
|---|---|---|
| `:label` | text | `:text` |
| `:button` | a button | `:label`, `:on-click`, `:disabled?` |
| `:text` | a one-line field | `:bind`, `:cols`, `:on-change` (gets the text), `:on-submit` |
| `:checkbox` | a box and a label | `:label`, `:bind` (true/false), `:on-change` |
| `:list` | lines to choose from | `:items`, `:bind` (the index), `:rows`, `:on-select`, `:on-activate` (get the item) |
| `:column`, `:row`, `:panel` | children | `:padding`, `:spacing`, children's `:grow` |
| `:window` | a column without padding | for a menu bar at the top |
| `:menu-bar`, `:menu` | menus | `:label`, `:items [{:label :event}]` (no `:event`: greyed) |

Every widget also takes `:on-enter`, `:on-leave`, `:on-focus` and
`:on-blur` events. Sizes come from the theme's fonts, so a window built
this way looks right in every theme. Options to `ui/window!`: `:app`,
`:events`, `:title`, `:center`, `:focus`, `:x` `:y`, `:w` `:h` (by
default the view's own size), `:fullscreen`, `:on-close`.

## The other style: objects

If you prefer to hold widgets and change them, as in Swing,
`beer.ui.objects` gives the same widgets as objects with setters and
listeners:

```clojure
(require '[beer.ui.objects :as o])
(def f   (o/frame "Hello"))
(def tf  (o/text-field {:cols 16}))
(def ok  (o/button "Greet"))
(def out (o/label "..."))
(o/add! f (o/column tf (o/row ok) out))
(o/on-action! ok (fn [e] (o/set-text! out (str "hello, " (o/text tf)))))
(o/show! f)
```

It is a `beer.ui` app underneath, so the same themes, keys and REPL
tools work on it. The `files-obj` package is the file browser written
this way; `files` is the same program in the data style.

## For programmers

- New widget kinds are maps of functions, registered with
  `beer.ui.core/reg-kind!`; a kind can wrap another one's event handling
  and reuse its painter. The help window's page is a list kind with two
  more keys: `/lib/beer/help/window.beer`.
- Themes are maps of colours, fonts, sizes and optional painters.
- The design, every event and the order things happen in:
  [ui.md](../ui.md).

Next: [7. Drawing](07-drawing.md).
