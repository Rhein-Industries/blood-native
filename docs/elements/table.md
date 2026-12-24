# Table

`base.table` is for a few rows that you write out: invoices, a summary, a comparison. It does not sort, choose or draw
only what is in view. For that, use a [data table](data-table.md).

```blood
pub enum Msg { Open }

pub fn draw(mut v: native.View<Msg>) {
    base.table(mut v, "invoices", label: "Recent invoices") { mut v =>
        base.table_header(mut v) { mut v =>
            base.table_row(mut v, "titles", hover: false) { mut v =>
                base.table_head(mut v, "id", "Invoice", width: 100.0)
                base.table_head(mut v, "amount", "Amount", align: .End)
            }
        }
        base.table_body(mut v) { mut v =>
            base.table_row(mut v, "inv001") { mut v =>
                base.table_cell(mut v, "id", "INV001", width: 100.0, header: true)
                base.table_cell(mut v, "amount", "$250.00", align: .End)
            }
        }
        base.table_footer(mut v) { mut v =>
            base.table_row(mut v, "total", hover: false, line: false) { mut v =>
                base.table_cell(mut v, "name", "Total", width: 100.0)
                base.table_cell(mut v, "amount", "$250.00", align: .End)
            }
        }
        base.table_caption(mut v, "Invoices of this month.")
    }
}
```

A row lays its cells side by side. Cells of one column line up when they have the same `width`, or the same `share` of
what the others leave. Nothing else keeps columns together.

## Parts

| Function | What it is |
|---|---|
| `table` | The whole table |
| `table_header`, `table_body`, `table_footer` | Groups of rows. Each has a key with a default |
| `table_row` | A row |
| `table_head`, `table_head_with` | The title of a column: a text, or what you declare |
| `table_cell`, `table_cell_with` | A cell: a text, or what you declare |
| `table_caption` | A line about the table, where you declare it |

A text that does not fit ends in an ellipsis.

## Options

`base.TableOptions`:

| Option | Default | What it does |
|---|---|---|
| `label` | `""` | What a screen reader calls the table |
| `min_width` | `0` | With a value above 0, the table scrolls sideways when it has less room |
| `style` | none | The look |

`base.TableRowOptions`:

| Option | Default | What it does |
|---|---|---|
| `selected` | `false` | Fills the row, and screen readers hear that it is selected |
| `hover` | `true` | The pointer marks it |
| `line` | `true` | A line under it |
| `style` | none | The look |

`base.TableCellOptions`, for heads and cells:

| Option | Default | What it does |
|---|---|---|
| `width` | `0` | Points. `0` takes a share of the free width instead |
| `share` | `1` | The part of the free width, against the other cells' parts |
| `align` | `.Start` | `tables.Align`: `.Start`, `.Center` or `.End` |
| `header` | `false` | The cell names its row. `table_head` ignores it |
| `style` | none | The look |

`header`, `body`, `footer` and `caption` take a `style`.

## Messages and keys

A table sends nothing and takes no keys. Buttons and checkboxes that you put into cells send their own messages.

## Screen readers

The table, its groups, its rows, its column titles and its cells each have their role. A cell with `header: true` is a
row header.

## Differences from nsh

The parts of nsh have no look of their own. These have one: padding, lines, a fill for the footer and colors from the
theme.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
