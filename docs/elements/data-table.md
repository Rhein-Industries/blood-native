# Data table

`base.data_table` shows a table of any number of rows and columns. It sorts, selects, resizes and moves columns, edits
cells and scrolls. It draws only what is in view, under titles that stay.

You keep a `base.DataTableState` in your state. The component sends steps, and you pass them to `update`.

```blood
pub struct State { pub people: base.DataTableState = people(), pub said: str = "" }
pub enum Msg { People(base.DataTableStep) }

fn people() -> base.DataTableState {
    let columns: Vec<tables.Column> = [
        tables.Column { key: "name", title: .Some("Name"), grow: 1.0, sortable: true },
        tables.Column { key: "age", title: .Some("Age"), width: 80.0, align: .End, sortable: true, editable: true }
    ]
    let data = tables.Rows.new(3).texts("name", ["Ada", "Grace", "Alan"]).numbers("age", [36.0, 45.0, 41.0])
    base.DataTableState.new(move columns, move data)
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.data_table(mut v, "people", s.people, label: "People", row_header: "name", style: style.new().h(240.0)) { move e => Msg.People(move e) }
    v.text("said", s.said)
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .People(step) => for change in s.people.update(move step) {
            match change {
                .Edited { row, key, .. } => s.said = "Changed ${key} of row ${row}"
                .Table(.RowActivated(line)) => if s.people.row_of(line) is .Some(row) { s.said = "Opened row ${row}" }
                _ => {}
            }
        }
    }
}
```

## Columns and rows

A `tables.Column` has a `key`, which names the field of the rows that it shows. The other fields:

| Field | Default | What it does |
|---|---|---|
| `title` | the key | The words in the title |
| `width`, `min_width`, `max_width` | `120`, `20`, `1200` | Points |
| `grow` | `0` | Its share of the free width. A column that is resized keeps its width instead |
| `align` | `.Start` | `.Start`, `.Center` or `.End` |
| `sortable` | `false` | The title has a sort button |
| `compare` | `.Auto` | How values are compared: `tables.Compare` |
| `pin` | `.None` | `.Left` or `.Right` keeps it in place while the others scroll |
| `editable` | `false` | A double press on a cell, or typing on it, edits it |
| `selectable` | `true` | Turn off for a column of buttons |
| `resizable`, `movable` | the table's | Whether a drag resizes or moves it |
| `auto_fit` | `false` | Fits it to its widest text, once |
| `fit_padding` | `0` | Extra room when fitting |
| `hidden` | `false` | Does not show |

`tables.Rows.new(count)` makes empty rows. `texts`, `numbers`, `bools` and `values` fill one column each.

## The state

`base.DataTableState.new(columns, rows)` takes the fields of `tables.Options` by name:

| Option | Default | What it does |
|---|---|---|
| `row_height`, `header_height` | `32`, the rows' | Points. Rows and titles are taller where a finger has to hit them |
| `rows_selectable`, `columns_selectable` | `true` | What a press selects |
| `cells_selectable` | `false` | A press selects a cell |
| `ranges_selectable` | `false` | Drag and Shift select a range of cells. Needs `cells_selectable` |
| `row_numbers` | with cells | A first column of row numbers |
| `stripe` | `false` | Every other row looks different |
| `resizable`, `movable` | `true` | Columns |
| `many_sorts` | `false` | A sort button adds to the sorts. Shift does so either way |
| `wrap` | `true` | A key past an end goes to the other end |
| `select_on_modifier_press` | `true` | Off: a press with Shift or Ctrl selects nothing |
| `has_more`, `load_more_threshold` | `false`, `20` | Asks for more rows this many rows before the end |
| `loading` | `false` | Rows are on their way |
| `row_count`, `data_start` | none, `0` | You hold only some of the rows, see below |

`grouped_by(key)` puts rows with the same text under a heading that opens and closes. `with_details(lines)` lets a row
open, with room as high as that many rows below it. `sorted_by_app()` leaves the sorting to you.

The state has functions to change it from `on`: `set_rows`, `append`, `set_value`, `set_columns`, `hide_column`,
`pin_column`, `set_column_width`, `fit_column`, `move_column`, `set_sorts`, `set_group_by`, `set_loading`, `set_has_more`,
`set_options`, `select`, `select_row`, `scroll_to`, `scroll_to_row`, `scroll_to_column`, `open_row`, `open_group`,
`start_edit`. Read it with `value`, `rows`, `selected_row`, `selection_text` and `dump`.

A *line* is what one row of the screen shows. With sorting, groups and open rows, lines differ from your rows. The
selection speaks of lines. `row_of(line)` and `line_of(row)` translate.

For very many rows, hold only those around the view. Give them with `set_page(rows, first, count)` and give another
page when `RowsShown` says the view left the one you have. Such a table is sorted by you and has no groups and no open
rows.

## Options of the component

`base.DataTableOptions`:

| Option | Default | What it does |
|---|---|---|
| `label` | `""` | What a screen reader calls it |
| `row_header` | `""` | The column whose cells name their rows |
| `enabled` | `true` | Off: it shows the rows and hears nothing |
| `empty`, `loading` | `"No rows"`, `"Loading"` | What it says without rows, and while they come |
| `sort_label`, `open_label` | `"Sort"`, `"Details"` | What screen readers say of those buttons |
| `ascending`, `descending` | the words | What they say of a sorted column |
| `bar_y`, `bar_x` | `true` | Scrollbars |
| `lines` | `true` | Lines between rows |
| `font_size` | `14` | Points |
| `looks` | `[]` | `base.DataTableColumnLook`: styles of a column, and colors for rises and falls |
| `style` | none | The look. Without a height it fills the room around it, at least 120 points |

`base.data_table_with` also takes two closures. The first gives a style for a `base.DataTablePart`. The second declares
the content of a part and returns `true`, or returns `false` to leave it to the table. Controls that you declare there
send their own messages.

## Events

`update` returns `base.DataTableEvent` values:

| Event | Meaning |
|---|---|
| `Table(change)` | A `tables.Change`: selection, presses, `Sorted`, `ColumnResized`, `ColumnMoved`, `Scrolled`, `RowsShown`, `LoadMore`, `Copied`, `MenuAsked` and more |
| `Edited { row, key, before, after }` | The user changed a value. The table's rows have it already |
| `RowOpened { row, open }` | A row showed or hid its details |
| `GroupOpened { name, open }` | A group opened or closed |

The table sorts and copies to the clipboard by itself.

## Keys

| Key | What it does |
|---|---|
| Arrows, Page Up, Page Down, Home, End | Move the selection. With Shift, the end of a range |
| Tab, Shift with Tab | Next or previous cell. Past the last one the focus leaves |
| Enter | Activates the selected row, or sorts the selected column |
| Space | Sorts the selected column |
| Left, Right on a row or heading | Close or open it |
| Ctrl or Cmd with C | Copies the selection, with tabs between columns |
| Escape | Clears the selection; once more, leaves the table |
| F2, or typing, on an editable cell | Opens its field |
| Enter, Tab in the field | Keep the text and go on |
| Escape in the field | Drops the text |
| Shift with F10, or the menu key | Asks for the context menu |

A press on a sort button goes from unsorted to ascending, to descending and back. A drag of a title moves a column, a
drag of its edge resizes it and a double press on the edge fits it. A right press or a long press asks for a menu: you
get `MenuAsked`. Call `close_menu` when your menu closed. A wheel turns three lines a notch.

## Screen readers

The table is a grid with rows, column headers and cells. A sorted title says so. A row says whether it is selected, and
whether it is open. While rows load, the grid is busy.

## Differences from nsh

The state is a value that you keep, and there are no callbacks. Pinned columns that leave no room for the others give
way: some of them scroll until the table is wider.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
