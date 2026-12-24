# Building plan: touch and readers in drawn editors

Paths: ours are relative to the tree copy `read/` (HEAD 29d30ff). nsh paths are relative to `nsh/src`;
`B/` means `crates/nsh-base/src/`. "Unverified" means not checked. Nothing here was compiled or run.

## 1. What exists now

The audit is older than the code. Core and some hosts already have much of the base.

Core and library
- Long press for any node: `View.on_long_press`, `View.long_press_at` (native/gestures.blood:51, :57); `View.leave_ways` (:149).
- Phone keyboard settings for drawn editors: `View.use_keyboard(id, Keyboard)` (native/fields.blood:139); `Keyboard {capitals, correct, spelling, ..}`, `Typing` (native/fields.blood:30-97). Sent as `BN_OP_TYPING` (desktop/host/bn_wire.h:25). No component calls `use_keyboard`.
- Screen reader text: `Access.text: Option<AccessText>`, `AccessText {text, skipped, from, to, caret, lines}`, `AccessLine {from, to, box}` (native/node.blood:290-314), encoded in native/wire.blood (`Out.access`, flag `ACCESS_TEXT` 0x100000), decoded in desktop/host/bn_wire.h:755-768. No base or packages file sets it (grep `AccessText`).
- `Input.Select {from, to}` exists for a reader moving the caret (native/event.blood:141). Editor, rich editor and terminal listeners have no `.Select` arm (base/editor.blood:260-290, base/rich_editor.blood:110-130, base/terminal.blood:228-236).
- `Command.TypeAt` asked by all three (base/editor_update.blood:153, base/rich_editor.blood:158, base/terminal.blood:164).
- `env.insets.keyboard` for a bar above the keyboard (native/surroundings.blood:21, :30).

Components
- Selectable text and text view (base/selectable.blood; text view uses the same `open_area`): finger rest selects a token (Context -> `.Hold`, :160; `Selection.hold`, packages/textview/selection.blood:107), two handles (`draw_handles`, :331; 44pt reach, 6pt gap, can cross), menu 20pt below the selection (:492), finger never drag-selects (:145). Tests: base/selectable_tests.blood:219, :230, :249.
- Code editor: finger scroll with glide, tap and double tap (base/editor_update.blood:545-565); long press selects the word and emits the app's `.Menu` event (:115-125). No handles, no own edit menu. Pointer drag past the edge scrolls (`pull`, :456; `step`, :587), mouse only. Readers get one line: role TextField, value = caret line +-1000 bytes, hint "Line N of M, column C" (base/editor.blood:209-222). Test base/editor_tests.blood:807.
- Rich editor: tap, double tap; a moving finger scrolls (base/rich_editor.blood:556-569); long press selects a word and opens Cut/Copy/Paste/Select all (`rich_point_at` :685, `rich_edit_menu` :699). No handles. Mouse drag past the edge scrolls at most 40pt per 40ms (`rich_drag_on`, :661). Readers get role and label only (:101). `WANTS_TEXT` and Typed/Compose/Paste work (:99-128).
- Terminal: finger scroll with glide, double tap then drag selects, tap opens a link (base/terminal_state.blood:526-580). No long press selection (`WANTS_CONTEXT` only when the program tracks the mouse, base/terminal.blood:144), no handles, no menu. Readers get value = shown lines (base/terminal.blood:146; terminal_state.blood `terminal_shown`). `send_composing` option (base/terminal.blood:37-40; packages/termview/typed.blood).

Hosts
- Drawn typing: GTK `GtkIMContext` (desktop/host/gtk_input.c:28-82), Win32 (desktop/host/win32_type.c, win32.c:1191), web hidden textarea (web/js/typing.js), Android `BaseInputConnection` (mobile/android/java/blood/host/Typing.java), iOS `UITextInput` (mobile/ios/uikit_keys.m:391-520). So the audit's "typing missing on five hosts" is mostly done. Quality gaps: see F3.
- `BN_OP_TYPING` is applied by no host in this copy (grep in desktop/host, mobile, web/js). Android picks autocorrect by role (Typing.java:38); iOS hardcodes off (uikit_keys.m:401-407); web hardcodes off (typing.js:26-27).
- `AccessText` is used only by AppKit (desktop/host/appkit_access.m:96-135, UTF-16 conversion, lines, change notices). C hosts parse it and drop it (gtk, win32, iOS). web/js/wire.js:148-169 `readAccess` and Android Access.java:100-126 do not read it; records are skipped by length on web (view.js, `r.next()`), Android unverified: check before the first component sets it.

Feature state
- F1 shared touch layer: open (only selectable has handles).
- F2 used by all four, scroll while dragging past edge: open. Selectable touch handles do not autoscroll (the autoscroll at selectable.blood:166-184 is `!touch`).
- F3 corrections, capitals, bar over keyboard: core ready, component and hosts open.
- F4 text to readers: core ready, components open, hosts open except AppKit (and selection across several nodes in text view).
- F5 typing checked per host: paths exist, checks open.

## 2. How nsh behaves

### 2.1 Code editor touch (B/editor/touch.rs)
- Constants: double tap 300ms, slop 24 (inclusive circle) :30-33; handle 32 wide, knob room 16, knob 10, stem 2 (:36-46).
- Tap: second tap near the first within 300ms, or `clicks>=2`, selects the word and forgets the tap. A tap strictly inside the selection, or on a handle (selection non-empty and focused), opens the edit menu. Otherwise the touch selection is dropped and the caret is placed.
- Long press: word under the finger; if the selected text is all whitespace, a caret instead; then the menu.
- The "touch selection" is remembered as a range and is valid only while there is exactly one selection equal to it (reversed counts). Handles show only while it is valid, non-empty and focused. Typing, another caret or a second selection ends it (test :616).
- Handle box: 32 x (line height + 16), centred on its end; start box from line top - 16, end box from line top (test :647). Start knob above, end knob below. A stem along the line except on Android (knob only there). Colour: theme primary.
- Handle drag: remember the finger's offset to the middle of the moving end's line and add scroll movement; break the undo group at begin. The handle cannot collapse the selection (stops at the other end); passing it swaps ends (tests :594, :604). The editor scrolls to keep the caret shown. Menu reopens on lift. Handles claim the touch so scroll views do not take it.
- Menu position: x = middle, y = top of the selection box (first row start to widest row end, :632), corrected for scrolling; the editor only emits the event, the app draws the menu (website/elements/editor.md:157).

### 2.2 Rich editor touch (B/rich_editor/view/touch.rs)
- Constants :45-66: double tap 300ms/24pt, word slop 4, handle 32, knob room 16, knob 10, stem 2, insertion handle 4s, its drag slop 6.
- Long press (:586): focus; word under the finger (not whitespace, line end or blank beside a line; 4pt slop) else caret; on a selectable node, node selection. Menu opens when the finger LIFTS.
- Moving after a long press sweeps by whole words (:273): later word -> (word start, its end); earlier -> (word end, its start); else the word. Menu at sweep end.
- Double tap word, triple tap paragraph. Tap on selection or handle reopens the menu. Tap on the caret (focused, menu closed) toggles the menu.
- Android only: insertion handle below the caret after a tap, editable only. Drag past 6pt moves the caret; tap toggles the menu; double tap on its line selects the word; gone after 4s untouched, on blur, typing or commands. Box as the end handle (:260).
- Handles only for text or select-all selections. A handle hides once the middle of its line leaves the viewport (:309). Menu keeps clear of knobs: selection box grown by 16 above and below (:332, test :1254).
- Menu (:346, test :1314): Cut (selection and editable), Copy (selection), Paste (editable; the clipboard is not read to decide), Select all (unless all is selected; an empty document counts as all). Order fixed. Select all from the menu keeps touch mode, except from a right-click menu.
- Any selection change not made by touch drops range, handles and a stale menu (`touch_follow`, :369).
- Desktop secondary press (:907): inside the selection keeps it, else moves the caret.

### 2.3 Autoscroll
- Editors (B/autoscroll.rs): every 16ms; inner zone min(16, length/4); points per step = 12 + min(past/(inner+80), 1) * 52; 0 if length <= 0. Scroll clamped to content, then the drag is applied again (B/rich_editor/view/controller.rs:3746-3790). Rich editor: vertical only.
- Selectable views (crates/nsh-core/src/selection.rs about :1439-1458): inside 16, min 12, max 64, linear over 96 per 16ms tick. Linux timer (crates/nsh-platform-linux/src/selectable_view.rs about :640-740) scrolls the innermost scroll view around the focus that can, both axes. iOS uses the display link, step scaled by frame time clamped 0.25..4 (selectable_view.rs about :1107-1152).

### 2.4 Selectable text on phones (for parity, ours is close)
- iOS (crates/nsh-platform-ios/src/selectable_view.rs :68-80, :540-760): highlight alpha 0.2, knob 11, stem 2, handle slop 22, double click 0.5s/5pt; haptic on long press and on handle swap; menu hidden while dragging; Copy and Select all.
- Android (crates/nsh-platform-android/java/com/longbridge/nsh/SelectableView.java, SelectionHandle.java): system long press timeout and touch slop, haptic, theme handle drawables, handle drag samples the line bottom - 2dp, floating action mode hidden during drag, system `Magnifier` (API 28+) on the dragged line with x clamped to the line. This is the only magnifier found in nsh; the editors have none of their own.
- Long press keeps URL and path tokens whole (ours: `word_at(.., token: true)`).

### 2.5 Phone keyboard in the rich editor
- `auto_correct` off by default; `auto_capitalize` none|sentences|words|characters, default none. Both forced off while the selection is in a code block (B/rich_editor/view/render.rs:3196-3203; website/elements/rich-editor.md about :191-204). A correction goes through normal text input, so bold stays bold (controller.rs:1618).
- Bar over keyboard: `input_accessory` names an app accessory; iOS only, nothing elsewhere (render.rs:3231-3238).
- App changes the text being composed: composition dropped and committed, keyboard buffer emptied (controller.rs:1903).
- Backspace removes a grapheme cluster, but one code point in scripts U+0590-08FF, 0900-0DFF, 0E00-0EFF, 0F00-0FFF, 1000-109F, 1780-17FF (B/sink_text.rs, `backspace_len`).
- iOS trackpad cursor (floating cursor, controller.rs:3967-4090): ignored while composing, caret follows to the nearest text, caret does not blink. Not in our hosts; leave out unless iOS is in scope.

### 2.6 Terminal typing (B/term/mod.rs)
- No autocorrect, no capitals; return sends "\r" and clears the buffer. Composed text is sent once when final; `send_composing` sends changes live with 0x7f per rewritten character, never erasing before where composing started. Ours: packages/termview/typed.blood (ported).
- nsh has no terminal-specific handles; its rows are one selectable area (about :691), so phones get the selectable behaviour of 2.4. That is what our terminal lacks.

### 2.7 What readers get
- Rich editor: a multi-line text box named by accessibility label or else placeholder; value = the document as shown, one line per textblock ("\n" between), mention as "@name", inline image as alt, block image nothing; selection in UTF-16; rects for the selection (cell box, node box, caret if empty) (render.rs:3205-3222, controller.rs:4100; website/elements/rich-editor.md about :996-1010). Task checkbox and details marker stay separate controls. Recompute only changed top-level blocks.
- Code editor: whole document as the text value with selection and bounds (website/elements/editor.md:1015-1026).
- Apple and Windows hosts turn this into text interfaces (crates/nsh-platform-macos/src/access.rs about :996-1075; crates/nsh-platform-windows/src/access.rs about :107-135). Its Linux, web and Android hosts were not found to give ranges or a document caret (grep `text_selection`): F4's AT-SPI check goes further than nsh.

## 3. Form in our library

### 3.1 packages/textsel (new; pure, tested without the rig)
Style as packages/textview/selection.blood. Suggested:
```
pub const DOUBLE_TAP_MS: f64 = 300.0      // SLOP 24.0, HANDLE_WIDTH 32.0, KNOB_ROOM 16.0, KNOB 10.0, STEM 2.0
pub struct Taps { pub at: layout.Point, pub when: f64 }
pub fn Taps.double(mut t: Taps, at: layout.Point, now: f64) -> bool
pub fn handle_box(first: bool, caret: layout.Rect) -> layout.Rect
pub fn clear_of_handles(selection: layout.Rect) -> layout.Rect
pub fn drag_ends(fixed: u64, at: u64) -> Option<(u64, u64)>      // .None when at == fixed
pub fn sweep(word: (u64, u64), at: (u64, u64)) -> (u64, u64)     // (anchor, head)
pub struct Offers { pub cut: bool, pub copy: bool, pub paste: bool, pub select_all: bool }
pub fn offers(selection: bool, editable: bool, all: bool) -> Offers
pub fn edge_speed(at: f64, length: f64, inner: f64) -> f64       // points per 16ms
```
Positions are u64 byte or document positions, so it serves all four. Keep words in textview (`word_at`, `caret_stops`); do not copy them.

### 3.2 base: drawing and listening
One private helper file (base is one flat namespace, tests included: prefix names, e.g. `grip_`):
`priv fn grip_handles<Msg>(mut v, first: Option<layout.Rect>, last: Option<layout.Rect>) -> Option<(bool, native.Pointer)>`
taking the two caret boxes in the coordinates of the open node; each component turns the pointer into its own position. Model: `draw_handles` (base/selectable.blood:331-375): 44pt reach, `WANTS_POINTER`, hidden from readers. Decide once between its dots+bars and nsh's 32x(line+16) box (question 1), and move selectable onto the helper.
- Editor: state in `EditorState` (kept model): `touch_range: Option<(u64,u64)>`, `taps`. New steps `.Handle{first, pointer}`. Carets from `editor_row_boxes` (used by `editor_boxes`, base/editor.blood). Menu: keep the `.Menu` event as nsh does, and add a built-in Cut/Copy/Paste/Select all only if the app set none (question 2). Autoscroll: feed the handle position into `dragged` and make `pull` use `edge_speed` when `env.touch` (editor_update.blood:456).
- Rich editor: state in `prose.Reader` (packages/prose/reader.blood). Carets from `Page.caret` (packages/prose/page.blood:448), hit from `Page.hit` (:573). Sweep: after `.Context` keep the pressed word; `.Move` events then call `sweep` (the finger must not be left to the scroll view after a long press: `leave_ways` at rich_editor.blood:177 releases it on movement; verify what the core sends after a Context). Menu on lift. Reuse `rich_edit_menu` with `offers`.
- Terminal: `.Context` on touch selects a token in the grid (packages/termview/select.blood), ask `WANTS_CONTEXT` on touch as selectable.blood:119-120 does, then handles and Copy/Paste/Select all. Not when the program tracks the mouse.
- Selectable/text view: add autoscroll during handle drag (the `.Reveal` mark at selectable.blood:298-311 is skipped while dragged by a finger; use `edge_speed` with `v.wake` + `.ScrollTo`, or keep Reveal) and `offers` for the menu.

### 3.3 Keyboard of the rich editor
`RichEditorOptions` (cite base/rich_editor.blood options): `pub correct: bool = false`, `pub capitals: native.Capitals = .None`, `pub keyboard_bar: bool = false`. After `v.open("text", ..)` call `v.use_keyboard(area, native.Keyboard { kind: .Text, capitals, correct: .Some(correct), spelling: .Some(correct) })`, with `.None`/false while the caret is in a code block (`shown.status().block == .Code`). Terminal and code editor: `capitals: .None, correct: .Some(false)`.
Bar over keyboard: core only, not a host accessory: when touch, focused and `keyboard_bar`, draw the toolbar (base/rich_toolbar.blood) in an overlay at `bottom = env.insets.keyboard` (cf. base/editor_panels.blood:129). Buttons must not take the focus, or the keyboard closes.

### 3.4 Readers
Each component fills `access.text`:
- `text`: window around what shows (suggest the visible rows plus one screen each side; hard cap about 64 KiB), `skipped` = characters (not bytes) before it, `from`/`to` bytes in `text`, `caret` and `lines` in node coordinates from the row geometry. Core clamps to char boundaries (`part_of`, native/node.blood:317).
- Editor (base/editor.blood:209): move from `value` = caret line to `text`; keep the hint and diagnostics. Keep `value` for hosts without the interface until they read `text`.
- Rich editor: a plain projection of the document with a map between its bytes and document positions (packages/prose, new function, e.g. `pub fn Page.spoken(p, from_y, to_y) -> Spoken`), one line per drawn line, rules of 2.7.
- Terminal: the shown lines (`terminal_shown`), lines = grid rows, caret = cursor cell. `from`/`to` = selection or cursor.
- Text view: its texts are separate nodes and already readable (unverified); only the cross-node selection is missing. Leave it unless a check fails.
- Handle `Input.Select` in all three listeners (terminal: only selects, never moves the program's cursor).
Readers must be told only when something changed; the wire diffs `Access` (native/fields_tests.blood:66-115). Building the string each pass for a 10 MB document is the cost to avoid: cache by revision and window.

### 3.5 Hosts (through the byte stream: AccessText, Typing; back: Select, Typed, Compose, Paste, Context)
- GTK (reference): implement `GtkAccessibleText` on the view widget (GTK 4.14.5 is installed; desktop/host/gtk_access.c). Whether 4.14 lets a reader SET caret or selection, and gives extents, is unverified (likely later versions only). Also `gtk_text` purpose/hints from `Typing`.
- Win32: the `ITextProvider` in desktop/host/win32_range.c works on `v->edit` only (`bn_edit_*` at :28, :127, :301-345; chosen at win32_access.c:605). Put a small "text source" interface under it with two backends: edit control and `BnAccess` text.
- Web: the focused element is the typing textarea (access.js `v.target`), whose value is the sentinel `REST` (typing.js). A reader needs the real text there or in a sibling element. Needs a design; see question 3. Also set `autocorrect/autocapitalize` from Typing.
- Android: in Access.java read the new fields, `setText`, `setEditable`, `setTextSelection`, movement granularities (letter, word, line), `ACTION_SET_SELECTION` -> Select. In Typing.java take input type from the node's Typing, not the role (:38); `getTextBeforeCursor` returns "" (:110-112), so corrections and auto capitals by the keyboard cannot work until it serves the text around the caret from AccessText. Same for iOS `textInRange` (uikit_keys.m:461-475).
- iOS: `accessibilityValue` now; a full `UITextInput`/reading-content interface is later work. Apply Typing in BNTyper (:401-407).
- AppKit: done; check that a moved caret sends Select (no `BN_EV_SELECT` found in appkit_access.m).

## 4. Tests

nsh's pins to carry over (input -> expected)
- B/editor/touch.rs:594 `drag_selection(6,18)` -> 6..18, End; `(6,6)` -> None.
- :604 `(12,18)` -> (12,18,End); `(12,0)` -> (0,12,Start, head 0).
- :616 touch range (6,12): same reversed -> live; caret elsewhere or two selections -> gone.
- :632 "quick select value\nnext", 8pt cell, 20pt rows: box(6,12) = (48,0) 48x20; box(6,21) y0 h40 x0 w>=96.
- :647 start box y -16 h36 centre x48; end y0 centre x96; point (96,28) is in end, (96,-1) is not.
- :666 and rich :1331: (10,10)/(20,20) near; (10,10)/(40,10) not.
- rich touch.rs:1234 word (6,11): at (12,15) -> (6,15); (0,5) -> (11,0); (6,11) -> (6,11).
- :1246 handle_selection (6,15), (11,0), (6,6) -> None.
- :1254 line y40 h20 -> menu rect y24 h52.
- :1289 caret (48,20) h20: insertion box y20 h36 centred.
- :1304 (10,10)->(13,13) no drag; dy 7 drags.
- :1314 (sel,edit,all): TTF=[Cut,Copy,Paste,All]; FTF=[Paste,All]; TFF=[Copy,All]; TTT=[Cut,Copy,Paste]; FTT=[Paste].
- B/autoscroll.rs:69 length 400, inner 16: 200->0; 384.05->12; +-1000->+-64; inner 0: 0 and 400 ->0, -1 -><0; length 0 ->0.

Rig tests (env touch; model base/editor_tests.blood:807, selectable_tests.blood:230)
- Per component: long press -> word and handles; drag end handle past start -> swapped; handle held at bottom edge for 30 frames -> scrolled and selection grew; lift -> menu; typing -> handles gone.
- Rich: long press then move -> whole words; code block -> Typing has capitals None, correct false; elsewhere as set.
- Access: rig `access(path).text` -> text, from/to, line count match; `.Select` moves the caret; unchanged pass sends nothing.
Attacks
- Empty document: long press gives caret, menu [Paste] only, AccessText with empty text and one line.
- 100 000 lines / one 1 MB line: AccessText bounded, `skipped` right, no per-frame whole-document walk.
- Right-to-left and mixed text, `env.rtl`: handle order follows logical ends; box x may be start > end.
- Emoji with ZWJ, combining marks, CRLF: handles and `from`/`to` only at cluster/char boundaries.
- Removed while a handle is held, menu open or autoscroll running: no wake loop, no late ScrollTo.
- Text changed by the app under a touch selection, or while composing: touch state dropped.
- Disabled and read-only: no Cut/Paste; disabled gives nothing.
- Two editors on a page; two fingers on two handles; glide running when long press arrives.

Outside: extend checks/access.py (it already uses `Atspi.Text`, :167) with editor, rich editor, terminal pages: text by char, word, line; caret after arrow keys; selection.

## 5. Order of work (each lands alone)
1. packages/textsel with the nsh pins. No behaviour change.
2. base handle helper; selectable moved onto it, plus autoscroll during handle drag.
3. Code editor: handles, touch range, tap-on-selection menu, autoscroll.
4. Rich editor: handles, sweep, menu on lift, (Android insertion handle last).
5. Terminal: long press, handles, menu.
6. Rich editor keyboard options via `use_keyboard`; bar over keyboard.
7. Check Android/web tolerate `ACCESS_TEXT`, then components fill `access.text` and handle Select: editor, terminal, rich editor.
8. GTK `GtkAccessibleText` + checks/access.py. 9. Win32 text source. 10. Android, web, iOS.
11. Hosts apply `BN_OP_TYPING` (only if the "input" packages have not by then).

Not possible or not verifiable on Linux
- Real phones; VoiceOver, TalkBack, Narrator; iOS UI tests; macOS build of any AppKit change.
- Android keyboards' correction behaviour: Robolectric checks calls only.
- UI Automation under Wine: client support is partial (unverified); Narrator-like reading by unit cannot be confirmed.
- CJK input methods in GTK/Chromium need an installed engine (unverified whether present); otherwise drive preedit through the test driver.
- A system magnifier: needs host support (Android only in nsh).

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **Screen reader hears only the caret line's surroundings; no touch selection handles or edit menu** (essential, missing). Value given to readers is up to 1000 bytes each side of the caret on one line without selection (nsh gives the text with its selection); long press, handles and menu are in nsh touch.rs:284 and 432.
  nsh: crates/nsh-base/src/editor/view.rs:1804. Ours: /tmp/claude-0/s/582132403189/scratchpad/read/base/editor.blood:209.

- **No selection handles or edit menu on touch, and readers get only the visible rows as one value** (useful, behaves differently). nsh draws selectable native text rows; ours is a canvas, so a phone user can select a word but has no menu to copy it.
  nsh: crates/nsh-base/src/term/mod.rs:680. Ours: base/terminal.blood:141.

- **A drag near the edge of a scroll view does not scroll until the pointer is past a line of hidden text** (marginal, behaves differently). Window maximized with the scroll view reaching the screen's bottom edge: nsh scrolls when the drag is within 16 points of it; ours only reveals the end's line, so it may not move and is much slower.
  nsh: crates/nsh-core/src/selection.rs:1439 (autoscroll_step: from 16 points inside the edge, 12-64 points per 16 ms). Ours: base/selectable.blood (DRAG_MS 50 and Reveal of the moving end).
