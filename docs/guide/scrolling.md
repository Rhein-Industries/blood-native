# Scrolling

`v.scroll` is a box whose content may be larger than itself. The platform scrolls it, so momentum, bars and the feel
are the platform's. For long lists use [a list](lists.md), which draws only the rows in view.

## A first sample

```blood
pub struct State { pub unread: u64 = 3 }

pub enum Msg { Top }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(8.0)) { mut v =>
        v.text("unread", "${s.unread} unread")
        base.button(mut v, "top", "Back to the top", .Top)
        v.scroll("log", style.new().flex(1.0).min_h(0.0).gap(4.0)) { mut v =>
            for i in 0..50 { v.text("line-$i", "Line $i") }
        }
    }
}

pub fn on(mut _s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg { .Top => cx.scroll_to(["page", "log"], 0.0) }
}
```

A scroll view needs a size that is smaller than its content. In a column, `flex(1.0).min_h(0.0)` gives it the room
that is left.

## Options

`v.scroll(key, style, axes)` takes a `native.ScrollAxes` before its body.

| Field | Default | What it is |
|---|---|---|
| `x`, `y` | `false`, `true` | the directions |
| `bars` | `true` | the platform's scroll bars |
| `by_user` | `true` | `false`: only the app scrolls it |
| `bounce` | `.Auto` | pulling past an edge: `.Auto` as the platform does, `.Always`, `.Never` |
| `wheel` | `0.0` | points per wheel step; `0.0` for the system's |
| `smooth_wheel` | `false` | wheel steps glide |
| `fling` | `0.0` | how much speed a fling keeps each millisecond; `0.0` for the platform's |
| `bar_inset` | none | keeps the bars away from the edges |
| `zoom_min`, `zoom_max` | `1.0` | see [Zoom](#zoom) |
| `snap` | `.None` | where a finger leaves it: at `.Pages`, or at `.Every` length. Only on iOS and in browsers; `base.scroll_area` does it everywhere |
| `drag_keyboard` | `.Stays` | what a finger that scrolls does with the keyboard on the screen: `.Hides`, `.Follows` |
| `tap_keyboard` | `.Auto` | what a tap beside the focused field does: `.Hides`, `.HidesUnlessPressed`, `.Stays` |

The hosts read different parts of this. What a host does not read, it does as the platform does.

| Host | Reads besides `x`, `y` and `bars` |
|---|---|
| Linux, GTK | `by_user`, `bounce`, `wheel`, `smooth_wheel`, `fling`, `bar_inset`, the zoom |
| Windows | `by_user`, `bounce`, `wheel`, `fling`, `bar_inset`, the zoom |
| macOS | `by_user`, `bounce`, `wheel`, `smooth_wheel`, `fling`, `bar_inset`, the zoom |
| iOS | `by_user`, `bounce`, `fling`, `bar_inset`, `drag_keyboard`, `tap_keyboard`, `snap` |
| Web | all but `fling` |
| Android | nothing |

So `by_user: false` does not stop the user from scrolling on Android. Of these hosts only the GTK one was run on its own
system, and the web one in browsers on Linux.

```blood
pub fn wide(mut v: native.View<Msg>) {
    v.scroll("strip", style.new().h(80.0).row().gap(8.0), x: true, y: false, bars: false) { mut v =>
        for i in 0..30 { v.text("item-$i", "Item $i") }
    }
}
```

## Asking the app to scroll

In `on`, with a path of keys:

- `cx.scroll_to(path, y)` scrolls a node to `y` points from its top. A third argument `false` makes it jump.
- `cx.reveal(path, how)` scrolls whatever the node is in until it shows. `native.RevealOptions` says where it
  comes to stand: `down` and `across` are `.Nearest`, `.Start`, `.Center` or `.End`; `margin`; `smooth`.

Smooth scrolling is left out when the user asks for less motion.

## Knowing where it is

While you draw:

- `v.scroll_of(id)` is how far a node is scrolled. Whoever asks is drawn again when it changes.
- `v.size_of(id)` and `v.extent_of(id)` are the size of the node and of its content. Both are `.None` before the
  first layout.
`id` is what `v.id_of("log")` gives in the same container.

## How it is scrolled

`v.scroll_state(key)` tells whether a view is at rest, dragged or gliding, and how far it is pulled past an edge.
`v.on_scrolling(key)` sends a message when that changes, and `v.on_pull(key, far, msg)` is for a pull that loads anew.
The GTK, Windows, macOS and web hosts report this, and so does `rig`. The hosts for phones do not yet, so there
these stay silent. In a browser a touchpad only glides, as no browser says when fingers rest on it. `base.scroll_area`
has a pull to refresh of its own, which follows the pointer.

## Zoom

`native.ScrollAxes` has `zoom_min` and `zoom_max`, and `Cx.zoom_to` and `v.zoom_of` go with them. The GTK, Windows,
macOS and web hosts zoom a scroll view; the others do not yet. To zoom what you draw yourself, use
[`v.on_pinch`](gestures.md#pinch).

## Scroll area of the components

`base.scroll_area` is a scroll view with bars in the look of the theme and more:

```blood
pub enum FeedMsg { Reload }

pub fn feed(loading: bool, mut v: native.View<FeedMsg>) {
    let at = base.scroll_area(mut v, "feed", refreshing: .Some(loading), to_top: true, style: style.new().flex(1.0).min_h(0.0)) { mut v =>
        for i in 0..40 { v.text("post-$i", "Post $i") }
    }
    if at.refresh { v.send(.Reload) }
}
```

Its options are in `base.ScrollAreaOptions`: `bars` (`.Hover`, `.Scrolling`, `.Always`, `.Platform`, `.None`), `fades`,
`to_top`, `refreshing`, `snap` (`.Pages`, `.Every(length)`, `.At(offsets)`), `start`, `follow_end` for a log or a chat,
and `keys`, which lets the arrow, page, Home, End and space keys scroll it. The node that scrolls is the one called
`view` inside it: `cx.scroll_to(["page", "feed", "view"], 0.0)`.

It returns where it is: `offset`, `viewport`, `content`, `refresh`, `rested`. `at.is_near_end(200.0)` says that it is
time to load more.

## Sticking

`style.new().sticky()` with an offset such as `.top(0.0)` keeps a box in view while what is around it scrolls. A host
says whether it can with `native.CAN_STICK`, which `v.env().can` asks. Where it cannot, the box scrolls along. The GTK,
Windows, macOS and web hosts say that they can.

## What differs per platform

- The speed, the bounce and the look of the bars are the platform's.
- In a terminal all offsets are whole cells.
- `base.scroll_area`'s pull to refresh needs a host that sends the pointer while the view is at its top. It was
  tried with the test rig and with made-up fingers in Chromium, not on a touch screen.

## Traps

- A scroll view inside a container that does not limit its size grows with its content and never scrolls.
- What is in a scroll view keeps its size along the way it scrolls. It does not shrink.
- Offsets count from the left and the top, also where text runs from the right and the view starts at its right end.
