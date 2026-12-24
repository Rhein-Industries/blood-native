# Checkbox

`base.checkbox` is a box to tick, with words beside it. `base.checkbox_group` is a list of them for any number of
choices. `v.checkbox` is the platform's own.

```blood
pub struct State { pub news: bool = false, pub days: Vec<str> = [] }
pub enum Msg { News(bool), Days(Vec<str>) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.checkbox(mut v, "news", "Send me news", s.news, text: "About once a month.") { on => Msg.News(on) }
    let days = [choices.Item.new("sat", "Saturday"), choices.Item.new("sun", "Sunday")]
    base.checkbox_group(mut v, "days", days, s.days, all: "Both days", label: "Days") { move x => Msg.Days(move x) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .News(on) => s.news = on
        .Days(x) => s.days = move x
    }
}
```

The box shows what you pass. If `on` does not store the new value, nothing changes.

## Options

`base.CheckboxOptions`:

| Option | Default | What it does |
|---|---|---|
| `mixed` | `false` | Neither on nor off. It wins over `checked`, and a press asks for on |
| `text` | `""` | A second line |
| `size` | `.Medium` | A box of 14, 16 or 20 points; 6 more on touch screens |
| `enabled` | `true` | Greys it out and takes no input |
| `invalid` | `false` | The box turns red. Say why in `text` or `hint` |
| `card` | `false` | A frame around the whole |
| `behind` | `false` | The box stands after the words |
| `icon` | the tick | What is drawn in a checked box |
| `label` | the title | What a screen reader says. A box without words needs it |
| `hint` | `text` | What a screen reader adds to the name |
| `described_by` | `0` | The id of a node that explains it, such as an error line: `v.id_of("why")` |
| `role` | `.Checkbox` | What a screen reader takes it for |
| `slop` | `0` | How far around it a press still counts, in points. On touch screens a box without words grows to 44 |
| `tab_stop` | `true` | Turn it off inside something that handles the keys itself |
| `box_style`, `style` | none | The look of the box, and of the whole |

`base.CheckboxGroupOptions`:

| Option | Default | What it does |
|---|---|---|
| `all` | `""` | The words of one more box above the others, which stands for all of them |
| `axis` | `.Vertical` | `.Horizontal` puts them side by side and wraps |
| `card`, `size`, `enabled`, `invalid` | as above | For every box |
| `label` | `""` | What a screen reader calls the group |
| `hint`, `described_by` | none | Said at each box |
| `item_style`, `style` | none | The look of each box, and of the group |

The items are `choices.Item`s. A checkbox shows `title` and `text`, and uses `value`, `label` and `enabled`; it shows
no icon.

The box for all is mixed while some are on. A press on it turns on every item that can be changed. When those are all on
already, it turns them off. Disabled items stay as they are.

For words of your own beside the box, `base.open_checkbox` opens the row: declare the content and call `v.close()`. It
returns the value that a press asks for.

## Messages

- `checkbox` sends the value that a press asks for: `true` from off and from mixed.
- `checkbox_group` sends all chosen values, in the order of the items. Values that no item has stay.

## Keys

Tab stops at each box, also in a group. Space and Enter press it.

## Screen readers

A checkbox with its name, its hint and its state: checked, not checked or mixed. A group is a group with its `label`.

## Differences from nsh

`base` draws the box and the mark, and takes the words as arguments. nsh leaves both to the app. nsh has no checkbox
group: there the app writes the box for all itself.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
In a terminal the mark is `[✓]`.
