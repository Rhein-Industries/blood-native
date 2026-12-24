# Sheet and drawer

`base.sheet` is a panel at an edge of the window with the page dimmed behind it: filters, details, a menu of pages.
`base.drawer` is a panel at the bottom that can be dragged and can rest at several heights.

```blood
pub struct State {
    pub filtering: bool = false
    pub places: bool = false
}
pub enum Msg { Filter, Close, Places, Drawer(surfaces.Event) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.button(mut v, "filter", "Filters", .Filter)
    base.sheet(mut v, "filters", s.filtering, .Close, side: .Left, title: "Filters") { mut v =>
        base.dialog_body(mut v, "body") { mut v => v.text("text", "Your filters go here.") }
        base.dialog_buttons(mut v, "foot") { mut v => base.button(mut v, "done", "Done", .Close) }
    }

    base.button(mut v, "places", "Places", .Places)
    base.drawer(mut v, "near", s.places, { e => Msg.Drawer(e) }, title: "Places nearby", detents: [.Medium, .Large]) { mut v =>
        base.dialog_body(mut v, "list") { mut v =>
            for i in 1..30u64 { v.text("place-$i", "Place $i", style.new().shrink(0.0)) }
        }
        base.drawer_footer(mut v, "foot") { mut v => base.button(mut v, "close", "Close", .Close) }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Filter => s.filtering = true
        .Places => s.places = true
        .Close => {
            s.filtering = false
            s.places = false
        }
        .Drawer(e) => if e is .OpenChange { open, .. } { s.places = open }
    }
}
```

As with a [dialog](dialog.md), declare both all the time and say whether they are `open`. The app closes them: a sheet
sends its message, a drawer sends an event. If you leave them open, they stay.

Inside them, `base.dialog_body` scrolls and `base.dialog_buttons` lines up buttons. In a drawer,
`base.drawer_footer`, declared last, stays at the bottom of what shows, at every height.

## Sheet options

| Option | Default | What it does |
|---|---|---|
| `side` | `.Right` | `.Left`, `.Right`, `.Top` or `.Bottom`. In a right-to-left language left and right change places. |
| `title`, `text` | `""` | The heading and a line below it. |
| `dismissable` | `true` | Escape, a press beside it and the cross close it. |
| `close_on_escape`, `close_on_press_outside` | `true` | Turn off one of these ways. |
| `close_button` | `true` | Shows the cross. |
| `close_label` | `"Close"` | What a screen reader calls the cross. |
| `label` | `""` | What a screen reader calls the sheet. Without it, the title. |
| `autofocus` | `true` | The first control gets the focus. |
| `width` | `384.0` | For the left and right sides. A part of the page stays in sight. |
| `style`, `shade_style` | none | The look of the panel and of the dimmed page. |
| `opened`, `closed` | `.None` | Messages sent once it is all there, and once it is all gone. |

## Drawer options

| Option | Default | What it does |
|---|---|---|
| `detents` | `[]` | The heights it rests at. Without any it is as tall as its content. |
| `detent` | `.None` | The height, when the app holds it. Change it on `.DetentChange`. One that is not in `detents` counts as the lowest. |
| `first` | `.None` | The first height when the app does not hold it. Without it, the lowest. |
| `swipe` | `true` | Dragged down far or fast enough, it closes. |
| `grabber` | `true` | Shows the handle at its top. |
| `grabber_label` | `"Resize"` | What a screen reader calls the handle. |
| `title`, `text`, `label` | `""` | As for a sheet. |
| `close_on_escape`, `close_on_press_outside` | `true` | Escape and a press beside it close it. |
| `autofocus` | `true` | The first control gets the focus. |
| `style`, `shade_style` | none | The look of the panel and of the dimmed page. |

A height is a `surfaces.Detent`: `.Medium` (half of the screen), `.Large` (all below the status bar), `.Height(points)`
or `.Fraction(0.0 to 1.0)`.

The drawer follows a finger or the mouse.

## Drawer events

| Event | When |
|---|---|
| `.OpenChange { open, reason }` | The user wants it closed. Set your flag, or keep it open. |
| `.Opened`, `.Closed` | It is all there, or all gone. |
| `.Cancel` | The user tried to close it, whether or not that closes it. |
| `.DetentChange(detent)` | The user moved it to another height. |

## Keys

Escape asks to close. Tab stays inside. Page Up and Page Down scroll `dialog_body`.

With several heights, Tab also reaches the handle:

| Key on the handle | What it does |
|---|---|
| Up, Page Up | The next larger height. |
| Down, Page Down | The next smaller height. |
| Home | The smallest. |
| End | The largest. |
| Enter, Space | Goes on to the next height. A press on the handle does the same. |

## Screen readers

A sheet and a drawer are dialogs, named by `label` or `title` and described by `text`. With several heights the handle
is a slider named by `grabber_label`, with a value such as "1 / 3". Otherwise it is hidden from them.

## Compared with nsh

nsh's sheet draws nothing of its own, and one component covers both uses. Here the panels come with a look, and the
draggable one is `drawer`. Both are drawn inside your window.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers. So dragging with a finger was never tried on a device.
The panels keep clear of the insets that the platform reports ([safe area](safe-area.md)).
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/sheet.blood`.
