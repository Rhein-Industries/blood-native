# Button

`base.button` is a button that the app draws, so it looks the same on every platform. `v.button` is the platform's own.

```blood
@derive(Copy) pub struct State { pub saving: bool = false, pub changed: bool = true }
@derive(Copy) pub enum Msg { Save, Delete }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.button(mut v, "save", "Save", .Save, enabled: s.changed, busy: s.saving)
    base.button(mut v, "delete", "", .Delete, variant: .Ghost, icon: .Some(icons.TRASH), label: "Delete")
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Save => s.changed = false
        .Delete => s.changed = true
    }
}
```

The arguments are the view, a key, the text and the message that a press sends. With an empty text and an icon the button
is square.

## Options

They are the fields of `base.ButtonOptions`.

| Option | Default | What it does |
|---|---|---|
| `variant` | `.Primary` | `.Primary`, `.Secondary`, `.Outline`, `.Ghost`, `.Destructive` or `.Link` |
| `size` | `.Medium` | 32, 36 or 40 points high for `.Small`, `.Medium`, `.Large`; 8 more on touch screens |
| `enabled` | `true` | `false` greys it out and takes no presses |
| `busy` | `false` | A spinner takes the place of `icon`, and presses do nothing |
| `icon` | `.None` | An icon before the text |
| `after` | `.None` | An icon behind the text |
| `label` | the text | What a screen reader says. A button with an icon alone needs it |
| `expanded` | `.Unset` | For a button that opens something: `.Yes` or `.No`, said by screen readers |
| `style` | none | Laid over the look of the variant |

A long text is cut off with an ellipsis. The button does not shrink in a row.

For a button that opens a menu, use [`base.menu_button`](menu.md).

## Message

One: the value you pass, once for each press.

## Keys

Tab stops at the button. Enter and Space press it.

## Screen readers

It is a button. Its name is `label`, or else the text. They hear `expanded` when it is set. A disabled or busy button is
said to be disabled; nothing else says that it is busy.

## Differences from nsh

The options choose a finished look. A busy button takes no presses. There is no `selected` state (use a
[toggle](toggle.md)), no message for the press going down or up, and no larger press area.

## Platforms

`base` draws it, so it looks the same everywhere. Only Linux with GTK has been run with real widgets and input: see
[What works where](../../README.md#what-works-where).
