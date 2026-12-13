# 5. Your first program

A program on beeros is a **package**: a directory with a `beer.edn` that
names it and its main namespace, and the source under `src/`. While you
work on one it lives in `~/projects` and is called a project; when it is
ready you **pack** it into `/pkg`, and everyone on the machine can run
it.

This chapter makes a small window that counts clicks. Everything is
done from Home, and every button has a function behind it that you can
call from a REPL instead; they are given as we go.

## Make a project

In Home, under Projects, press **New...**, type `counter` and press
Enter. (From a REPL: `(beer.pkg/new! "counter")`.)

That makes `~/projects/counter`:

```
beer.edn                  the package: its name, main namespace, paths
README                    how to run and pack it
src/counter/core.beer     the namespace counter.core
```

`beer.edn` is plain data:

```clojure
{:name        "counter"
 :version     "0.1.0"
 :description ""
 :main        counter.core
 :paths       ["src"]
 :terminal    false}   ; it opens its own window
```

`:main` is the namespace whose `-main` runs. A namespace's file follows
its name: `counter.core` is `src/counter/core.beer`, and a `-` in a name
becomes `_` in the file name.

## Run it

Select `counter` in the list and press **Run** (or double-click it).
A small window says "Hello from counter!"; its Close button closes it.
(From a REPL: `(beer.pkg/start "counter")`. The bar's Programs menu
has it too.)

## Change it

Press **Edit**. The editor, beermacs, opens `src/counter/core.beer` in a
terminal window. Its keys are Emacs's; the ones you need now:

| key | does |
|---|---|
| arrows, C-a C-e | move; start and end of the line |
| C-k | delete to the end of the line |
| C-x C-s | save |
| C-x C-c | leave the editor |

Make the file say this:

```clojure
(ns counter.core
  (:require [beer.ui :as ui]))

;; What the window shows, from the app state.
(defn view [app]
  [:column {:id :root}
   [:label {:id :count :text (str "Clicked " (:n app) " times")}]
   [:row {:id :buttons}
    [:button {:id :add :label "+1" :on-click [:counter/add 1]}]
    [:button {:id :reset :label "Reset" :on-click [:ui/set [:n] 0]}]
    [:button {:id :close :label "Close" :on-click [:ui/close]}]]])

;; How events change the app state.
(def events
  {:counter/add (fn [app [_ k]] (update app :n + k))})

(defn -main [& args]
  (ui/window! view {:title "counter" :center true :events events :app {:n 0}}))
```

Save it with C-x C-s and press **Run** again. Run notices which files
of the project changed and loads them again, so you get the new
version:

![The counter window](img/counter.png)

## How it works

The window is built with `beer.ui`, in the style of re-frame and Elm:

- **The app state** is one value, here `{:n 0}`, given as `:app`.
- **`view`** is a function from the state to the window's contents: a
  tree of widgets written as vectors, `[kind {options} children...]`.
  Every widget has an `:id`.
- **A click is an event**, and an event is data: `[:counter/add 1]`.
  `:events` maps its name to a handler that takes the state and the
  event and returns the new state. `[:ui/set [:n] 0]` and `[:ui/close]`
  are built in.
- After each event the window calls `view` again and repaints what
  changed. Nothing in the program draws.

Because it is all values, you can try the parts at a REPL. Open one
(Home's REPL button) and type:

```clojure
(require 'counter.core)
(counter.core/view {:n 3})          ; the tree for a given state, as data
(def w (counter.core/-main))        ; -main returns the window (a map)
(beer.ui/dispatch! w [:counter/add 5])
(:app (beer.ui/state w))            ; => {:n 5}
```

Try a change of your own: a "+10" button is one line in `view`, next
to "+1":

```clojure
    [:button {:id :add10 :label "+10" :on-click [:counter/add 10]}]
```

Save and Run.

## Pack it

When it works, select it in Home and press **Pack** (or
`(beer.pkg/pack! "counter")`). That writes `/pkg/counter.tar`, an
ordinary tar file with the same layout as the project. It is now an
installed program: in the Programs menu of every user, and runnable
with `(beer.pkg/start "counter")`.

While the project is in your `~/projects` it comes first, so you can
keep working on it and pack again whenever you like.

## Where next

- [Getting started](01-getting-started.md), if you skipped it.
- The widgets and everything `beer.ui` can do: [ui.md](../ui.md).
- Packages in detail (`beer.edn`, assets, `beer.pkg/resource`):
  [packages.md](../packages.md).
- The editor's keys: [beermacs.md](../beermacs.md).
