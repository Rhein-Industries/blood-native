# Accordion

`base.accordion` is a column of sections, each of which opens under its header. For one section use a
[collapsible](collapsible.md).

```blood
pub struct State { pub open: Vec<str> = ["ship"] }
pub enum Msg { Open(Vec<str>) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let parts = [
        base.AccordionSection { id: "ship", title: "Shipping" },
        base.AccordionSection { id: "back", title: "Returns", note: "30 days" }
    ]
    base.accordion(mut v, "faq", parts, s.open, { ids => Msg.Open(ids.clone()) }) { mut v, id =>
        v.text("text", if id == "ship" { "We ship on weekdays." } else { "Send it back unused." })
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Open(ids) => s.open = move ids }
}
```

It takes the sections, the ids of the open ones, a function that makes the message, and a closure that declares what is
in the section with the id it gets.

## Sections

A `base.AccordionSection` has an `id`, which stays the same while the title changes, and a `title`. It can have:

| Field | Default | What it does |
|---|---|---|
| `icon` | none | Before the title |
| `note` | `""` | A few words at the end of the header |
| `enabled` | `true` | Off: the user cannot open or close it. It stays as you have it |
| `label` | `""` | What a screen reader says instead of the title |

## Options

`base.AccordionOptions`:

| Option | Default | What it does |
|---|---|---|
| `variant` | `.Lines` | `base.AccordionVariant`: `.Lines` under each section, `.Box` with one frame, `.Cards` with a frame each |
| `multiple` | `false` | Several can be open. Otherwise opening one closes the others |
| `unfold` | | A `base.Unfold`: `animated` (`true`), `spring`, `keep` (`false`) |
| `enabled` | `true` | |
| `level` | `3` | The heading level of the headers, for screen readers |
| `label`, `style` | none | |

A closed section is not declared, so its fields and scroll positions are lost. With `unfold: base.Unfold { keep: true }`
it stays there unseen. Where the user asks for less motion, sections open and close at once.

## Messages

The ids of the open sections, as the user wants them, in the order they were opened. You keep them.

## Keys

Each header is a stop of Tab. Enter and Space press it. There are no arrow keys between headers.

## Screen readers

Each header is a heading that holds a button which says whether its section is open. A note is read with the title.
The content is a region with the section's name.

## Differences from nsh

The open sections are yours. There is no accordion that keeps them.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
