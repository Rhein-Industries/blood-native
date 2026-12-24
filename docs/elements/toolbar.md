# Toolbar

A row or a column of tools that is one stop of Tab. `base.toolbar` holds whatever you declare inside. `base.tools` draws
a list and moves what has no room into a menu.

```blood
pub struct State {
    pub bold: bool = false
    pub last: str = ""
}
pub enum Msg { Tool(str) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.tools(mut v, "text", [
        base.tool("undo", "Undo", .Some(icons.UNDO)),
        base.tool_separator(),
        base.tool_toggle("bold", "Bold", s.bold, .Some(icons.BOLD)),
        base.tool_menu("insert", "Insert", [menus.action("image", "Image"), menus.action("link", "Link")]),
        base.tool_space(),
        base.tool("share", "Share", .Some(icons.SHARE)).with_title()
    ], label: "Text") { id => Msg.Tool(id.clone()) }

    base.toolbar(mut v, "page", label: "Page") { mut v =>
        base.button(mut v, "back", "Back", .Tool("back"), variant: .Ghost, size: .Small)
        base.toolbar_separator(mut v, "line")
        base.toolbar_group(mut v, "zoom", label: "Zoom") { mut v =>
            base.button(mut v, "in", "Larger", .Tool("in"), variant: .Ghost, size: .Small)
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Tool(id) => {
            if id == "bold" { s.bold = !s.bold }
            s.last = move id
        }
    }
}
```

`send` of `tools` gets the id of the tool that was pressed, or of the menu item that was chosen. The app holds which
toggles are on.

## Tools

| Function | What it is |
|---|---|
| `base.tool(id, title, icon)` | A button. |
| `base.tool_toggle(id, title, on, icon)` | A button that stays pressed while `on`. |
| `base.tool_menu(id, title, items, icon)` | Opens a menu of `menus.Item`s. |
| `base.tool_group(title, tools)` | Tools that stay together. |
| `base.tool_separator()` | A line. |
| `base.tool_space()` | Takes the free room, so what follows is at the end. |

The icon is optional. A tool without one shows its title; `.with_title()` shows both. `.with_enabled(false)` greys a
tool out.

## Options

| Option of `tools` | Default | What it does |
|---|---|---|
| `axis` | `.Horizontal` | |
| `size` | `.Small` | |
| `enabled` | `true` | |
| `label` | `""` | What a screen reader calls the bar. |
| `more_label` | `"More"` | What it calls the button of the menu with the rest. |
| `style` | none | |

`toolbar` takes `axis`, `enabled`, `label` and `style`. `toolbar_group` takes the same; give it the toolbar's `axis`.
`toolbar_separator` takes the axis and a style.

`tools` is as wide as its parent, or as high if vertical. `toolbar` does not move anything into a menu.

## Keys

| Key | What it does |
|---|---|
| Tab | Enters the bar at the item that had the focus last, and leaves it in one step. |
| Left, Right (Up, Down in a column) | Go from item to item, round the ends. |
| Home, End | The first and the last item. |
| Enter, Space | Press it. |

The other two arrows belong to the items, so Down opens a menu. A text field, a slider or a select inside needs the
arrows itself and stays a Tab stop of its own.

## Screen readers

The bar is a toolbar named by `label` and says which way it runs. A group is a group named by its title or `label`. A
toggle says whether it is pressed. Separators are hidden.

## Compared with nsh

The keys follow nsh. `base.tools`, which makes a bar from a list with a menu for what does not fit, is an addition.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/toolbar.blood`.
