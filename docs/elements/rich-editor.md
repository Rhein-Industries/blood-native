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
| `starter` | | `richtext.StarterOptions`: `without`, `heading_levels`, `nests_tasks`, `links` and more. |
| `tables` | full width | `richtext.TableOptions`. |
| `triggers` | `[]` | Characters that open a menu while something is typed after them, such as `@` and `/`. |

`s.doc.run(.Format { format: .Bold })` runs a command. `run_named` and `run_named_chain` take the names and arguments of
Tiptap's commands. Kinds of nodes, rules and keys of your own are a `richtext.Extension`: add it to
`prose.EditorOptions.extensions()` and give all of them to `prose.Editor.of`.

## Options

| Option | Default | What it does |
|---|---|---|
| `enabled` | `true` | |
| `read_only` | `false` | Select, copy and open links. No toolbar. An attempt to type comes as `Refuse`. |
| `toolbar` | `true` | Buttons above the text. |
| `placeholder` | `""` | Shown while nothing is written. |
| `placeholders` | `[]` | The same for an empty block with the cursor in it, by kind: `("heading", "Title")`. |
| `label` | `""` | What a screen reader calls it. Else the placeholder, else `"Text"`. |
| `theme` | `.None` | A `prose.Theme`. Else from the colors around. |
| `min_height`, `max_height` | `0.0` | As high as its text between these. With neither it takes the room given. |
| `framed` | `true` | A border with round corners. |
| `pad` | `16.0` | Room between the edge and the text. |
| `scroll_margin` | `.None` | How far the cursor stays from the edges when the page follows it. Else `pad`. |
| `covered_above`, `covered_below` | `0.0` | How much of the page something of the app's own lies over. |
| `autofocus` | `false` | It has the focus as soon as it shows. |
| `suggestions` | | The menu for `triggers`. |
| `bubble` | `false` | Buttons beside what is selected. |
| `menu` | `true` | The menu of a right click. |
| `sends_links` | `false` | Links that are clicked come as `Open`. Else the system opens them. |
| `files` | `[]` | Files that may be pasted and dropped: `image/*`, `.csv`, `*/*`. |
| `largest_file` | `0.0` | Larger ones come unread, as `too_large`. |
| `reports_scroll` | `false` | Sends `Scroll`. |
| `anchor` | `.None` | A position that gets a node, for a popup of the app's. `base.rich_anchor(id)` is its id. |
| `images` | `[]` | Pairs of an image's address and a file path. |
| `style` | | |

An image whose address is not in `images` shows its description. The editor loads nothing from the web.

`base.rich_toolbar(mut v, key, s.doc, editor: id, ..)` puts a toolbar elsewhere. Its options `formats`, `undo`, `blocks`,
`lists`, `align` and `inserts` choose the buttons.

The focus is on the node `text` inside the editor: `cx.focus(["doc", "text"])`.

## Menus while typing

`triggers` say when a menu opens, and `suggestions` what is in it. `s.doc.suggesting()` tells what is typed so far, to
look for people on a server. What is chosen becomes a mention, or runs a command. `base.rich_blocks()` are the kinds of
blocks for a menu after `/`.

<!-- blood: new menus -->
```blood
pub struct App { pub doc: prose.Editor = prose.Editor.with(prose.EditorOptions { triggers: ["@", "/"] }) }
pub enum Msg { Doc(prose.Action) }

pub fn draw(s: App, mut v: native.View<Msg>) {
    let items: Vec<base.RichSuggestion> = [base.RichSuggestion { value: "anna", title: "Anna Berg" }]
    if s.doc.suggesting() is .Some(typed) && typed.trigger == "/" { items = base.rich_blocks() }
    base.rich_editor(mut v, "doc", s.doc, suggestions: base.RichSuggestions { items, empty: "Nobody" }, bubble: true) { a => Msg.Doc(a.clone()) }
}
```

`bubble` shows buttons beside what is selected. `base.rich_bubble` puts something of your own there, or beside the cursor
or an image, see its option `beside`.

## What the app hears

Each `prose.Action` has a `deed`. An app that wants to do something itself looks at it before `apply`:

<!-- blood: new deeds -->
```blood
pub struct App { pub doc: prose.Editor = prose.Editor.new(), pub sent: Vec<str> = [] }
pub enum Msg { Doc(prose.Action) }

pub fn on(mut s: App, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Doc(a) => match a.deed {
            // Enter sends, as in a chat. Shift+Enter starts a line.
            .Key { chord } if chord.key == "Enter" && !chord.shift => {
                s.sent.push(s.doc.markdown())
                s.doc = prose.Editor.new()
            }
            .Paste { files, .. } if !files.is_empty() => for f in files { let _ = s.doc.run(.Image { src: f.path.clone(), alt: f.name.clone() }) }
            _ => { let _ = s.doc.apply(a) }
        },
    }
}
```

| Deed | When |
|---|---|
| `Type`, `Key`, `Run`, `Select` | The user wrote, pressed a key, used a button or moved the cursor. |
| `Paste` | Something was pasted or dropped: `text`, `html`, `files`, and `at` for the place of a drop. |
| `Move` | What was selected was dragged somewhere else, or with Ctrl (Option on a Mac) a copy of it. |
| `Choose` | Something was taken from the menu of a trigger. |
| `Focus`, `Compose` | The text has the focus or lost it. An input method began or ended. |
| `Refuse` | Somebody tried to write in a text that is only read. |
| `Scroll` | The page is somewhere else, with `reports_scroll`. |
| `Open` | A link was clicked, with `sends_links`. |

When the app puts another document in the place of one that an input method is composing in, what is composed is dropped.

## Copy and paste

What is copied goes to other programs as text and as HTML, and what comes from them is cleaned: only what the document
has a kind for stays. Lists from Word become lists, and black text takes the color of your theme. Mod+Shift+V pastes the
text alone. HTML is copied and pasted on Linux and macOS so far. The other hosts have text.

## Places in the document

`base.rich_go_to` scrolls to a position, `base.rich_boxes` tells where a range is in the window, and `base.rich_target`
what is under a point. `base.rich_editor_with` draws something of the app's own over the text, such as the cursors of other
writers. For writing together, `s.doc.core.share` begins, `unsent` and `receive` exchange the changes, and
`richtext.SharedDoc` keeps them in one order.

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

A link opens with a press while Ctrl or Command is held, or with a plain press in a read-only editor, and tells where it
goes while the pointer rests on it. `richtext.LinkOptions` changes that and adds protocols. `javascript:` and `data:`
addresses are never opened.

## Limits

- Only the lines in view are drawn, and the editor breaks the lines itself from widths that the platform measures.
- Search marks what `s.doc.core.look_for` finds. There is no search panel: the app makes its own.
- The words of the toolbar and its panels are in English. There is no option for another language.

## Screen readers

A screen reader meets a text field with the `label`, or a document when `read_only`. Tasks are checkboxes, rules are
separators, tables and images are named as such.

## Differences from nsh

In nsh a session holds the document, and the app drives it from TypeScript or Rust. Here the document is a value in your
state, a `prose.Editor`. The names of nodes, marks and commands, and the JSON, are those of nsh and Tiptap.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
Input methods are those of the platform. Those of other systems and the keyboards of phones have not been tried.
