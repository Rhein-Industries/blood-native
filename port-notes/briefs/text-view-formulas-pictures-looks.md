# Building plan: text view: formulas, pictures, looks

Slug `text-view-formulas-pictures-looks`, wave 4. Deps named by the package: "core: looks, texts, pictures,
native elements", "pictures", "theme, classes and parts of components".

Paths: `R/` = scratchpad/read (our tree), `N/` = scratchpad/nsh/src, `NV` = `N/crates/nsh-base/src/text_view`,
`NT` = `N/crates/nsh-base/tests/base`. Nothing was compiled or run for this plan. "Unverified" marks what was not
checked in code.

## 1. What exists, feature by feature

The audit (gap.py) is older than the code. Trust this table.

| # | Feature | State | Where |
|---|---|---|---|
| 1a | Block formulas as in print | DONE | `R/base/text_blocks.blood:144-179`, `R/packages/markup/formula.blood:41` |
| 1b | Formulas inside a line | OPEN (Unicode text) | `R/packages/textview/flow.blood:202` |
| 2a | Pictures from web addresses | OPEN (needs "pictures") | `R/base/text_blocks.blood:261-270` |
| 2b | Own nodes and pictures inside a line | OPEN, now possible | `R/native/mixed.blood:22`, `R/packages/textview/flow.blood:210,244` |
| 3a | Own colors in the usual code block | DONE | `R/base/text_view.blood:208-212`, `R/base/text_blocks.blood:45` |
| 3b | More languages | OPEN (small) | `R/packages/textview/pieces.blood:162-163` |
| 4a | A look for each part, per view | DONE, a few parts short | `R/base/text_view.blood:103-164` |
| 4b | Looks for all views below | OPEN | |
| 4c | Hidden bars of code and tables | DONE | `R/base/text_view.blood:40-41` |
| 5a | Scroll to any range | DONE | `R/base/text_view.blood:34`, `:70`, `:452-473` |
| 5b | Own mark at the end of streamed text | DONE | `R/base/text_view.blood:196`, `:423-449` |
| 6 | Change the syntax tree before it is shown | mechanism DONE, example and streaming OPEN | `R/base/text_view.blood:242` (`document_view`) |
| 7 | Terminal form with the language above code | OPEN | `R/base/text_blocks.blood:21` has no terminal branch |
| 8a | Selection menu with own items | DONE | `R/base/text_view.blood:43-50`, `R/base/selectable.blood:9-26` |
| 8b | Own copied text | partly, see 2.8 | `R/base/text_view.blood:16`, `R/native/node.blood:31` |

Tests that already hold the done parts are in `R/base/text_view_tests.blood`: parts drawn by the app (:243),
app-built document (:260), formula drawn and read aloud (:270), app colors in the usual code block (:294), page goes
to a part once (:309), looks (:348), app draws the caret bar (:412), app's menu (:450).

## 2. How nsh behaves (open features, and the differences in done ones)

### 2.1 Formulas in a line (`NV/view.rs:2829-2868`)
- An app's `render_math` comes first, with `{ tex, display: false }`.
- In a terminal: `tex_text(tex)` as ordinary text (`NV/tex_text.rs:9`).
- Otherwise typeset at BODY_SIZE (15), inline mode, middle of the formula on the middle of the text
  (`align_middle`). Accessible name is the TeX. A copy puts `$tex$` in its place (`copy_text`).
- TeX that cannot be read: the TeX source in the inline-code look.

### 2.2 Block formulas (`NV/view.rs:1253-1310`), differences from ours
- nsh: size BODY_SIZE*1.1 = 16.5, vertical padding 0.25*15 = 3.75, centered, horizontal scroll with no bar.
  Ours: size `(p.size*1.2).round()` = 18 (`text_blocks.blood:145`), padding 0.4 em (`text_pieces.blood:360`).
- nsh: a selection takes a block formula as the one thing of its line. Ours is a canvas: it cannot be the start or
  end of a selection (read from code, not run).
- nsh in a terminal: `tex_text` in a muted band. Ours draws the canvas there too; what the console host shows for
  canvas text is unverified. Branch on `v.env().is_terminal()`.
- nsh unreadable TeX: box like a code block (padding 14/16, radius 8, 1pt border, muted bg, mono 13, line 13*1.6).
  Ours: the TeX as a centered text (`text_blocks.blood:146-148`).
- nsh draws KaTeX glyph outlines and honours `\color` (`NV/math.rs`). Ours draws letters of a platform math font
  and ignores `glyph_id` (`text_blocks.blood:159`): a mark that only exists as a glyph id (large delimiters) cannot
  be drawn, because `packages/draw` has no glyph operation. Whether `typeset_formula` with `FallbackMetrics` ever
  emits such a mark is unverified; `\color` in `markup.typeset_formula` is unverified.

### 2.3 Pictures (`NV/view.rs:2937-3126`)
- `cid:` and `mid:` sources never load: the alt text shows (`:3122`).
- Natural size is asked asynchronously (1 pixel = 1 point) unless both sizes are given in points (block), or width
  and height are both given (inline).
- On load error: no room is taken and the alt text shows after it.
- Alone in a paragraph (block form, `NV/view.rs:1157-1175` sends such paragraphs to `image_column` :2919, one under
  another): box width = given width, else (given height) height*aspect, else natural width, else 0 until known; at
  most 100% of the text; aspect from both given point sizes, else natural, else 1; radius 8; fit contain.
- In a line: `inline_image_size(width, height, aspect, line)` (`:3298`): both given: as given; width only:
  h = w/aspect, else line; height only: w = h*aspect, else h; neither: h = 0.75*line, w = h*aspect, else h. Each at
  least 1. Fractions are of the line height. Moved down by `min(h, line)/2 - 0.35*(line/1.7)` (`:3145`).
- The `title` is a hint. Press: in a link it presses the link (and shows the link's hint and menu), otherwise it
  reports the image. Role Link or ImageButton.
- `render_image(image, context{link})` replaces the picture. nsh still wraps it with the press: block form as wide
  as the text, inline form at most as wide as the text (`:3010-3030`).
- Terminal: the picture is drawn like elsewhere; a terminal that cannot shows the alt text in brackets
  (`:2995`, comment only).

Ours today: pictures with width or height <= 24pt count as "in a line" and show only their alt text
(`flow.blood:143-147`, `:244`); all others split the paragraph into blocks (`:243-276`) and are laid beside each
other with gap 8, aligned at the bottom (`text_blocks.blood:273-303`). nsh keeps every image of a paragraph that has
words in the line, whatever its size, and puts images of a text-less paragraph one under another. Both differ.

### 2.4 Own nodes in a line (`NV/view.rs:2889-2908`)
Order: a plugin's `render(node)`; else `render_custom` (inline); else the node's `content` as inlines; else its
`text`. A renderer returning plain text flows with the words, keeps its background span and takes the surrounding
weight; one returning a box keeps its size (test `NT/text_view.rs:3928`). Block nodes: same order
(`custom_block` `:2650`), ours has `TextPart.Node` for blocks only (`text_pieces.blood:373-379`).

### 2.5 Highlighter and languages
- nsh `CodeHighlighter::new(|block| -> Vec<(byte range, style)>)` (`NV/view.rs:822-868`): given by context to all
  views below; a range that starts before the last end, is empty, is out of bounds or splits a character is skipped;
  what is left out is plain. Ours: `PartDrawn.Colored` per view. Already enough for the feature.
- nsh colors about 200 languages out of the box (`website/elements/text-view.md`, "Render functions"); unknown is
  plain. Ours only what `syntax.lang_from_name` knows (`pieces.blood:162-181`). `R/packages/markup/highlight.blood`
  and `code_languages.blood:308-322` already read many more (grammar table, tags, YAML, CSS family, Markdown) and
  the view does not use them.

### 2.6 Looks
nsh: `TextViewParts.part(part, fn(style) -> style)`, provided by context, so every view below gets it; applied in
order, then the view's `classes`, then its `styles` (`NV/parts.rs:235-290`; test `NT/text_view.rs:170-228`: root
11pt reaches all paragraphs; class 18 beats typed 11; style 23 beats class). Part list: `NV/parts.rs:80-233`.

Ours has `TextLook` for almost all. Without a counterpart: `text_style` (color/size for all text, set under the
document's own colors, test `NT/text_view.rs:229`), `code_block_header`, `code_block_scroll`, `table_scroll`,
`table_grid` (test `:282`, app's frame on the grid). Covered under other names: root = `Text`, footnote_label =
`Marker`, footnote_reference = `NoteLink`, summary_marker = `Arrow`, custom = `Node`/`NodeBlock`.

### 2.7 Scroll to a range and caret (done; differences only)
nsh `revealRange` (`NV/view.rs:362-390`): runs on the next animation frame; target is the first search match meeting
`[start, max(end, start+1))`, else the block holding `start` (past the end: last block); centers it vertically.
Ours scrolls the mark into view with 24pt above and below. Change only if centering is wanted. nsh's caret is the
app's own view placed inline after the last letter, once per document; on a line of its own after a rule, image-only
block and the like (`N/docs/dev/text-view.md:81-83`). Ours takes no room in the text.

### 2.8 Own copied text and the menu
- nsh menu: default items Open Link, Copy Link; app items `{id, label, linkSchemes}`; an app item shows on every
  right click; schemes: URI scheme or `"path"`; `#`, `?` and empty never match (`NV/view.rs:194-260`). Desktop right
  click only; iOS and Android keep the platform's gestures (`website/elements/text-view.md:454-506`). Ours has this.
- "Copied text": nsh's `selectedText({format})` (`NV/view.rs:336-355`) gives plain, Markdown or HTML of the
  selection, and `copy_text` lets a rendered formula state what a copy holds. Ours has the format in `copies` and
  `TextSelection.copy`. Missing: a part drawn by the app (formula, node, picture) cannot say what a copy holds.
- Our formulas: the plain text of a formula is its TeX with `plain_len = tex.len` (`pieces.blood:115-121`,
  `flow.blood:202`), and the copy is `document().copied_range(...)` over plain offsets (`text_view.blood:343-344`).
  A plain copy is a cut of that plain text (`packages/markup/copy.blood:51-54`), so it gives the bare TeX; nsh
  gives `$tex$` for an inline formula. To match, the plain path must add the `$` (the document's plain offsets stay).
- With holes, `native.text_of` joins `span.text` (`native/texts.blood:40-45`), so `selectable.lines_in`
  (`selectable.blood:380-392`) sees U+FFFC: check `TextSelection.text`, which a text view must not hand out with
  U+FFFC in it (`area.copy` at `text_view.blood:343` covers only the copy).

### 2.9 Terminal code block (`NV/view.rs:1979-2018`)
- Only when the language is non-empty after trim and `code_block_language_label` (default true, `:109`): a line
  ` ts ` (one space each side), bold, text color = theme background, background = theme border, as wide as itself,
  flush with the text's left edge.
- Directly under it a muted band: code one cell in from each side, no padding rows, as wide as the longest line,
  wraps inside the band (ends one cell before the view's edge). App or built-in colors apply. Caret at the end.
- Test `NT/terminal.rs:899-936`: blank row before the label, code one row under, one column in, two rows high for
  two lines, three rows to the next paragraph. `:950-964`: with the flag off no label, code directly in place.

## 3. Form in our library

### 3.1 Inline formulas (and the shared machinery for anything in a line)
1. `packages/textview/flow.blood`: a run kind "hole". The flow's text holds `"\u{FFFC}"` (3 bytes) for it, with
   `exact = false`, `plain_len` = the plain length (tex.len for a formula). Then `to_plain`, `of_plain` (`:90,:103`),
   links, matches and tints keep working without offset tables. Suggested:
   `pub enum Inset { Formula(str), Picture(Picture), Node(markup.CustomNode) }` and `Flow.insets: Vec<Inset>`, in
   order of the holes. `weave` needs a flag (formulas typeset or not: terminal, unreadable TeX) so that the flow
   keeps Unicode text where no box is used.
2. `base/text_pieces.blood:draw_flow` (`:120-176`): after `push_spans`, give each hole span `hole: "inset-$n"`
   (all of one flow distinct) and `copies: .Some("$$tex$")` for formulas; then call
   `v.mixed(inner, move text, move look, |mut v, name| ...)` when the flow has insets, else `v.rich` as now.
   `mixed` sizes each hole from what the body drew last time (`mixed.blood:36-38`), centers it on its line and
   hides it when the line is cut.
3. Watch the ids. `mixed` opens `key`, then `"in"`, then the words (`mixed.blood:28-49`). `draw_flow` uses
   `v.id_of(inner)` for selection, matches, caret, reveal and link boxes, and returns that id (`:133,:173`); with
   `mixed` it must be the id of the words node. Check `draw_details` (`text_pieces.blood:487-517`), which computes
   child ids by hand. Spans must still be found by `v.texts_in` (`native/texts.blood:16`): text drawn inside a hole
   would be collected as a text of its own and become a selection line; draw hole bodies as canvas or inert.
4. Formula body: reuse `draw_formula`'s mark loop as `priv fn formula_canvas(mut v, key, f: markup.Formula, ink)`,
   with `typeset_formula(tex, false, size)`. Inline mode already pads so the middle is the math axis
   (`formula.blood:57-61`), which is what `mixed`'s centering needs. Size = the flow's font size.
   The ink is the text color of the flow (quote, done task, link), so pass it down.
5. Matches and selection over a hole: tints are span backgrounds; the hole span is not drawn
   (`desktop/host/bn_wire.h:559-563`), so tint the hole's box in the core. Unverified: whether a selection tint over
   a hole shows at all.
6. Hosts: only GTK leaves room for holes (`native/mixed.blood:21`; wire at `native/wire.blood:416-424`). Console and
   web show a missing sign. So: terminal keeps Unicode text; web needs the fallback kept until its host has holes
   (`v.env().os == .Web`) or the hole support is added by whoever owns the host.

### 3.2 Pictures and nodes in a line
- Same holes. `is_small` (`flow.blood:143`) and the paragraph split (`:243-276`) change to nsh's rule: a paragraph
  with any words keeps its pictures in the line; a paragraph of pictures alone becomes blocks.
- Inline size: port `inline_image_size` as `priv fn inline_picture_size(w: Option<markup.ImageLength>,
  h: Option<markup.ImageLength>, aspect: Option<f64>, line: f64) -> layout.Size`. The baseline shift
  `0.35*em` is not expressible by `mixed`'s centering; give the hole body a taller box with the picture placed low,
  or add an offset to `mixed` (question below).
- Keep press, link, hint, menu and `.Picture` hook of `draw_picture` (`text_blocks.blood:318-358`); the menu logic
  there uses the picture's id as a "text" spot, which stays valid.
- Nodes: `TextPart.Node` also for inline ones. `wants(.Node, name)` true: hole, `draw` fills it, and `.Usual` draws
  `content`/`text` inside the hole (which cannot wrap with the line: say so in the doc comment). `wants` false:
  as now, styled pressable text (`flow.blood:210-218`), which wraps and needs no hole.

### 3.3 Pictures from addresses
Wait for "pictures" (see `briefs/pictures.md`): it brings the loader connection and `base.picture`. Then
`picture_file` returns a source kind instead of a path, and `draw_picture` uses the loader's state (loading, ready
with size, failed). Keep today's rule that file paths to other machines are refused (`text_blocks.blood:259-270`).
The `probe` hack for sizes (`:283-288`) goes. `TextViewOptions.pictures` (`text_view.blood:55`) stays as the app's
override. Keep `cid:`/`mid:` not loadable. Decide whether remote addresses load by default (question below).

### 3.4 More languages
`packages/textview` already owns `CodePart` with `syntax.Tone` runs (`pieces.blood:46`, `:156-199`). Use
`markup.CodeHighlighter` (`highlight.blood:125-153`) when `lang == .Plain`, mapping `CodeToken` (`:12-33`: keyword,
string, number, title, attribute, type, deletion, bold, italic, comment) onto `syntax.Tone`; or make Blood's
languages go the same way and drop `syntax` here. Keep the 40-line parts (`PART_LINES`, `pieces.blood:38`) and
incremental state: markup's highlighter ports nsh's parts of 256/16 lines. Colors stay ours
(`text_blocks.blood:89-102`). Addition and info-string rules: first word of the info string names the language
(`NV/highlight.rs:722`), unknown is plain (`:743`). `package.blood` of textview needs no new dependency (markup is
there).

### 3.5 Looks for all views below
`View.hand_down_own` needs `bind.Pack` (`native/parts.blood:184`); `style.Style` does not derive it as far as a
search shows (unverified). Do not invent a second pattern here: "theme, classes and parts of components" owns "one
pattern for style per part and state". Take whatever it lands. If nothing fits, the smallest form:
`pub fn use_text_looks<Msg>(mut v: native.View<Msg>, looks: TextLooks)` keeping a serialized form under one
handed name, merged in `text_view` as: handed parts first, `o.looks.parts` after (later wins, as
`text_view.blood:388` applies them). Add `TextLook.CodeHeader, CodeScroll, TableScroll, TableGrid` and apply them
where those boxes are opened (`text_blocks.blood:21`, `:184`). Base names are one namespace across `base/`
(for-others.md): prefix private names.

### 3.6 Terminal code block
In `draw_usual_code` branch on `v.env().is_terminal()`: language line, then band (`p.c.muted`, pad_x one cell from
`env.cell`, no vertical padding, no border or radius). Option `code_language_label: bool = true`. Actions: nsh's
terminal block has none (`:1979-2018` draws no action bar); decide whether to keep ours. Put no `text` for the
label among the selectable texts: mark it `access.hidden` with at most 6 characters and it becomes a "marker"
(`selectable.blood:387`), so prefer `inert`/apart handling and check a Select All.

### 3.7 Copied text of app parts
If wanted: `PartDrawn.Own` cannot carry text. Smallest form: `TextParts.copies(s, part) -> Option<str>` with a
default of `.None` (check whether Blood trait defaults work; unverified), used for the hole span's `copies` and in
the plain text. Own copy text that changes the document's plain offsets is not worth it; ask first.

### 3.8 Syntax tree example
No new API: `markup.Parser` -> `markup.Document` -> edit -> `base.document_view(v, key, document, edition, parts,
options, send)`. Add to `examples/gallery/text_view.blood` one page that rewrites a node (nsh's example: word
abbreviations, `website/elements/text-view.md:906`). For streaming use `markup.MarkdownStream`'s document and a new
`edition` per change. Note: with an app-built document there is no source, so `copies: .Markdown` cannot copy the
source text as written. nsh's plugin trait (`NV/extension.rs:159`; block/inline/render, first `Some` wins) is a
convenience over this; closures cannot be stored, so it would be a trait, not needed for the listed feature.

## 4. Tests worth having

nsh's own (file:line: input -> expected):
- `NT/terminal.rs:633` `$16.7\,\text{ms}$` and a `$$t_{\text{frame}} = \tfrac{1000}{60}$$` in a terminal -> "16.7 ms",
  "t_frame = 1000/60", no `\text`.
- `NT/terminal.rs:899` `ts` fence and long line -> label " ts " and band geometry as in 2.9.
- `NT/terminal.rs:950` `code_block_language_label(false)` -> no " python " text.
- `NT/text_view.rs:65` annotated code -> spans keep their styles, action gets block.
- `NT/text_view.rs:121` annotated content that does not spell the code -> ignored (ours: `pieces.blood:166`).
- `NT/text_view.rs:170`, `:180` typed root size reaches paragraphs; view's own style beats it.
- `NT/text_view.rs:229` `text_style` part stays under the document's colors.
- `NT/text_view.rs:282` app's frame on a table's grid.
- `NT/text_view.rs:734` image late in a wrapped line lies on the last line, inside the column.
- `NT/text_view.rs:857` app's 400pt picture in a 300pt column -> 300 alone and linked; 100 stays 100; in a cell 60;
  inline 20x10 stays.
- `NT/text_view.rs:913` 1200pt inline app picture -> 300x150; 80 stays 80x40.
- `NT/text_view.rs:1036` `width=1200 height=300` in 300pt -> 300x75.
- `NT/text_view.rs:3584` pictures line up as their block aligns (start, middle, end of 300).
- `NT/text_view.rs:3928` custom inline: text result keeps background and weight 600; box result stays a box.
- `NV/view.rs:4257` inline size table, line 24: w40 h20 nothing else; given (32,20) stays; w40 aspect2 -> (40,20);
  w40 unknown -> (40,24); h10 aspect2 -> (20,10); h10 unknown -> (10,10); none aspect2 -> (36,18); none unknown ->
  (18,18); 50%/50% -> (12,12); 0/0 -> (1,1).
- `NV/view.rs:4303` shift at line 25.5: 10pt high -> 5 - 0.35em; as high as the line or more -> 12.75 - 0.35em.
- `NV/view.rs:4316` `cid:`/`mid:` not loadable.
- `NV/math.rs` tests (:361, :435): seven common formulas typeset, marks stay in the box; `\frac{a}`, `{a`, 10000
  `{` -> none. Ours mostly has these (`packages/markup/formula_tests.blood:16,24,121,125`).

Attacks:
- A formula wider than the view inside a line (mixed caps at the text width, `mixed.blood:52`): it must clip or
  scroll, not spill. 10000 `{` and a 100 kB formula in a line.
- 500 formulas in one paragraph: hole names, `mixed` counts holes by a loop over earlier holes (quadratic,
  `mixed.blood:34-36`).
- Formula or picture in a right-to-left paragraph, in a table cell, heading, list marker line, link, footnote,
  and in a `<details>` summary; in a line cut by `lines`.
- Text containing a literal U+FFFC next to a real hole.
- Selection starting inside, ending at and spanning a hole; copy in all three formats; Select All.
- Search match covering a formula's plain text; reveal to it.
- Streaming: `$a` not closed, then closed (box appears, ids of later links stable); picture still loading when the
  view goes away; picture that fails; picture of 0x0 or 100000x1.
- Own node whose part draws nothing (hole of size 0); `wants` changing between updates.
- App colors with ranges inside a character, overlapping, past the end (ours must skip, not crash).
- A fence whose language is 10 kB long, or `../x`.

## 5. Order of work, each step lands alone
1. More languages (3.4). Smallest, only `packages/textview`.
2. Terminal code block and language label flag (3.6). Test with a terminal `Env` (`cell` set).
3. Formulas: terminal and unreadable-TeX forms; block size 16.5 and padding, if parity is wanted.
4. Holes in `flow.blood` plus `draw_flow` through `mixed`, with inline formulas as the first user. The largest step.
5. Inline pictures and inline own nodes on top of 4.
6. Missing `TextLook`s; "all below" after the theme package.
7. Gallery example for the syntax tree.
8. After "pictures": addresses through the loader, natural sizes, failed state.

Not possible or not verifiable on this machine:
- Holes on macOS, Windows, iOS, Android and web hosts: not built here; only GTK leaves room.
- Real formula looks depend on the fonts installed (STIX Two Math and the rest of `text_blocks.blood:140`); the test
  rig measures with its own ruler, so tests can prove structure and boxes, not looks. No nsh-equal KaTeX rendering
  without glyph drawing and shipped fonts.
- Kitty graphics or half blocks in a terminal: whether our console host draws pictures is unverified
  (`console/image.blood` exists).
- Screen reader reading of a formula in a line.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **Formulas, pictures and own nodes within a line are text only** (useful, missing). `the $\frac{a}{b}$ rate` shows as Unicode text ("a/b") where nsh typesets it in the line, and a copy gives that text where nsh gives `$\frac{a}{b}$`. `<img src=x.png height=20>` (a badge) shows only its alt text where nsh shows the picture. An app cannot draw an inline formula or node (TextPart.Formula and .Node are block only).
  nsh: crates/nsh-base/src/text_view/view.rs:2825-2860, 2937, 3298-3319. Ours: base/text_pieces.blood:274; packages/textview/flow.blood:143-147.

- **Display formulas are set larger than in nsh** (marginal, behaves differently). With text of 15, `$$x^2$$` is typeset at 18 points; nsh uses 16.5 (1.1 times the body size).
  nsh: crates/nsh-base/src/text_view/view.rs:1281. Ours: base/text_blocks.blood:145.
