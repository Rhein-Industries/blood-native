# Menu bar

`base.menu_bar` draws the app's menus as a bar in the window, for systems without a menu bar of their own. It shows on
Linux, on Windows and in terminals.

```blood
pub struct State { pub last: str = "" }
pub enum Msg { Chose(str) }

priv fn bar() -> Vec<menus.Item> {
    [
        menus.submenu("File", [menus.action("new", "New").with_shortcut(keymap.primary('n')), menus.standard(.Quit)]),
        menus.submenu("View", [menus.action("zoom", "Zoom in")])
    ]
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.menu_bar(mut v, "menus", bar()) { id => Msg.Chose(id.clone()) }
    v.text("last", s.last)
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Chose(id) => s.last = move id }
}
```

Each entry of the list is a `menus.submenu`. An action among them is a title that acts at once. The items are those of a
[menu](menu.md).

## Options

`base.MenuBarOptions`:

| Option | Default | What it does |
|---|---|---|
| `enabled` | `true` | |
| `icons` | `[]` | The icons that items name |
| `auto_hide` | `false` | Hidden until Alt alone is pressed, or a key opens a menu |
| `shortcuts` | `true` | The shortcuts of the items choose them while the window has the keyboard |
| `standard` | `false` | Adds an Edit menu unless there is one, and Quit to the first menu |
| `app` | `""` | The app's name, for labels that say it |
| `everywhere` | `false` | Draws the bar on macOS, phones and the web too |
| `label` | `"Menu bar"` | What a screen reader calls it |
| `style`, `panel_style` | none | The look of the bar and of the menus |

Without `everywhere` nothing is drawn on macOS, phones and the web, and no shortcut of the bar works there. This component
does not install a menu in the macOS menu bar.

On macOS, which the bar only reaches with `everywhere`, `standard` adds an app menu and a Window menu instead of putting
Quit into your first menu.

With `standard`, `base` carries out Quit, Close, Minimize and Zoom. The others reach your app by the name of their role: `undo`,
`redo`, `cut`, `copy`, `paste`, `selectAll`. Answer each with the command of that name, such as `cx.edit(.Copy)`. It goes to the
field that had the focus before the menu opened, or takes the text that is selected.

In a terminal, Minimize, Zoom and Full Screen are left out, as an app cannot do that to its window there.

## Messages

`menu_bar` sends the id of the chosen item. `menu_bar_events` hands every `menus.Event` to a closure that returns
`.Some(msg)` or `.None`. An item chosen by its shortcut has an empty `path`.

## Keys

| Key | What it does |
|---|---|
| F10 | Opens the first menu |
| Alt with a letter | Opens the menu whose title starts with it |
| Left, Right | The menu before or after |
| Escape | Closes the menu and stays on its title; again returns the focus to where it was |
| Tab | With the keys on a title: leaves the bar |

In a terminal, Ctrl+N, Ctrl+P, Ctrl+F and Ctrl+B are the arrows in an open menu, and Ctrl+G is Escape.

Inside a menu the keys are those of a [menu](menu.md). While a menu is open, the pointer on another title opens that one.

## Screen readers

A menu bar with its `label`. Each title is a menu item that says whether its menu is open.

## Differences from nsh

`base` can draw the bar on every system with `everywhere`; nsh draws none on macOS, phones and the web.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
