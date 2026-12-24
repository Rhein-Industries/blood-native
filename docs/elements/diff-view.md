# Diff view

`base.diff_view` shows the changes between two texts as code review tools do: side by side or in one column, with changed
words, syntax colors, hidden equal lines that open, and comments under lines.

```blood
pub struct App { pub diff: base.DiffState = base.DiffState.new("let a = 1\n", "let a = 2\n", language: "rust"), pub line: u64 = 0 }
pub enum Msg { Diff(base.DiffStep) }

pub fn draw(s: App, mut v: native.View<Msg>) {
    base.diff_view(mut v, "diff", s.diff, style: style.new().h(200.0)) { x => Msg.Diff(x.clone()) }
}

pub fn on(mut s: App, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Diff(step) => for e in s.diff.update(step) { if e is .Line(line) { s.line = line.number } }
    }
}
```

The app keeps a `base.DiffState` and hands every `DiffStep` to `update`, which returns `base.DiffEvent`. Each view has a
state of its own. Without a height the view is as tall as its rows. With a height, or `grow`, the rows scroll inside it,
and only the rows in view are made.

## The texts

`base.DiffState.new(old, new, ..)` compares two texts. `base.DiffState.of_patch(patch, ..)` shows the files of a unified
diff, such as `git diff` prints, and fails with `diffview.PatchError` for a text that it cannot read. `set_texts` and
`set_files` show others.

The further arguments are `diffview.ViewerOptions`:

| Field | Default | What it does |
|---|---|---|
| `layout` | `.Split` | or `.Unified`, one column |
| `inline` | `.Phrases` | What is marked in changed lines: `.Phrases`, `.Words`, `.Characters`, `.None` |
| `indicators` | `.Bars` | `.Bars`, `.Classic` (`+` and `-`), `.None` |
| `context` | `3` | Equal lines around each change |
| `expand_all` | `false` | Hides nothing |
| `line_numbers`, `tint_lines`, `highlighting` | `true` | |
| `wrap` | `false` | Else long lines scroll sideways |
| `ignore_whitespace` | `false` | |
| `language` | `""` | A name, extension or file name. A patch goes by its file names. |
| `file_headers` | `false` | A header also for the only file of a patch |
| `select_on_press` | `false` | A press on code selects its line |
| `action_rows` | `false` | A line below each change for the app's buttons |
| `inset` | none | A `diffview.Inset`: space around the content, `top`, `right`, `bottom`, `left` in points |

## Options of the view

| Option | Default | What it does |
|---|---|---|
| `enabled` | `true` | |
| `label` | `"Changes"` | |
| `font`, `font_size`, `line_height` | `"monospace"`, `13.0`, `20.0` | The font must give all characters one width. |
| `comments` | `false` | A button beside a line, and Enter, send `Comment`. |
| `changes` | `false` | Buttons on each change that revert or keep it. |
| `menu` | `false` | A secondary click, long press or the menu key send `Menu`. |
| `ruler` | `false` | Marks beside the view show where changes are. |
| `framed` | `true` | |
| `own_headers`, `own_gaps`, `own_add` | `false` | The app draws these parts with `diff_view_with`. |
| `look`, `parts`, `words`, `style` | | Colors, single parts, texts for other languages. |

## Events

| Event | When |
|---|---|
| `Line(info)` | A line number was pressed. |
| `Selected(range)` | Other lines are selected. |
| `Comment(range)` | A comment on these lines is wanted. |
| `Changed(texts)` | A change was reverted or kept. These are the texts now. |
| `Opened(gap)` | Hidden lines show now. |
| `File { index, path, collapsed }` | A file was opened or closed. |
| `Scrolled` | It scrolled, or shows other lines. |
| `Menu { line, at }` | With `menu`. |

## Changing it from the app

`next_change`, `previous_change`, `go_to_change`, `reveal_line`, `scroll_to_file`, `expand_all`, `collapse_all`,
`set_layout`, `select_lines`, `selected_text`, `stats` and `changes` are functions of the state.

## Comments

`set_annotations` makes room under lines, and `diff_view_with` asks you to draw each. `base.diff_thread` draws a thread and
`base.diff_composer` a box for the first comment, with `diffview.Threads` as the model. Both send `base.DiffThreadEvent`.
The app keeps the draft. `examples/gallery/diff_view.blood` has the whole exchange.

<!-- blood: in fn note(mut v: native.View<Msg>, thread: diffview.Thread, draft: str) -->
```blood
base.diff_thread(mut v, "thread", thread, draft, { _time => "Today" }, me: "You") { move e => Msg.Diff(.Tick(0.0)) }
```

## Keys

| Keys | Does |
|---|---|
| Up, Down | Select the line above or below. With Shift, select more. |
| Ctrl or Command with Left, Right | Go to the old or the new side |
| N, P, or F7, Shift+F7 | Next and previous change |
| Page Up, Page Down, Space, Shift+Space, Home, End | Scroll |
| Left, Right | Scroll long lines sideways |
| Ctrl or Command with C | Copy the code, without numbers and marks |
| Ctrl or Command with A | Select the code of one side |
| Enter | Comment with `comments`, else `Line` |
| Escape | Clear the selection |

The code runs from left to right in every language.

## Screen readers

The view is a region with the `label`, and in it a focusable document whose value says what is selected. Lines are read
with their number and whether they were added or deleted. Hidden lines and file headers are buttons.

## Differences from nsh

The app keeps a `base.DiffState` in place of passing two strings and calling functions on a reference. The buttons that
keep or revert a change, the comment button, the marks beside the view and the keys between changes are built in. In nsh
the app adds the buttons and draws the ruler itself.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
