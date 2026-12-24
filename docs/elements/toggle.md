# Toggle

`base.toggle` is a button that stays pressed, such as Bold in a toolbar. `base.toggle_group` is a row of them.

```blood
pub struct State { pub star: bool = false, pub marks: Vec<str> = [], pub align: str = "left" }
pub enum Msg { Star(bool), Marks(Vec<str>), Align(Vec<str>) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.toggle(mut v, "star", "Favorite", s.star, icon: .Some(icons.STAR)) { on => Msg.Star(on) }
    let marks = [choices.Item.icon("bold", icons.BOLD, "Bold"), choices.Item.icon("italic", icons.ITALIC, "Italic")]
    base.toggle_group(mut v, "marks", marks, s.marks, label: "Text style") { move x => Msg.Marks(move x) }
    let sides = [choices.Item.new("left", "Left"), choices.Item.new("right", "Right")]
    base.toggle_group(mut v, "align", sides, [s.align.clone()], picks: .One, joined: true, label: "Alignment") { move x => Msg.Align(move x) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Star(on) => s.star = on
        .Marks(x) => s.marks = move x
        .Align(x) => if x.len() > 0 { s.align = x[0].clone() }
    }
}
```

`choices.Item.icon(value, icon, label)` makes an item with an icon and no words.

## Options

`base.ToggleOptions`:

| Option | Default | What it does |
|---|---|---|
| `icon` | `.None` | An icon before the text. With an empty text the toggle is square |
| `framed` | `false` | A line around it |
| `size` | `.Medium` | 32, 36 or 40 points high; 8 more on touch screens |
| `enabled` | `true` | Greys it out and takes no input |
| `label` | the text | What a screen reader says. A toggle with an icon alone needs it |
| `slop` | `0` | How far around it a press still counts, in points. `style` is then the box inside |
| `tab_stop` | `true` | Turn it off inside something that handles the keys itself |
| `style` | none | Laid over the usual look |

`base.ToggleGroupOptions`:

| Option | Default | What it does |
|---|---|---|
| `picks` | `.Any` | `.Any`: any number. `.One`: always one. `.OneOrNone`: one, or none after a second press |
| `axis` | `.Horizontal` | `.Vertical` puts them below each other |
| `arrows` | `.None` | Which arrows move the focus. `.None` means all four |
| `joined` | `false` | The toggles touch and share their lines, as a segmented control. They are framed then |
| `framed`, `size`, `enabled` | as above | For every toggle |
| `label` | `""` | What a screen reader calls the group |
| `item_style`, `style` | none | The look of each toggle, and of the group |

A group shows the `title` and `icon` of each `choices.Item`, not its `text`.

`base.open_toggles` returns a `base.Toggles` for a layout of your own, such as a line between two toggles: call
`open_item` and `v.close()` for each item, then `base.Toggles.close`.

## Messages

- `toggle` sends the opposite of what you passed.
- `toggle_group` sends the values that should be pressed, in the order of the items. With `.Any`, values that no item has
  stay. With `.One` and `.OneOrNone` the message holds one value or none. With `.One` a press on the pressed toggle sends
  nothing.

## Keys

A group is one stop of Tab: at the first pressed toggle, or else at the first. Arrows, Home and End move the focus
without pressing. Space and Enter press. Inside a `base.toolbar` the bar's keys do the moving.

## Screen readers

Each toggle is a button that is pressed or not. A group is a toolbar with its `label`, or a plain group inside a toolbar.

## Differences from nsh

`base` draws the toggles from data. A group also says how many can be pressed (`picks`) and can join them (`joined`). In
nsh the app writes both.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
