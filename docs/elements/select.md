# Select

`base.select` takes one value from a list that opens under a button. On touch screens the list is a sheet at the bottom.
To narrow a long list by typing, or to take several values, use a [combobox](combobox.md).

```blood
pub struct State { pub fruit: Option<str> = .None }
pub enum Msg { Fruit(Option<str>) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let fruits = [
        choices.Item.new("apple", "Apple"), choices.Item.new("banana", "Banana").with_text("Ripe on Friday"),
        choices.Item.new("cherry", "Cherry").with_enabled(false)
    ]
    base.select(mut v, "fruit", fruits, s.fruit.clone(), placeholder: "Pick a fruit", label: "Fruit", clearable: true) { x => Msg.Fruit(x.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Fruit(x) => s.fruit = move x }
}
```

## Items

A `choices.Item` has these fields. `choices.Item.new(value, title)` sets the first two.

| Field | What it is |
|---|---|
| `value` | What the message carries. Each item needs its own |
| `title`, `text` | The words, and a second line |
| `icon` | Stands before the title, also in the closed select |
| `label` | What a screen reader says instead of the title |
| `keywords` | More words that a search finds it by |
| `enabled` | `false` shows it, but it cannot be chosen |
| `group` | Items next to each other with the same group share one header |

`with_text`, `with_icon`, `with_label`, `with_keywords`, `with_group` and `with_enabled` set them in a chain.

## Options

`base.SelectOptions`:

| Option | Default | What it does |
|---|---|---|
| `placeholder` | `"Select"` | Shown while nothing is chosen |
| `searchable` | `false` | A search field above the list. It hides what has the text neither in its title nor in a keyword |
| `search_placeholder` | `"Search"` | What stands in that field |
| `empty` | `"No results"` | Shown when nothing matches |
| `clearable` | `false` | A button that takes the choice back. Screen readers call it "Clear"; no option changes that word |
| `enabled` | `true` | Greys it out. The list cannot open |
| `size` | `.Medium` | `.Small`, `.Medium` or `.Large` |
| `invalid` | `false` | The box turns red. Say why in `hint` |
| `label`, `hint`, `described_by` | none | For screen readers |
| `style` | none | The look of the closed select |

The popup is at least as wide as the select and at most 320 points high. It opens on the other side when there is more
room there. A long list draws only the rows in view.

## Message

`Option<str>`: the chosen value, or `.None` when it was cleared. Choosing the value that is already chosen sends nothing.

## Keys

| Key | Closed | Open |
|---|---|---|
| Down, Enter, Space | Opens at the first item, or at the chosen one | Down moves. Enter and Space choose |
| Up | Opens at the last item, or at the chosen one | Moves up |
| Letters | Choose the item whose title starts with them | Move to it |
| Home, End, Page Up, Page Down | | Move the highlight |
| Escape | | Closes |
| Tab | Goes on | Closes and goes on |

With `searchable`, the letters, Space, Home and End belong to the search field while the list is open.

## Screen readers

The closed select is a combobox with its name, the chosen title as its value, and whether it is open. Each row is an
option that is selected or not. A group header is a heading.

## Differences from nsh

The value is always yours: there is no select that keeps it. You cannot set whether it is open, draw your own rows or add a
header. For rows of your own use a [combobox](combobox.md).

## Platforms

`base` draws the list; it is not the system's menu. Only Linux with GTK has been run with real widgets and input: see
[What works where](../../README.md#what-works-where).
