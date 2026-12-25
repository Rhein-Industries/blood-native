# Text view

`base.text_view` shows Markdown or HTML with native text: headings, lists, tasks, tables, code with colors, quotes, alerts,
pictures, footnotes, details and formulas. With `selectable` the user can select across all of it.

```blood
pub struct App { pub source: str = "# Notes\n\nSee [the site](https://example.com).", pub link: str = "" }
pub enum Msg { Text(base.TextViewEvent) }

pub fn draw(s: App, mut v: native.View<Msg>) {
    base.text_view(mut v, "text", s.source, open_links: true) { move e => Msg.Text(move e) }
}

pub fn on(mut s: App, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Text(e) => if e is .Link { url, .. } { s.link = url.clone() } }
}
```

Give it the whole text every time. What did not change is not read again.

## Options

| Option | Default | What it does |
|---|---|---|
| `format` | `.Markdown` | or `.Html` |
| `reading` | all on | `markup.Options`: `math`, `html`, `alerts`, `links`, `images`, `frontmatter`, `preserve_line_breaks`. |
| `extensions` | `[]` | Syntax of the app's own. |
| `selectable` | `false` | The user can select across all of it. Inside a selectable area it is part of that either way. |
| `copies` | `.Plain` | What a copy holds: text, Markdown or HTML. |
| `orders` | none | A `base.SelectionOrders`: another number in `select_all` or `clear` than before does that once. |
| `streaming`, `caret` | `false` | The text is still arriving; a bar stands at its end. |
| `open_links` | `false` | Opens links that have a scheme, such as `https:`. |
| `follow_anchors` | `true` | A link to `#name` scrolls to that heading or footnote. |
| `link_hints` | `true` | Says where a link goes while the pointer rests on it. |
| `matches`, `current` | `[]`, `.None` | Marks the results of a search and scrolls to one. |
| `reveal` | | Scrolls to a part of the text. |
| `copy_code` | `true` | A copy button on code blocks. |
| `code_actions` | `[]` | More buttons on code blocks. |
| `code_bars`, `table_bars` | `true` | Scroll bars of wide code and tables. |
| `menu`, `menu_rows`, `menu_icons`, `usual_rows` | `true`, `[]`, `[]`, `true` | The context menu. |
| `tasks` | `true` | Tasks can be ticked. |
| `pictures`, `picture_files` | `[]`, `true` | Files for pictures, by their `src`; whether other files that the text names are read. |
| `press_pictures` | `false` | A press on a picture is reported. |
| `label` | `""` | What a screen reader calls it. |
| `words`, `looks`, `style` | | Its own words, the look of parts, the look of the whole. |

## Events

| Event | When |
|---|---|
| `Link { url, mods }` | A link was pressed. |
| `Task { index, checked }` | A task was ticked. The view does not change the text; the app does. |
| `Picture { src, alt }` | A picture was pressed, with `press_pictures`. |
| `Code { action, code, language, id }` | A button of a code block. `copy` after the code was copied. |
| `Menu { action, url, text }` | A row of `menu_rows`. |
| `Selection(..)` | The selection changed. |
| `Node { name, text }` | A node of an extension was pressed. |

## Text from strangers

A text can name files of this computer as pictures, and they are shown. For text that you did not write, set
`picture_files: false`, and think about `reading: markup.Options { html: false }`. Pictures are never fetched from the web.
A link whose address runs code or names a file is reported and not opened.

<!-- blood: in fn stranger(s: App, mut v: native.View<Msg>) -->
```blood
base.text_view(mut v, "reply", s.source, picture_files: false, reading: markup.Options { html: false }) { move e => Msg.Text(move e) }
```

## Search

`base.find_in_source(source, query, base.TextViewOptions {})` gives the `matches`. Set the same options that change how the
text is read. `base.text_of_source` gives the text that the positions count in.

## Parts of your own

`base.text_view_with` asks a `base.TextParts` implementation to draw code blocks, formulas, pictures, the place above a
table, the caret, or the nodes of your extensions. `base.document_view` shows a `markup.Document` that the app built.
`examples/gallery/text_view.blood` shows these.

## Keys

The keys for selecting are those of [selectable text](selectable-text.md). Tab goes from link to link.

## Screen readers

A screen reader meets a document with headings and their levels, lists, tables, code blocks, links, checkboxes for tasks
and buttons for details. A formula is read as text.

## Differences from nsh

Events arrive as one message, `base.TextViewEvent`, and there are no functions on a reference to the view. What nsh does
with render functions is done with `base.text_view_with`. Pictures are not loaded from the web: give the app's files with
`pictures`.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
