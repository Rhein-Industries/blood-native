# List

`base.list` shows a list of any length. It draws only the rows near the ones in view. Rows can be chosen, opened, found
by typing and walked through with the keyboard. For columns that sort and resize, use a [data table](data-table.md).

```blood
pub struct State {
    pub files: Vec<u64> = [1, 2, 3]
    pub chosen: Vec<u64> = []
    pub scroll: base.ListScroll = base.ListScroll.new()
    pub opened: Option<u64> = .None
}
pub enum Msg { Files(base.ListEvent), Last }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.list(mut v, "files", s.files, s.chosen, { i => "File ${s.files[i]}" }, { mut v, i => v.text("name", "File ${s.files[i]}") },
        choosing: .Extended, opens: true, row_size: .Some(32.0), scroll: s.scroll, label: "Files",
        style: style.new().h(240.0)) { e => Msg.Files(e.clone()) }
    base.button(mut v, "last", "Go to the end", .Last)
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Files(e) => match move e {
            .Choose(keys) => s.chosen = move keys
            .Open(key) => s.opened = .Some(key)
            _ => {}
        }
        .Last => s.scroll.to_end()
    }
}
```

The list takes, after its key:

- the keys of the rows, one `u64` for each. Give each row its own, and keep it when the list changes. What is chosen,
  the highlight, the measured height and the place in view follow it.
- the keys of the chosen rows,
- a function that gives the text of the row at a place, for typing and for screen readers,
- a function that declares what is in the row at a place. Places count from 0.

The list needs a bounded height, from `style` or from what is around it. A list with `in_page` is the exception.

## Choosing and opening

`choosing` is one of `rows.Choosing`:

| Value | What a press does |
|---|---|
| `.None` (default) | Nothing is chosen. The keys scroll |
| `.Single` | Chooses that row alone |
| `.Multiple` | Toggles the row. Shift adds all rows from the last one pressed |
| `.Extended` | Chooses the row alone. Ctrl or Cmd toggles it. Shift chooses all rows from the last one pressed. On a touch screen a press toggles |

With `opens: true` rows can also be opened: with Enter or a double press, and with one press when `choosing` is `.None`.

## Options

`base.ListOptions`:

| Option | Default | What it does |
|---|---|---|
| `choosing`, `opens` | `.None`, `false` | See above |
| `checks` | `false` | Marks chosen rows with a check |
| `follows` | `false` | With `.Single`, the row an arrow key goes to is chosen at once |
| `wraps` | `false` | The arrow keys go on at the other end |
| `disabled_rows` | `[]` | Keys of rows that cannot be chosen |
| `row_size` | none | The height of every row, or the width in a horizontal list. Without it each row is measured. Rows to choose from are at least 44 points on a touch screen |
| `estimated` | `50` | What a row counts as until it is measured |
| `columns` | `1` | More than 1 makes a grid |
| `gap`, `column_gap`, `padding` | `0`, `0`, none | Space between and around the rows |
| `lines` | `false` | A line between rows. A grid has none |
| `axis` | `.Vertical` | `.Horizontal` scrolls sideways |
| `headers` | `[]` | Places of rows that head a section. They cannot be chosen |
| `sticky`, `sticky_offset` | `true`, `0` | Headers stay at the top while their section is in view. Not in a grid or an inverted list |
| `header`, `footer` | `false` | Calls the row function with `base.LIST_HEADER` or `base.LIST_FOOTER`, for what comes before and after the rows |
| `empty` | `""` | The text of a list without rows. Without it, nothing |
| `draws_empty` | `false` | Calls the row function with `base.LIST_EMPTY` instead of showing that text |
| `loading` | `false` | A spinner below the last row |
| `in_page` | `false` | The list lies at its full length in the scroll view around it, which scrolls it. It is vertical then |
| `inverted` | `false` | Row 0 is at the bottom, as the newest message of a chat, and the list opens there |
| `alignment` | `.Top` | `lists.Alignment`: `.Bottom` opens at the end and stays there while rows are added |
| `follow_end`, `follow_end_animated` | none, `false` | Stays at the end while the content grows, when it is within this many points of it |
| `opening` | `.Start` | `lists.Opening`: `.Start`, `.Index(u64)` or `.End` |
| `scroll` | new | Where you send the list |
| `bar` | `true` | The scrollbar |
| `more_at_end`, `more_at_start` | `1`, none | How near an end, in heights of the list, it asks for more rows |
| `in_view`, `in_view_for` | none, `0` | Sends `InView`: what counts as in view, and for how many milliseconds |
| `soon`, `scrolled` | `false` | Sends `Soon` and `Scrolled` |
| `enabled`, `label` | `true`, `""` | Greys it out; what a screen reader calls it |
| `style`, `row_style`, `header_style` | none | The look |

`inverted`, `alignment` and `follow_end` are for lists that scroll by themselves. `inverted` is turned off with `in_page`.

## Sending the list somewhere

Keep a `base.ListScroll` in your state and pass it as `scroll`. The list goes there when you change it.

| Function | Where |
|---|---|
| `to_row(key, at, animated)` | A row. `at` is a `rows.At`: `.Nearest` (default), `.Start`, `.Center`, `.End` |
| `to_start`, `to_end` | An end |
| `to_offset(points, animated)` | So far from the start |
| `to_place(place)` | Where the list was, from a `Scrolled` message |

## Messages

`base.ListEvent`:

| Event | When |
|---|---|
| `Choose(keys)` | Other rows are chosen. The keys are in the order they were chosen |
| `Open(key)` | A row was opened |
| `MoreAtEnd`, `MoreAtStart` | The list came near an end. Sent once, and again when the number of rows changed. `MoreAtStart` needs `more_at_start` |
| `InView(span)` | The places of the rows in view changed |
| `Soon(span)` | These rows are about to come into view. Load their pictures now |
| `Scrolled(place)` | The list is somewhere else |

The app owns what is chosen. A `Choose` that you do not store changes nothing.

## Keys

With rows to choose or open:

| Key | What it does |
|---|---|
| Up, Down (Left, Right in a horizontal list) | Moves the highlight |
| Page Up, Page Down, Home, End | Moves it by a screenful, or to an end |
| Space | Chooses the highlighted row |
| Enter | Opens it with `opens`, chooses it otherwise |
| Shift with a move or Space | Chooses a range (`.Multiple`, `.Extended`) |
| Ctrl or Cmd with A | Chooses all (`.Multiple`, `.Extended`) |
| Ctrl or Cmd with a move | `.Extended`: moves without choosing |
| Letters | Jumps to the row whose text starts with them. A pause of a second starts again |

With `.Extended` a plain move chooses, too. In a grid, the arrows go to the neighbours, and Home and End stay within one
line; with Ctrl or Cmd they go to the ends of the list.

Without rows to choose or open, the arrows scroll by 40 points, Page Up, Page Down and Space by most of a screenful,
and Home and End go to the ends.

## Screen readers

A list to choose from is a listbox. Each row is an option with its text, whether it is selected, and its place in the
list. Otherwise it is a list of list items. A section header is a heading. With `loading` the list says it is busy.

## Differences from nsh

The rows are known by keys you give, and what is chosen is yours. There is no pull to refresh and no snapping to rows
or pages. Instead of a separator element there is `lines`.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
