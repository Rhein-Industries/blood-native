# Rich text editor

`base.rich_editor` is a document to write in: headings, lists, tasks, quotes, code, tables, links and images, with a
toolbar, undo, and Markdown that turns into styles while you type.

```blood
pub struct App { pub doc: prose.Editor = prose.Editor.new() }
pub enum Msg { Doc(prose.Action) }

pub fn draw(s: App, mut v: native.View<Msg>) {
    base.rich_editor(mut v, "doc", s.doc, label: "Page", placeholder: "Write something") { a => Msg.Doc(a.clone()) }
}

pub fn on(mut s: App, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Doc(a) => { let _ = s.doc.apply(a) } }
}
```

The app owns the document as a `prose.Editor`. The component sends what the user did, and `apply` does it.

## Reading and writing documents

<!-- blood: in fn load(mut s: App) -->
```blood
s.doc = prose_markup.from_markdown("# A title\n\nSome **bold** words.")
let markdown = s.doc.markdown()
let html = s.doc.html()
let words = s.doc.counts().words
```

`prose_markup.from_html` reads HTML. `to_json` and `prose.Editor.from_json` use the JSON that Tiptap writes. `text` gives
the text alone.

`prose.Editor.with(prose.EditorOptions { .. })` changes what an editor does:

| Field | Default | What it does |
|---|---|---|
| `shortcuts` | `true` | Markdown becomes styles while typed, such as `# `, `- ` and `**bold**`. |
| `limit` | `.None` | The most characters. |
| `starter` | | `richtext.StarterOptions`: `without`, `heading_levels`, `nests_tasks` and more. |
| `tables` | full width | `richtext.TableOptions`. |
| `triggers` | `[]` | Characters such as `@` and `/` that start a search, see [menus while you type](#menus-while-you-type). |

## Options

| Option | Default | What it does |
|---|---|---|
| `enabled` | `true` | |
| `read_only` | `false` | Select, copy and open links. No toolbar. |
| `toolbar` | `true` | Buttons above the text. |
| `placeholder` | `""` | Shown while nothing is written. |
| `placeholders` | `[]` | What an empty block says while the cursor is in it, as pairs of a kind and a text: `("heading", "Title")`. |
| `label` | `""` | What a screen reader calls it. Else the placeholder, else `"Text"`. |
| `theme` | `.None` | A `prose.Theme`. Else from the colors around. |
| `min_height`, `max_height` | `0.0` | As high as its text between these. With neither it takes the room given. |
| `framed` | `true` | A border with round corners. |
| `pad` | `16.0` | Room between the edge and the text. |
| `scroll_margin` | `.None` | How far the cursor stays from the edges when the page scrolls to it. Else `pad`. |
| `autofocus` | `false` | The text has the focus as soon as it shows. |
| `suggestions` | none | The menu after a trigger, a `base.RichSuggestions`. |
| `bubble` | `false` | Buttons for styles and links beside what is selected. Not when `read_only`. |
| `files` | `[]` | The kinds of files that may be pasted and dropped: `"image/*"`, `".csv"`, `"*/*"`. None are taken without. |
| `largest_file` | `0.0` | Pasted files with more bytes come as `too_large`, unread. `0.0` sets no limit. |
| `reports_scroll` | `false` | Sends `.Scroll` when the page scrolls or changes its height. |
| `anchor` | `.None` | A position that gets a node, for a popup of the app's. `base.rich_anchor(id)` is its id. |
| `images` | `[]` | Pairs of an image's address and a file path. |
| `style` | | |

An image whose address is not in `images` shows its description. The editor loads nothing from the web.

`base.rich_toolbar(mut v, key, s.doc, editor: id, ..)` puts a toolbar elsewhere. Its options `formats`, `undo`, `blocks`,
`lists`, `align`, `inserts` and `links` (a link button without `inserts`) choose the buttons.

The focus is on the node `text` inside the editor: `cx.focus(["doc", "text"])`.

## What the app hears

Every message is a `prose.Action`. Its `deed` says what happened, and `apply` does what changes the document or the
selection. Look at it first for what the app has to do itself:

| Deed | When |
|---|---|
| `.Paste { files, .. }` | Something was pasted or dropped. Nothing is made of files: store them and put in what you want. |
| `.Choose { trigger, value, label, command }` | Something was taken from the menu after a trigger. `apply` puts it in. |
| `.Focus { on }` | The text got the focus, or lost it. |
| `.Compose { on }` | An input method began to compose, or ended. |
| `.Refuse` | Somebody tried to type, paste or delete in a text that can only be read. |
| `.Scroll { y, height, room }` | With `reports_scroll`. |

A file is a `prose.PastedFile`: `name`, `path`, `kind` (its MIME type), `size`, `url`, `temporary` and `too_large`. Keep a
copy of a `temporary` one, which may go away.

## Menus while you type

Give the editor its `triggers`, and the component the items for what is typed now, which `s.doc.suggesting()` tells.
`base.rich_blocks()` has the usual list for `/`.

```blood
pub struct Notes { pub doc: prose.Editor = prose.Editor.with(prose.EditorOptions { triggers: ["@", "/"] }) }
pub enum NotesMsg { Doc(prose.Action) }

pub fn draw_notes(s: Notes, mut v: native.View<NotesMsg>) {
    let items: Vec<base.RichSuggestion> = match s.doc.suggesting() {
        .Some(typed) => if typed.trigger == "/" { base.rich_blocks() } else { [base.RichSuggestion { value: "anna", title: "Anna Berg" }] }
        .None => []
    }
    base.rich_editor(mut v, "doc", s.doc, label: "Notes", bubble: true, suggestions: base.RichSuggestions { items }) { a => NotesMsg.Doc(a.clone()) }
}

pub fn on_notes(mut s: Notes, move msg: NotesMsg, mut _cx: native.Cx<NotesMsg>) {
    match move msg { .Doc(a) => { let _ = s.doc.apply(a) } }
}
```

A `base.RichSuggestion` has `value`, `title`, `note`, `icon`, `keywords`, `group`, `enabled` and `command`. Without a
`command` a mention takes the place of what was typed. `base.RichSuggestions` has:

| Field | Default | What it does |
|---|---|---|
| `items` | `[]` | What is offered. |
| `filterable` | `true` | Shows only what matches, the best first. Off, the app does that itself. |
| `loading` | `false` | More are coming. |
| `empty` | `""` | Stands there when nothing matches. Without it the menu goes away. |
| `label` | `"Suggestions"` | What a screen reader calls the list. |
| `width`, `max_height` | `280.0` | |
| `style` | | |

## Around the text

- `base.rich_bubble(mut v, key, v.id_of("doc"), s.doc) { mut v => .. }` shows your own panel beside the selection. Declare
  it after the editor, in the same container. Options: `enabled`, `side` (`.Top`), `gap` (`8.0`), `pad` (`4.0`), `label`
  (`"Selection"`) and `style`.
- `base.rich_editor_with(mut v, key, s.doc, places, send) { mut v, i, move boxes => .. }` draws over the document, such as
  the cursors of others. Each of `places` is a pair of positions, and `boxes` are where that text is.
- `base.rich_boxes(mut v, id, from, to)` and `base.rich_target(mut v, id, at)` tell where positions are in the window, and
  what is at a point. `id` is `v.id_of("doc")`.
- `base.rich_go_to(mut cx, ["doc"], pos)` scrolls to a position, for an outline. The cursor stays.

`examples/gallery/rich_notes.blood` uses all of this but `rich_bubble`, `rich_boxes` and `rich_target`.

## Keys

Mod is Command on Apple's keyboards and Ctrl elsewhere.

| Keys | Does |
|---|---|
| Mod+B, I, U | Bold, italic, underline |
| Mod+E, Mod+Shift+S, Mod+Shift+H | Code, strikethrough, highlight |
| Mod+Alt+1 to 6, Mod+Alt+0 | Heading, paragraph |
| Mod+Alt+C | Code block |
| Mod+Shift+7, 8, 9 | Numbered, bulleted, task list |
| Mod+Shift+B | Quote |
| Mod+K | The link panel, with a toolbar or a bubble |
| Mod+\ | Clear formatting |
| Mod+Z, Mod+Shift+Z | Undo, redo |
| Mod+Shift+V | Paste as plain text |
| Shift+Enter, Mod+Enter | A line break |
| Tab, Shift+Tab | Move a list item in and out; go to the next and previous table cell |

While the menu after a trigger shows, Up, Down, Page Up and Page Down move in it, Enter and Tab take an item, and Escape
closes it.

Where Tab moves nothing, it leaves the editor. In the toolbar the arrow keys, Home and End go from button to button, and
Tab stops there once.

A link opens with a press while Ctrl or Command is held, or with a plain press in a read-only editor. `javascript:` and
`data:` addresses are never opened.

## Limits

- Only the lines in view are drawn, and the editor breaks the lines itself from widths that the platform measures.
- Search marks what `s.doc.core.look_for` finds. There is no search panel: the app makes its own.
- The words of the toolbar and its panels are in English. There is no option for another language.

## Screen readers

A screen reader meets a text field with the `label`, or a document when `read_only`. Tasks are checkboxes, rules are
separators, tables and images are named as such.

## Differences from nsh

In nsh a session holds the document, and the app drives it from TypeScript or Rust. Here the document is a value in your
state, a `prose.Editor`. Parts of your own, such as new kinds of nodes, go in with `prose.Editor.of`. nsh tells the app
what is typed after a trigger and leaves the menu to it; here the component draws the menu.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
Input methods are those of the platform. Those of other systems and the keyboards of phones have not been tried.
