# Terminal

`base.terminal` shows what a program writes and hands the app what the user types. It runs no program itself.

```blood
pub struct App { pub term: base.TerminalState = base.TerminalState.new() }
pub enum Msg { Term(base.TerminalStep) }

pub fn draw(s: App, mut v: native.View<Msg>) {
    base.terminal(mut v, "terminal", s.term, label: "Log", read_only: true, style: style.new().h(200.0)) { move m => Msg.Term(move m) }
}

pub fn on(mut s: App, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Term(step) => for e in move s.term.update(move step, mut cx) {
            if e is .Resize { .. } && s.term.text().trim().is_empty() {
                let _ = s.term.write_str("\x1b[32mReady\x1b[0m\r\n", mut cx)
            }
        }
    }
}
```

The app keeps a `base.TerminalState`. Hand every message to `update`, also while the terminal is of no use for now. `write`
takes the bytes of a program, and `write_str` a text of your own, with lines that end in `\r\n`.

## Events

`update`, `write`, `write_str` and `paste` return events. Act on those of `write` too: a program asks the terminal
questions, and the answers are `Data`.

| Event | What the app does |
|---|---|
| `Data(bytes)` | Sends them to the program. |
| `Resize { cols, rows }` | Tells the program. The first one is the time to start it. |
| `Title(text)`, `Directory(address)` | Shows them, or not. |
| `Bell` | |
| `Open(link)` | With `own_links`. |
| `Risky { text, lines, controls }` | With `guards_paste`: asks the user, then calls `paste`. |
| `Focus(on)` | |

## A shell

The package `shell` runs programs on pseudo-terminals on Linux and macOS. It needs C code and the environment, so the app's
manifest has to allow that. This fragment is not compiled with this page; `examples/gallery/terminal.blood` is the complete
version.

```text
.Data(bytes) => shell.Programs.write(program, bytes)
.Resize { cols, rows } => if running { shell.Programs.resize(program, cols, rows) }
                          else { program = shell.Programs.start(shell.login(), cols, rows)? }
```

## Options

| Option | Default | What it does |
|---|---|---|
| `label` | `"Terminal"` | |
| `read_only` | `false` | No input. Scroll, search, select and copy still work. |
| `enabled` | `true` | |
| `scrollback` | `1000` | Lines kept after they scroll off. |
| `font`, `font_size`, `line_height` | `"monospace"`, `13.0`, `18.0` | All characters of the font need one width. |
| `ansi` | `.None` | The 16 colors. |
| `cursor`, `cursor_color`, `cursor_blink` | `.Program`, the text's, `true` | No blinking when the user wants less motion. |
| `flashes` | `false` | Flashes on the bell. |
| `own_links` | `false` | Links come as `Open` instead of being opened. |
| `guards_paste` | `false` | Asks before a paste that could run commands. |
| `send_composing` | `false` | Sends what an input method composes while it changes, for phone keyboards. |
| `word_characters` | `"@-./_~?&=%+#"` | Punctuation that a double click takes as part of a word. |
| `style` | | Size, padding, border and the default colors. Without a height it takes the room there is. |

The state has `focus`, `paste`, `paste_clipboard`, `copy_selection`, `select_all`, `text`, `title`, `size`, `reset`,
`clear_scrollback`, `scroll_to_end`, `scroll_to_top`, `scroll_by`, `scroll_to_prompt`, `find`, `find_next` and
`open_search`.

## Keys

The terminal takes what the program can receive, Tab among it, so Tab does not leave a terminal that takes input. It keeps
these for itself:

| Linux and Windows | Mac | Does |
|---|---|---|
| Ctrl+Shift+C, Ctrl+Shift+V | Command+C, Command+V | Copy, paste |
| Ctrl+Insert, Shift+Insert | | Copy, paste |
| Ctrl+Shift+F | Command+F | Search |
| Ctrl+Shift+A | Command+A | Select all |
| Shift+Page Up, Page Down, Home, End | Command+Page Up, Page Down, Home, End | Scroll |
| Ctrl+Shift+Up, Down | | Scroll a line |
| | Command+Up, Down | Previous and next prompt, if the shell marks them |

A full-screen program gets the scrolling keys. In a read-only terminal the arrows, Page Up, Page Down, Home and End scroll.

Ctrl or Command with a press opens a link. Where a program made a link with other words than its address, the address shows
while the pointer is on it. A program cannot write to or read from the clipboard by itself.

## Screen readers

The terminal is a text field, or a document when `read_only`, with the `label`. Its value is the text in view. New output is
not announced by itself.

The buttons and words of the search panel are in English and have no option.

## Differences from nsh

The app keeps a `base.TerminalState` and writes to it, in place of a reference to the view. The terminal emulator cannot
be swapped for another one. Search, the paste guard and `own_links` are not among what nsh's page describes.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
The package `shell` runs programs on Linux and macOS. It has not been run on a Mac.
