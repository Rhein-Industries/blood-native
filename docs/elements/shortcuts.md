# Shortcuts

An app lists its keys in a table and says which part of the window does which action. The package `base` then has ready
views of that table: a list, a sheet, a settings page and hints.

```blood
pub struct App { pub saved: u32 = 0, pub help: bool = false, pub user: str = "" }
pub enum Msg { Save, Help(bool), User(str) }

const TABLE: str = """
[
  { "bindings": { "mod+s": "app::Save", "mod+/": "app::Shortcuts" } }
]
"""

fn actions() -> Vec<keymap.ListedAction> {
    [
        keymap.ListedAction { action: "app::Save", title: "Save", group: "File" },
        keymap.ListedAction { action: "app::Shortcuts", title: "Show the shortcuts", group: "Help" },
    ]
}

pub fn draw(s: App, mut v: native.View<Msg>) {
    v.use_keys(TABLE, user: s.user.clone())
    v.on_action("app::Save", .Save)
    v.on_action("app::Shortcuts", .Help(true))
    base.button(mut v, "help", "Shortcuts", .Help(true), variant: .Outline)
    base.shortcut_sheet(mut v, "sheet", actions(), s.help, .Help(false))
    base.chord_hint(mut v, "chord")
}

pub fn on(mut s: App, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Save => s.saved += 1
        .Help(open) => s.help = open
        .User(json) => s.user = move json
    }
}
```

## The table

- `v.use_keys(table, user: ...)` gives the window its shortcuts. Call it at the start of `draw`, every time.
- `mod` is Command on Apple's keyboards and Ctrl elsewhere.
- A block with a `context` applies while the focus is inside a container that called `v.key_context` with that name.
- `null` as the action takes keys away.
- `user` is what the user changed. It goes over the app's table.
- A mistake in the app's table is shown in red at the foot of the window, and that table is left out.

`v.on_action(name, msg)` sends `msg` when the action runs while the focus is in the container being filled. At the top of
`draw` it is for the whole window. For a shortcut without a name, `v.on_shortcut("mod+s", msg)` is enough, but it does not
show in the views below.

## The views

Each view takes `keymap.ListedAction` items: `action` as the table names it, a `title`, a `group` for the heading it stands
under, and the `context` its keys are for. Put the items of one group one after the other.

<!-- blood: in fn settings(s: App, mut v: native.View<Msg>) -->
```blood
base.shortcut_list(mut v, "list", actions())
base.shortcut_settings(mut v, "settings", actions(), max_strokes: 2) { json => Msg.User(json.clone()) }
base.action_keys(mut v, "hint", "app::Save")
```

| Function | What it shows |
|---|---|
| `base.shortcut_list` | Every action with its keys, with a search by name, group and keys. |
| `base.shortcut_sheet` | The list in a dialog. It takes `open` and a `close` message. |
| `base.shortcut_settings` | The list with a [shortcut input](shortcut-input.md) for each action. |
| `base.chord_hint` | A line at the foot of the window while a shortcut of several keys waits for the next one. Declare it once, at the end of `draw`. |
| `base.action_keys` | The keys of one action drawn as keys. Nothing without keys, and nothing on touch screens. |
| `base.menu_shortcut` | The keys of an action as `Option<keymap.Shortcut>`, for the `shortcut` of a menu row. `.None` for a chord of several strokes. |

`base.kbd` on [Label and keys](label.md) draws keys that you name yourself.

### The list and the sheet

| Option of `shortcut_list` | Default |
|---|---|
| `searchable` | `true` |
| `search_placeholder` | `"Search by name or keys"` |
| `empty` | `"No shortcuts found"` |
| `max_height` | `420.0`, then it scrolls |
| `label` | `"Keyboard shortcuts"` |
| `style` | |

`shortcut_sheet` has `title` (`"Keyboard shortcuts"`), `text`, `search_placeholder`, `empty`, `close_label` (`"Close"`),
`width` (`560.0`) and `style`. It sends `close` for Escape, a press outside and the cross. It does not open by itself: give
it an action, as above.

### The settings page

`send` gets the user's whole table as JSON after each change. Save it, and pass it to `use_keys` as `user`.

- Keys that already run something else in the same context are asked about first.
- Keys that the system keeps are turned down with the reason: for example Ctrl+Q and Alt+F4 on Linux and Windows, and
  Command+Q on a Mac.
- An action that the user changed gets a button that gives it back its first keys. "Reset all" asks first.
- A saved table that cannot be read is reported on the page.

Its options are `enabled` (off: look, do not change), `searchable`, `search_placeholder`, `empty`, `max_height`,
`max_strokes` (`1`), `style`, and every text it shows, such as `replace`, `cancel`, `reset_all`, `taken` and `refused`, for
other languages.

## Keys in the list

While the search field has the focus, Up, Down, Page Up and Page Down scroll the list. In the sheet the page keys scroll it
from anywhere in the dialog. Lists longer than 80 rows draw only the rows near the view.

## Screen readers

The list and the settings page are a group with a list in it. Each row is read with the action's title, its keys and its
place in the list. A question or a refusal on the settings page is announced as an alert.

## Differences from nsh

nsh has the table of shortcuts, but `nsh/base` has no list, sheet, settings page or hints for it.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
`mod` and the way keys are written follow the user's keyboard. The system decides which keys reach the app.
