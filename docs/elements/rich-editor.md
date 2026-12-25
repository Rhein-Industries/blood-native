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

## Options

| Option | Default | What it does |
|---|---|---|
| `enabled` | `true` | |
| `read_only` | `false` | Select, copy and open links. No toolbar. |
| `toolbar` | `true` | Buttons above the text. |
| `placeholder` | `""` | Shown while nothing is written. |
| `label` | `""` | What a screen reader calls it. Else the placeholder, else `"Text"`. |
| `theme` | `.None` | A `prose.Theme`. Else from the colors around. |
| `min_height`, `max_height` | `0.0` | As high as its text between these. With neither it takes the room given. |
| `framed` | `true` | A border with round corners. |
| `pad` | `16.0` | Room between the edge and the text. |
| `anchor` | `.None` | A position that gets a node, for a popup of the app's. `base.rich_anchor(id)` is its id. |
| `images` | `[]` | Pairs of an image's address and a file path. |
| `style` | | |

An image whose address is not in `images` shows its description. The editor loads nothing from the web.

`base.rich_toolbar(mut v, key, s.doc, editor: id, ..)` puts a toolbar elsewhere. Its options `formats`, `undo`, `blocks`,
`lists`, `align` and `inserts` choose the buttons.

The focus is on the node `text` inside the editor: `cx.focus(["doc", "text"])`.

## Beside and around it

- `base.rich_bubble` shows a panel of your own beside the selection. Declare it after the editor, in the same container, with
  `v.id_of("doc")` for an editor with the key `"doc"`. The option `bubble` brings one with buttons for styles.
- `base.rich_toolbar` is the toolbar alone, for another place in the window.
- `base.rich_boxes` gives the places of a piece of text in the window, `base.rich_target` what is at a point, and
  `base.rich_go_to` scrolls to a position.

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
| Mod+K | The link panel, with a toolbar |
| Mod+\ | Clear formatting |
| Mod+Z, Mod+Shift+Z | Undo, redo |
| Shift+Enter, Mod+Enter | A line break |
| Tab, Shift+Tab | Move a list item in and out; go to the next and previous table cell |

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
state, a `prose.Editor`. Parts of your own, such as new kinds of nodes, go in with `prose.Editor.of`. A paste is taken as
text: files and pictures that are pasted or dropped are not taken.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
Input methods are those of the platform. Those of other systems and the keyboards of phones have not been tried.
