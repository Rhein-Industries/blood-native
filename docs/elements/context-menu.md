# Context menu

`base.context_menu` gives an area a menu. It opens with the secondary button, with a finger that is held, or with the menu
key or Shift+F10 while something in the area has the focus.

```blood
pub struct State { pub last: str = "" }
pub enum Msg { Chose(str) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let items = [menus.action("open", "Open"), menus.separator(), menus.action("delete", "Delete").destroys()]
    base.context_menu(mut v, "file", items, { id => Msg.Chose(id.clone()) }, focusable: true, label: "Letter.txt") { mut v =>
        v.text("name", "Letter.txt")
    }
    v.text("last", s.last)
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Chose(id) => s.last = move id }
}
```

The items are those of a [menu](menu.md). The function takes them, then `send`, then the options, then the content of the
area. Of areas inside areas the innermost answers. One context menu is open at a time.

## Options

`base.ContextMenuOptions`:

| Option | Default | What it does |
|---|---|---|
| `enabled` | `true` | `false` gives no menu |
| `focusable` | `false` | Tab stops at the area. Use it when nothing inside takes the focus, or the keyboard cannot reach the menu |
| `title` | `""` | A line above the items |
| `icons` | `[]` | The icons that items name |
| `stays_open` | `false` | A press outside closes nothing and reaches what was pressed. For rows of a list: a secondary click on another row opens that row's menu |
| `presentation` | `.Auto` | A popup, or a sheet on phones |
| `open` | `.None` | Set it to open or close the menu yourself |
| `label` | `""` | What a screen reader calls the menu, and a focusable area |
| `style`, `panel_style` | none | The look of the area and of the menu |

With `open: .Some(true)` the menu opens below the area with its first item highlighted.

## Messages

`context_menu` sends the id of the chosen item. `context_menu_events` hands every `menus.Event` to a closure that returns
`.Some(msg)` or `.None`. Use it to mark the row that the menu is about: it hears `.Opened` and `.Closed` at level 0.

## Keys

The menu key, or Shift+F10 (not on Apple systems), opens the menu below what has the focus. Inside it the keys are those of
a [menu](menu.md). Escape gives the focus back.

## Screen readers

The menu is a menu of menu items. A `focusable` area is a group named by `label`. Nothing on the area says that it has a
menu, so say it in your text or give a button too.

## Differences from nsh

The menu is drawn by `base`. There are no native menus of iOS or Android and no preview.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
