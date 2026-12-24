# Card

`base.card` is a raised sheet that holds one thing. `base.pressable_card` is one large button.

```blood
pub struct State { pub opened: bool = false }
pub enum Msg { Open, Save }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.card(mut v, "profile", title: "Profile", text: "Seen by your team.") { mut v =>
        base.card_foot(mut v, "foot") { mut v => base.button(mut v, "save", "Save", .Save) }
    }
    base.pressable_card(mut v, "project", .Open, title: "Project") { mut v =>
        v.text("state", if s.opened { "Open" } else { "Closed" })
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Open => s.opened = !s.opened
        .Save => {}
    }
}
```

## Options

`base.CardOptions`:

| Option | Default | What it does |
|---|---|---|
| `title`, `text` | `""` | A heading and a sentence below it |
| `level` | `3` | The heading level of the title |
| `pad` | none | Room inside and between the parts. Without it 24 points, 16 on a touch screen. `0` lets a picture reach the edges |
| `enabled` | `true` | Off turns off all that is in it |
| `label` | the title | What a screen reader calls it |
| `style` | none | |

## Parts

- `base.card_head(mut v, key, title, text, level) { mut v => … }`: a title and a sentence, and at their end what the
  closure declares, such as a button. Where there is no room, that goes below.
- `base.card_foot(mut v, key) { mut v => … }`: the row at the foot. On a touch screen its parts share the width.

Put nothing else to press into a pressable card.

`base.aspect_ratio(mut v, key, 16.0 / 9.0) { mut v => … }` is a box that keeps its proportions, for a picture in a card
or anywhere else. What does not fit is cut off.

## Keys

Tab reaches a pressable card. Enter and Space press it.

## Screen readers

A card with a title or a label is a group. A pressable card is a button. It reads out what is in it, unless it has a
`label`.

## Differences from nsh

nsh has no card component.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
