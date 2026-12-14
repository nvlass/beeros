# 7. Drawing

Widgets are for forms. For a game, a plot or a paint program you want
pixels: a **canvas**, a window that is just a picture you draw on and a
stream of the keys and mouse moves it gets.

## A canvas from the REPL

```clojure
(def c (beer.wm/canvas! {:w 320 :h 200 :scale 2 :title "drawing"}))
(def s (:surface c))

(beer.gfx/fill-rect-on! s 0 0 320 200 0x202830)       ; the background
(beer.gfx/fill-rect-on! s 20 20 60 40 0xE0B040)       ; a filled rectangle
(beer.gfx/line-on! s 0 199 319 0 0x80C0FF)            ; a line
(beer.gfx/circle-on! s 200 100 50 0xFF8080)           ; a circle
(beer.gfx/rect-on! s 100 120 80 50 0xFFFFFF)          ; an outline
(beer.font/draw-on! s (beer.font/font "terminus-16") 10 170 "hello, canvas" 0xFFFFFF nil 1)

(beer.wm/show! c)                                     ; now put it on screen
```

![A canvas](img/drawing.png)

- **`canvas!`** opens the window: `:w` x `:h` pixels, each shown
  `:scale` times bigger (here 640x400 on screen). `:fullscreen true`
  takes the whole screen instead.
- **`(:surface c)`** is where you draw. Nothing shows until
  **`show!`**: draw a whole frame, then show it, and nobody sees it
  half-drawn.
- Colours are numbers `0xRRGGBB`; `(beer.gfx/color 224 176 64)` makes
  one from parts.
- `(beer.wm/close-canvas! c)` closes it.

The drawing calls, all on a surface `s`:

| call | draws |
|---|---|
| `(beer.gfx/fill-rect-on! s x y w h colour)` | a filled rectangle (a pixel is 1 x 1) |
| `(beer.gfx/line-on! s x1 y1 x2 y2 colour)` | a line |
| `(beer.gfx/rect-on! s x y w h colour)` | a rectangle's outline |
| `(beer.gfx/circle-on! s cx cy r colour)` | a circle's outline |
| `(beer.gfx/copy-rect-on! s sx sy w h dx dy)` | copies part of the picture (scrolling) |
| `(beer.font/draw-on! s font x y text colour bg scale)` | text; `bg` nil is transparent |
| `(beer.image/draw! s img x y key)` | a picture from `(beer.image/load "x.bmp")`; pixels of colour `key` are see-through |

Fonts are named after their files in `/share/fonts`:
`(beer.font/available)` lists them.

## Events: a sketch pad

`(:events c)` is a channel. While the canvas has the focus, it gets:

- `{:type :key :key :a :down? true ...}` for each key going down and up;
- `{:type :button :button :left :down? true :x 10 :y 20}` for mouse
  buttons;
- `{:type :pointer :x 10 :y 20}` when the mouse moves;
- `{:type :wheel ...}` for the wheel;
- `{:type :close}` when the window's close box is clicked.

Positions are in canvas pixels. A program reads the channel in a loop;
`<!` waits for the next event. Here is a whole program, a sketch pad
(make a project `sketch` and put it in `src/sketch/core.beer`):

```clojure
(ns sketch.core)

(def W 320)
(def H 200)
(def paper 0xF4F0E6)
(def ink 0x203040)

(defn clear! [c]
  (beer.gfx/fill-rect-on! (:surface c) 0 0 W H paper)
  (beer.font/draw-on! (:surface c) (beer.font/font "terminus-12") 4 2
                      "drag to draw, c clears, q quits" 0x808080 nil 1)
  (beer.wm/show! c))

(defn -main [& args]
  (let [c (beer.wm/canvas! {:w W :h H :scale 2 :title "sketch"})]
    (clear! c)
    (loop [pen nil]                       ; [x y] while the button is down
      (let [ev (<! (:events c))
            t (:type ev)
            key (when (and (= t :key) (:down? ev)) (:key ev))]
        (cond
          (or (= t :close) (= key :q)) (beer.wm/close-canvas! c)
          (= key :c) (do (clear! c) (recur nil))
          (= t :button) (recur (when (:down? ev) [(:x ev) (:y ev)]))
          (and (= t :pointer) pen (>= (:x ev) 0))
          (do (beer.gfx/line-on! (:surface c) (first pen) (second pen) (:x ev) (:y ev) ink)
              (beer.wm/show! c)
              (recur [(:x ev) (:y ev)]))
          :else (recur pen))))))
```

The loop carries the program's state, `pen`, from one event to the
next. (A pointer that leaves the window arrives as `-1, -1`, hence the
`>= 0`.)

## Moving things: a bouncing ball

A game doesn't wait for events: it draws a frame, looks for events
without waiting (`poll!` gives nil when there are none), and sleeps a
little:

```clojure
(ns ball.core)

(def W 320)
(def H 200)

(defn step [b]
  (let [dx (if (or (< (+ (:x b) (:dx b)) 0) (> (+ (:x b) (:dx b)) (- W 8))) (- (:dx b)) (:dx b))
        dy (if (or (< (+ (:y b) (:dy b)) 0) (> (+ (:y b) (:dy b)) (- H 8))) (- (:dy b)) (:dy b))]
    (assoc b :x (+ (:x b) dx) :y (+ (:y b) dy) :dx dx :dy dy)))

(defn draw! [c b]
  (let [s (:surface c)]
    (beer.gfx/fill-rect-on! s 0 0 W H 0x102030)
    (beer.gfx/fill-rect-on! s (:x b) (:y b) 8 8 0xE0B040)
    (beer.wm/show! c)))

(defn -main [& args]
  (let [c (beer.wm/canvas! {:w W :h H :scale 2 :title "ball"})]
    (loop [b {:x 10 :y 10 :dx 3 :dy 2}]
      (let [ev (poll! (:events c))]
        (if (and ev (= (:type ev) :close))
          (beer.wm/close-canvas! c)
          (do (draw! c b)
              (sleep 33)
              (recur (step b))))))))
```

`step` is a plain function from one state of the ball to the next: try
it at the REPL, `(ball.core/step {:x 10 :y 10 :dx 3 :dy 2})`. About 30
frames a second (`sleep 33` milliseconds) is plenty for this.

The `bounce` package (Programs → bounce) is the next step up: several
balls, a paddle on the arrow keys, a sprite loaded from a BMP file in
the package (`beer.pkg/resource-bytes`). Its source is
`/pkg/bounce.tar/bounce/core.beer`, about 90 lines.

## For programmers

- A canvas is its own off-screen surface; the window manager composes
  the surfaces onto the screen, so you never draw over another window.
  `show!` copies your surface to the screen, scaled.
- Ctrl-\ stops the task that made the canvas, if a loop runs away.
- `beer.ui` windows are canvases too: the widgets are drawn with these
  same calls.
- Speed, roughly, in QEMU: a full 320x200 fill is cheap (it's in C);
  text costs about 25 microseconds a character; `show!` of a 960x600
  canvas about 7 ms.
- The design: [console.md](../console.md) ("Canvases", "Compositing"),
  [ui.md](../ui.md) ("Fonts").

Next: [8. Under the hood](08-under-the-hood.md).
