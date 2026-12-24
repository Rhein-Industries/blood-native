# Building plan: components: terminal forms, words, windows

Slug `components-terminal-forms-words-windows`, wave 6. Goal: components look right in a terminal, speak every language, use several windows.
Paths: `nsh:` is relative to `scratchpad/nsh/src`, `b/` is `nsh:crates/nsh-base/src/`, everything else is our tree (read copy at 29d30ff).
Nothing was compiled or run. "(unverified)" marks what was not checked in the code. Our tree moves; check before you rely on a line.

## 0. Start here

- Dependencies in package.py: "components that move", "touch and readers in drawn editors" (also edits base/{terminal,selectable,text_}* and packages/termview), "core: windows, popups, embedding", "languages in the app". Read their briefs in `scratchpad/briefs/` and see what reached the trunk before you start.
- No report for "languages in the app" was found in `scratchpad/early/` or `reports/`, and base uses no i18n. `packages/i18n` has no dependents in packages/base/native/console.
- Terminal test: `env.is_terminal()` (native/cells.blood:6), cell size `env.cell_size()` (:9). Rig tests make one with `native.Env { cell: layout.Size { w: 8.0, h: 16.0 } }` (base/checkbox_tests.blood:142, base/hover_card_tests.blood:107).
- Our terminal host is `console/`. Much of nsh's "terminal form" is done there for all boxes and icons, so look at what console paints before adding a branch in base.

## 1. What exists already

Done (do not redo):
- Checkbox, radio, switch marks: base/checkbox.blood:81-82, base/radio.blood:63-64, base/switch.blood:72-73.
- Spinner as one character: base/loading.blood:26. Number input buttons in a row: base/number_input.blood:75.
- One-row options in lists: base/option_rows.blood:19-20. Tooltip without rest delay, hover card, choice, menu bar, divider: base branches exist.
- Tree rows one cell high: base/tree.blood:105 (branch), dock bar 2 cells and handle step of one cell: base/dock.blood (branches near :190, :410).
- Resizable handles one column, moved by keys column by column: packages/panes/group.blood:115-116, :331-334; test console/components_tests.blood:56. Dock tabs on one row with drop mark: :73.
- Icons as characters: console/icon.blood:12-18 (X, CHECK, chevrons, arrows, ellipsis, menu, grip, circle, star). So the audit's "icons become braille dots" is out of date for select, menu, tree, chips. Other icons are dropped.
- Native slider/progress controls as `━`/`─`/`●`: console/paint.blood:379-392. Scroll bars `┃`/`│`: console/paint.blood (~:494-520).
- Announce texts on the last row: console/notice.blood:9 (1500 + 50 per char, 2000..8000 ms).
- Dock: tab dropped outside reports `DropOutside { panel, at }`: base/dock.blood:~297-303, packages/docks/live.blood:24, :37; test base/dock_tests.blood:289-293.
- Update prompt drawing and state: base/updater_prompt.blood, packages/updater/prompt.blood (stages, presses, actions), gallery examples/gallery/updater_prompt.blood:12-29.

Not done: `is_terminal` appears in none of base/{menu_panel,select,combobox,date_picker,calendar,pagination,otp_input,accordion,progress,tabs,toolbar,toast}.blood nor text_*.blood. No shared place for default words. No window opener for tear-off or update prompt. Terminal view is tied to `vt` (packages/termview/view.blood:74).

## 2. nsh behavior, feature by feature

### 2.1 Constants (b/terminal.rs, lines 388-473)
`[✓]` `[ ]` `[–]` checkbox; `[●]` `[ ]` radio; switch = checkbox. `◆` area picked, `│` color thumb, swatch 4 spaces, mark gap 1 cell.
Slider `─` track, `━` fill, `●` thumb. Progress `━` full, `─` empty, segment 4 (:423-428).
Trigger arrow ` ▾` (:431), clear ` ×` (:434), submenu ` ›` (:436), menu `✓` `●` blank (:439-444). Dividers `│` `─`, rule `─`.
OTP `·` empty, `●` masked (:455-458). Quote `▎`. Disclosure `▸ ` `▾ ` two blanks for leaf (:466-471). Tree indent 2 (:473).
Mark slot 3 cells (:293). Accent hsla(217/360, 0.91, 0.6) (:219).
`track_cell(f, n) = round(f*(n-1))`, NaN -> 0 (:514). `progress_bar`: round(f*n) heavy (:540). Indeterminate: seg=min(4,n), at=step % (n+seg), filled when cell+seg>at && cell<at (:560).

### 2.2 Select, combobox, date field
- One-row band. Content: chosen titles, else placeholder (muted); app's own `trigger` replaces it. Marks sit over the band's end, absolute, right aligned (b/terminal.rs:268-289): optional `×` slot (only while there is a value and it is clearable), then `▾` slot; each 3 cells, total 3 or 6 (:330). Own trigger must leave those cells free.
- Muted; accent while trigger focused, list open, or pointer over them (select.rs:898-900: lit = !disabled && (focused || shown)). Never a Tab stop; arrow press toggles the list; hidden from readers.
- List opens below (never covering, select.rs:806-813). Trigger as wide as the select (test terminal.rs:1685). Menu list at least as wide as widest row (listbox.rs ~1340-1420, unverified line), header rows bold muted, a rule under the search field when searchable (`rule_line`), no renderGroup/renderItem.
- Combobox (combobox.rs:384-389): input one row, as wide as the room left, then `×`, `▾`; rows full width; no own item renderers.
- Date picker (date_picker.rs:1080): same band with clear and arrow at end (test nsh:crates/nsh-base/tests/base/date_picker.rs:1250).

### 2.3 Tabs, pagination, calendar, code entry
- Tabs (tabs.rs:180-191): a row, 2 cells apart, no indicator, selected bold, app classes for indicator ignored.
- Pagination (pagination.rs:341-362 styles off; :470, :542): words "Previous", page numbers, `…`, "Next" (the component's labels default to `‹` `›` unless the app gives words; unverified), current page banded, 2 cells apart. Test terminal.rs:1516: x("1")-x("Previous") = (8+2)*8 px, pages 3 cells apart, "Next" 4 cells after "24".
- Calendar (calendar.rs:1767-1780): day column 2 cells right-aligned, 2 blank cells between columns, month 26 cells wide (7*2+6*2), months 2 blank cells apart, today bold, outside-month days muted, selected days banded, `‹ ›` text arrows. Month/year views centered in the month's width, years 4 a row (:98, normal 5), months 3 a row (:93). Test terminal.rs:1482.
- OTP (otp_input.rs:353; docs components.md "In a terminal" at :655): cells in a row, field one cell on the middle of the active cell so the terminal cursor shows, `·` muted empty, `●` masked, no blink animation (:245). A bordered cell without fill is a 3-row framed box, next cell's line accent. Test terminal.rs:1636 (2 dots, 2 slots).

### 2.4 Menus, accordion, tree
- Menu item (menu.rs rows; fitted = !terminal at :2271): title from row start; check `✓` / radio `●` at row end (blank when unchecked, so marks line up), submenu ` ›`; separator is a full-width rule line (:3666).
- Accordion (accordion.rs:213, :293): `▸ `/`▾ ` leads the title; panel indented 2 blanks, 1 cell gap. A trigger with its own mark gets no lead (test terminal.rs:566).
- Tree (tree.rs:1173): 2 cells per depth, `▸ ▾`, two blanks for a leaf. Test terminal.rs:262.

### 2.5 Slider, progress, scroll bar, handles, toolbar
- Slider (slider.rs:724-735): drawn on a cell grid; a focused key step is one change+end each (no key release). Vertical: a `│`/`┃` column (components.md table).
- Progress (progress.rs:83-135): one row; heavy line in indicator color (else accent) then light; indeterminate segment moves 1 cell per 120 ms, only while indeterminate; reduced motion: static `progress_indeterminate(n, 0)`.
- Scroll bar: none of the component's own (scrollbar.rs:561); the host's.
- Resize handle (resize_handle.rs:259-292): `│`/`─`, muted, accent on hover/drag/focus, focus stop, arrows along its axis move one cell (each a whole drag). A pointer-only handle (table columns) is blank until hovered.
- Toolbar separator (toolbar.rs:125-142): horizontal bar: a `│` cell in border color, invisible when it starts a wrapped row; vertical bar: a rule line.

### 2.6 Toasts (toast/stack.rs:163-172, :330-385)
- Only the newest toast shows, on the viewport's bottom row whatever the stack's position; others stay mounted hidden; nothing stacks, moves or animates; a newer one takes the line.
- The stack takes no cell. The row stays mounted while the stack is (even empty, invisible) so the root's bottom safe area of one cell stays (website/docs/tui.md:248-255, :335); toasts do not make content jump.
- Escape closes, only while it holds a toast and close_on_escape (default on); not the Android back button. Timeouts and toast buttons work as usual.
- Status line (b/status_line.rs:16-20, :39-69, :76-100): only toasts claim it; the newest claim shows. The row is an overlay at left/right/bottom 0, one cell high, theme background (covers what is under it), pointer passes its empty parts (BoxNone), never framed.

### 2.7 Markdown (b/text_view/view.rs)
- Blocks one blank row apart, no margins; inside lists none (:1188-1205 area, `block`). A rule is left out entirely with its blank row (:3495-3506).
- Heading (:1345-1375): plain bold text, no `#`; h1,h2 accent, h3 foreground, h4+ muted; h1 only followed by a `─` rule line.
- Quote: `▎` bar in accent, 1 cell before muted text. Alert: one tinted band, 1 cell padding, no extra rows, icon bold in its color (`i ✓ i ! !` for note/tip/important/warning/caution) then text; left line in color when there are no bands.
- Lists: bullets `• ◦ ▪` by depth (:3509); ordered "1. " right aligned; task `☐ `/`☑ ` (:1475), checked in accent.
- Code (:1975-2015): band, 1 cell each side, as wide as the longest line up to the text width, muted background; language ` ts ` bold inverted above, unless the app names it.
- Math: unicode text (tex_text), display math in a band. Footnote ref `[1]`.
- Table (:2036-2150, :3407-3483): `┌─┬─┐ │ ├─┼─┤ └─┴─┘`, 1 cell padding each side, header bold; widths = widest line per column (min 1), spans add `3*(span-1)`; if wider than the view, narrow the widest column (ties: leftmost) a cell at a time to min 6, then scroll horizontally. Tests terminal.rs:981, :1013, :1056.
- Images drawn, alt where impossible. RichEditor markers likewise (components.md table, unverified). DataTable titles `↑ ↓ ↕`, no lines between, handles not Tab stops (tests data_table.rs:722, :807, :1154).

### 2.8 Words
- nsh itself does not translate component defaults (no i18n use in nsh-base); its i18n only covers state words for readers and system menus. So this goes past nsh; website/docs/i18n.md:82 is the audit's source.
- Our existing pattern: per-component structs with English defaults (`words: XWords = XWords {}`): DateWords base/dates.blood, TextWords base/text_view.blood (near :85), WindowWords, CarouselWords, DiffWords, ColorWords, EmojiWords, DragWords. Looked-up pattern: `menus.Labels.for_locale(v.locale(), os)` (packages/menus/labels.blood:19, with tag fallback then English).
- Literal defaults in option structs (grep `pub [a-z_]+: str = "`): alert.blood:18, breadcrumb, combobox, command, data_table, dialog:27, diff_thread, diff_view, dock, editor, editor_panels, emoji_picker, list, loading, menu_bar, nav_stack, number_input, pagination, resizable, rich_toolbar, scroll_area, select, sheet, shortcut_input, shortcuts, sidebar, split_view, status_line, tabs, terminal, text_input, title_bar, toolbar, toast ("Notifications"; "Close" near :245).
- Words written inline, easy to miss: base/select.blood:55 "Clear"; updater_prompt.blood (all sentences from about :62); editor_panels ("Find", "Replace", "No results", ...); editor.blood "Line x of y, column z"; rich_toolbar block names and link/image fields; color_parts channel names; label.blood:83-104 key names.
- i18n data languages: de en es fa fr hi id it ja ko nl pl pt ru sv th tr vi zh (19; no ar/he). Translations API: packages/i18n/translations.blood (add_file, translate, lookup_choice, `%{name}` fill; missing key gives "<tag>.<key>"), Messages has set_locale, component_locale, right_to_left.

### 2.9 Windows
- Tear-off (website/elements/dock.md:239-262): desktops only; tab released outside the area's window changes nothing in the layout and reports panel + screen point (null on Linux). The app opens `Window.open(.., id "panel-<panel>", at screenPoint if any)` and removes the panel (`removePanel`). Nothing reported inside a Dialog, in a locked area, on other platforms; full screen has no outside; no drag between windows.
- Update prompt in a window (b/updater_prompt.rs:1-75): window id "nsh-updater", title "Software Update", not resizable, not minimizable/maximizable, title bar hidden (content draws it), width 560, height 540 with release notes, else start 200 and size to content height. If the window cannot open, return false and the system alert is used. `install()` registers it as the update presenter. Progress text "X MB of Y MB", MB = bytes/1e6 with one decimal.
- Menus that do not fit: in nsh every desktop overlay (menu, popover, select list, tooltip) is a popup window that reaches past the app window (website/elements/overlay.md:176-184); on Linux the compositor flips/slides; on X11 without compositor, and on other platforms, stays inside and slides back. `MenuButton` is the system menu (website/elements/menu.md:547-604; web opens nothing). No "switch to system menu only when too big" rule was found. This depends on core windows' popup surfaces and system context menus.

### 2.10 Own emulator (b/term/emulator.rs, 204 lines)
- `TerminalSize {cols, rows}` default 80x24, each at least 1. Colors Indexed | Rgb. Style fg, bg, bold, dim, italic, underline, strikethrough, inverse, hidden. `TerminalLine {runs of (text, style)}`, `TerminalCursor {col,row}`, `TerminalModes {application_cursor, bracketed_paste}`, events `Title, Bell, Reply(bytes)`.
- Trait: feed, resize, line_count, line(i) (empty past the end), screen_size (default None), cursor (None hidden), cursor_position (default cursor else 0,0), take_events, modes (default). Factory (size, scrollback) provided by context; default VtEmulator.
- term/mod.rs ~:323: screen size = emulator's or the requested; write: feed, take_events, revision+1, Title -> TitleChange, Bell, Reply -> send (also when read only).
- So a foreign emulator gets lines, cursor, two modes. No mouse reporting, no scrollback search, no kitty, no selection state of its own.

## 3. Form in our library

### 3.1 Terminal helpers
New `base/cells.blood`: `priv fn cell_of(env) -> Option<layout.Size>`, `priv fn trigger_marks<Msg>(mut v, clear: Option<str>, lit: bool) -> TriggerPress`, mark constants. Model: `terminal_mark` used by checkbox/radio/switch (find it next to them) for how text marks are drawn and colored. Readers still get the button from the real node (make marks `hidden: true`, keep the clear button's label).
Host/core split: all forms are ordinary nodes and text; nothing new on the wire. Character choice for icons stays in console/icon.blood. Keep widths in multiples of `env.cell`.

Per component (decide base vs console):
- select.blood/combobox.blood/date_picker.blood: in terminal, no padding/border box, content row one cell high, then `×` slot and `▾` slot of 3 cells; muted/accent. Skip match-cover in popup (popup.blood already never covers).
- tabs.blood (:270-320): gap = 2 cells, no indicator node, selected text bold, height = cell.h, no track padding. tab_row(TabsKind) variants must all collapse.
- pagination.blood (pager/page_row, about :80-200): words instead of chevrons, gap 2 cells, current page a band.
- calendar.blood (calendar_cell; CALENDAR_MONTH_GAP, WEEK_GAP): width 2 cells + 2 gap, row one cell, no 4 px gap, today bold, outside muted; year view 4 a row. Also used by date popups. Note our `calendar_cell` uses touch sizes.
- otp_input.blood: cells 1 row (bordered look: framed 3 rows), `·`/`●`, drop the 2 px caret view and use the field's caret.
- accordion.blood:94 uses `turning(.., CHEVRON_DOWN, .., 180.0)` (collapsible.blood:134): in terminal draw `▸`/`▾` text first, indent panel 2 cells. Today console shows `▾`/`▴`.
- menu_panel.blood (~:345-358): marks column moves to the row end; radio is a 7x7 box (console glyph unverified, use `●` text); submenu `›` (console shows `▸`).
- progress.blood (bar_look :145, heights 4/8/12): one cell row of `━`/`─`; step 120 ms via `v.wake`, none when reduced motion. progress_ring: spinner or percent (nsh has no ring form; unverified).
- slider.blood: rail boxes become light/heavy lines in console (fit.blood, "thin box to line") but heavy vs light and thumb `●` are unverified: paint a row and test.
- toolbar.blood:121-132: separator is size 1x20 with margins: one column in terminal, no margins.
- toast.blood: in terminal skip cards: show newest only, one row at `env.height - cell.h`, full width, same model (limit, duration, escape, action, close buttons as text). Safe area: the stack must reserve a row for content even when empty; how we reserve it (env insets come from the host) is not settled, see questions. status_line.blood:31 is the neighbour for a one-row bar. Card layout code is at toast.blood:~190-250.
- text_view/text_pieces.blood/text_blocks.blood: a terminal branch in draw_piece (:346), draw_heading (:383), draw_quote (:400, border-left 2px becomes `▎` text column), draw_list/draw_task (:434, :467: `☐`/`☑`), Rule (:365-370: skip, and do not count it for spacing), draw_code (text_blocks.blood:9-45), draw_table (:184: needs the cell fitting above as a pure function in packages/textview so it can be tested without a view), draw_notes (:523). Gaps: `p.em()` must give whole cells. Some blocks may already look acceptable: paint them first with console/headless.

### 3.2 Words
Suggestion: keep the XWords structs (public API stays) and add a locale lookup, as menus does:
- `pub fn XWords.for_locale(locale: str) -> XWords`, with data in one place: `base/words/<tag>.yml` embedded, or `packages/i18n` data with keys `base.<component>.<word>` ("one place" in the feature text: one YAML per language).
- Make option fields `words: Option<XWords> = .None` and resolve `o.words ?? XWords.for_locale(v.locale())`; loose `str` options like `placeholder: str = "Select"` need a sentinel ("" meaning default) or `Option<str>`. Both change call sites: decide once, apply to all.
- Plurals ("Show 20 more lines", counts) use `lookup_choice`; fill with `%{count}`. Arabic-style plural data not present.
- Base depending on i18n (yaml, toml) is new: check size and capability effect in package.blood (unverified). "languages in the app" may hand down a locale or message table; use it.

### 3.3 Windows
- Tear-off: base already reports. After core windows: a helper `dock_tear_off(panel, at)` in the app/gallery that opens a window with id "panel-<panel>", removes the panel from this layout. Exclude: locked dock, modal dialog, terminal (nsh does; ours checks only `outside env` at base/dock.blood:~299, locked stops drags at :192/:208; modal unverified).
- Update prompt: `updater` package or base: function opening a window 560 wide (540 high with notes) that draws `base.updater_prompt` (already "fills what it is put in"), with fallback to a system alert when windows cannot open. Today only `Cx.window` (GTK only, native/event.blood:436-442).
- Menus: nothing in base until core offers popup surfaces; then base/popup.blood `open_popup` asks for them and uses the placement the host reports back (today: clamps to env at popup.blood:58-74, menu_panel.blood:105-141).

### 3.4 Emulator
packages/termview: add `trait Emulator` with the nsh surface plus what the view asks of vt: view.blood:74 (field), :95 (new), :135-142 (feed, sync_output), :153 (events), :191-197 (scrollback), :235 (modes), :289-290 (resize); keys.blood (encode, kitty flags), mouse.blood, select.blood, find.blood, links.blood, lines.blood (22 uses of vt). Easiest cut: `lines.blood`'s `Line {runs, wrapped, links}` is already vt-free; make View generic `View<E: Emulator = VtEmulator>` over lines, cursor, size, title, modes; features a foreign emulator cannot give (mouse reporting, find, rich selection, kitty keys) turn off. I found no `dyn` use in the tree, so expect a type parameter through TerminalState (base/terminal_state.blood:149) and `base.terminal` (base/terminal.blood:61) (language support unverified).

## 4. Tests worth having

From nsh (nsh:crates/nsh-base/tests/base/), each: input -> expected.
- terminal.rs:116 marks: rows "[ ] Agree","[–] All","[●] Free", after presses "[✓] ..." (done; keep).
- :187 progress 0.3 over 4 cells "━───", 0.4 "━━──"; unit (b/terminal.rs:617, :639): indeterminate(6,2) "━━────", (6,7) "────━━", (6,10) "──────"; slider_track(5,1,3) "─━━━─".
- :214 slider: row of `─`/`━` with `●`. :262 trigger ` ▾`, tree "▸ ", "▾ src", "    lib.rs", "  README.md". :302 select: placeholder or own trigger, two arrows.
- :364 accordion lead and panel column; :566 own mark no lead.
- :591 markers "1. First","◦ nested","☐ Open task","☑ Done task","[1]"; :633 formula "16.7 ms"; :651 headings blank rows; :674 alerts 2 rows apart; :697 alert icon in band; :725 blocks apart, list items not; :745 quote bar, rule draws nothing; :849 only title ruled; :899 code band under language; :950 no label when named; :981 table narrows to 49 columns and wraps; :1013 spanning table through resizes; :1056 marker on first row.
- :1082 number input side by side; :1356 checkbox children keep column; :1453 command rows; :1482 calendar (x("9")-x("8") = 4 cells); :1516 pagination offsets; :1544 progress takes indicator color; :1636 masked OTP; :1685 select trigger as wide as select.
- date_picker.rs:1250 clear and arrow at band end; popups.rs:1625 tooltips at once; data_table.rs:807 sort glyph; dock.rs:1784 compact sheet rows.

Ours to add:
- Toasts in a terminal rig: three pushed -> one row at bottom with the last; Escape closes it, previous shows; empty stack keeps the row; 1-row window does not crash.
- Huge: 500-option select open in a 10x5 terminal; table of 40 columns; 10,000-char title in a band (truncated, marks stay); progress NaN, -1, 2; width 0, 1 and 2 cells (marks wider than band).
- RTL: band marks at the start side; tabs, calendar, table mirrored; `›`/`▸` become `‹`/`◂`; Arabic text in bands (GTK right-to-left issues are noted in for-others.md).
- Removed while open: select removed with list open; toast closed while pointer on it; dock panel removed mid-drag then released outside; update window closed during download; emulator swapped while selecting.
- Words: every XWords has every key in every language (one test walking the data); missing key falls back to English, not "de.base..."; plurals 0/1/2/5 (ru, pl); long German strings in a 40-column terminal.
- Emulator: a fake emulator with 0 lines, cursor None, line() past end, resize to 1x1, Reply while read only.

## 5. Order of work (each step lands alone)

1. base/cells helpers + select, combobox, date picker bands (with tests).
2. tabs, pagination, accordion, menu marks, toolbar line.
3. calendar, OTP, progress, slider (first paint in console, fix only what looks wrong).
4. toasts on the bottom row.
5. Markdown terminal form; table fitting as a pure tested function.
6. Words: decide the shape; then component by component; then translations (YAML for 19 languages). After "languages in the app".
7. Emulator trait in packages/termview (after "touch and readers in drawn editors" lands, same files).
8. Windows: tear-off helper and update window after "core: windows, popups, embedding"; popup surfaces for menus last.

Not verifiable or not possible on Linux:
- Screen position of a drop outside (GTK gives none, as in nsh); tear-off placement is the window system's choice.
- macOS/Windows behavior of system menus and popup windows, hidden title bar there.
- Terminal looks in real terminal programs (console/headless is what you can check); box glyph widths in CJK locales.
- Translations' correctness can be checked for completeness only, not quality.
- Terminal and windows do not meet: tear-off and the update window are desktop only.

Gallery: add pages or states in examples/gallery per component touched (PORTING.md), run through `scripts/gallery.py` rules.

## 6. Open contradictions and decisions

1. Progress glyphs: nsh docs/dev/components.md:672 says `█` with eighths and `░`; code (b/terminal.rs:423-426) and website/docs/tui.md say `━`/`─`. Follow code and tests.
2. Tooltip place: docs/dev/components.md:696 and the test name popups.rs:1625 say status line; the code (tooltip.rs:217-243, placement/align of the trigger; status_line.rs:16-20 has only toast claims) and website/docs/tui.md:250 put it next to the trigger. Follow the code (ours already opens at the trigger).
3. Where terminal forms live: base branch or console painting. Base where structure changes (bands, rows, marks); console where only the glyph differs.
4. Words API: `Option<XWords>` + `for_locale`, or a handed-down value from "languages in the app".
5. Toast bottom row safe area: who reserves it.
6. "Menus of the system when they do not fit": nsh has no such switch; does the builder mean popup windows past the edge (recommended reading) or system context menus?
7. Emulator: full-feature trait, or nsh's small surface with the extras off.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **No terminal form of the calendar and date picker in the base components** (useful, missing). nsh draws a cal-like month in terminals; the base calendar uses point sizes only.
  nsh: crates/nsh-base/src/calendar.rs:1750-1780. Ours: base/calendar.blood:139.

- **Terminal forms of the slider and code entry are not drawn** (useful, missing). The models offer Slider.cells/thumb_cell and Code.Cell.terminal_text; the views never use them.
  nsh: crates/nsh-base/src/slider.rs:1040. Ours: base/slider.blood:146-210; base/otp_input.blood:135-166.

- **The terminal view takes no other emulator** (marginal, missing). nsh's TerminalEmulatorFactory replaces the emulator; ours is fixed to vt.
  nsh: crates/nsh-base/src/term/emulator.rs:178. Ours: packages/termview/view.blood.

- **Terminal forms of the other controls are only partly there** (useful, missing). Trigger marks, disclosure triangles, menu marks, quote bars, one-row code entry and the like are listed in that package's features.
  nsh: crates/nsh-base/src/terminal.rs:184. Ours: base/.
