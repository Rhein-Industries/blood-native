# Animation

Most motion is a change of a style that should not jump. Give the node a `transition` and the host animates it, without
a new `draw` per frame. For anything else, ask for frames and compute each one from the clock.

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
| `props` | all | a set of `style.TRANSITION_COLORS`, `_OPACITY`, `_TRANSFORM`, `_FRAME` (place and size), `_SHADOW` and more |
| `spring` | none | a `style.Spring` in place of `ms` and `easing`; GTK only, the others use `ms` |

A transition starts from what is on screen, so a change in the middle of one turns around there. It needs the same node
before and after, so keep the key. A node that is new does not move, and one that is gone is removed at once. Gradients
change at once. To move something, change `move_by`, `scale` or `rotate` rather than the layout where you can.

To hear that it is over, call `v.on_transition_end(key, msg)` after the node.

## Frames of your own

`v.animate()` asks for one more frame, and `v.wake(at)` to be drawn at a time. `v.env().now` is the clock in
milliseconds, the same during a whole update. Keep the start time in the state, and compute what to show from the
time that passed:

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
state; a message at a later time comes from `cx.after` ([Background work](../background-work.md#motion)).

## Things that go on by themselves

`base.spinner` turns and `base.skeleton` pulses until they are no longer declared. The `animation` of a style repeats one of
`.Spin`, `.Ping`, `.Pulse` and `.Bounce`; so far the GTK host alone shows it.

## Less motion

Users can ask their system for less motion. The hosts then apply transitions at once. Motion that you compute yourself
is yours to stop: check `v.env().reduced_motion`, as above.

## The `animate` package

`packages/animate` has easing curves, springs, keyframes, timelines and models that move boxes to new places and out of
the view. No component and no host uses it, and `native` does not step it for you. An app that wants it keeps the model
in its state, steps it on each frame and draws what it says.
