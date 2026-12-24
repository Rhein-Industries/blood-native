# Split view

A sidebar, an optional content column and the detail, side by side. In a narrow window the sidebar becomes a drawer
over the rest, or the columns show one at a time.

```blood
pub struct State {
    pub columns: panes.ColumnVisibility = .Automatic
    pub place: str = "Inbox"
}
pub enum Msg { Columns(panes.ColumnVisibility) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.split_view(mut v, "mail", s.columns, { x => Msg.Columns(x) }, has_content: true) { mut v, move part =>
        match part.column {
            .Sidebar => v.text("name", "Folders")
            .Content => v.text("name", s.place)
            .Detail => {
                base.sidebar_button(mut v, "sidebar", s.columns, has_content: true) { x => Msg.Columns(x) }
                v.text("name", "A message")
            }
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg { .Columns(x) => s.columns = x }
}
```

The view fills its parent. `body` is asked for each column, and every column is declared all the time, so it keeps its
state while it is hidden. `part` also says whether the window is `narrow`, the sidebar is a `drawer`, or only the strip
of icons shows (`rail`).

## Which columns show

The app holds a `panes.ColumnVisibility`. `send` gets what the user wants instead. An app that keeps its value turns the
user down.

| Value | Wide window | Narrow, `.OneColumn` |
|---|---|---|
| `.Automatic` | All columns | Sidebar |
| `.All` | All columns | Sidebar |
| `.DoubleColumn` | Content and detail; with two columns, both | Content; with two columns, sidebar |
| `.DetailOnly` | Detail | Detail |

With `.Drawer`, the default, a narrow window shows the content or the detail, and `.All` opens the sidebar over it.

`base.sidebar_button` shows and hides the sidebar. Give it the same `has_content` and `narrow_below`. From your own
code, `base.sidebar_toggled(visibility, cx.env, ...)` returns the value after such a press. In `.OneColumn` your app
has to show the way back to the column before.

## Options

| Option | Default | What it does |
|---|---|---|
| `has_content` | `false` | There are three columns. |
| `sidebar_width` | 200 points | `panes.ColumnWidth`: `min`, `ideal`, `max`. |
| `content_width` | 320 points | The same. |
| `narrow` | `.Drawer` | `.Drawer` or `.OneColumn`. |
| `narrow_below` | `600.0` | A window less wide than this is narrow. |
| `rail` | `0.0` | Width of the strip that stays when the sidebar is hidden, for icons. |
| `collapsible` | `true` | Dragging the edge well below the smallest width, or Enter on the handle, hides the sidebar. |
| `enabled` | `true` | With `false` the handles stay where they are. |
| `grip` | `.None` | `.None`, `.Dots` or `.Bar` on the handles. |
| `sidebar_label` | `"Sidebar"` | What a screen reader calls the drawer. |
| `sidebar_handle`, `content_handle` | `"Resize the sidebar"`, `"Resize the list"` | What it calls the handles. |
| `handle_style`, `sidebar_style`, `style` | none | |

The component keeps the widths the user set. They are not handed to the app, so a restart begins with your widths.

## Keys and pointer

Drag an edge to resize. A double press gives a column its own width back. A press beside the drawer, or Escape, closes
it.

Tab reaches each handle. The arrow keys move it by 10 points; Up makes the column wider and Down narrower. Home and End
go as far as it can. Enter hides the sidebar, or gives the content column its width back.

## Screen readers

Each handle is a separator with the width as its value. The drawer is a dialog named by `sidebar_label`.

## Compared with nsh

nsh gives each column a navigation stack, and uses the system's split view on iOS. Here a column holds whatever you
declare, and `base` draws it on every platform. `narrow: .Drawer` and the strip of icons are additions.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

See also [sidebar](sidebar.md) and [resizable](resizable.md). The gallery's code is in `examples/gallery/split_view.blood`.
