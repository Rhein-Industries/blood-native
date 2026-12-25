# Radio

`base.radio_group` shows a few choices, of which one is taken. All of them are in view. For a long list use a
[select](select.md).

```blood
pub struct State { pub plan: str = "free" }
pub enum Msg { Plan(str) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let plans = [choices.Item.new("free", "Free"), choices.Item.new("team", "Team").with_text("For up to ten people.")]
    base.radio_group(mut v, "plan", plans, .Some(s.plan.clone()), label: "Plan") { x => Msg.Plan(x.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Plan(x) => s.plan = move x }
}
```

The value is `.Some` of an item's `value`, or `.None` while nothing is taken.

## Options

`base.RadioGroupOptions`:

| Option | Default | What it does |
|---|---|---|
| `axis` | `.Vertical` | How they are laid out. `.Horizontal` wraps |
| `arrows` | `.None` | Which arrows move the choice. `.None` means all four |
| `card` | `false` | A frame around each |
| `behind` | `false` | The ring stands after the words |
| `size` | `.Medium` | `.Small`, `.Medium` or `.Large` |
| `enabled` | `true` | Greys all out |
| `invalid` | `false` | The rings turn red. Say why in `hint` |
| `label` | `""` | What a screen reader calls the group |
| `hint`, `described_by` | none | Said at each radio, because the focus is never on the group |
| `item_style`, `style` | none | The look of each radio, and of the group |

A radio shows the `title` and `text` of its `choices.Item`. An item with `enabled: false` cannot be taken. It shows no
icon.

## One radio

`base.radio(mut v, key, title, checked, msg)` is a single radio that sends `msg` when an unchecked one is pressed. Its
`base.RadioOptions` are `text`, `size`, `enabled`, `invalid`, `card`, `behind`, `label`, `hint`, `described_by`,
`slop`, `tab_stop`, `ring_style` and `style`. Radios that belong together are better in a group.

For a layout of your own, `base.open_radios` returns a `base.Radios`. Call `open_item` and `v.close()` for each item,
then `base.Radios.close`, which returns the value that was asked for.

## Messages

The group sends the value that a press or an arrow key asks for. A press on the checked radio sends nothing.

## Keys

The group is one stop of Tab, at the checked radio, or else at the first that is enabled. Arrows move to the next one and
take it. They pass over disabled radios and go round the ends. Where text runs from right to left, Left and Right are
swapped. Space and Enter take the radio that has the focus.

## Screen readers

The group is a radio group with its `label`. Each radio has its name, its hint and whether it is checked.

## Differences from nsh

`base` draws the ring and takes the items as data. In nsh each radio is an element whose ring and words the app draws.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
