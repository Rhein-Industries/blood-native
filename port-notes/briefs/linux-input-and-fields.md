# Building plan: linux: input and fields

Paths: `R` = scratchpad/read (our tree), `H` = R/desktop/host, `N` = scratchpad/nsh/src/crates/nsh-platform-linux/src.
Everything was read, nothing compiled or run. "(unverified)" = a guess about GTK or a behaviour nobody tried.

## 0. In one paragraph

The core side is in the tree (events, commands, wire version 4). The work is the GTK host in C. The contract is
H/bn_wire.h:978-1020 ("version 4 fingers, fields and drops"), events at H/bn_wire.h:813-857, bn_touch/bn_typing
at H/bn_wire.h:~636-685, BnScroll at H/bn_wire.h:604-628. `apply()` (H/gtk.c:560) drops every new op at H/gtk.c:626
(`default:`). Ops carry their length, so a short read is safe. A change to native/* or bn_wire.h belongs to the core track
(write it into core_changes, do not edit).

New ops to carry out: TOUCH 10, TYPING 11, MENU 12, FINGER 47, TAKE_DROP, INSERT, END_COMPOSING, EDIT, TAKE_KEYS,
TYPE_INTO, ZOOM_TO, PASS_KEY 55 (H/bn_wire.h:25-55; codes also R/native/wire.blood:676, :746).
TOUCH, TYPING, MENU start with a node id: add them to the id test at the top of apply() (`op <= BN_OP_SELECT` covers
them, since they are below 20); FINGER..PASS_KEY read their own arguments (TAKE_DROP, INSERT, END_COMPOSING name a node).

## 1. What we have

| Where | What it does now |
|---|---|
| H/gtk_input.c:161 on_pressed | primary: PRESS; secondary: CONTEXT; every other button ignored |
| H/gtk_input.c:194 on_released | PRESS a clicks, b c place, text window place; no `d` (finger) |
| H/gtk_input.c:223 push_pointer | code = phase \| button<<8 only; c clicks; no kind, held, d, pressure, tilt |
| H/gtk_input.c:233 bn_count_clicks | GtkSettings time/distance (400 ms, 5 px); counts without limit |
| H/gtk_input.c:267 on_drag_begin | GtkGestureDrag: one finger; GDK buttons 1,2 (= core 0,1); claims the sequence at once |
| H/gtk_input.c:315 on_motion | HOVER (phase 4) for WANTS_POINTER |
| H/gtk_input.c:327 on_wheel | WHEEL a b c precise, mods; no text, so the core gets place (0,0) |
| H/gtk_input.c:349 on_scroller_wheel | picks the scrolling view, 300 ms latch; Shift swaps axes |
| H/gtk_input.c:457 on_drop, :541 make_drop | DRAG_OVER 1/0, DROP_FILES, DROP_TEXT; types FileList, x-moz-url, string |
| H/gtk_input.c:754 on_stage_held | touch-only long press becomes CONTEXT; not for fields or selectable text |
| H/gtk_input.c:769 key_name, :789 place_name | names and DOM codes; no media/volume/browser keys |
| H/gtk_input.c:870 send_key | KEY `name\x1ftext\x1fcode\x1fbase`, a down, b repeat |
| H/gtk_input.c:937 on_key_first | native field: only Tab, Backspace with cursor at start and no selection, Ctrl/Alt/Super+Enter in TextView |
| H/gtk_input.c:957 on_key_last | what GTK left over |
| H/gtk_input.c:991 on_key_up; :1003 on_active | key up sent; losing the window releases only the held space bar |
| H/gtk_input.c:31-55, :57 type_into | GtkIMContext for drawn editors (KEY_TEXT, COMPOSE) |
| H/gtk_content.c:115 on_select | SELECT only with WANTS_SELECT |
| H/gtk_content.c:202 make_edit | GtkText (role text box) or GtkTextView in a scrolled window; class bn-plain |
| H/gtk_content.c:256 set_field | purpose table, NO_SPELLCHECK/PRIVATE by purpose, max_len, alignment |
| H/gtk_content.c:405 set_scroll | reads x, y, bars only; the rest of BnScroll is ignored |
| H/gtk.c:526 on_pasted | clipboard text only, BN_EV_PASTE |
| H/gtk_view.c:698 bn_view_aim, :735 contains | can_target and hit shape |

### Done already (do not rebuild)

- Key code and base text: H/gtk_input.c:789-840 and :870-898 (the audit line "sends neither" is old).
- Backspace from a field with the cursor at the start: H/gtk_input.c:921, :949. nsh sends it only for an EMPTY field;
  R/base/combobox.blood:280 already checks `m.query().is_empty()`.
- Middle button as a pointer for a node with WANTS_POINTER: GDK 2 -> button 1 passes H/gtk_input.c:275, :280 (unverified
  in a window). WANTS_TOUCH (what on_aux_click sets) is sent with WANTS_POINTER, R/native/wire.blood:706-710.
- Back by Escape and Alt+Left: decided in the core (R/native/back.blood:89, R/native/scene.blood:1102). Mouse back and
  forward too: a pointer DOWN with button 3/4 becomes BrowserBack/BrowserForward in R/native/scene.blood:1177-1181.
  The host only sends the buttons. GDK_KEY_Back is sent as "GoBack" (H/gtk_input.c:780), which the core accepts.
- Selection shows in one-line fields, grey without focus: H/gtk_text.c:727-731. Letters' caret and selection colors
  reach fields: H/gtk_text.c:695-724. NOT done: `Field.caret` / `Field.selection`, which travel only in TYPING.
- Ctrl/Alt/Super+Enter in a multiline field goes to the app: H/gtk_input.c:855.
- Focus at start and by command: H/gtk_input.c:128 (Tab selects all, else no selection, :123). Set selection:
  H/gtk.c:490. Editors can be composed in: H/gtk_input.c:57-84.
- Long press as menu for touch: H/gtk_input.c:754 (needs a change, see 2.a).
- Drops of files, links, text with a place: H/gtk_input.c:457 (old events; replaced by OFFER/DROP).
- Core halves ready: R/native/gestures.blood:51,:89,:131,:136,:149,:165,:201; fields.blood:172,:212,:263;
  goods.blood:111,:216; signal.blood:117-136 reads events 32-42.

## 2. Open features

### 2.a Fingers, buttons, areas, pen

Event form (R/native/signal.blood:147-156, H/bn_wire.h:852-857): kind POINTER, `code = phase | button<<8 | kind<<16 |
held<<24`; phase 0 down 1 move 2 up 3 cancel 4 hover; button 0 main 1 middle 2 secondary 3 back 4 forward; kind 0 mouse
1 touch 2 pen 3 eraser; held = bits 1<<button (0 on down/move with button<8 is filled in by the core). a b place in node,
c clicks, d finger id (0 mouse), text = `wx\x1fwy\x1fpressure\x1ftiltx\x1ftilty` (degrees, right and towards user).

Who hears: the innermost node with WANTS_POINTER, every finger with its id until lifted, wherever it goes; mouse also
hover; buttons 3 and 4 go to node 1 if nothing wants them. Tell every button going down AND up: the core makes drags,
pinches, long presses and aux clicks itself. Core keeps at most 64 fingers (R/native/touch.blood MOST_FINGERS).

MUST FIX FIRST in the queue: `replaces()` (H/gtk.c:46) merges pointer moves with equal `code` and ignores `d`, so the
moves of two fingers eat each other. Compare `d` too. Also let PINCH move, OFFER, CARET, SCROLLING (same code), ZOOMED
keep only the last.

Sharing (H/bn_wire.h:989-997), from BN_OP_TOUCH {slop, ways|leaves<<4, for_good, long_ms, finds}:
- for_good = 0: presses, scrolling and the menu work as if the node were not there, but a finger going one of `ways`
  must not scroll yet. BN_OP_FINGER {finger, node}: node 0 = may scroll from where it is now; node = everything else is
  over (no press, scroll, menu), send ACTIVE 0 and SCROLLING rest for what ended, keep sending POINTER.
- for_good = 1: the finger is the node's. `leaves`: once it went that way and something around can scroll that way,
  send POINTER_CANCEL to the node and let it scroll. A mouse stays with the node.
- Today H/gtk_input.c:284 claims at once, so any node with long press, aux click or pan (they all get WANTS_POINTER)
  probably stops touch scrolling and maybe the press around it (unverified). Do not claim when for_good = 0.
- A scroll view holds ACTIVE back 130 ms or until lift, none if it scrolls (nsh-core input.rs:47 SCROLL_PRESS_DELAY).
- R/base uses leave_ways in drag.blood:94, nav_stack.blood:271, rich_editor.blood:177, scroll_area.blood:187,
  selectable.blood:126, sortable.blood:344: these are the pages to try.
- for-others asks: hand a touch to a draggable after a long press in a scroll view. The core's FINGER does that.

GTK shape (suggestion, unverified): one capture-phase legacy controller already exists (H/gtk_input.c:1030 on_pointer).
Take GDK_TOUCH_BEGIN/UPDATE/END/CANCEL and buttons 8/9 (-> core 3/4) there; finger id = a counter per
GdkEventSequence, from 1 (nsh: input.rs next_id). Put the logic into functions with plain arguments, so checks can
call them (GdkEvents cannot be made by hand):

    void bn_finger(BnView *on, uint32_t phase, uint32_t finger, uint32_t kind, uint32_t button, double x, double y,
                   double pressure, double tilt_x, double tilt_y, uint32_t mods);   /* x y in the stage */

Keep GtkGestureDrag for the mouse and ignore emulated events (gdk_event_get_pointer_emulated; nsh
text_input.rs:627-640 does the same). Then `sequence` of the drag gesture must not send a second stream for a touch.

Press event: d = 1 + the number of the finger that pressed, 0 for none (H/bn_wire.h:894).

Press areas and pass-through: slop extends `contains` (H/gtk_view.c:735) unless something in front; a parent with
overflow hidden still clips. finds: AUTO as now; INSIDE = itself not found, children are (careful: GTK refuses the
children too if contains is false and overflow is hidden); ITSELF = children can_target off; ALL = found whatever is
around. nsh: input.rs:1970-2019 (pointer_events BoxNone/BoxOnly, hit_slop, clip), test input.rs:5036.
NO_POINTER is handled in H/gtk_view.c:698-703.

Long press: the core times it (default 500 ms, R/native/gestures.blood LongPressOptions; nsh LONG_PRESS 500,
PAN_SLOP 6, PRESS_SLOP 10, VELOCITY_WINDOW 100: nsh-core/src/input.rs:22-51). Host duty: on_stage_held must do nothing
when a view between the hit and the menu's node has long_ms > 0 (H/bn_wire.h:999); it claims the gesture, so otherwise
the node gets CANCEL. The core also drops such a Context (R/native/touch.blood:976).

Pen (nsh input.rs:2678-2716): tools PEN, ERASER, PENCIL, BRUSH; eraser = kind 3; pressure = axis clamped 0..1, 0.5 if
none; tilt = xtilt*90, ytilt*90; a stylus's side buttons are buttons 2 and 3 (state BUTTON2/3_MASK).

Clicks: nsh cycles 1,2,3,1 (input.rs:2969-2984). Ours counts on. See questions.

### 2.b Pinch, scrolling, zoom

- BN_EV_PINCH (WANTS_PINCH 0x2000000): code 0 start 1 move 2 end 3 cancel; a = scale since start (absolute, NOT nsh's
  per-step `scale/before-1`, input.rs:3318-3325); b = degrees since start, clockwise; c d place in node; text window
  place. GDK: GDK_TOUCHPAD_PINCH, gdk_touchpad_event_get_pinch_scale is absolute; get_pinch_angle_delta is radians per
  step, add up and convert (nsh input.rs:3346-3392). nsh treats cancel as end; we have code 3: use it.
  The listener latched at Begin keeps the gesture (input.rs:3306-3317). Two-finger pinches are the core's.
- Ctrl+wheel: send it as WHEEL with mods Ctrl to the pinch node (core turns it into a pinch). The node gets
  WANTS_PINCH, maybe not WANTS_WHEEL, so on_scroller_wheel (H/gtk_input.c:358) must treat Ctrl + WANTS_PINCH like
  WANTS_WHEEL, and attach a wheel controller for it. nsh: a factor of 1.1 per notch (ZOOM_STEP, nsh-core input.rs:40,
  :1118), pinch ends 300 ms after the last step (ZOOM_IDLE :45; nsh input.rs:3395-3447).
- WHEEL text must be `x\x1fy\x1fwx\x1fwy` (H/bn_wire.h:896). Take it from the current event's position.
- Wheel step: BnScroll.wheel > 0 = points per notch; 0 = system's, which is page^(2/3) (H/gtk_input.c:344; nsh
  input.rs:3995-4000). high-resolution wheels send fractions of a notch: keep fractions (nsh input.rs:1518-1545).
  smooth_wheel: glide each notch (bn_scroll_to(..., TRUE) takes 250 ms, H/gtk.c:433-459); add up to the glide's
  target, not to the value on the way. No glide with reduced motion (nsh scroll.rs:709-731).
- by_user 0: neither wheel, finger nor bar scrolls; only the app. bounce never/always: GtkScrolledWindow overshoots
  on touch by itself (unverified what can be turned off). fling and bar_inset: inset = margin on the scrollbars
  (unverified); fling needs own momentum: may be left out, say so.
- BN_EV_SCROLLING (WANTS_SCROLL_STATE): code 0 rest 1 drag 2 glide; a b overpull (negative past left/top), c d
  velocity pt/s; sent on change, and every step while pulled past. Readers: R/native/scrolls.blood:41 on_scrolling and
  on_pull (pull to refresh, needs b < 0 at release). HARD: GtkScrolledWindow does not tell how far it is overshot; the
  adjustment stays clamped (unverified). edge-overshot gives only the edge. A pull likely needs own touch handling.
- Zoom (zoom_max != 1): the host zooms by itself (two fingers, touchpad, Ctrl+wheel), clamp zoom_min..zoom_max, then
  ZOOMED (a = factor), then SCROLL with the offset in SHOWN points. BN_OP_ZOOM_TO {node, zoom, x, y, smooth}: x y is
  where it is scrolled to afterwards. Shape: scale the holder's transform (H/gtk_view.c allocate), configure the
  adjustments with extent*zoom (H/gtk.c:425 place_scroll); reveal (H/gtk.c:469) and held_by (H/gtk_view.c:~470) must
  use the same factor. Zooming views do not glide wheel notches (nsh-core/src/scroll.rs:2336). nsh rubber-bands
  past the limits (scroll.rs:464-474); not asked of us.
- Fades: already core work (R/base/scroll_area.blood:36-39, :180 draws them). Host has nothing to do (unverified
  in a GTK window; look at the scroll area page once).
- drag_keyboard / tap_keyboard: on-screen keyboard only; on Linux at most drop focus. Leave.

### 2.c Fields (BN_OP_TYPING = bn_typing)

Store BnTyping in BnView; apply in set_field AND when TYPING arrives (order of CONTENT and TYPING is not fixed; make
make_edit apply it too, a multiline switch rebuilds the widget).

- Return (on_return: 0 auto 1 send 2 send-and-leave 3 break). The core resolves auto before sending
  (R/native/fields.blood:100-137: one line = send, multiline = break). SEND and SEND_AND_LEAVE: host sends SUBMIT, also
  from a multiline field; Shift or Alt with Return breaks the line, Ctrl/Super still send (nsh text_input.rs:2148-2150,
  test :2456). But our sends_field (H/gtk_input.c:855) gives Ctrl+Enter to the app as a key, also here: for a SEND
  field make Ctrl+Enter SUBMIT, keep the key path for BREAK fields. The core takes focus away itself (scene.blood:1095).
  Order in nsh: the input method sees the Return first; only if it does not consume it, submit
  (gtk_text_view_im_context_filter_keypress, text_input.rs:1148-1160). Also flush the text change before SUBMIT.
  All of KP_Enter, ISO_Enter count. BREAK on a one-line field cannot happen (core makes it send).
- Purpose/keyboard (0 auto 1 text 2 email 3 url 4 phone 5 digits 6 decimal 7 signed 8 search 9 none):
  EMAIL, URL, PHONE, DIGITS; digits+secret -> PIN; secret -> PASSWORD; decimal/signed -> NUMBER; else FREE_FORM;
  none -> GTK_INPUT_HINT_INHIBIT_OSK (nsh mapping text_input.rs:1653-1668).
- Capitals (0 auto 1 none 2 sentences 3 words 4 all) -> UPPERCASE_SENTENCES/WORDS/CHARS. correct (0/1/2) and spelling:
  2 -> SPELLCHECK|WORD_COMPLETION, 1 -> NO_SPELLCHECK. secret -> PRIVATE, no capitals, no spelling (text_input.rs:
  1668-1686). The core already clears them for secrets. GTK itself checks no spelling: these are hints to the input
  method only (not verifiable here).
- look, autofill, label: nothing to do on Linux (label: unverified that GTK has no API).
- Colors: caret/selection from TYPING (0 = keep what Letters or the theme give). nsh: hidden caret = transparent; else
  caret color or text color; selection given opaque color is tinted at 30% (default #007aff), text keeps its color;
  also :backdrop (text_input.rs:1718-1758). Merge into css_of (H/gtk_text.c:695) by passing them into bn_rule.
  hide_caret: `caret-color: transparent` (nsh hides it during composing too, class nsh-composing, :754-764).
- select_on_focus: select all when the field takes focus; with a pointer, only at release and only if nothing was
  selected by the drag, not for Shift-click (nsh text_input.rs:627-668).
- TELLS_CARET: BN_EV_CARET a b c d = caret rect in the node; only while focused, not while the host applies, after the
  text change, only when changed (nsh :448-465; width at least 1, :114-145). GTK: gtk_text_compute_cursor_extents;
  text view: get_iter_location + buffer_to_window_coords. Also on scroll and resize.
- TELLS_COMPOSING: BN_EV_COMPOSING text = preedit, empty at the end. nsh: only when the text changes; the end is sent
  from an idle AFTER the committed text's change event, then the held app value applies (text_input.rs:496-556). Ours:
  extend on_compose/settle (H/gtk_content.c:182-200).
- TELLS_TYPING: BN_EV_TYPING text = what a key types, or a name ("Enter", "Backspace"). nsh: "Backspace" only in an
  empty editable field, "Escape" plain (not while it cancels composition), "Enter" at submit (text_input.rs:1096-1162,
  :673-689). The wire says "a key goes to a field": send for committed text (insert-text by the user) and names.
- BN_OP_INSERT {node, text}: the user's edit, one undo step, replaces the selection, scroll caret into view, sends the
  usual TEXT. Read-only: nothing. Normalize first: CRLF and CR -> LF; one line: cut trailing LF, other LF -> space
  (nsh-core text_edit.rs:727-734, test :1088). Use GtkText "delete-from-cursor" + "insert-at-cursor" or buffer
  begin_user_action/insert_interactive_at_cursor (nsh text_input.rs:2095-2138). max_len must still clip (on_insert,
  H/gtk_content.c:139). Must not run with bn_applying set, or bn_push drops TEXT (H/gtk.c:53-58) and on_insert ignores
  the limit: lower bn_applying around it. While composing: finish composition first (see questions).
- BN_OP_END_COMPOSING: commit what is composed as the user's commit would (nsh mount.rs:592-595,
  text_input.rs:2024-2088: reset the field's IM context, got through an EventControllerKey's get_im_context).
  gtk_text_reset_im_context / gtk_text_view_reset_im_context may discard instead of commit (unverified, try with a
  real input method).
- Undo/redo: GtkText needs enable-undo (default on, unverified). replace_text (H/gtk_content.c:149) resets undo when
  the app changes the text; leave it.
- Scroll place of a text area: a multiline field with WANTS_SCROLL gets SCROLL (nsh text_input.rs:1301-1319) and
  BN_OP_SCROLL_TO clamps to 0..upper-page (:1323-1331). Today bn_scroll_to returns at once without holder
  (H/gtk.c:448) and no scroll event comes from fields: connect the TextView scroller's vadjustment. Check what the core
  asks for on a field (unverified which wants bit).
- Focus at start: done (commands). Keep "no selection" on programmatic focus (H/gtk_input.c:123).
- BN_OP_TYPE_INTO {node or 0}: while no field has focus and input methods are off, give it focus as soon as an IM
  begins to compose. Letters arrive as BN_OP_INSERT without that. Needs a GtkIMContext on the window while the goal is
  set and focus is in no field/WANTS_TEXT node; see type_into (H/gtk_input.c:57).

### 2.d Keys around fields

- Backspace: done. Page keys: GtkText probably leaves them, so on_key_last gets them; GtkTextView uses them, and
  should (unverified both; add to checks/window.sh). If they do not arrive from a one-line field, add PageUp/PageDown
  to the exceptions in H/gtk_input.c:949.
- TAKE_KEYS {count, {mods, name}}: in on_key_first, before types_with and before the native-field return: if the key
  matches ("*" = all), push KEY with c = 4 and stop it. Never for a secret field (BnTyping.secret or purpose 1), never
  while composing (field or drawn editor). A letter means the key that types it, else the key at its US place (use
  latin()/place_name, H/gtk_input.c:806).
- BN_OP_PASS_KEY {1 = the field gets it after all}. HARD: GTK4 cannot replay an event later. Suggestion (unverified):
  push the key, call bn_turn() inside the handler (H/native_host.h:49-57; the handler runs inside bn_wait), let apply()
  store the answer, then return FALSE (pass) or TRUE. Beware: apply() may destroy the focused view under the handler.
  Each waiting key gets exactly one answer (R/native/app.blood:40-50).
- KEY c bits: 1 composing, 2 it came up because the window lost the keyboard, 4 waits. Track the keys that are down
  and on on_active(inactive) send each up with c = 2 (H/gtk_input.c:1003).

### 2.e Paste, menus, edit commands

Paste (TELLS_PASTE 8, HOLDS_PASTE 16): on "paste-clipboard" of GtkText/GtkTextView read the clipboard and push
BN_EV_PASTED; with HOLDS stop the signal (g_signal_stop_emission_by_name), nothing is inserted. nsh: event is async and
may come after the inserted text there (text_input.rs:391-413); our goods.blood:216 says "after this message", so for
a non-held paste read first and insert from the callback, or accept the order (question). Menu Paste and Shift+Insert
go through the same signal; middle-click primary paste does not (unverified).
Drawn editors: BN_OP_PASTE still answers with BN_EV_PASTE (H/bn_wire.h:1055); if the node also tells PASTE, send
PASTED too (R/native/goods.blood:222 waits for it).

Reading (nsh system.rs:1903-1998):
- text always; html if the formats contain "text/html", decoded from UTF-8 (BOM or not) or UTF-16 with BOM (:1969-1998).
- files from GDK_TYPE_FILE_LIST, only absolute paths. An image (GDK_TYPE_TEXTURE) is saved as PNG when there is no file
  or when a listed file cannot be opened; files that open stay, a file list alone never also becomes an image
  (:1940-1967; test :2211: [gone, readable] + image -> 1 url + 1 image; [readable] -> url only).
- Form (H/bn_wire.h:838-851): parts joined by \x1e, first letter t h l k f; files FIRST; `f name \x1f path \x1f mime
  \x1f bytes \x1f url \x1f flags` (t = made by the host, b = larger than paste_most: not read, path may be empty). Strip
  \x1e and \x1f from texts and urls; leave out a file whose name has one. Temporary image: a file of the host's in a
  private temp dir (g_dir_make_tmp), name "image.png" (nsh ops.rs:1262), flag t; delete at bn_close.
- Larger than paste_most (0 = no limit): name it, flag b (nsh ops.rs:~1245 too_large).

Menus:
- BN_OP_MENU {node, n, {name, label}}: items of the app for selected text. Append them with
  gtk_text_set_extra_menu / gtk_text_view_set_extra_menu / gtk_label_set_extra_menu (GTK4 API, unverified on 4.14 for
  look); an action per item pushes MENU_ITEM text `name\x1f<selected text>`. "_" -> "__" in labels (nsh
  input.rs:1290-1345). Empty selection: disable. R/native/fields.blood:263 on_selection_item.
- nsh's own menu for selected text: Copy (only with a selection) and Select All; popover no arrow, halign start,
  position bottom, 1x1 at the pointer (input.rs:1209-1247). Fields keep GTK's menu (order Cut, Copy, Paste, Select All,
  :1448-1461). GtkLabel's own menu is fine for us.

BN_OP_EDIT {u8 UNDO REDO CUT COPY PASTE SELECT_ALL, u64 node or 0}: node = a native field -> activate
"text.undo", "text.redo", "clipboard.cut", "clipboard.copy", "clipboard.paste", "selection.select-all" on v->edit
(gtk_widget_activate_action; nsh chrome.rs:1143-1166). 0 = the text that is selected: the GtkLabel that has a selection
(copy, select-all only). Drawn editors never get here (R/native/fields.blood:233-258). If the field has no focus
(menu just closed) still act on the node. nsh runs it from an idle after the menu gave focus back.
Roles: menu_panel.blood:461-466 handles only Minimize, Zoom, Quit, Close; nobody calls cx.edit for Cut..SelectAll and
Full Screen reaches the app by name (chosen_item, :476-485). See questions. nsh ToggleFullScreen: chrome.rs:1136-1140.

### 2.f Drops

Replace DRAG_OVER/DROP_FILES/DROP_TEXT sending for drops by BN_EV_OFFER and BN_EV_DROP (keep DRAG_OVER for the look;
"It stands for both events above that drop", so never send both forms or a file arrives twice; decide per R/native/
goods.blood:135-150 which DRAG_OVER is still expected).
- OFFER: whenever the drag is over another node or place: a b in the node, text = kinds known before the drop (`k`
  parts from gdk_drop_get_formats mime types; `t`/`l` only if already readable).
- BN_OP_TAKE_DROP {node, yes}: refuse (return 0 from motion) when no; until it comes, accept if WANTS_DROP.
- DROP: files first, then l, t, h. Add "text/html" (read like paste) and picture data -> temp file with t.
- links: only http/https count as links (nsh file_drop.rs:classify_file_entry); file: with absolute path is a file.
  x-moz-url: UTF-16 LE/BE with or without BOM, first line only, odd length = nothing, read at most 2*16384+64 bytes
  (file_drop.rs:14-16, :64-105). Already done in H/gtk_input.c:377-455.
- Action: COPY if offered, else MOVE, both accepted (file_drop.rs:action); already at H/gtk_input.c:419-431.
- nsh preloads the value to refuse early (controller.set_preload) and finds the innermost listener up to a modal or
  window root (input.rs:4171-4181).

### 2.g Keys: names to add to key_name and place_name

Names by keyval (nsh keyboard.rs:1027-1109): AudioPlay MediaPlayPause, AudioPause MediaPause, AudioStop MediaStop,
AudioNext MediaTrackNext, AudioPrev MediaTrackPrevious, AudioRecord MediaRecord, AudioRewind MediaRewind,
AudioForward MediaFastForward, AudioMute AudioVolumeMute, AudioLowerVolume AudioVolumeDown, AudioRaiseVolume
AudioVolumeUp, Forward BrowserForward, Refresh BrowserRefresh, Stop BrowserStop, Search BrowserSearch, Favorites
BrowserFavorites, HomePage BrowserHome, Back BrowserBack (ours "GoBack"), Num_Lock NumLock, Scroll_Lock ScrollLock,
ISO_Level3_Shift AltGraph, Multi_key Compose, Meta_L/R "Alt", dead_* "Dead", else gdk_keyval_name, else "Unidentified".
Today an unnamed key is dropped (H/gtk_input.c:786 returns NULL). buf is 8 bytes: return static strings for long names.
AltGraph and Compose must not count as modifiers in mods.

Codes by hardware keycode (nsh keyboard.rs:715-900; our index = keycode-8):
79 AudioVolumeMute, 7A AudioVolumeDown, 7B AudioVolumeUp, 7C Power, 7D NumpadEqual, 80 ShowAllWindows, 81 NumpadComma,
82 Lang1, 83 Lang2, 84 IntlYen, 88 BrowserStop, 89 Again, 8B Undo, 8C Select, 8D Copy, 8E Open, 8F Paste, 90 Find,
91 Cut, 92 Help, 94 LaunchApp2, 96 Sleep, 97 WakeUp, 98 LaunchApp1, A3 LaunchMail, A4 BrowserFavorites, A6 BrowserBack,
A7 BrowserForward, A9 Eject, AB MediaTrackNext, AC MediaPlayPause, AD MediaTrackPrevious, AE MediaStop, AF MediaRecord,
B0 MediaRewind, B3 MediaSelect, B4 BrowserHome, B5 BrowserRefresh, BB NumpadParenLeft, BC NumpadParenRight,
BF..CA F13..F24 (hex; 5D Lang5, 61 IntlRo, 62 Lang3, 63 Lang4, 64 Convert, 65 KanaMode, 66 NonConvert).
R/packages/keymap/dom.blood has the same numbers in its `xkb` column.

### 2.h GtkAccessibleText for drawn editors (nsh has none: ours alone)

Data: BnAccess has_text, text, text_skipped, text_from/to (bytes), text_caret, n_lines of bn_line{from,to,box}
(H/bn_wire.h:707-712; R/native/node.blood:299-318). Interface (GTK >= 4.14, machine has 4.14.5): vfuncs get_contents,
get_contents_at (granularity CHARACTER, WORD, SENTENCE, LINE, PARAGRAPH), get_caret_position, get_selection,
get_attributes, get_default_attributes; then gtk_accessible_text_update_contents / _caret_position /
_selection_bound on change. All offsets are CHARACTERS of the whole part: convert bytes; decide whether to add
text_skipped (do not: GTK only holds the part). LINE from `lines` (they include the break), words by
pango_get_log_attrs.
- BnView is G_DEFINE_FINAL_TYPE (H/gtk_view.c:7) and access arrives after creation, so the interface cannot be added
  per view. Suggestion (unverified): a small child widget of its own type with role TEXT_BOX that implements the
  interface, made when has_text; or a BnTextView subtype if the core can say so at create.
- Caret moves and typing by the reader are not in this GTK interface (read-only); SELECT/Typed stay unused.
- Guard with GTK_CHECK_VERSION(4,14,0). No component in R/base fills access.text yet (rich_editor.blood:100 is
  WANTS_TEXT): without that nothing can be checked but a probe node; tell the owner.

## 3. Form in the library

No Blood type changes are needed for most of it; every public name exists. New things are C:
- H/gtk_host.h struct _BnView: add `BnTouch touch`, `BnTyping typing` (+ `gboolean told_composing`), menu items,
  zoom, take-keys is global. H/gtk.c apply(): one case per op.
- Keep the files by topic: fingers and pinch in a new H/gtk_touch.c, paste/drop goods in a new H/gtk_goods.c (check
  that the build picks them up: checks/host.sh uses desktop/host/gtk*.c; see also R/desktop package build list).
  gtk_input.c is 1094 lines already, and linux-looks (wave 4) also touches gtk*.
- Byte stream: host -> core only the events of H/bn_wire.h; nothing about gestures is decided in the host except what
  native widgets do (scroll, zoom, menu, paste, submit).
- checks: H/bn_wire.h BN_PROBE_* (only COMPOSE = 100, :899) is the way for tests to drive a handler; bn_probe
  H/gtk.c:662. New probes need bn_wire.h/native_host.h edits (core's file: note it) or call the C functions directly
  from checks/host.c as it does now.

## 4. Tests worth having

nsh tests that pin behaviour:
- text_input.rs:2442: 'a', Shift+A, Return type; BackSpace, Delete, Ctrl+x do not; Ctrl+z and Ctrl+Shift+Z undo, z not.
- text_input.rs:2456: Submit+none true; BlurAndSubmit+Ctrl true; Submit+Shift false; BlurAndSubmit+Alt false; Newline false.
- text_edit.rs:1088 (nsh-core): "a\r\nb\r\n" -> multiline "a\nb\n", one line "a b".
- keyboard.rs:1121: the media/browser table of 2.g.
- input.rs:4187: (Down,(0,0.125)) stays; (Down,(0,0)) -> (0,1) whole notch.
- input.rs:4475: GDK 1 left 2 middle 3 right 8 back 9 forward, 4..7 none. :4498: held from state: none/Ctrl -> none,
  BUTTON2 -> middle, BUTTON3 -> right.
- input.rs:4322, :4339: menu items keep GTK order; only allowed actions; empty -> none.
- input.rs:4728 two fingers zoom a zoomable scroll view; :4878 Ctrl+wheel zooms around the pointer; :4792 taps of a
  finger count up; :5014, :5198 a press in a field's padding focuses it; :5036 box-none rects; :5287 no press if the
  target became disabled/hidden/detached before release.
- system.rs:2211 the image/file rule of 2.e. file_drop.rs:552 link-only drag accepted; :697 only odd schemes refused;
  :723 moz-url decoding.

Attacks:
- 70 fingers; the same id down twice; up without down; node removed, disabled or hidden while a finger is on it, while
  FINGER names it, while a pinch runs, while a long press waits; two fingers' moves queued before a turn (d must hold).
- FINGER, PASS_KEY, INSERT, EDIT, ZOOM_TO for unknown or removed ids; TYPING on a non-field; field switching to
  multiline while composing; truncated op buffers (checks/host.c already fuzzes: add the new ops).
- INSERT of 10 MB, past max_len, "\r\n", into read-only, during composition, Hebrew/Arabic (byte vs character offsets
  in SELECT, CARET, AccessText).
- Paste: empty clipboard, huge image, file with \x1f in its name, non-UTF-8 name, html with NUL, node removed while the
  async read runs (keep id + born, not the pointer: on_pasted H/gtk.c:526 checks only id).
- Secret field: TAKE_KEYS "*" must not get letters; PASTED must still obey HOLDS.
- Zoom 0, NaN, zoom_min > zoom_max; scroll view removed during a glide; RTL window: overpull signs, menu place.

## 5. Order of steps (each lands alone)

1. replaces() with `d`; WHEEL place; buttons 8/9; held; key names/codes; KEY c=2 on focus loss. Small, window.sh.
2. TYPING: hints, colors, hide caret, select on focus, send from multiline. SUBMIT rules.
3. Fields talk: COMPOSING, CARET, TYPING, INSERT, END_COMPOSING, scroll place of text areas.
4. EDIT and MENU / MENU_ITEM.
5. Paste (PASTED, HOLDS) and the goods writer; then OFFER / TAKE_DROP / DROP on the same writer.
6. TOUCH: slop, finds, fingers with ids, FINGER, pen, long_ms against the menu, 130 ms ACTIVE.
7. BnScroll: by_user, wheel, smooth_wheel; PINCH (touchpad, Ctrl+wheel); zoom with ZOOM_TO/ZOOMED; SCROLLING.
8. TAKE_KEYS, PASS_KEY, TYPE_INTO (not used by R/base yet; check `capture_keys` users before spending much).
9. AccessibleText.

Cannot be verified on this Linux machine: real touch (only calling the handlers), touchpad pinch, pen, a real input
method's preedit and commit (the probe only emits preedit-changed), on-screen keyboard hints, what a screen reader
says, Wayland clipboard/drop behaviour without labwc. Under Xvfb with Openbox and xdotool (checks/window.sh) one can
check: side buttons, middle click, Ctrl+wheel, Return/Shift+Return, Page keys, clipboard paste with xclip-like
sources (unverified which tools are installed), AT-SPI Text via checks/access.py. Drag and drop from another
program is hard there (unverified).
