# Selectable text

`base.selectable` makes all text declared inside it one text to select: a drag goes from one paragraph into the next.

```blood
pub struct App { pub picked: str = "" }
pub enum Msg { Picked(base.TextSelection) }

pub fn draw(s: App, mut v: native.View<Msg>) {
    base.selectable_with(mut v, "letter", { move x => Msg.Picked(move x) }, label: "Letter") { mut v =>
        v.text("greeting", "Dear Ada,")
        v.text("body", "Thank you for your letter.")
    }
}

pub fn on(mut s: App, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Picked(x) => s.picked = x.text.clone() }
}
```

`base.selectable` is the same without the message. A single text can also be made selectable with `style.new().selectable()`,
which leaves selecting to the platform and does not reach into other texts.

Texts in things that are pressed, such as buttons, texts in inert nodes and texts hidden from screen readers are left out.
A [text view](text-view.md) inside is part of the selection. An area inside another one is part of the outer one.

## Options

| Option | Default | What it does |
|---|---|---|
| `enabled` | `true` | |
| `label` | `""` | What a screen reader calls the group. |
| `menu` | `true` | A menu with Copy, Select all and your rows. |
| `menu_rows`, `menu_icons` | `[]` | Rows of your own, and their icons. |
| `usual_rows` | `true` | Without it the menu has only `menu_rows`. |
| `orders` | | `base.SelectionOrders`: raise `select_all` or `clear` to do that once. |
| `tint` | the usual | The color behind the selection. |
| `style` | | |

## What the app hears

`base.TextSelection` has `text`, `copy` (what a copy gives), `bounds` (where it is in the window, for a floating bar),
`dragging`, and `chosen`, the id of the row of `menu_rows` that the user just chose.

## Pointer and keys

| Input | Does |
|---|---|
| Drag | Selects |
| Double click, triple click | A word, a whole text |
| Shift with a press | Extends the selection |
| Ctrl or Command with A | All |
| Ctrl or Command with C or Insert | Copy |
| Shift with arrows | Extends by letters and lines |
| Ctrl+Shift (Option+Shift on a Mac) with Left, Right | By words |
| Shift+Home, Shift+End | To the ends of the line |
| Escape | Clears the selection |

The Shift keys change a selection that is there. They do not start one. One area has a selection at a time.

On a touch screen a finger that rests on a word selects it, and a finger that moves scrolls.

## Screen readers

The area is a group with the `label`. The texts in it are read as they are.

## Differences from nsh

In nsh any view can be `selectable`. Here you wrap the texts in `base.selectable`, or make one text selectable with its
style.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
How a finger selects has not been tried on a phone.
