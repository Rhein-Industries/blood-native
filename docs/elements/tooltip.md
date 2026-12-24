# Tooltip

A short hint beside the node that it explains. It takes no presses and no keys.

```blood
pub struct State { pub saved: u64 = 0 }
pub enum Msg { Save }

pub fn draw(_s: State, mut v: native.View<Msg>) {
    base.button(mut v, "save", "", .Save, icon: .Some(icons.CHECK), label: "Save")
    base.tooltip(mut v, "save", "Save the document", shortcut: "Ctrl+S")
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg { .Save => s.saved += 1 }
}
```

`base.tooltip(mut v, key, text)` belongs to the node called `key` declared just before it. A button without a text
still needs a `label` of its own. `shortcut` only shows the keys; it does not bind them.

`base.tooltip_box` takes content of your own. Give it a `label` that says the same in words.
`base.tooltip_with` also takes a `send` for `.Change { open, reason }`, `.Shown` and `.Gone`.

<!-- blood: in fn status(mut v: native.View<Msg>) -->
```blood
v.button("state", "Saved", .Save)
base.tooltip_box(mut v, "state", label: "Saved two minutes ago", side: .Bottom) { mut v =>
    v.text("text", "Saved two minutes ago", style.new().weight(500))
}
```

## When it shows

The pointer rests on the node for `delay`. Once a tooltip has shown, the next one shows at once, for up to 300 ms after
the pointer left. A press on the node hides it. Of two nodes inside each other, the inner one shows.

It also shows at once when the keyboard moves the focus to the node, except on macOS and iOS outside a terminal. On a
touch screen the pointer shows none. In a terminal it shows without a delay.

## Options

| Option | Default | What it does |
|---|---|---|
| `side` | `.Top` | The side of its node; the other one where this one has no room. |
| `align` | `.Center` | `.Start`, `.Center` or `.End`. |
| `gap` | `4.0` | Distance from the node. |
| `along` | `0.0` | Moves it along the node's edge. |
| `margin` | `4.0` | Distance from the window's edges. |
| `delay` | `500.0` | Milliseconds. With `std.f64.INFINITY` only the app shows it. |
| `arrow` | `false` | An arrow that points at the node. |
| `shortcut` | `""` | Keys shown behind the text. `tooltip` only. |
| `enabled` | `true` | |
| `open` | `.None` | Set it when the app decides. |
| `starts_open` | `false` | Shows from the start, until the pointer or the focus leaves. |
| `label` | `""` | The hint for screen readers. For `tooltip` it is the text if you give none. |
| `motion` | 150 ms in, 100 ms out | `base.PopupMotion`. |
| `style` | none | The look of the tooltip. |

## Screen readers

The hint is added to the node: `label` becomes its description, if it has none yet and is not named the same. It is
there whether or not the tooltip shows.

## Compared with nsh

In nsh a tooltip is a property of an element. Here it is a call after the node. The rules for delay, grace and focus
are those of nsh.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

For content that the user can reach, use a [hover card](hover-card.md) or a [popover](popover.md). The gallery's code
is in `examples/gallery/tooltip.blood`.
