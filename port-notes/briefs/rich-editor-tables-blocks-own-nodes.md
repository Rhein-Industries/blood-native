# Building plan: rich editor: tables, blocks, own nodes

Paths: `ours` are under the repository root (read from the fixed copy). `R/` = nsh `crates/nsh-base/src/rich_editor/`, `T/` = nsh `crates/nsh-base/tests/base/rich_editor/`.
Nothing here was compiled or run. "unverified" = I did not open or could not tell.

The audit (gap.py) is older than the tree. Much of features 1 and 2 is built. Start from section 1, not from the gap list.

## 0. Before you start

- Machine A, wave 4. The package "rich editor: commands, clipboard, suggestions" was started early (PORTING.md) and `for-others.md:173` says the visible editor does not yet use the new keyboard, pointer, clipboard and block-list functions of `packages/richtext`. It will change `rich_pointer`, `rich_key` and `rich_edit_menu`. Sync after it lands (`$S/landed.sh --wait w-rich-editor-commands-clipboard-suggestio`), then re-find line numbers in `base/rich_editor.blood`. No `early/` report existed when this was written.
- All files of base share one set of names: prefix new ones with `rich_`/`Rich` (`for-others.md:135`).
- A menu made with `menu_run` must not keep its model at the owner's id: use `v.beside(id, name)` (`for-others.md:136`).

## 1. What exists now

### Done (check it works, do not rebuild)
- Cells drawn with a tint when selected; drag and Shift+Arrow select cells: `base/rich_editor.blood` `rich_part` `.Cell` branch and `rich_pointer` :549; `is_among` :469. Tests `base/rich_editor_tests.blood:342`, `:370`.
- Merge, split, header row/column, add/delete row/column/table in the toolbar menu: `base/rich_toolbar.blood` `rich_table_commands` (about :249-260); test `rich_editor_tests.blood:186`.
- Merged cells laid out and drawn: `packages/prose/grid.blood` `place_table` :13 (uses `richtext.TableMap`); tests in `grid_tests.blood`.
- Copy of cells as tabbed text (test :342). Pasting cells in the model: `packages/richtext/table_paste.blood:246` `paste_in_table`. The view sends only plain text (`prose.Deed.Paste`, `editor.blood:126`); pasting cells as cells needs the HTML clipboard of the other package.
- Column width / row height by dragging a border: `Page.border_at` `grid.blood:203`, `Page.resized` :228 (row >= 16, column >= min_width, <= 4000, flips in right-to-left), preview `Page.set_resize` `page.blood:139`, commit in `rich_pointer` `.Up` (`rich_editor.blood` :549 ff.); hover bands `rich_borders` :365, reach 3.
- Grips of the cursor's row and column, press selects the line, drag moves it with a 2-point drop line: `rich_grips` :335, `rich_grip` :389. Sizes 24x12, bar 16x4, slop 4 (:327-331). Test `rich_editor_tests.blood:383`.
- Rows with a `height` attribute, table extras `cellMinWidth`, `resizable`, `lastColumnResizable`, `fullWidth` (`richtext/kit_specs.blood:180-188`; `prose` default is full width, `prose/editor.blood:36`).
- Block drag as a model: `richtext.Editor.press_handle` `pointer.blood:109`, `move_pointer` :131, `release_pointer` :163, `drop_beside` `drop.blood:81`, `block_target` :110, `BlockPlace` :6, `DIRECT_SLACK` 6 :14. `base` uses none of it.
- Decorations as a model: `richtext/decoration.blood:10-23` (Inline, Hidden, Glyph, Widget, Node), `DecorationSet` :93-168. The view draws only search matches and suggestions (`rich_found` `rich_editor.blood:286`; `Editor.decorations` `richtext/editor.blood:275`).
- Extensions as data: `richtext/extension.blood:9` `Behavior`, :36 `Extension` (nodes, marks, keys, input and paste rules). `prose.Editor.of(extensions)` `prose/editor.blood:79`, so an app can already add node types.

### Open
| # | Item | State |
|---|---|---|
| a | Wide tables scroll sideways | `column_widths` shrinks them instead (`grid.blood:77`, the last lines of it); page has `overflow_x = .Hidden` (`rich_editor.blood` `rich_page` :133 ff.) |
| b | Grips follow the hovered cell; grip press opens a menu; touch behaviour | missing |
| c | Stretched-last-column rule | missing |
| d | Block handle and drop line in the view | missing |
| e | Folding blocks (details) | missing entirely: no node specs (grep `details` finds only test data and Markdown) |
| f | App-drawn nodes | missing: unknown leaf draws `[name]` (`rich_part` `.Other`); unknown containers are stacked like plain blocks |
| g | App decorations | model only |
| h | Click and paste hooks | missing |
| i | Look per part and node | only `prose.Theme` (`prose/theme.blood:5`): sizes and colors |

## 2. How nsh behaves (open items only)

### a. Column tracks (`R/view/table.rs:190-229`)
- Sized column: `max(width, cellMinWidth)` px (`cellMinWidth` default 25, `:146-155`).
- Unsized, not full width: `fit-content(20rem)` (320, our `COLUMN_MAX`). Unsized, full width: `minmax(min-content, auto)`.
- Full width, all sized: last column `minmax(w, auto)`, so the table is never narrower than the text.
- Sized columns are NEVER shrunk. Too wide = the table scrolls on its own; text above and below does not move; the document does not change (`T/tables.rs:206`, `:275`).
- Rows: `minmax(height, auto)` or `auto` (`table.rs:237-261`).

### b. Grips and menu
- Which cell (`table.rs:944-960`): the hovered cell first (mouse; on touch platforms the pressed cell), else the selection's cell. No focus condition. Grips stay with the selection's cell when the pointer hovers elsewhere and leaves (`T/tables.rs:559`). Read-only: no grips (`T/tables.rs:1331`).
- Ours today: only `p.focused && is_in_table`, never hover.
- Column grip centred on the table's top border, clipped to the scroll viewport (`table.rs:806`); row grip on the viewport's left border (`:823`), so both stay visible when scrolled. Right-to-left: unverified in nsh; ours already mirrors the row grip.
- Priority on press (`table.rs:1103`): inner tables first, grips before borders. Borders: 3 points each side (`HANDLE`, `:45`); grips 24x12 (`:48`); slop 4 (`:51`); min row 16 (`:54`). Resize handles exist only on desktop.
- Press (`:1167-1197`): selects the row/column at once. Desktop: a gesture starts with `grip_press`. Touch: no drag at all, the menu is reported at once.
- Moved (`:1244` ff.): `hypot(dx,dy) >= 4` cancels the "press". A column move still ignores until `|dx| >= 4`. So a (3,3) wobble neither reports nor moves (`T/tables.rs:845`). Ours tests one axis only (`rich_grip`).
- Release (`:1364-1420`): not editable = nothing. `grip_press` = menu `{table: position before the table, row or column, bounds of the grip in the window}` (`:1205-1238`, type `R/view/mod.rs:265`); none if the table or line is gone. nsh leaves the menu to the app. Drop line at the target's left if `target < from`, else right.

### c. Stretched last column (`table.rs:177-188`, `:1376-1386`)
Full width, last column, all others sized, and it is unsized or drawn > 0.5 wider than its width: narrowing it by drag saves nothing; widening saves. Commit a width or height only if `value != start`. Examples in `T/tables.rs:275`: all sized then +50 on column 0 gives 150; stretched last -30 keeps 100, +30 saves more than drawn+20; 500+500, narrow by 50 gives 450; 300x3 scrolled, drag column 1 by +20 gives 320.

### d. Block drag (`R/view/controller.rs`)
- nsh has NO built-in handle. `session.drag_block(pos, point)`, `drag_to(point)`, `end_drag()` (`R/view/session.rs:693-703`); the app draws the handle in `content_layer` (scrolls with the document, takes no press itself).
- `drag_block` (`controller.rs:3408-3468`): editable only; any block, tables too, never inline. Inside a selection over >= 2 siblings carries them all; a single block becomes a node selection. Takes the pointer from any table gesture. One drop = one undo step.
- Target (`:3509` ff., `block_drop` `:3637`): innermost block containing y, before/after by half, else nearest with 6 (`:84`) in favour of a place that takes it unwrapped; next to a list an item joins it. Our `block_target` already does this.
- Drop line (`R/view/render.rs:2953-2988`): inside text, a caret-shaped bar; else a horizontal line as wide as the block, 1.5 high (`CARET_WIDTH` `:49`), centred on the edge, color = foreground.
- Edge scrolling (`crates/nsh-base/src/autoscroll.rs:8-43`): tick 16 ms, zone 16 (at most viewport/4), speed 12 to 64 per tick, ramp over zone+80.
- The demo's handle (`examples/gallery/demos/BlockEditorDemo.tsx:799-850`): drag starts after `hypot > 4`; a ghost with the block's text (80 characters then an ellipsis); horizontal travel >= 32 sinks/lifts a list item after the drop; a tap opens a block menu (menu contents unverified). Demo also has Mod-Shift-Up/Down (move block), Mod-D (duplicate), block-run selection: app code, not the library.
- I found no headless test of `drag_block` in nsh.

### e. Details
- Nodes (`R/details.rs`): `details` (content `detailsSummary detailsContent`, group block, defining, isolating, attr `open` default true, HTML `<details open>`), `detailsSummary` (inline*, defining, `<summary>`, context `details/`, priority 60), `detailsContent` (block+, defining, `div` in `details/`, priority 60). `details.rs:52-115`. Not in the starter kit (`R/extensions/kit.rs:1217`).
- Drawn (`render.rs:540-600`): row of marker U+25BE open / U+25B8 closed (muted foreground), gap 4, then the summary; content below only when open. The marker is a button, name = summary text or "Details", with expanded state.
- Fold is view state per block, starting at the attribute (`controller.rs:1019`): not an edit, no undo, works read-only (`T/details.rs:72`, `:86`).
- Closing with the caret inside moves it to the end of the summary (`controller.rs:3348`; `T/details.rs:95`: 8 to 4). Arrows never enter closed content (`:131`); nested closed: caret goes to the outer summary (`:149`: 12 to 3).
- Backspace (`details.rs:186-245`), keymap priority 200: caret at offset 0, in the summary or first content block, and the fold holds no text and no leaf other than empty textblocks: delete the fold; if the block before ends in a textblock the caret goes to its end, else into a paragraph at the fold's place.

### f. App-drawn nodes (`R/view/node_view.rs`)
- `NodeView`: `create`, `update(node, decorations) -> bool` (false = remake), `editable_content_slot() -> bool` (false = atom; true = the app draws around the editable children), `select`/`deselect`, `handle_event -> bool`, `destroy` (`:176-225`). Events `Press{at, click}` and `Key` (`:28`). Context gives position, node, selected (`:41`). A node view never changes the document itself.
- Mark views: `create(mark, text)` (`:232-236`).
- Tests: `T/mod.rs:681` atom renders; `:695` inline one follows position and selection; `T/node_view_presses.rs` (press selects the node, small wobble keeps it, drag out selects text).

### g. Decorations
Inline attrs (with inclusive start/end), replacement (hide, or one other character), widget with side, node attrs (nsh `R/state/decoration.rs`). A widget takes width in its line but no document position; only inside a textblock; deleting the character on its side drops it. Tests `T/view_features.rs:882`, `:944`, `:1785`.

### h. Hooks (`R/state/plugin.rs:129-469`)
`handle_key_down`, `handle_text_input`, `handle_paste`, `handle_click_on` (per ancestor, innermost out, with `direct`), `handle_click`, double and triple, `handle_drop`, `transform_pasted(_text,_html)`, `filter_transaction`, `append_transaction`, `decorations`, `node_views`. First plugin returning true stops; transforms chain. Order on press: node view's `handle_event`, then plugin hooks, then default. Paste: transform html/text, parse, `transform_pasted`, `handle_paste`, else replace (controller.rs, around :2822-3023, line numbers unverified).

### i. Parts (`R/view/parts.rs:27-203`)
root, content, caret, selection, placeholder, gap_cursor, drop_cursor, task_checkbox, task_checkmark, focused_node, composition, selected_node, bullet_marker, ordered_marker, selected_cell, table_grip, table_resize_handle, table_drop_indicator, selection_handle(+start/end), and `nodes`/`marks` maps keyed `heading` or `heading[level=1]` (attribute key applies after the type key). Each has a class and an inline style. Bullets cycle by depth, ordered 1. a. i. Tests `T/mod.rs:926`, `:1196`; `T/tables.rs:659` (a header cell's own style beats the theme's background).

## 3. The form in our library

### a. Wide tables
- `grid.blood` `column_widths`: delete the final "too wide" scaling. Sized stay as set; unsized already start at `least` and grow to `most`.
- Each too-wide table needs its own sideways scroll, as `draw_table` does (`base/text_blocks.blood:202-209`: `overflow_x = .Scroll`, `overflow_y = .Hidden`, `.Scroll(ScrollAxes { x: true, y: false })`, then `v.scroll_of`). In `rich_parts` open one node per such table (key from its position) and draw the table's parts, cell tints, caret, selection boxes, search marks, grips and bands relative to it.
- Everything that maps place to document must add the offset: `Page.hit`, `border_at`, `line_near`, `caret`, `selected`. Do it in ONE place: keep the offsets in the `Page` (`Page.set_scrolls(table, x)`), or convert in the view before and after. Reveal the caret sideways too (`rich_reveal` :251 is vertical only). Edge scroll while selecting/dragging must do x.
- Risk (unverified): inner scroll node versus the page node's `WANTS_POINTER` and `leave_ways(.Any)` (`rich_page`), and wheel passing up for vertical scrolling. Try this first, alone.

### b. Grips and menu
- Hover: `v.pointer_at(page_id, hover: true)` (`native/gestures.blood:235`) hears the mouse over the page and its children; keep `hovered_cell: Option<u64>` in `prose.Reader` (`prose/reader.blood:32`). On touch use the last tapped cell.
- `Moving` (`reader.blood:22`) keeps press x and y; test `hypot >= 4` for "was a press", keep the one-axis rule for moving. No drag on touch.
- Menu: built in (the editor has its own toolbar and menus) from `rich_table_commands`, filtered by axis; open with `menu_run`, model at `v.beside(id, "table-menu")`. See question 1.

### c. In `rich_pointer` `.Up`: skip the command if the column is stretched and `now.size < r.was.size`. Needs `Grid` to say whether the table is full width and which columns are sized (`grid.blood` `Grid`, filled in `place_table`).

### d. Block handle
- Places: `Section` has parts for leaves only; lists, items, quotes and details have no box. Record `(from, x, y, w, h)` for every block in `place_block` (`page.blood:212`) as `Section.boxes`, mirrored in right-to-left like `parts` (`section_of` :189). `Page.places() -> Vec<richtext.BlockPlace>`, and `Page.block_at_y`.
- Draw the handle in `rich_page` for the hovered block (list item, else top-level block), in the left pad (right in rtl). Option `RichEditorOptions.block_handle: bool = false` (question 2); with a `pad` under about 24 there is no room: widen it when on.
- Drag: the view holds `Option<richtext.PointerDrag>`-like state in `Reader`; `press_handle`/`move_pointer` take `mut Editor`, and the view must not change the document, so compute on the model in the view (copy) or factor `blocks_beside` + `block_target` into functions on `EditorState`. Send a new `prose.Deed.Drop { slice, insert, source }`, applied with `EditorState.plan_drop(slice, insert, true, .Some(source))` (`drop.blood:19`). Refuse if the source changed meanwhile (`is_still_there`, `pointer.blood`; test `pointer_tests.blood:125`).
- Drop line: as `rich_grips`' "drop" node, `NO_POINTER`, `c.foreground`, 1.5 high. Edge scroll as `rich_drag_on` :661 (ours: 40 ms, clamp 40; nsh values in 2d; keep ours for consistency unless the commands package changed them).

### e. Details
- `packages/richtext`: `pub fn details_extension() -> Extension` beside `mention_extension` (`kit.blood:177`), `NodeSpec` fields at `spec.blood:33-63` (has `defining`, `isolating`), `HtmlRule.context`/`priority` (`html_rule.blood:61-65`). Backspace command + key binding `priority` 200. Add it to `prose.EditorOptions.extensions` (`prose/editor.blood:41`) behind an option (question 3). HTML round trip; Markdown: today `<details>` reads as two paragraphs (`richtext/markdown_tests.blood:150`), check what writing gives.
- Fold state: `Reader.folds: Vec<(u64, bool)>`, positions mapped through edits (or keyed by node identity; unverified which is cheap). `place_block`: `details` = marker part (new `PartKind.Fold { open }`, 16 wide, as `.Check`) + summary indented, content only when open. `Page.update` reuses sections whose node is equal (`page.blood:159`): a fold change must set `is_guess`, as `set_resize` does (:139).
- Hidden content: caret moves (`rich_move` :767), `hit`, `beside`, `selected` and find must skip it. Easiest if the closed content has no parts; then check `Page.spot_near` (:768) sends the caret to the summary end and that keys send a `Select` there.

### f. App-drawn nodes
- Follow the trait form of `base/text_view.blood:214-240` (`TextParts { wants, draw -> PartDrawn }`, `text_view_with`): `pub trait RichParts<Msg> { fn wants(s, name: str) -> bool; fn draw(s, mut v: native.View<Msg>, part: RichPart) }`, `RichPart { name, attrs, pos, selected, width }`, and `rich_editor_with(v, key, doc, parts, o, send)`; `rich_editor` calls it with a usual impl.
- Height: the app's node is as high as it draws. Measure with `v.size_of` and feed back like images (`rich_picture` :481, `Page.set_image_size` `page.blood:127`): `Page.set_node_size(pos or key, size)`. Key sizes so that equal nodes do not collide (two equal atoms have equal content).
- Only nodes drawn: mount what is in view (`m.page.between`), so app state for a node must live in the app or in attrs.
- Atom first; "editable slot" (app frame around editable children, e.g. a callout) second: give it insets `(left, top, right, bottom)` that `place_block` adds, and draw the frame behind.
- A press on the node selects it (model: `pointer_tests.blood:62`); controls inside must win over the page's pointer (as `.Check` does).
- Inline atoms already show their leaf text; custom inline drawing and mark views: leave out, say so.

### g. Decorations
- Keep the app's set in `richtext.Editor` and map it on every dispatch: `editor.add_decorations(items)`, `remove_decorations`; merge in `Editor.decorations()` (`editor.blood:275`). An option on the component would not follow edits.
- Draw: Inline with attrs `background`, `color`, `underline` (document these names; wavy underline for spelling depends on what `style.TextStyle` has, unverified); Node: background and border around its box; Hidden/Glyph: in `lines_of`; Widget: needs a reserved width inside a line (`prose` line breaking) and then `RichParts.draw`. Widgets are the hard one: last step.
- Comment threads: the app needs the place: `rich_anchor` :40 already gives one position.

### h. Hooks
Blood closures cannot be kept, so no plugin objects. Send events instead: keep `send: (prose.Action) -> Msg` and add options `on_press: bool`, handled in a second function, or widen with `rich_editor_events(v, key, doc, o, send: (RichEditorEvent) -> Msg)` where `enum RichEditorEvent { Edit(prose.Action), Press { pos, node: str, clicks, mods, direct }, Paste { text, html }, Drop {..}, TableMenu {..} }`. "Handled" cannot be answered back: an app that wants to replace a paste must get the event INSTEAD of the default (`o.own_paste: bool`). Key hooks exist as `Extension.keys`; transforms of typed text as input and paste rules. `filter_transaction`/`append_transaction`: only as new `Behavior` data; skip, and note it in the report.

### i. Looks
- Paint-only parts: `RichEditorOptions.looks: RichLooks { content, caret, selection, placeholder, gap_cursor, drop_cursor, task_box, task_tick, marker_bullet, marker_ordered, selected_node, selected_cell, grip, resize_handle, drop_line }`, each `style.Style {}`, applied with `.with` after the base look (order as `base/tree.blood`, see the classes brief).
- Looks that change measures (box, padding, border, margin per node, `heading[level=1]`) belong in `prose.Theme`, because layout needs them and `Page.update` compares the theme: `Theme.nodes: Vec<(str, BlockLook { pad, margin_top, margin_bottom, background, border, radius, size, weight, color })>`, key `name` or `name[attr=value]`. Marks: `(str, style.TextStyle)` in `lines_of`.
- Classes on parts: the classes package is another one (wave 2); do not wait for it.

## 4. Tests worth having
Ours go in `packages/prose/grid_tests.blood`, `packages/richtext/<topic>_tests.blood`, `base/rich_editor_tests.blood` (helpers `rich_letter`, `rich_point`; page size in tests: see the top of that file).

From nsh:
- `T/tables.rs:206` 7 columns, long text, one width 118 -> last column off view; scrolling shows it; paragraph above unmoved; document unchanged.
- `T/tables.rs:275` full width and stretched-last cases (numbers in 2c).
- `T/tables.rs:441` handles follow a table inside a quote while scrolled.
- `T/tables.rs:559` hover moves grips; leaving returns them to the selection.
- `T/tables.rs:796` press without drag on column grip 0 -> event (no row, column 0) and the column selected. `:820` past slop -> column moves, no event. `:845` (3,3) neither; (2,2) is a press. `:877` touch tap reports.
- `T/tables.rs:1331` later tables show grips; read-only shows none.
- `T/details.rs:37-62` open shows both, closed the summary only, marker toggles, summary editable.
- `T/details.rs:72` fold then Ctrl+Z does nothing. `:86` read-only folds. `:95` caret 8 -> 4. `:131` Right stops at summary end. `:149` 12 -> 3.
- `T/details.rs:225-281` Backspace: empty fold goes (also from the body); a rule or text keeps it; only fold leaves an empty paragraph.
- `R/details.rs:348` block put in a summary goes after the fold; `:386` in content stays; `:429` HTML round trip; `:475` nested keeps its own summary.
- `T/mod.rs:681`, `:695` own node drawn, follows position and selection.
- `T/view_features.rs:944` a decoration follows edits; `:882` caret steps over a widget; `:1785` hidden and substituted text.

Attacks:
- Table 50 columns x 500 rows: layout time; `TableMap` caps slots at 1<<20.
- Right-to-left wide table: scroll starts at the right; grips, bands, drop line, `resized` sign.
- Table or row removed (undo, app edit) while a border or grip is held or its menu is open: nothing happens, no crash (positions in `Resizing`/`Moving` are stale).
- Block removed while dragged; drag onto itself; drag a list's only item; drag into its own content; drag a table into a cell.
- Fold closed while composing, while a selection crosses it, while a drag selects across it; Delete at the summary's end; paste into a closed fold.
- Own node of height 0, huge, or changing height every draw (must not loop); two equal own nodes; node removed while its control has focus.
- Decoration past the end of the document, empty range, two widgets at one position.

## 5. Order of work (each lands alone)
1. Sideways scroll of wide tables + stretched-column rule (a, c). Riskiest mechanism, do first.
2. Grip hover, slop, touch, menu (b).
3. `Section.boxes`, block handle, drag, drop line (d). Model is ready.
4. Details: extension, keys, HTML; then layout, marker, fold, caret rules (e).
5. Own atom nodes through `RichParts` (f), then editable slot.
6. Looks: `RichLooks`, then `Theme.nodes` (i).
7. Events for press, paste, drop (h).
8. Decorations: inline and node, then hidden/glyph, then widgets (g).
Gallery page `examples/gallery/rich_editor.blood`: add a wide table, a fold, one own node, the handle. New files with nsh behaviour start with the port header (PORTING.md).

Not possible or not verifiable on Linux: touch behaviour (only through `Env.touch` in the test rig); Android/iOS platform differences; feel of edge scrolling, hover and cursors needs a real window; screen reader names of marker and grips; other hosts need `WANTS_TEXT` before typing works at all (`for-others.md:140`).

## Questions for the builder
1. Grip press: built-in menu (suggested) or an event to the app as nsh does? Both is possible with step 7.
2. Block handle: built in behind an option (the package asks for "blocks dragged by handle") or only a session-like API plus a demo as nsh?
3. Details in `prose.EditorOptions` by default? nsh: not in the starter kit.
4. Fold state: view only (as nsh) means two views fold separately and saved HTML keeps the old `open`.
5. nsh's docs say pasting cells is not ported in one place (`docs/dev/rich-editor.md`, Tables model) and describe it in another; ours has the model, so wire it when HTML paste lands.
6. Parts list of nsh says the caret is 2 wide, `render.rs:49` draws 1.5; take 1.5 unless the gallery shows otherwise.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **Block images that do not fit where the split puts them are not moved on** (marginal, missing). With a node type that holds exactly fixed textblocks (nsh's details summary, or an app's own), JSON with an image in that textblock: ours gets .None from create_and_fill and leaves the node unsplit, so the image stays inside the text and the document fails the check. nsh's moved_on puts the image in the next place that takes it. The built-in kit has no such node yet.
  nsh: crates/nsh-base/src/rich_editor/formats/block_image.rs:99. Ours: packages/richtext/block_image.blood:47.

### Decided on 25 December 01:30 UTC

Which alignment a document stores: see the entry of that time in for-others.md. If the branch before yours has not done it, it is yours.
