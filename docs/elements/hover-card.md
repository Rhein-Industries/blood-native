# Hover card

A preview of what a node points at, such as the person behind a name. It opens while the pointer rests on the node and
stays while the pointer is on either of them.

```blood
pub struct State { pub opened: u64 = 0 }
pub enum Msg { Visit }

pub fn draw(_s: State, mut v: native.View<Msg>) {
    base.button(mut v, "name", "@mira", .Visit, variant: .Link)
    base.hover_card(mut v, "name", align: .Start, label: "Mira Chen") { mut v =>
        v.text("name", "Mira Chen", style.new().weight(600))
        v.text("role", "Design lead")
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg { .Visit => s.opened += 1 }
}
```

`base.hover_card(mut v, key)` belongs to the node called `key` declared just before it. The node keeps its role and
what it does when pressed.

The keyboard does not open a card in a window. Put what matters on the page that the node leads to as well.

`base.hover_card_with` takes a `send` that hears the same events as a [popover](popover.md): `.Change { open, reason }`,
`.Shown` and `.Gone`.

## Options

| Option | Default | What it does |
|---|---|---|
| `side` | `.Bottom` | The side of its node; the other one where this one has no room. |
| `align` | `.Center` | `.Start`, `.Center` or `.End`. |
| `gap` | `6.0` | Distance from the node. |
| `along` | `0.0` | Moves it along the node's edge. |
| `margin` | `8.0` | Distance from the window's edges. |
| `open_delay` | `600.0` | Milliseconds the pointer rests first. With `std.f64.INFINITY` only the app, or a press on a touch screen, opens it. |
| `close_delay` | `300.0` | Milliseconds the pointer may be away from both. With `std.f64.INFINITY` it stays until Escape or a press outside. |
| `arrow` | `false` | An arrow that points at the node. |
| `scrolls` | `false` | Its content scrolls when there is not enough room. |
| `enabled` | `true` | |
| `open` | `.None` | Set it when the app decides. |
| `starts_open` | `false` | |
| `label` | `""` | What a screen reader calls the card. |
| `motion` | 150 ms in, 100 ms out | As for a popover. |
| `style` | none | The look of the card. |

## Keys, touch and terminals

Escape and a press outside close the card at once. A press on the node does not close it.

On a touch screen nothing hovers. A press on the node opens and closes the card, and the node still does what a press
does.

In a terminal the focus opens the card.

## Screen readers

The card is a group named by `label`. On a touch screen the node says whether it is expanded.

## Compared with nsh

nsh leaves the look to the app. Its hover card follows the pointer only; here the focus also opens it in a terminal.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/hover_card.blood`.
