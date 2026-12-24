# Sidebar

The places of an app, in groups. It usually stands in the sidebar column of a [split view](split-view.md).

```blood
pub struct State { pub place: str = "inbox" }
pub enum Msg { Go(str) }

fn places() -> Vec<base.SidebarGroup> {
    [base.SidebarGroup { title: "Mail", items: [
        base.SidebarItem { id: "inbox", title: "Inbox", icon: .Some(icons.INBOX), badge: "3" },
        base.SidebarItem { id: "folders", title: "Folders", icon: .Some(icons.FOLDER), items: [
            base.SidebarItem { id: "work", title: "Work" }
        ] }
    ] }]
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    let _ = v.open("column", style.new().w(240.0).h_full())
    base.sidebar(mut v, "places", places(), s.place) { id => Msg.Go(id.clone()) }
    v.close()
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Go(id) => s.place = move id }
}
```

`send` gets the id of the item that the user chose. The app marks it by passing it back as `chosen`. An item inside a
closed item marks the closed one.

The sidebar takes the room left in its column, and scrolls. Declare a name of the app or an account button around it.

The component keeps which items and groups the user opened or closed. The `open` field only says how they start.

## Groups and items

`base.SidebarGroup`:

| Field | Default | What it is |
|---|---|---|
| `title` | `""` | The heading. A collapsible group needs one. |
| `items` | | |
| `collapsible` | `false` | A press on the heading hides and shows the items. |
| `open` | `true` | Whether a collapsible group starts open. |

Groups are told apart by their titles.

`base.SidebarItem`:

| Field | Default | What it is |
|---|---|---|
| `id` | | No other item of the sidebar may have it. |
| `title` | | |
| `icon` | `.None` | |
| `badge` | `""` | A short text at the end. |
| `enabled` | `true` | A disabled item disables the items below it too. |
| `label` | `""` | What a screen reader says instead of the title. |
| `items` | `[]` | Items below this one. A press then opens and closes it. |
| `open` | `false` | Whether they start open. |
| `page` | `false` | It has items and is also a place: a press chooses it, and only its arrow opens it. |

## Options

| Option | Default | What it does |
|---|---|---|
| `rail` | `false` | Icons only, for a narrow strip. A title shows beside the icon under the pointer or keyboard focus. An item with items opens them in a panel beside it. An item without an icon shows its first letter. |
| `label` | `"Sidebar"` | What a screen reader calls it. |
| `style` | none | |

## Keys

The sidebar is one stop of Tab.

| Key | What it does |
|---|---|
| Up, Down | The line above or below. |
| Home, End | The first and the last line. |
| Right | Opens an item, or goes to the first one in it. |
| Left | Closes it, or goes to the item that it is in. |
| Enter, Space | Presses it. |

In a right-to-left language Left and Right change places.

## Screen readers

The whole is a navigation area named by `label`, and the lines are a tree. Each item says its title and badge, its
level, whether it is selected and the current page, and whether it is expanded.

## Compared with nsh

nsh has no sidebar component. Its apps build one in a split view. The look here follows shadcn/ui.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/sidebar.blood`.
