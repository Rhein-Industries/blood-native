# Command

`base.commands` is a list of the app's commands with a search over it. `base.palette` shows the same over the dimmed page,
the way a shortcut opens a command palette.

```blood
pub struct State { pub open: bool = false, pub ran: str = "" }
pub enum Msg { Open, Close, Run(str) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let primary = if v.env().apple { native.SUPER } else { native.CTRL }
    v.on_key("k", .Open, primary)
    base.button(mut v, "open", "Commands", .Open)
    let commands = [
        choices.Command { id: "new", title: "New file", group: .Some("File"), icon: .Some(icons.PLUS), shortcut: .Some("mod+n") },
        choices.Command { id: "theme", title: "Change theme", group: .Some("View"), keywords: ["dark", "light"] }
    ]
    base.palette(mut v, "palette", commands, s.open, .Close) { id => Msg.Run(id.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Open => s.open = true
        .Close => s.open = false
        .Run(id) => { s.ran = move id; s.open = false }
    }
}
```

A choice leaves the palette open. The app closes it, or shows other commands. The palette does not bind the shortcuts that
it shows, and nothing opens it by itself: the app does, here with `v.on_key`.

## Commands

A `choices.Command` has `id`, `title`, `note` (short text after the title), `icon`, `label`, `keywords`, `group`,
`shortcut` (text such as `"mod+shift+p"`, shown as this keyboard writes it, and not on touch screens), `enabled` and `checked`.

## Options

`base.CommandOptions`:

| Option | Default | What it does |
|---|---|---|
| `placeholder` | `"Type a command or search"` | In the search field |
| `searchable` | `true` | `false` has no field: the list takes the focus and letters jump to a title |
| `filterable` | `true` | The query hides what does not match |
| `ranked` | `false` | The best matches come first instead of your order |
| `separators` | `true` | Lines between the groups |
| `loading` | `false` | A spinner turns |
| `query`, `default_query` | `.None`, `""` | The query, kept by the app or by the list |
| `start` | `""` | The id that is highlighted when it appears; else the first |
| `recent` | `[]` | Ids used last, the latest first. They lead in a group of their own until something is typed |
| `recent_title` | `"Recent"` | The heading of that group |
| `title`, `text` | `""` | A line above the search, and one below the commands |
| `empty`, `busy` | `"No results"`, `"Loading"` | The words of the list |
| `label` | `"Commands"` | What a screen reader calls it |
| `autofocus` | `false` | Takes the focus when it appears. A palette always does |
| `width` | `560` | The width of a palette, where there is room |
| `max_height` | `320` | The largest height of the list |
| `row_height` | `0` | The height of a row; `0` for the usual one |
| `style` | none | The look of the panel |

The app keeps the list of recent ids itself.

## Messages

- `commands` and `palette` send the id of the chosen command.
- `palette` sends your `close` message for a press beside it and for Escape. Escape first clears the search.
- `commands_with` and `palette_with` hear every `choices.Palette.Event`: `.Select(id)`, `.QueryChange(text)`,
  `.HighlightChange(id)` and `.Cancel`. They also take a closure that draws a row; `base.command_row` is the usual one. To
  search on your side, set `filterable: false` and answer `.QueryChange` with other commands.

## Keys

Up, Down, Page Up and Page Down move the highlight. Enter runs it. Escape clears the query, then cancels. Without a search
field Home, End, Space and letters work on the list too.

## Screen readers

A palette is a dialog named by `label`. The search field is a combobox that controls a list box. The rows are options; a
checked command is said to be checked. Group titles are headings.

## Differences from nsh

The panel has a look, `palette` puts it in a dialog, and `recent` and `ranked` are built in. nsh leaves these to the app.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
