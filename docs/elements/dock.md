# Dock

Panels in tabs that the user arranges. Groups of tabs split the room, tabs are dragged from one group to another, and
docks stand along the left, right and bottom.

The app keeps the layout in its state as a `docks.Area`. Panels are named by keys.

```blood
pub struct State { pub area: docks.Area }
pub enum Msg { Work(docks.Edit) }

pub fn start() -> State {
    let area = docks.Area.new(docks.row([docks.tabs(["main", "notes"]), docks.tabs(["preview"]).sized(240.0)]))
    area.set_dock(docks.Dock { side: .Left, root: docks.tabs(["files"]), size: 180.0 })
    State { area: move area }
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    let panels: Vec<base.DockPanel> = [
        base.DockPanel { id: "files", title: "Files", closable: false },
        base.DockPanel { id: "main", title: "main.blood" },
        base.DockPanel { id: "notes", title: "Notes" },
        base.DockPanel { id: "preview", title: "Preview" }
    ]
    base.dock(mut v, "work", s.area, panels, { x => Msg.Work(x.clone()) }, label: "Workspace") { mut v, move part =>
        match part {
            .Panel(id) => v.text("text", id)
            _ => ()
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Work(edit) => { let _ = s.area.apply(edit) } }
}
```

`send` gets what the user did as a `docks.Edit`. `area.apply` does it. To refuse an edit, do not apply it.

The dock fills its parent. `panels` says what the tabs show; a key that is missing there shows as it is.

## What the app draws

| `base.DockPart` | Where |
|---|---|
| `.Panel(key)` | The content of a panel. |
| `.Prefix(key)`, `.Toolbar(key)` | The start and end of a tab bar whose group shows this panel. |
| `.Header { side, compact }` | The strip above a side dock, if `header` is above 0. |
| `.Empty` | The center when it has no panel left. |
| `.Tab { panel, active }` | The inside of a tab, with `own_tabs`. |

## A panel

| `base.DockPanel` | Default | What it is |
|---|---|---|
| `id` | | The key in the area. |
| `title` | `""` | Without a title and an icon the tab shows the key. |
| `icon` | `.None` | |
| `closable` | `true` | It has a cross, as long as something else is left where it is. |
| `visible` | `true` | A hidden panel keeps its place. |
| `label` | `""` | What a screen reader says. A tab with an icon alone needs one. |

## Options

| Option | Default | What it does |
|---|---|---|
| `locked` | `false` | Nothing moves and nothing closes. |
| `resizable` | `true` | With `false` the handles are only lines. |
| `form` | `.Auto` | `.Auto`, `.Full` or `.Compact`. |
| `size` | `.Medium` | The height of the tab bars. |
| `header` | `0.0` | Height of the strip above each side dock. |
| `own_tabs` | `false` | You draw what is in the tabs. |
| `keep` | `true` | Panels that are not shown stay declared, so they keep their state. |
| `enabled` | `true` | |
| `label` | `""` | What a screen reader calls the dock. |
| `handle_label`, `close_label`, `close_hint`, `dismiss_label` | `"Resize"`, `"Close"`, `"Press Delete to close"`, `"Put away"` | Words for screen readers. |
| `style` | none | |

## Narrow docks

A dock under 600 points wide is compact: one group at a time, one bar with all tabs of the center, and a side dock
slides in above it. `base.dock_compact(mut v, id)` says whether the dock is compact, so a button that opens a dock can
call `area.toggle_dock(side, compact)`.

## Changing and saving the layout

`docks.Area` has `add(key, place)`, `remove(key)`, `move_to(key, target)`, `select(key)`, `set_dock_open(side, open)`
and `zoom(group)`. `to_json()` writes the layout, and `docks.Area.from_json(text)` reads it back; it fails with a
`docks.BadArea` that says where.

A tab dropped outside of the window sends `.DropOutside`. It changes nothing: there is only one window so far.

## Keys and pointer

A tab is dragged onto another group, to the edge of a group to split it, or along a bar. Escape calls a drag off. A
finger holds a tab for a moment first, and can drag it only where the bar's tabs all fit.

| Key on a tab | What it does |
|---|---|
| Left, Right, Home, End | Go from tab to tab and show it. |
| Delete | Closes the tab. |
| Ctrl+Shift+Page Up, Page Down | Moves it along the bar. |
| Ctrl+Shift+arrow | Moves it into the group on that side, or into a new one. |

A handle moves 10 points with an arrow key and all the way with Home and End. Enter or a double press between two
groups gives both the same room. On the edge of a side dock, Enter closes the dock and a double press gives back its
usual size.

A middle click closes a tab where the platform reports that button. GTK does not.

## Screen readers

Bars are tab lists, tabs say whether they are selected and which panel they control, and handles are separators with a
value.

## Compared with nsh

nsh can tear a tab off into a new window, which there is not here. The app holds the layout and applies each edit.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/dock.blood`. For fixed panels, use [resizable](resizable.md) or
[tabs](tabs.md).
