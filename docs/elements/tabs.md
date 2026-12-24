# Tabs

A row or a column of tabs, one of which is selected. `base.tabs` draws the tabs, `base.tab_panels` the content that
goes with them, and `base.document_tabs` draws tabs that the user closes, moves and adds.

```blood
pub struct State {
    pub section: str = "overview"
    pub files: Vec<base.Tab> = [base.Tab { id: "a", title: "notes.md" }, base.Tab { id: "b", title: "todo.md" }]
    pub file: str = "a"
}
pub enum Msg { Section(str), File(base.TabsEvent) }

fn sections() -> Vec<base.Tab> {
    [base.Tab { id: "overview", title: "Overview" }, base.Tab { id: "activity", title: "Activity", badge: "12" }]
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.tabs(mut v, "tabs", sections(), s.section, label: "Sections") { x => Msg.Section(x.clone()) }
    base.tab_panels(mut v, "panels", sections(), s.section) { mut v, id => v.text("text", "This is $id.") }

    base.document_tabs(mut v, "files", s.files, s.file, addable: true, label: "Open files") { e => Msg.File(e.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Section(id) => s.section = move id
        .File(e) => {
            e.apply(mut s.files, mut s.file)
            if e is .Add { s.files.push(base.Tab { id: "new-${s.files.len()}", title: "untitled" }) }
        }
    }
}
```

The app holds the selected id. `send` also gets the id of the selected tab when it is pressed again. If no tab has the
id, none is selected.

## A tab

| Field | Default | What it is |
|---|---|---|
| `id` | | Stays the same while the title changes. |
| `title` | `""` | |
| `icon` | `.None` | |
| `badge` | `""` | A short text behind the title. |
| `enabled` | `true` | |
| `label` | `""` | What a screen reader says. A tab with an icon alone needs one. |
| `fixed` | `false` | No cross and no closing, among tabs that can be closed. |

## Options

| Option | `tabs` | `document_tabs` | What it does |
|---|---|---|---|
| `variant` | `.Pill` | `.Card` | `.Pill`, `.Underline` or `.Card`. |
| `size` | `.Medium` | `.Medium` | |
| `axis` | `.Horizontal` | `.Horizontal` | `.Vertical` makes a column. |
| `fill` | `false` | not offered | The tabs share the whole width. |
| `manual` | `false` | `false` | The arrows move the focus only; Enter or Space selects. |
| `menu` | `false` | `true` | A button that lists all tabs when they do not fit. |
| `closable` | not offered | `true` | Each tab has a cross. |
| `movable` | not offered | `true` | Tabs can be moved. |
| `addable` | not offered | `false` | A button for a new tab. |
| `enabled` | `true` | `true` | |
| `label` | `""` | `""` | What a screen reader calls the row. |
| `close_label`, `add_label`, `menu_label` | not offered | `"Close"`, `"New tab"`, `"All tabs"` | Names for screen readers. |
| `close_hint` | not offered | `"Press Delete to close"` | |
| `style` | none | none | |

`tab_panels` takes `keep` (default `false`): a panel that was shown once stays, out of sight, so its scroll position and
typed text stay too. It also takes `style`.

## Messages of document tabs

| `base.TabsEvent` | Meaning |
|---|---|
| `.Select(id)` | The user picked a tab. |
| `.Close(id)` | |
| `.Move { id, to }` | The tab belongs at index `to`, counted without it. |
| `.Add` | The user asked for a new tab. |

`e.apply(mut tabs, mut selected)` does all of them but `.Add` to your list. When the selected tab closes, the next one
is selected, or the one before.

## Keys and pointer

| Key | What it does |
|---|---|
| Left, Right (Up, Down in a column) | Move among the tabs and select. |
| Home, End | The first and the last tab. |
| Tab | Enters the row at the selected tab and leaves it in one step. |
| Delete (also Backspace on Apple's systems) | Closes the tab with the focus. |
| Ctrl+Shift+Page Up, Page Down | Moves it. |
| Escape | Calls off a drag. |

A mouse drags a tab to another place. A finger does not drag; it scrolls the row. A middle click closes a tab where the
platform reports that button.

A row that does not fit scrolls. With a mouse it also gets buttons to step along.

## Screen readers

The row is a tab list named by `label`, and says which way it runs. Each tab says its name and badge and whether it is
selected. A panel is a tab panel named after its tab.

## Compared with nsh

In nsh the app builds each tab from its own elements. Here you give a list of `base.Tab` values and the component draws
them.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/tabs.blood`. For panels that the user arranges, use a [dock](dock.md).
