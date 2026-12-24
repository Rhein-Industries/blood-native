# Pagination

`base.pagination` is a row of page numbers with Previous and Next. `base.pager` is the foot of a table: how many rows
make a page, which rows show, and the pages.

```blood
pub struct State { pub page: u32 = 1, pub at: base.Paging = base.Paging {} }
pub enum Msg { Page(u32), At(base.Paging) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.pagination(mut v, "pages", s.page, 20) { page => Msg.Page(page) }
    let (from, to) = s.at.span(240)
    v.text("range", "Rows ${from} up to ${to}")
    base.pager(mut v, "foot", 240, s.at) { at => Msg.At(at) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Page(page) => s.page = page
        .At(at) => s.at = at
    }
}
```

`pagination` takes the current page, counted from 1, and how many pages there are. The page is held within them.

## Options of `pagination`

`base.PaginationOptions`:

| Option | Default | What it does |
|---|---|---|
| `visible` | `5` | How many pages to show at most, at least 5. An odd number keeps the current one in the middle. Left out pages are an ellipsis |
| `compact` | `false` | Previous and Next alone, with "3 / 12" between them |
| `note` | `""` | Stands before Next, such as "3 of 12" |
| `labeled` | `false` | Writes the words beside the arrows |
| `size` | `.Medium` | `.Small`, `.Medium` or `.Large` |
| `enabled` | `true` | |
| `previous`, `next`, `page_label` | `"Previous"`, `"Next"`, `"Page"` | What is written or said |
| `label` | `"Pages"` | What a screen reader calls the row |
| `style` | none | The look |

## Pager

`base.Paging` has `page` (from 1, default 1) and `size` (rows to a page, default 10).

| Function | What it gives |
|---|---|
| `pages(rows)` | How many pages there are, at least 1 |
| `span(rows)` | The first row on the page and the one after the last, from 0 |
| `resized(size)` | The same place with another size: the first row stays on the page |

`base.PagerOptions` has `sizes` (`[10, 20, 50, 100]`), `sizes_label` (`"Rows per page"`), `of` (`"of"`), `size`
(`.Small`) and the other options of `pagination`, without `labeled` and `note`. The size in use is offered in any case.
The sizes are a [select](select.md).

## Messages

`pagination` sends the page that the user picked, never the current one. `pager` sends the new `Paging`. You keep it and
draw the rows of `span`.

## Keys

Each button is a stop of Tab, and Enter or Space presses it. The page that was pressed keeps the focus wherever it
moves in the row. So does Previous or Next when it can go no further.

## Screen readers

The row is navigation with its label. The buttons say "Previous", "Next" or "Page 3", and the current page is marked as
the current one. The text of the pager is a status, so a change is read out.

## Differences from nsh

The pages are yours, and there is no pagination that keeps its own. The pager and `Paging` come with it.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
Where text runs from right to left the arrows are mirrored.
