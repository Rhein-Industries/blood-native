# Scroll area

`base.scroll_area` is a box that scrolls what is in it. It has scrollbars in the look of the theme, and can fade its
edges, pull to refresh, snap, and follow its end. The system does the scrolling. For long lists use a
[list](list.md), which makes only the rows in view.

```blood
pub struct State { pub count: u64 = 30 }
pub enum Msg { More }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let at = base.scroll_area(mut v, "log", label: "Log", follow_end: true, style: style.new().h(200.0)) { mut v =>
        for i in 0..s.count { v.text("$i", "Line $i") }
    }
    if at.rested && at.is_near_end(40.0) { v.send(.More) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .More => s.count += 10 }
}
```

The node that scrolls is called `view` inside the area, so `cx.scroll_to(["log", "view"], 0.0)` takes it to the top.

## Options

`base.ScrollAreaOptions`:

| Option | Default | What it does |
|---|---|---|
| `vertical`, `horizontal` | `true`, `false` | Which ways it scrolls |
| `bars` | `.Scrolling` | `base.ScrollBars`: `.Hover`, `.Scrolling`, `.Always`, `.Platform` or `.None`. None shows while all fits |
| `gutter` | `false` | Keeps the content clear of the bars |
| `fades`, `fade_color` | none | A `scrolling.Fading`: how far in the content fades at an edge it goes on beyond |
| `to_top`, `to_top_label` | `false`, `"Scroll to top"` | A button that shows once the top is a view away |
| `refreshing`, `refresh_label` | none, `"Refreshing"` | `.Some(false)`: a pull past the top asks for a refresh. Pass `.Some(true)` until it is done |
| `refresh_height` | `0` | Above 0 you draw the sign of the pull yourself |
| `snap`, `snap_align` | `.None`, `.Start` | `base.Snap`: `.Pages`, `.Every(length)` or `.At(offsets)` |
| `start` | `0` | Where it is at first. `std.f64.INFINITY` is the end |
| `follow_end` | `false` | Stays at the end while content is added there, unless the user is elsewhere |
| `keys` | `true` | Takes the focus and the scroll keys |
| `label` | `""` | With a label it is a region for screen readers |
| `content_style` | none | The box of the children: padding, gap, direction |
| `style` | none | The box around it. Without a height it grows with the content, up to its maximum height |

## What it returns

A `base.Scrolled`: `offset`, `viewport`, `content`, `refresh` (the user pulled), `pulled` and `rested` (it came to rest).
`is_near_end(within, horizontal)` says whether it is near the end. Sizes are zero the first time.

The function returns a value, not a message. To act on it, send one: `v.send(.More)`. `draw` runs often, so act only
on something that changes, or check that you have not asked already.

## A bar for a view of your own

`base.scrollbar(mut v, key, of)` draws a bar for the scroll view with the id `of`. Declare it after the view, in the
same box, and turn the view's own bars off. `base.autoscroll(mut v, of, pointer)` scrolls a view while something is
dragged near its edge.

## Keys

When there is something to scroll: the arrows, Page Up, Page Down, Space, Home and End. A key that cannot move it any
farther goes on to the area around it. Keys typed in a field stay in the field.

## Screen readers

The bars are hidden from them. The button to the top is a button, and a refresh is read as a status.

## Differences from nsh

It is a function on the view. To know where it is, take what it returns.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
Where text runs from right to left, one that scrolls sideways starts at its right end.
