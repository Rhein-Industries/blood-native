# Badge

`base.badge` is a word or a number in a capsule: a state, a category, how many are waiting. `base.pressable_badge` works
like a button, and `base.removable_badge` has a cross.

```blood
pub struct State { pub unread: bool = false, pub tag: bool = true }
pub enum Msg { Filter, Remove }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.badge(mut v, "new", "New")
    base.badge(mut v, "count", "3", variant: .Destructive, label: "3 unread")
    base.pressable_badge(mut v, "unread", "Unread", .Filter, on: .Some(s.unread), variant: if s.unread { .Primary } else { .Outline })
    if s.tag { base.removable_badge(mut v, "tag", "rust", .Remove) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Filter => s.unread = !s.unread
        .Remove => s.tag = false
    }
}
```

In a row a badge stands in the middle. In a column give it `self_align(.Start)`.

## Options

`base.BadgeOptions`, for all three:

| Option | Default | What it does |
|---|---|---|
| `variant` | `.Primary` | `.Primary`, `.Secondary`, `.Outline`, `.Ghost`, `.Destructive` or `.Link` |
| `icon`, `after` | none | An icon before or behind the text |
| `busy` | `false` | A spinner instead of the icon |
| `enabled` | `true` | |
| `on` | none | For screen readers: whether what a pressable badge switches is on. The look is yours |
| `label` | `""` | What a screen reader says instead of the text |
| `remove_label` | `"Remove"` with the text | What a screen reader calls the cross |
| `style` | none | |

A long text ends in an ellipsis. One or two characters make a circle.

## Keys and touch

A pressable badge is a stop of Tab. Enter and Space press it, and the cross of a removable one the same way. On a touch
screen they are 44 points high.

## Screen readers

A plain badge is read as text, or as an image when it has a `label`. A pressable one is a button, with `on` as pressed. A
removable one is a group with a button.

## Differences from nsh

nsh has the badge as an example in its gallery, not as a component.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
