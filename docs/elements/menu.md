# Menu

`base.menu_button` is a button that opens a menu. `base.menu` opens one from anything you draw. See also the
[context menu](context-menu.md) and the [menu bar](menu-bar.md).

```blood
pub struct State { pub grid: bool = true, pub last: str = "" }
pub enum Msg { Chose(str), Menu(menus.Event) }

priv fn items(s: State) -> Vec<menus.Item> {
    [
        menus.action("copy", "Copy").with_shortcut(keymap.primary('c')),
        menus.check("grid", "Show grid", s.grid),
        menus.submenu("Share", [menus.action("mail", "By mail"), menus.action("link", "Copy link")]),
        menus.separator(),
        menus.action("delete", "Delete").destroys()
    ]
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.menu_button(mut v, "file", "File", items(s)) { id => Msg.Chose(id.clone()) }
    base.menu(mut v, "more", items(s), { e => Msg.Menu(e.clone()) }, label: "More") { mut v =>
        base.icon(mut v, "icon", icons.ELLIPSIS)
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    let id = match move msg {
        .Chose(id) => move id,
        .Menu(e) => base.chosen_item(e) ?? ""
    }
    if id == "grid" { s.grid = !s.grid }
    if !id.is_empty() { s.last = move id }
}
```

## Items

Items are data: `menus.Item`. Make the list again at each draw.

| Function | Item |
|---|---|
| `menus.action(id, title)` | Does something |
| `menus.check(id, title, on)` | Has a check mark |
| `menus.radio(id, title, on)` | One of a group, with a dot |
| `menus.submenu(title, items)` | Opens a menu of its own |
| `menus.section(title, items)` | A group between separators, with its title above |
| `menus.separator()`, `menus.heading(title)` | A line, and a text that cannot be chosen |
| `menus.standard(role)` | A standard command such as `.Copy` or `.Quit` |

`with_text` adds a second line, `with_icon(name)` an icon, `with_shortcut` or `with_keys` a shortcut that is shown,
`with_label` and `with_hint` words for screen readers, `with_enabled(false)` greys out, `destroys()` colors the item red,
and `stays_open()` keeps the menu open after it. The app owns the check marks: change `on` when the item is chosen.

An icon name is matched with the icons you pass in `icons`, as in `with_icon(icons.COPY.name)`. Any other name is taken
for the address of an image.

With `base.menu` the node around your closure is the trigger, and it is already a button: draw inside it what you like.

## Options

`base.MenuButtonOptions`: `variant` (`.Outline`), `size` (`.Medium`), `enabled`, `icon`, `arrow` (`true`), `side`
(`.Bottom`), `align` (`.Start`), `title` (a line above the items), `icons`, `stays_open`, `presentation` (`.Auto`),
`label`, `style` and `panel_style`.

`base.MenuOptions` has `enabled`, `side`, `align`, `gap` (4), `match_width`, `title`, `icons`, `stays_open`,
`presentation`, `open`, `label`, `style` and `panel_style`.

- `stays_open`: a press outside closes nothing and reaches what was pressed.
- `presentation`: `.Auto` is a sheet on phones and in narrow windows of tablets, else a popup. `.Popover` or `.Sheet`
  forces one.
- `open` (only `menu`): leave it unset, and the menu opens and closes by itself. Set it, and your app decides: follow
  `.Opened` and `.Closed` of level 0.

## Messages

`menu_button` sends the id of the chosen item. `menu` sends every `menus.Event`: `.Opened` and `.Closed` with the level,
the submenu's id and a reason, `.Cancelled`, `.Chosen { id, role, path }` and `.Focus`. `base.chosen_item(e)` returns the
id, or the name of the role (such as `copy`) for an item that has only a role. For Quit, Close, Minimize and Zoom without
an id it returns `.None`, because `base` does them.

## Keys

| Key | What it does |
|---|---|
| Enter, Space, Down on the button | Opens at the first item |
| Up on the button | Opens at the last item |
| Up, Down, Home, End, Page Up, Page Down | Move, past what is disabled |
| Letters | Find an item by its title |
| Right, Left | Enter and leave a submenu; swapped right to left |
| Enter, Space | Choose, or open a submenu |
| Escape | Leaves a submenu, then closes |
| Tab | In a popup, closes and goes on. In a sheet, goes from item to item |

With a pointer, resting 120 ms on a submenu's row opens it, and 300 ms on another row closes it, so that you can move
across to it.

## Screen readers

The trigger is a button that opens a menu and says whether it is open. Items are menu items, checkable or radio items.
They have their name, their hint and second line, the shortcut as their value, and their place in the menu.

## Differences from nsh

Menus are drawn by `base` and take only data. There are no native menus of iOS or Android and no preview, and you cannot
draw an item yourself.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
