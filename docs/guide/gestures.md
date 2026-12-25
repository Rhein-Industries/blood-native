# Gestures

A press, a long press, a drag, a pinch. You declare a node and then say, by its key, what it does with a finger or the
mouse. The core works out which gesture it is from the raw events of the host, so the rules are written once, in
`native/touch.blood` and `native/gestures.blood`. What each host sends differs: see [What differs](#what-differs-per-platform).

## A first sample

A card that is swiped to the left to archive it:

```blood
pub struct State {
    pub pulled: f64 = 0.0
    pub archived: bool = false
}

pub enum Msg { Dragged(native.Pan), Archive }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let c = v.colors()
    v.view("page", style.new().fill().pad(16.0).gap(8.0)) { mut v =>
        if s.archived {
            v.text("gone", "Archived")
        } else {
            let look = style.new().pad(16.0).h(60.0).rounded(8.0).bg(c.card).border(1.0, c.border)
                .transform(style.Transform { x: s.pulled })
            v.view("mail", look) { mut v => v.text("title", "Lunch on Friday?") }
            v.on_pan("mail", native.PanOptions { way: .Left }) { p => Msg.Dragged(p) }
            // Whoever cannot swipe gets the same with a screen reader, where the host offers actions.
            v.on_access_action("mail", "archive", "Archive", .Archive)
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Dragged(p) => match p.phase {
            .Start | .Move => s.pulled = p.by.x.min(0.0)
            .End => {
                if p.by.x < -120.0 || p.speed.x < -500.0 { s.archived = true }
                s.pulled = 0.0
            }
            .Cancel => s.pulled = 0.0
        }
        .Archive => s.archived = true
    }
}
```

The message of a drag comes once for each step. `phase` is `.Start`, `.Move`, `.End` or `.Cancel`. Treat `.Cancel` as
"nothing happened": something else took the finger, or the system did.

## What there is

Each is attached to a node declared before, by its key. If there is no node of that name, the container that is being
filled counts, if it has that name.

| Call | What it does |
|---|---|
| `v.pressable(key, style, msg)` | a box that sends `msg` when pressed, by pointer or keyboard |
| `v.on_press_at(key)` | a message with the place of each press (`native.Pressed`: `at`, `window`, `mods`, `clicks`) |
| `v.on_press_down(key, msg)`, `v.on_press_up(key, msg)` | as a press begins and ends |
| `v.on_long_press(key, msg)` | held without moving; no press follows |
| `v.on_aux_click(key, msg)` | a click with the middle button; a third argument picks `.Secondary`, `.Back` or `.Forward` |
| `v.on_pan(key, options)` | a drag |
| `v.on_pinch(key)` | two fingers, a touchpad, or the wheel with Ctrl |
| `v.on_wheel(key)` | each turn of the wheel; nothing around the node scrolls with it there |
| `v.press_area(key, sides)` | lets a small node take presses beyond its edges; of the hosts, only Android's does this |
| `v.pointer_at(id)` | the fingers themselves, for a component that makes its own gesture |

The secondary button and a long press for a menu are a different thing: they come as the menu gesture, which
`base.context_menu` uses.

### Options of a drag

`native.PanOptions`:

| Field | Default | What it is |
|---|---|---|
| `way` | `.Any` | `.Horizontal`, `.Vertical`, `.Left`, `.Right`, `.Up`, `.Down` |
| `after` | `10.0` | points to go that way before it counts |
| `across` | `10.0` | points it may stray to the side before that |
| `edge` | `.None` | the finger has to go down within `strip` points of this edge, such as `.Some(.Left)` for a drawer |
| `strip` | `20.0` | see `edge` |
| `fingers` | `1` | how many it takes at least |
| `first` | `false` | goes before what scrolls inside the node |
| `enabled` | `true` | |

`native.Pan` has `by` (since the start), `step`, `speed` in points per second, `at` and `window`, `origin`, `fingers`
and `mods`.

One node has one drag. Of several `on_pan` for it the options of the first count, and the first one hears.

To draw a node where the finger is without keeping the drag in your state, ask `v.pan_of(key)` while you declare it.
It is `.None` when nothing is on its way.

### Long press

`native.LongPressOptions` has `after` (500 milliseconds), `label` and `enabled`. A screen reader user cannot hold a
finger down. Give a `label`, such as `Show the details`, and the node offers it as an action of the screen reader, on
the hosts that have such actions. Without a label it is not offered.

```blood
pub enum Held { Details }

pub fn row(mut v: native.View<Held>) {
    v.view("row", style.new().pad(12.0)) { mut v => v.text("name", "report.pdf") }
    v.on_long_press("row", .Details, after: 400.0, label: "Show the details")
}
```

### Pinch

`native.Pinch` has `scale` (how many times farther apart than at the start), `step` (than at the last step), `turn` in
degrees, `speed`, `turn_speed`, `at` and `fingers`. `v.pinch_of(key)` is the one on its way.

## Scrolling and gestures at once

Until it is clear whose a finger is, what is around the node and inside it has it too. A list scrolls, and a row can
still be pressed.

- A row that is swiped sideways in a list: give it `way: .Left` or `.Horizontal`. The list keeps the fingers that go up
  and down.
- A sheet with a list in it: a drag without `first` lets the list scroll to its end before the sheet moves, and hands
  the finger back when the sheet is where it began.
- A slider or a drawing surface that takes the pointer for itself can give some ways back:
  `v.leave_ways(id, .Vertical)`.

This sharing needs the host to take part. See below.

## Testing gestures

`rig` puts fingers on the app without a platform:

```blood
impl rig.App<Msg> for State {
    fn draw(s: Self, mut v: native.View<Msg>) { draw(s, mut v) }
    fn on(mut s: Self, move msg: Msg, mut cx: native.Cx<Msg>) { on(mut s, move msg, mut cx) }
}

test "a swipe to the left archives" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<State, Msg>(State {})
        let at = r.center(["page", "mail"])
        r.swipe(at, layout.Point { x: at.x - 200.0, y: at.y })
        assert r.app.state.archived
        assert r.has_text("Archived")
    }
}
```

`r.tap`, `r.hold`, `r.drag`, `r.pinch`, `r.turn_wheel` and `r.click` are in `packages/rig/hands.blood`. A test shows
what the core does with these events. It does not show that a platform sends them.

## What differs per platform

Gestures come from the pointer events of the host. The hosts do not all send the same. This table is read from the
host code; no gesture in it was tried on a real touch screen or touchpad. Those of the web were tried with made-up fingers in
Chromium.

| Host | Fingers | Drag inside a scrolling list | Ctrl and wheel to `on_pinch` |
|---|---|---|---|
| Linux, GTK | sent as a mouse | the node keeps the pointer it takes | only with `v.on_wheel` on the node too |
| macOS | mouse and trackpad as a mouse | the node keeps the pointer | yes |
| Windows | mouse and fingers | shared | only with `on_wheel` too |
| Android | fingers | shared | only with `on_wheel` too |
| iOS | fingers | the node keeps the finger | only with `on_wheel` too |
| Web | fingers, pens and all buttons of the mouse | shared | yes, and the pinch of a touchpad |

- "Shared" means that the list around or inside still scrolls until the core knows that the finger makes your gesture.
- "Keeps the pointer" means that a node with `on_pan`, `on_pinch`, `on_long_press` or `pointer_at` takes a finger that
  goes down on it from scrolling. On iOS, think before you put a long press on every row of a long list.
- In a browser a drag begins or the list scrolls: once the browser scrolls with a finger, no drag comes of that finger any more.
- The macOS host passes the pinch and the turn of a trackpad to `on_pinch`; it was never run on a Mac. The others report
  no pinch of a touchpad as such.
- A GTK app never sees `env.touch`: see [Device and environment](device-and-environment.md#what-each-host-reports).

## Traps

- A drag turned off (`enabled: false`) while it is on its way ends with `.Cancel`. So does a node that goes away from
  the tree.
- `on_pan` and friends are about the node declared last with that key. Call them after the node, in the same
  container.
- A mouse counts as a finger only while its main button is down. For hover, use `pointer_at` with `true` as its second argument.
- A swipe is invisible. Give the same thing a button, a menu entry or an access action.
