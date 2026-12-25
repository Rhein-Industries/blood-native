# Editor

`base.editor` is a code editor: line numbers, folding, syntax colors, several carets, search and replace, completions and
marked problems. The app keeps a `base.EditorState` and hands it what the editor sends.

```blood
pub struct App { pub code: base.EditorState = base.EditorState.new("SELECT 1;\n", language: "sql") }
pub enum Msg { Code(base.EditorStep) }

pub fn draw(s: App, mut v: native.View<Msg>) {
    base.editor(mut v, "code", s.code, label: "Query", style: style.new().h(240.0)) { move m => Msg.Code(move m) }
}

pub fn on(mut s: App, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Code(step) => for e in move s.code.update(move step, mut cx) {
            if e is .Changed { let _text = s.code.text() }
        }
    }
}
```

The text lives in the state, not in a value that goes in and out. Hand every `EditorStep` to `update`. It returns what
happened as `base.EditorEvent`. One state is for one editor on screen.

Give the editor a height, or a parent in which it can grow. With `min_rows` or `max_rows` it is as high as its text.

## How it edits

These are arguments of `base.EditorState.new`, after the text. `configure` changes them later.

| Setting | Default | What it does |
|---|---|---|
| `language` | `""` | A name, an extension or a file name: `rust`, `py`, `main.go`. Anything else is plain text. |
| `languages` | `[]` | Languages of the app's own. |
| `own_colors` | `false` | The app gives the colors with `color_line`. |
| `wrap` | `false` | Long lines go on in the next row. |
| `read_only` | `false` | Select, search and copy only. |
| `tab_size`, `hard_tabs` | `0`, `.None` | `0` and `.None` follow the language. |
| `auto_close`, `auto_indent` | `true` | Close brackets and quotes; keep the indentation. |
| `completes`, `triggers` | `false`, `[]` | Ask the app for completions, also after the triggers. |
| `pastes` | `.Insert` | `.Tell` also reports a paste, `.Hold` leaves it to the app. |
| `proposes`, `pause` | `false`, a delay | Ask the app how the text could go on, after a pause in milliseconds. |
| `defines` | `false` | Ask where a name is defined, with Ctrl or Command held over it. |
| `past_end` | `.Screen` | How far the text scrolls past its last line. |
| `around` | `.None` | Rows that stay in view around the caret. |

The known languages are listed in `packages/editing/languages.blood`.

## How it looks

| Option of `base.editor` | Default |
|---|---|
| `enabled` | `true` |
| `label` | `"Code"` |
| `placeholder` | `""` |
| `line_numbers`, `folding`, `highlight`, `active_line`, `indent_guides` | `true` |
| `whitespace` | `false` |
| `rulers` | `[]`, column numbers |
| `font_size`, `line_height` | `13.0`, `20.0` |
| `min_rows`, `max_rows` | `0`: take the room given |
| `framed` | `true` |
| `autofocus` | `false` |
| `bar_inset` | none |
| `mark_width` | `3.0`, how wide the marks of `decorate` beside the numbers are |
| `style`, `parts`, `syntax` | your look, the look of single parts, syntax colors |
| `words` | `base.EditorWords`, what it says, for other languages |

## Working with it

The state has functions to read the text (`text`, `position`, `selection`, `line_count`), to change it (`insert`,
`replace`, `set_text`, `open`, `select`, `go_to`, `run`), to search (`find`, `replace_all`, `open_search`) and to fold.
`go_to` and `reveal` put a line in the middle, unless it shows already.

Problems are marked with `diagnose`. `decorate` adds marks of the app's own, and `show_blocks` makes room between lines,
which `base.editor_with` lets you draw in.

<!-- blood: in fn mark(mut s: base.EditorState) -->
```blood
s.diagnose([codeedit.Mark { range: editing.Span { start: 0, end: 6 }, item: codeedit.Diagnostic { message: "no such column", severity: .Warning } }])
```

Ranges are in bytes. `span_of` makes one from the line and UTF-16 columns of a language server.

Some events ask the app for an answer, now or later:

| Event | The answer |
|---|---|
| `Complete { id, .. }` | `offer(items, id)` with `base.EditorItem` |
| `Propose { id, offset }` | `propose(text, id)` |
| `Hover(range)` | `explain(range, base.EditorCard { .. })` |
| `Link(range)` | `link(range)`, when the name leads somewhere |

`HoverEnd` says that the pointer has left what the last `Hover` was about, for an app that shows something of its own.

The app also hears `Changed`, `Moved`, `Scrolled`, `Folded`, `Focus`, `LineNumber`, `Accepted`, `Pasted`, `Define`, `Act`,
`Related`, `Pressed` and `Menu`. The editor draws no context menu: on `Menu` the app shows its own.
`base.editor_boxes` says where a range is in the window.

## Keys

Mod is Command on Apple's keyboards and Ctrl elsewhere.

| Keys | Does |
|---|---|
| Mod+C, Mod+X, Mod+V | Copy, cut, paste. Without a selection, the whole line. |
| Mod+Z, Mod+Shift+Z | Undo, redo |
| Mod+F | Search. Ctrl+H, or Command+Option+F on a Mac: replace. |
| F3, Shift+F3 | Next and previous match |
| Mod+D, Mod+Shift+L | Select the next or all places like the selection |
| Mod+L, Mod+A | Select the line, all |
| Alt+Up, Alt+Down | Move lines |
| Shift+Alt+Up, Shift+Alt+Down | Duplicate lines |
| Mod+/, Shift+Alt+A | Line comment, block comment |
| Mod+Shift+K | Delete lines |
| Mod+Enter, Mod+Shift+Enter | New line below, above |
| Tab, Shift+Tab, Mod+], Mod+[ | Indent, outdent |
| Ctrl+Shift+[ and ], on a Mac Command+Option+[ and ] | Fold, unfold |
| Ctrl+Space | Completions, with `completes` |
| Mod+. | `Act`: what can be done here |
| F12 | `Define`, with `defines` |
| Escape | One caret, then close the search |

The editor is the context `Editor` in the app's table of [shortcuts](shortcuts.md). A key bound there is the app's before
it is the editor's. `null` takes a key from the editor, and names such as `editor::DuplicateLinesDown` give it other keys.
`base.editor_action_names()` lists them all.

Tab indents, so it does not leave an editor that can be written in. To give Tab back to the window, bind `tab` and
`shift+tab` to `null` in the context `Editor`.

## Screen readers

A screen reader meets a text field with the `label`. Its value is the line of the caret, up to about 1,000 bytes on each
side of it. The hint says the line and column, the problems there and the number of further carets. It does not get the
whole document.

## Differences from nsh

In nsh the editor takes a `value` and reports changes, or keeps the text itself. Here the app keeps a `base.EditorState`
and passes it every step. Parts are styled with a list of `parts`, not with a class for each.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
Input methods are those of the platform. Those of other systems and the keyboards of phones have not been tried.
