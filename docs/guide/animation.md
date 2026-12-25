# Animation

Say what should move, and the app is not drawn again while it does:

| To | Use |
|---|---|
| ease a change of a style | a [transition](#transitions) |
| let something come, go, shake or sway | a [motion](#coming-going-and-drawing-the-eye) |
| let the rest glide when a list changes | a [layout animation](#layouts) |
| let one view grow out of another | [shared elements](#shared-elements) |
| move things by a number of your own, or with the scrolling | [values](#values) |

For anything else, ask for [frames](#frames-of-your-own) and compute each one from the clock.

## Transitions

```blood
pub fn lamp(on: bool, mut v: native.View<bool>) {
    let look = style.new().size(24.0, 24.0).rounded(12.0).transition(style.Transition { ms: 200.0 })
    v.pressable("lamp", (move look).bg(if on { style.rgb(0xf5b301) } else { style.rgb(0xd0d7de) }), !on, label: "Lamp") { mut _v => () }
}
```

| Field | Default | Meaning |
|---|---|---|
| `ms` | 150 | how long |
| `delay` | 0 | before it starts |
| `easing` | (0.4, 0, 0.2, 1) | a cubic Bezier, `style.Easing { x1, y1, x2, y2 }` |
| `props` | all | a set of `style.TRANSITION_COLORS`, `_OPACITY`, `_TRANSFORM`, `_FRAME` (place and size), `_SHAPE` (corners and widths of borders), `_SHADOW` and more |
| `spring` | none | a `style.Spring` in place of `ms` and `easing`; GTK only, the others use `ms` |

A transition starts from what is on screen, so a change in the middle of one turns around there. It needs the same node
before and after, so keep the key. A node that is new or gone needs a [motion](#coming-going-and-drawing-the-eye). Gradients
change at once. To move something, change `move_by`, `scale` or `rotate` rather than the layout where you can.

To hear that it is over, call `v.on_transition_end(key, msg)` after the node.

## Coming, going and drawing the eye

Each of these goes after the node, with its key:

```blood
pub struct Card { pub id: u64, pub title: str }
pub struct State { pub cards: Vec<Card> = [], pub mistakes: u64 = 0 }
@derive(Copy) pub enum Msg { Remove(u64), Wrong }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("list", style.new().gap(8.0)) { mut v =>
        v.stagger(40.0)
        for card in s.cards {
            let key = "card-${card.id}"
            v.button(key, card.title, .Remove(card.id))
            v.enter(key, .FadeInUp)
            v.exit(key, .FadeOutRight)
        }
    }
    v.button("password", "Try", .Wrong)
    v.attract("password", s.mistakes, .Shake)
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg {
        .Remove(id) => {
            cx.animate_layout(animate.layout_ease())
            s.cards.retain { card => card.id != id }
        }
        .Wrong => s.mistakes += 1
    }
}
```

- `enter` plays when a node appears. `exit` plays when it is no longer declared: it stays on screen until that is over, but nobody
  can press it. If it comes back meanwhile it turns around.
- `attract` plays when a number, a text or anything else that you give it is another one than before. `cx.play_motion` does the same from
  `on`.
- `repeat` goes on for as long as you declare it: `v.repeat("bell", .Sway)`.
- `stagger` has the children of a container come and go one after the other.
- `on_motion_end` makes a message of the end.

There are 12 entrances, 9 exits, 11 motions that draw the eye and 6 that go on, all in `animate.Preset`. For one of your own give
`enter_with` and the others an `animate.Motion`:
`animate.motion(animate.KeyframeTiming { ms: 400.0 }).values(.Scale, [0.6, 1.1, 1.0]).values(.Opacity, [0.0, 1.0])`.

## Layouts

`cx.animate_layout`, as above, lets everything glide that the same update moves: views go to their new places, new ones fade in and
those that are gone fade out. `cx.animate_layout_of(path, pace)` does so for one view and what its size pushes along. A
change of the window's size is there at once.

## Shared elements

Give two nodes one name, and the one that appears grows out of the one that was there:

<!-- blood: new shared -->
```blood
pub fn draw(open: bool, mut v: native.View<bool>) {
    if open {
        v.pressable("large", style.new().size(320.0, 240.0), false, label: "Close") { mut _v => () }
        v.shared("large", "photo")
    } else {
        v.pressable("small", style.new().size(80.0, 60.0), true, label: "Open") { mut _v => () }
        v.shared("small", "photo")
    }
}
```

`native.SharedOptions` has the pace, how the content is resized on the way, and `bounds: true` for two boxes with different content, where
the old one fades. It works between the pages of a `base.nav_stack` as well.

`v.follow(key, target, pace)` keeps one view along another, such as the line under the open tab.

## Values

A value has a name and is a number that moves. Tie it to as many properties as you like. `cx.animate` moves it with a timing,
a spring that takes over the speed that it has, or a decay after a throw:

<!-- blood: new values -->
```blood
pub struct State { pub open: bool = false }
@derive(Copy) pub enum Msg { Toggle }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.button("toggle", "Toggle", .Toggle)
    v.view("panel", style.new().size(200.0, 120.0).bg(v.colors().card)) { mut _v => () }
    let x = native.animated("open")
    v.bind("panel", .X, x.clone().to([0.0, 1.0], [-200.0, 0.0]))
    v.bind("panel", .Opacity, x)
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    s.open = !s.open
    cx.animate("open", .Spring { to: if s.open { 1.0 } else { 0.0 } })
}
```

A value can be mapped to numbers, angles and colors (`to`, `to_colors`, `through`), reckoned with (`add`, `times` and so on) and held between two
bounds (`within`). `v.value_of` reads one while you draw, which draws the app in each of its frames. For several in a row or together, play a
timeline: `cx.play("intro", animate.sequence([cx.step("a", …), cx.step("b", …)]))`. `animate_then` and `play_then` send a message at the
end and say whether it finished or was interrupted.

`native.scrolled(id)` is how far a view is scrolled and `native.pulled(id)` how far it is pulled past its edge. This header shrinks and hides
as the page goes down, and comes back as soon as it goes up:

<!-- blood: new header -->
```blood
pub fn draw(mut v: native.View<u64>) {
    let page = v.id_of("page")
    v.view("header", style.new().h(56.0)) { mut v => v.text("title", "Letters") }
    v.bind("header", .Y, native.scrolled(page).within(0.0, 56.0).snapping().times(-1.0))
    v.scroll("page", style.new().flex(1.0)) { mut v => for i in 0..100u64 { v.text("row-$i", "Letter $i") } }
}
```

`v.pan_values` and `v.pinch_values` have fingers move values.

## Frames of your own

`v.animate()` asks for one more frame, and `v.wake(at)` to be drawn at a time. `v.env().now` is the clock in
milliseconds, the same during a whole update. Keep the start time in the state, and compute what to show from the
time that passed:

<!-- blood: new frames -->
```blood
pub struct State { pub from: f64 = -1.0e9 }
@derive(Copy) pub enum Msg { Go }

const LASTS: f64 = 600.0

pub fn draw(s: State, mut v: native.View<Msg>) {
    let t = if v.env().reduced_motion { 1.0 } else { ((v.env().now - s.from) / LASTS).clamp(0.0, 1.0) }
    if t < 1.0 { v.animate() }
    let left = 1.0 - t
    let out = 1.0 - left * left * left
    v.view("page", style.new().pad(16.0).gap(12.0)) { mut v =>
        v.button("go", "Again", .Go)
        v.view("dot", style.new().size(20.0, 20.0).rounded(10.0).bg(v.colors().primary).move_by(200.0 * out, 0.0)) { mut _v => () }
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg { .Go => s.from = cx.env.now }
}
```

`draw` runs once for each frame that you ask for, so stop asking when the motion is over. `draw` cannot change the
state: `v.on_frame` sends a message for each frame while it is declared, and one at a later time comes from `cx.after` ([Background work](../background-work.md#motion)).

## Things that go on by themselves

`base.spinner` turns and `base.skeleton` pulses until they are no longer declared. The `animation` of a style repeats one of
`.Spin`, `.Ping`, `.Pulse` and `.Bounce`; so far the GTK host alone shows it.

## Less motion

Users can ask their system for less motion. Transitions, motions, layouts and shared elements are over at once then, and what goes on
stands still. `native.MotionOptions { always: true }` is for a motion that says something. A value that you move with `cx.animate`
moves all the same, and so does what you compute yourself: check `env().reduced_motion` for those.

## Who draws the frames

Up to now the core works out each frame and sends the host what changed, without `draw`. For hosts that will say so it cuts the
motion into straight lines and sends them once: `desktop/host/bn_wire.h` tells how. No host does that yet. Nothing is drawn
for what nobody can see, and what has an end is over on time in a hidden window as well.

`packages/animate` holds the easings, springs, keyframes and timelines. It knows nothing of views, so a program without any can use it, too.
