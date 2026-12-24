# Resizable

Panels side by side, or stacked, with a handle between each two that the user drags to share the room.

```blood
pub struct State { pub sizes: Vec<f64> = [] }
pub enum Msg { Sizes(Vec<f64>) }

pub fn draw(_s: State, mut v: native.View<Msg>) {
    let panels: Vec<panes.Panel> = [
        panes.Panel { id: "files", size: .Some(200.0), min: 120.0, collapsible: true },
        panes.Panel { id: "text" }
    ]
    base.resizable_local(mut v, "work", panels, label: "Resize the files") { mut v, id =>
        v.text("name", id)
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Sizes(x) => s.sizes = move x }
}
```

`body` declares what is in the panel with the given id. A panel that is hidden or closed is declared too, so it keeps
its state. The group fills its parent unless `style` says otherwise. Groups can stand inside panels.

The component keeps the sizes the user set. `base.resizable` also tells the app, once a handle is let go.

<!-- blood: in fn told(mut v: native.View<Msg>) -->
```blood
let panels: Vec<panes.Panel> = [panes.Panel { id: "one" }, panes.Panel { id: "two" }]
base.resizable(mut v, "two", panels, { e => match e {
    .Resized { sizes, .. } => Msg.Sizes(sizes.clone())
    .Closed(_) | .Opened(_) => Msg.Sizes([])
} }) { mut v, id => v.text("name", id) }
```

| `base.ResizableEvent` | Meaning |
|---|---|
| `.Resized { sizes, changed }` | A handle was moved or reset. `sizes` has every panel that shows, in order. |
| `.Closed(id)` | A collapsible panel was closed. |
| `.Opened(id)` | It was opened again. |

## A panel

`panes.Panel`:

| Field | Default | What it is |
|---|---|---|
| `id` | | No other panel of the group has it. |
| `size` | `.None` | The size it wants, in points. Without one it takes an even share. A new value replaces the user's size. |
| `min` | `100.0` | |
| `max` | `.None` | |
| `fixed` | `false` | Keeps its size when the group grows or shrinks. It needs a `size`. |
| `visible` | `true` | A hidden panel takes no room. |
| `collapsible` | `false` | A drag well below `min` closes it. |

## Options

| Option | Default | What it does |
|---|---|---|
| `axis` | `.Horizontal` | `.Vertical` stacks the panels. |
| `enabled` | `true` | With `false` the handles stay where they are. |
| `grip` | `.None` | `.None`, `.Dots` or `.Bar`. |
| `label` | `"Resize"` | What a screen reader calls the handles. |
| `handle_style` | none | The line of a handle. It is one point thick, or the `w` or `h` given here. |
| `style` | none | |

## Keys and pointer

Drag a handle. A double press resets the panels on both sides of it.

Tab reaches each handle.

| Key | What it does |
|---|---|
| Left, Right, or Up, Down for a stack | Move the handle by 10 points. |
| Up, Down, side by side | Make the panel before the handle larger or smaller. |
| Home, End | As far as the panel before or after it goes. |
| Enter | Closes or opens the collapsible panel beside it. Without one, resets. |

A panel closed at the edge of the group leaves its handle there. A press or a drag opens it again.

## Screen readers

Each handle is a separator with the size of a panel as its value: the one before it, or in a stack the one below.

## Compared with nsh

In nsh each panel is a child with its own callback. Here you give a list of panels and one block that fills them.
Collapsible panels are an addition.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/resizable.blood`. For an app's sidebar, use a [split view](split-view.md).
