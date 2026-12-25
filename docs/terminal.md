# Apps in a terminal

The package `console` draws an app in the character cells of a terminal. Your `draw` and `on` stay as they are.
[Running in a terminal](project-structure.md#running-in-a-terminal) shows the `main` for it. This page says how such an app
is used, and what your code can ask.

## Keys

Your app comes first: its shortcuts, its actions and the keys that a component takes. What nobody has a use for does this:

| Key | What it does |
|---|---|
| Tab, Ctrl+N; Shift+Tab, Ctrl+P | The next control or link; the one before |
| Up, Down | The nearest control there, and scrolling where there is none in sight |
| Left, Ctrl+B; Right, Ctrl+F | The control beside it |
| Enter, Space | Presses a button, opens a link |
| Escape, Ctrl+G | Closes what is open on top, ends a selection, leaves a field, or goes back (`v.on_back`) |
| Page Up, Alt+V; Page Down, Ctrl+V | Scrolls by a page |
| Home, Alt+<; End, Alt+> | The first and the last control of what scrolls |
| Ctrl+S, Ctrl+R | Searches the text on the screen, forward and back |
| Ctrl+C | Copies the selection. Without one it asks the app to end |
| F10 | Opens the [menu bar](elements/menu-bar.md), if the app has one |
| Ctrl+H, then E | Shows the log: what was written to standard error |

A field takes the keys of a shell's line, such as Ctrl+A, Ctrl+E, Ctrl+K, Ctrl+W, Ctrl+Y and Alt+B, beside those of a text
field. Select all is Ctrl+Shift+A or Alt+A there.

A shortcut of your app with Ctrl wins over the shell's keys: `mod+k` in your table takes Ctrl+K from every field. Ctrl with A, C,
V, X, Y or Z and all keys with Alt stay with the field, unless the shortcut has `when: .Always`.

Enter sends a field of several lines that has `on_return: .Send`, and Alt+Enter breaks the line. So does Shift+Enter, where the
terminal tells it from Enter.

On a Mac a terminal keeps Command for itself. There a shortcut with Command works with Ctrl, and `v.key_label` says Ctrl.

Terminals that speak kitty's keyboard protocol also tell when a key repeats and when it comes up. In others `v.key_up_at` stays
silent.

## Mouse and selection

A press, a drag, the wheel, hovering and the right button work as in a window. Text with `style.new().selectable()` or inside
`base.selectable` can be selected, by words or lines with two or three clicks. Pulled past the edge of what scrolls, a selection
goes on and the text follows.

Texts and boxes with an address are links of the terminal itself, so its own way to open them, often a click with Ctrl or
Command held, works as well.

## Clipboard

What the app copies goes to the terminal with OSC 52, also over SSH. Some terminals ignore that or ask the user first. The app itself still
pastes what it copied last.

For Ctrl+V the app asks the system it runs on: `pbpaste` on a Mac, `wl-paste`, `xclip` or `xsel` on Linux, and the clipboard itself on
Windows. Without any of these programs, the terminal's own key for pasting works. Over SSH the clipboard asked is that of the
other computer.

A file dropped on the terminal arrives as its path. If the file exists, the node under the pointer gets it as `Input.Drop`.

## Ending

| What happens | What the app hears |
|---|---|
| Ctrl+C, Ctrl+Q through a menu, `cx.quit` | `v.on_close` with `.Quit`, and `cx.stay` keeps it open |
| `SIGTERM`, `SIGINT` | `v.on_close` with `.Terminate`. A second signal before the answer ends it |
| The terminal's window is closed | `v.on_quit`. The app gets the time that it asks for, but cannot stay |

`console.run` returns the code that `cx.quit` was given. The terminal is as it was before in every case, also after a trap,
whose text is printed then.

## What users can set

| Variable | What it does |
|---|---|
| `CONSOLE_COLORS` | `truecolor`, `256`, `16` or `none`, where the terminal is misjudged |
| `NO_COLOR` | No colors |
| `CONSOLE_MOUSE=off` | Leaves the mouse to the terminal. The wheel then sends arrow keys |
| `LANGUAGE`, `LC_ALL`, `LC_MESSAGES`, `LANG` | The user's languages, for [translations](languages.md) |
| `LC_TIME` | Another country's dates and numbers |
| `TZ` | The time zone, if not the system's |

`console.switches(std.os.args())` reads the same and more from the command line, and `console.HELP` is the text about it.

## Announcements

`cx.announce("Saved")`, which a screen reader would say in a window, shows on the last row for two to eight seconds, by its length. Up to three
more wait for their turn. An `assertive` one shows at once.

## Limits

- Used on Linux only. On a Mac no app was run. On Windows, whole apps were started under Wine only.
- The terminal shows the caret and the selection of a field its own way. Colors that you give them have no effect.
- Pinching and the side buttons of a mouse do not reach the app.
- On Windows the app does not learn the name of the time zone.
