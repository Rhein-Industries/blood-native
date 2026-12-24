# Collapsible

`base.collapsible` is a header with an arrow, and under it content that shows while it is open. `base.reveal` is the
content alone, for your own switch. For several sections use an [accordion](accordion.md).

```blood
pub struct State { pub more: bool = false, pub extra: bool = false }
pub enum Msg { More(bool), Extra(bool) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.collapsible(mut v, "more", "Advanced", s.more, { open => Msg.More(open) }) { mut v =>
        v.text("text", "For people who know.")
    }
    base.switch(mut v, "switch", "Show extra", s.extra) { on => Msg.Extra(on) }
    base.reveal(mut v, "extra", s.extra) { mut v => v.text("text", "Shown by your own switch.") }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .More(open) => s.more = open
        .Extra(on) => s.extra = on
    }
}
```

## Options of `collapsible`

`base.CollapsibleOptions`:

| Option | Default | What it does |
|---|---|---|
| `icon` | none | Before the title |
| `note` | `""` | A few words at the end of the header |
| `enabled` | `true` | |
| `unfold` | | How it opens, see below |
| `label` | `""` | What a screen reader says instead of the title |
| `style` | none | |

## `reveal`

`base.RevealOptions` has `unfold`, `role`, `label` and `style` for the content. Set `expanded` on your button, so that
screen readers hear it.

## Opening and closing

`base.Unfold`:

| Field | Default | What it does |
|---|---|---|
| `animated` | `true` | The height springs open and shut. Where the user asks for less motion it comes and goes at once |
| `spring` | none | A `structure.Spring` of your own |
| `keep` | `false` | What is inside stays unseen while closed, and keeps its scroll position and half typed text |

Without `keep` the closed content is not declared.

## Message

`collapsible` sends whether it is to be open from now on. You keep it.

## Keys and screen readers

The header is a stop of Tab. Enter and Space press it. Screen readers hear a button that says whether it is open, and
the content is a region with the header's name.

## Differences from nsh

The open state is yours.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
