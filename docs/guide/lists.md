# Lists and tables

`base.list` shows a list of any length. It draws only the rows near the ones in view, so 100,000 rows cost little more
than a screenful. `base.data_table` does the same for rows in columns.

A few rows do not need either. Declare them in a loop, each with a key of its own.

## A first sample

```blood
pub struct State {
    pub ids: Vec<u64> = []
    pub names: Vec<str> = []
    pub chosen: Vec<u64> = []
    pub opened: str = ""
    pub scroll: base.ListScroll
}

pub enum Msg { List(base.ListEvent), Top }

pub fn start() -> State { State { ids: [7, 9], names: ["notes.txt", "photo.png"], scroll: base.ListScroll.new() } }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(12.0).gap(8.0)) { mut v =>
        base.button(mut v, "top", "To the top", .Top)
        base.list(
            mut v, "files", s.ids, s.chosen, { at => s.names[at].clone() },
            { mut v, at => v.text("name", s.names[at]) },
            label: "Files", choosing: .Single, opens: true, scroll: s.scroll, style: style.new().flex(1.0).min_h(0.0),
        ) { e => Msg.List(e.clone()) }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .List(e) => match e {
            .Choose(keys) => s.chosen = keys.clone()
            .Open(key) => if s.ids.find_index({ id => id == key }) is .Some(at) { s.opened = s.names[at].clone() }
            _ => ()
        }
        .Top => s.scroll.to_start(true)
    }
}
```

- `keys` has one number for each row, and the number stays with its row. The choice, the highlight, the measured size
  and the place in view follow it. Do not pass the place in the list as the key if rows can move.
- `chosen` holds the keys of the chosen rows. The app owns it.
- `name` and `row` are called with places, from 0 on. `name` is what a screen reader reads and what typing searches.
- Give the list a height: `flex(1.0).min_h(0.0)` in a column, or `.h(…)`.

## Events

| `base.ListEvent` | When |
|---|---|
| `Choose(keys)` | the choice changed |
| `Open(key)` | a row was opened, with `opens: true` |
| `MoreAtEnd`, `MoreAtStart` | the list came near that end: load more. Said again only when the number of rows changed |
| `InView(span)` | the rows in view changed (needs `in_view`) |
| `Soon(span)` | rows about to show (needs `soon`) |
| `Scrolled(place)` | the list is somewhere else (needs `scrolled`); give the place to `ListScroll.to_place` later |

## Options

The ones that matter most, from `base.ListOptions`:

| Option | Default | What it is |
|---|---|---|
| `choosing` | `.None` | `.Single`, `.Multiple` (each press toggles, Shift extends) or `.Extended` (as in a file manager) |
| `opens` | `false` | a double press or Enter opens; one press if nothing can be chosen |
| `checks` | `false` | marks chosen rows with a check |
| `row_size` | `.None` | every row has this height; else each is measured |
| `estimated` | `50.0` | the height of a row that was not measured |
| `columns`, `gap`, `column_gap`, `padding`, `lines` | | a grid, and the looks between rows |
| `headers` | none | places of rows that head a section; they stick while their section shows |
| `header`, `footer` | `false` | `row` is called with `base.LIST_HEADER` and `base.LIST_FOOTER` |
| `empty`, `draws_empty`, `loading` | | what an empty or a loading list shows |
| `in_page` | `false` | the list lies at full length in the scroll view around it |
| `inverted`, `alignment`, `follow_end`, `opening` | | lists that start or stay at the end, such as a chat |
| `axis` | `.Vertical` | `.Horizontal` for a row of cards |
| `enabled`, `label`, `style`, `row_style` | | as everywhere |

The keys: the arrows, Home, End, Page Up and Page Down move; typing finds a row by its name; Enter and Space choose or
open; Ctrl or Cmd and A chooses all where several can be. A list with `choosing: .None` and no `opens` scrolls with the
keys.

On a touch screen rows to choose from are at least 44 points high.

## Tables

`base.data_table` has columns that sort, resize and move, frozen columns, groups, cells that are edited and rows that
open. Its state is larger than a value, so the app keeps it: a `base.DataTableState`. The table sends a step, the app
hands it to `update`, and gets back what happened.

<!-- blood: new table -->
```blood
pub struct State { pub table: base.DataTableState }

pub enum Msg { Table(base.DataTableStep) }

pub fn start() -> State {
    let columns: Vec<tables.Column> = [
        tables.Column { key: "name", title: .Some("Name"), width: 160.0, sortable: true }
        tables.Column { key: "size", title: .Some("Size"), width: 80.0, sortable: true, align: .End }
    ]
    let rows = tables.Rows.new(2).texts("name", ["notes.txt", "photo.png"]).numbers("size", [12.0, 340.0])
    State { table: base.DataTableState.new(columns, rows) }
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.data_table(mut v, "files", s.table, label: "Files", row_header: "name") { move step => .Table(move step) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Table(step) => for event in s.table.update(move step) {
            if event is .Table(.RowActivated(_)) {
                // Open the row here.
            }
        }
    }
}
```

`data_table_with` lets the app draw cells and details of its own. `base.table` is another thing: plain rows and cells
that you declare yourself, without windowing. `base.tree` is for rows within rows.

## What differs per platform

The lists and tables are built from views and a scroll view, so they look and work alike everywhere. What the platform
decides is the scrolling itself. The windowing and the keys are tested with `rig`. Speed with very long lists was not
measured on phones or on Windows and macOS.

## Traps

- A list without a limited height grows to show every row, and draws every row.
- `name` and `row` borrow your state while `draw` runs. Keep them cheap: they are called for each row in view.
- Rows that are far from view are not declared, so what a row kept by itself is gone when it comes back. Keep what
  matters in your state.
