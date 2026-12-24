# Combobox

`base.combobox` is a field to type in, with a list under it that narrows as you type. `base.combobox_many` takes several
values. On touch screens the field opens a sheet with a search in it.

```blood
pub struct State { pub city: Option<str> = .None, pub tags: Vec<str> = [] }
pub enum Msg { City(Option<str>), Tags(Vec<str>) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let cities = [choices.Item.new("bern", "Bern"), choices.Item.new("oslo", "Oslo").with_keywords(["Norway"])]
    base.combobox(mut v, "city", cities, s.city.clone(), placeholder: "City", clearable: true) { x => Msg.City(x.clone()) }
    let tags = [choices.Item.new("bug", "Bug"), choices.Item.new("docs", "Docs")]
    base.combobox_many(mut v, "tags", tags, s.tags, label: "Tags", free: true) { x => Msg.Tags(x.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .City(x) => s.city = move x
        .Tags(x) => s.tags = move x
    }
}
```

The items are the `choices.Item`s of a [select](select.md). The query is matched against titles and keywords.

## Functions

| Function | For |
|---|---|
| `combobox` | One value: sends `Option<str>` |
| `combobox_many` | Several values, each a chip in the field: sends all of them in the order they were chosen |
| `combobox_events` | An app that finds the items itself. `send` turns each `choices.Combobox.Event` into `.Some(msg)` or `.None` |
| `combobox_with` | The same, with your own rows and something below the list. `base.combobox_row` is the usual row |

The events are `.Change(values)`, `.Confirm(values)` (once for each closing), `.QueryChange(text)`,
`.OpenChange { open, reason }`, `.Cancel`, `.Open` and `.Close`. To search on your side, set `filterable: false`, answer
`.QueryChange` with other items and set `loading: true` meanwhile. Put the chosen items in `known`, so that their titles
stay in the field when your items no longer hold them.

## Options

`base.ComboboxOptions`:

| Option | Default | What it does |
|---|---|---|
| `placeholder` | `"Search"` | What stands in the empty field |
| `filterable` | `true` | The query hides what does not match |
| `loading` | `false` | A spinner turns |
| `known` | `[]` | Chosen items that may not be in `items` |
| `free` | `false` | Text that is no item becomes a value of its own |
| `clearable` | `false` | A button that takes back everything |
| `multiple` | `false` | Several values. Only `combobox_events` and `combobox_with` read it |
| `query` | `.None` | The query, if the app keeps it |
| `default_query` | `""` | The query each time the list opens |
| `autofocus` | `false` | Takes the focus when it appears, except on touch screens |
| `icon` | `.None` | An icon at the start of the field |
| `list_title`, `list_note` | `""` | A line above and below the items |
| `side`, `align` | `.Bottom`, `.Start` | Where the list opens |
| `max_height` | `320` | The largest height of the popup |
| `row_height` | `0` | The height of a row; `0` for the usual one |
| `foot_height` | `0` | The height of what `combobox_with` draws below the items |
| `enabled`, `invalid`, `size` | `true`, `false`, `.Medium` | As on other fields |
| `label`, `hint`, `described_by` | none | For screen readers. Without a `label` the placeholder is the name |
| `empty`, `busy`, `add` | `"No results"`, `"Loading"`, `"Add"` | The words of the list |
| `clear_label`, `remove_label` | `"Clear"`, `"Remove"` | The names of the buttons that take away |
| `style` | none | The look of the field |

With `free`, Enter, Tab and a press outside take the typed text, and Escape drops it. A row "Add" offers it while no item
has that title.

## Keys

| Key | What it does |
|---|---|
| Typing | Opens the list and narrows it |
| Down, Up | Opens the list at its start or end, or moves in it |
| Page Up, Page Down | Move by the rows in view |
| Enter | Chooses the highlighted item |
| Ctrl or Cmd with Enter | Closes and keeps the values |
| Escape | Closes |
| Tab | Closes and goes on |
| Backspace | With several values and an empty query: takes the last one away |

## Screen readers

The field is a combobox with its name, the chosen titles as its value and whether it is open. With several values the box
around it is a group, and each chip has a button named `remove_label` and the title. Rows are options.

## Differences from nsh

`free` and `known` are new. The value is always yours. The list is drawn by `base`; the app styles the field and can fill the
rows, not the other parts.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
Keyboards of phones have not been tried.
