# Building plan: macos: input and fields

Paths: `ours` = /tmp/claude-0/s/582132403189/scratchpad/read, `nsh` = /tmp/claude-0/s/582132403189/scratchpad/nsh/src.
Ours: H = `desktop/host`. nsh: M = `crates/nsh-platform-macos/src`, C = `crates/nsh-core/src`.
Line numbers are of the read copy (HEAD 29d30ff). "(unverified)" = read in part or inferred, not checked. Nothing was compiled or run.

Both dependencies are in the trunk (core input/gestures/fields, macOS services). The core has every event and command this
package needs, so the work is ObjC in H/appkit*.{h,m} plus checks. The core stays untouched unless a question in 6 says so.

## 1. What exists now

Done already (do not redo):
- Physical key code and unmodified key on a Mac: H/appkit_input.m:245 `bn_place_name` (has Fn, ShiftLeft/Right, MetaRight, Numpad*), :269 `base_of`, :319 `push_key` sends name, typed, place, base. Side follows from the code's suffix in the core. On GNUstep the code is empty (:259).
- Edit commands (BN_OP_EDIT undo..selectAll): H/appkit_app.m:510 `edit`, :566; drawn editors get them as events (native/fields.blood:235 `take_edits`).
- Typing into drawn editors with input methods, caret for the IME (BN_OP_TYPE_AT): H/appkit_input.m:470-540.
- Screen reader text of drawn editors (letter, line, selection, frames): H/appkit_access.m:112-134 and :548-594; checks H/appkit_app_checks.m:341-351. Feature 7 is done unless a Mac run shows otherwise.
- Long lists and many updates, timed: H/appkit_rough_checks.m:592 `long_lists`, :672 `many_updates`. Feature 8 is done on GNUstep; no Mac numbers.
- Momentum stays with the node the fingers began on: H/appkit_input.m:841 `wheel` (`pointer.wheel`). Phases are not sent because BN_EV_WHEEL has none (nsh's event has none either).
- Ctrl+click opens the menu (:751); menu key and Shift+F10 send context (:326 `bn_open_context`); window drag after 3 pt (:800).
- Drop of files and text with its place: :935 `bn_drag`, :940 `bn_drop`.
- Enter with Cmd/Ctrl/Option in a multiline field is the app's: H/appkit_field.m:616. Smart quotes/dashes/replacement are off in non-text multiline fields: :464.

Not host work (components or core already do it):
- Snapping/paging: the native `ScrollAxes` has no such field (native/node.blood:122-146); base/scroll_area.blood:128 snaps itself. Fades: the component draws gradients (base/scroll_area.blood:266). Pull: native/scrolls.blood:50 `on_pull` needs only BN_EV_SCROLLING with `past` from the host.
- Long press (500 ms), aux click, drags, pinch by two fingers, back/forward by side buttons (native/scene.blood:1177 `goes_aside`): the core makes them from pointer events. The host only has to send them.

Missing in the host (apply() at H/appkit.m:554 sends unknown ops to `bn_app_command`, which skips them by length):
BN_OP_TOUCH, TYPING, MENU, TAKE_KEYS, PASS_KEY, TYPE_INTO, INSERT, END_COMPOSING, TAKE_DROP, ZOOM_TO, the BnStick tail of
BN_OP_FRAME (H/appkit.m:518 `set_box` reads 8 floats only), most of BnScroll (H/appkit_scroll.m:108 reads x, y, bars),
events OFFER, DROP, PINCH, SCROLLING, ZOOMED, CARET, COMPOSING, TYPING, PASTED, MENU_ITEM, pointer button/kind/held/pressure.
`about` (H/appkit.m:552) already reads the node id for ops <= BN_OP_SELECT, so TOUCH/TYPING/MENU/CARRY get `v`; the others read their own id.
GTK has none of TAKE_KEYS/TYPING/SCROLLING/OFFER either (only stick), so there is little to copy; the contract is H/bn_wire.h:979-1018.

## 2. and 3. Each open feature: how nsh behaves, and the form here

No new public Blood API. All names below are ObjC inside H.

### A. Buttons, pointer data, aux clicks, long press
Ours: `push_pointer` (H/appkit_input.m:592) sends code = phase only; no otherMouse* and no rightMouse pointer events (:971-976).
Wire (H/bn_wire.h:848-857): code = phase | button<<8 | kind<<16 | held<<24; a b place; c clicks; d finger id (0 = mouse); text = window x, y, pressure 0..1, tilt x, y degrees, joined by \x1f.
BUTTON ORDER DIFFERS: AppKit `buttonNumber` 0 left, 1 right, 2 middle, 3 back, 4 forward. Wire: 0 main, 1 middle, 2 secondary, 3 back, 4 forward (native/event.blood Pointer). Swap 1 and 2. Held = bit per WIRE button, from `NSEvent.pressedMouseButtons` with bits 1 and 2 swapped.
nsh: names Middle/Back/Forward, >=5 Other(n) for aux only (M/input.rs:96-100, :3903-3925); held button = left, else right, else 2..4 (M/input.rs:3927).
Do: add `otherMouseDown/Dragged/Up:` and make right down/up send pointer events. Send to the innermost BN_WANTS_POINTER node (nodes with `on_aux_click`/`on_long_press` arrive with that bit: native/wire.blood:709). Buttons 3 and 4 go to node 1 if nothing wants them. Ignore >4.
Right button: if the context menu took the press (`context()` returned YES) send no pointer events for it (M/input.rs:1375-1397 cancels the aux click). The core itself drops secondary aux clicks over BN_WANTS_CONTEXT (native/touch.blood:741-744).
BN_EV_PRESS (H/bn_wire.h:894) also wants b c = place in node, d = 0, text = window place; ours sends a and mods only (:823). `bn_press` (:608, key press) stays `a` only.
Right-up and other-up must reach the node even after the pointer left (keep the pressed node per button). `BNWindow sendEvent` already swallows other-button events of a dismissing press (:1078-1096).
130 ms: in a scroll view hold BN_EV_ACTIVE back 130 ms or until release, none if it scrolls (bn_wire.h:987; C/input.rs:47 SCROLL_PRESS_DELAY). Ours `set_active` at once in `mouse_down` (:751-797).
Other numbers, core side, for checks: PRESS_SLOP 10, PAN_SLOP 6, PRESS_RETENTION 8, LONG_PRESS 500 ms (C/input.rs:22-49).

### B. Larger press areas, pointing (BN_OP_TOUCH)
`bn_touch` (H/bn_wire.h:633-649): slop sides, ways|leaves, for_good, long_ms, finds. Mac needs slop and finds only (ways/for_good/long_ms are for fingers; long press is the core's).
Store `BnSides slop; uint8_t finds` on BNView; change `hit_in` (H/appkit_input.m:41): hit if inside bounds grown by slop, later siblings and children first, slop clipped by what clips the node (`wrap`). Finds: INSIDE = not itself; ITSELF = no children; ALL = whole subtree even if ancestors are inert/unclipped. The rule to match is native/hit.blood:32-93 (read it; `reaches(r, p.slop, ...)`). `hover_at` and `wheel` use `bn_hit`, so they follow.

### C. Pen (tablet)
nsh (M/input.rs:3185-3233): proximity event: `eraser = entering && pointingDeviceType == Eraser`, kept until the next proximity. Every mouse event (all down/up/drag types + moved) or TabletPoint with subtype TabletPoint: pressure clamped 0..1; tilt = `event.tilt` * 90 degrees each axis, +y toward the bottom; barrel = buttonMask has PenLowerSide or PenUpperSide. A mouse event without that subtype clears the pen state. Release/cancel report pressure 0 (M/input.rs:3249-3290); a mouse reports 0.5 while down, 0 otherwise (core default, unverified for hover).
Do: kind 2 pen / 3 eraser in code; barrel has no wire field (held secondary covers it, unverified). `tabletProximity:` on BNWindow/BNStage. GNUstep has none: `#ifndef GNUSTEP`, `--types` only.

### D. Magnify and rotate (BN_EV_PINCH), and Ctrl+wheel
Only nodes with BN_WANTS_PINCH (0x2000000), or a scroll view that zooms (section F).
nsh pinch (M/input.rs:3753-3825): phase Began/Changed/Ended|Cancelled -> start/move/end; other phases ignored; the nearest listener keeps the gesture from start to end; a node that pinches natively nearer than the listener takes it instead.
Wire (bn_wire.h events enum, and signal.blood:122): code = phase (0 start,1 move,2 end,3 cancel), a = scale since start, b = degrees clockwise, c d = place in node, text = window place.
AppKit: `magnification` is a step: scale = max(0.01, scale * (1 + m)) (M/input.rs:3753-3760). `rotation` is counterclockwise degrees: turn -= rotation (:3819-3823). Magnify and rotate come as separate gestures at once: keep one state per node, one START on whichever begins first, one END when both ended.
Ctrl + wheel with BN_WANTS_PINCH: send it as BN_EV_WHEEL with Ctrl in mods (bn_wire.h:998); the core makes the pinch. So `wheel` must let Ctrl+wheel go to a BN_WANTS_PINCH node even without BN_WANTS_WHEEL.
On the Mac the trackpad and the touch pointer are never both, so no doubling.

### E. Wheel latching and steps
nsh (M/input.rs:4409-4520, :4671-4745): trackpad gesture + momentum stay on the view of the first move; MayBegin clears the latch and stops glides; mouse notches stay on one view while the same axis repeats within 200 ms (WHEEL_LATCH, C/input.rs:35, :1127); an inner view sliding under the pointer does not take over; a view at its edge does not hand the rest outward.
Ours: notches re-hit-test each time (`pointer.wheel = gesture ? to : nil`). Add `last_time`, `axis` and latch 200 ms. For the app's BN_WANTS_WHEEL keep sending raw deltas negated, `c` = precise (lines for a mouse, do NOT multiply by 10).

### F. Scroll views: state, stick, zoom, gliding wheel, BnScroll
Read all of `bn_scroll` (H/bn_wire.h:608-628): by_user 0 = ignore wheel, scroller and drag (app scroll still works); bounce 0 platform / 1 always / 2 never -> elasticity (now always Automatic: H/appkit_scroll.m:136-137); wheel = points per notch (0 = AppKit's); smooth_wheel; fling (AppKit momentum cannot be changed: ignore, say so); bar_inset -> `scrollerInsets`; zoom_min/max; keyboards ignored.

BN_EV_SCROLLING (only if wants BN_WANTS_SCROLL_STATE 0x4000000): code 0 rest, 1 drag, 2 glide; a b = points past the edge (<0 left/top); c d = points/s. Send on each phase change, and every step while past an edge (bn_wire.h:1000-1001). `moved:` (H/appkit_scroll.m:64) clamps the offset: take `past` = raw - clamped there.
Phase from the wheel event: phase Began -> drag; phase Ended -> rest (or glide if momentum begins); momentumPhase Began -> glide; momentum Ended -> rest; thumb drag (`BNScroller`, H/appkit_scroll.m:44-59) = drag; `bn_glide_step` = glide. nsh events for comparison: DragStart at gesture begin, DragEnd at finger lift, MomentumStart/End around the glide, ScrollEnd after all (M/scroll.rs:3886-3930, :4039, :4094-4180). nsh waits 100 ms for momentum after a lift (M/scroll.rs:89): do the same before saying rest, or the core's `on_pull` sees rest instead of a release. `on_pull` fires when phase leaves Drag, using the last `past` (native/scrolls.blood:184-192), so the last drag report must carry the real `past`.
Velocity: nsh's estimate is M/scroll.rs:113-124 (merge <2 ms, reset >200 ms, keep 0.2 of old); a simple two-sample speed is enough (unverified whether any component needs more).
Refresh spring stiffness etc. (M/scroll.rs:126-138) is AppKit's own elasticity here; do not port.

Stick (BnStick, H/bn_wire.h:768-787): parse after the frame (as gtk.c:574), shift the frame as gtk_view.c:461-485 `held_along`/`held_by` (top wins over bottom, left over right, clamp to parent's content box; also with padding and borders), recompute in `moved:` and on every frame/content change; draw stuck views above siblings. Then, and only then, add `stick` to `can` in H/appkit_app.m:151 (and :147 on GNUstep; GNUstep can do it too): the core counts on it (native/stick.blood:41-43).

Zoom (zoom_max != 1; bn_wire.h:1002): the node zooms itself by pinch, Ctrl+wheel; then BN_EV_ZOOMED a=zoom, then BN_EV_SCROLL with offset in SHOWN points. BN_OP_ZOOM_TO u64 node, f32 zoom, x, y, u8 smooth (:53). Use `allowsMagnification`, `min/maxMagnification` on NSScrollView (not in GNUstep; unverified). bounds origin is in unzoomed units there: multiply by magnification for SCROLL and divide for SCROLL_TO. nsh: Ctrl+wheel step = scale * 1.1^(-lines), ends 300 ms after the last (C/input.rs:40, :45, :1119; M/input.rs:3827-3870); a pinch keeps the point under the fingers, rubber-bands past limits and springs back (M/scroll.rs:3592-3650); `bn_scrolls` must allow both axes when zoomed.

Gliding wheel (smooth_wheel; nsh M/scroll.rs:3935-4038): only for notches (not precise), not while a gesture runs, not zoomable, not with reduced motion. Notches add to the TARGET, not to where the glide is. Curve is packages/scrolling/wheel_glide.blood:8-100 (= C/scroll/wheel_glide.rs:67-79): frame 1000/60 ms; 12 frames up to 120 pt, 6 from 480 pt, linear between; cubic-bezier(0.42,0,0.58,1); starts one frame in; retargeting keeps the speed. Port those 4 functions to C and step them in `bn_move` (as `bn_glide_step`, H/appkit_scroll.m:159). Without smooth_wheel a notch lands at once: override BNScrollView `scrollWheel:` for non-precise events when `wheel` > 0 or smooth: delta_points = lines * wheel.

### G. Keys: sides, Fn, app first, keys taken first, type into
Modifiers (nsh M/keyboard.rs:1-55 order, :886-945): each modifier key is its own KeyDown/KeyUp with its code, held codes tracked so that releasing one Shift while the other is held is still reported; Fn (keyCode 63, NSEventModifierFlagFunction) is reported as "Fn"; CapsLock direction from the flag. Ours `modifier_key` (H/appkit_input.m:432) compares flags only: no Fn, second Shift press/release silent. Use keyCode + held set. Window losing the keyboard: send key up with c:2 for all held (bn_wire.h:1018; nsh clears without reports, the wire asks for them). Ours `windowDidResignKey` (:1138) sends none.
Key name: ours calls keyCode 114 "Insert" (:302), nsh "Help" (M/keyboard.rs:853-884). Keep ours unless you want nsh's (web says Insert for that key on Windows, Help on Mac).
BN_EV_KEY c (bn_wire.h:890-893): 1 composing, +2 cancelled, +4 waits. Ours never sets c. Set 1 for keys during marked text.

App's shortcuts before menus and fields. nsh: a per-surface local monitor runs the app keymap first; consumed means no menu, no field, no beep; skipped while composing; secure field keeps typed characters and Backspace/Delete (M/keymap.rs:1-20, :67-195, :296); Cmd+Q, Cmd+H, Option+Cmd+H, Cmd+M, Ctrl+Cmd+F (dev Cmd+R) are never the app's (M/keyboard.rs:621, test :1081).
Ours: `performKeyEquivalent:` (H/appkit_input.m:1111) lets `super` (menus) go first.
The host does not know the keymap. It has two tools:
 (1) BN_OP_TAKE_KEYS: u16 n, then (u32 mods, text) each, "*" = all (bn_wire.h:51, :1011-1015). The core sends only captures on the focus path and `when == .Always` shortcuts (native/keys.blood:333, native/captures.blood:88-104).
 (2) Any key sent with c:4 is answered by BN_OP_PASS_KEY (u8, 1 = not used) (native/app.blood:47-50).
Proposed: in `sendEvent:`, for a key down that (a) matches the take list, or (b) has Command and is not one of the reserved five, send it with c:4, keep the NSEvent in a FIFO, return; on PASS_KEY 1 replay it: `[super sendEvent:e]` (or menu `performKeyEquivalent:` then super) with a flag that skips interception; on 0 drop it. While one waits, queue later keys behind it too (order). Never intercept with marked text (field editor `hasMarkedText` or BNView `marked`) or in a `secret` field (purpose 1 or BnTyping secret). Matching a letter: the key that types it, else US position (ours has `latin()` :236).
(b) makes every Command chord round-trip, which is what nsh's order needs; drop (b) if question 1 says so. Is the reply fast enough: the app runs on the same main loop via bn_turn, so it arrives in the next update (unverified in menus/modal loops).
Menu item labels for shortcuts: packages/keymap/native_menu.blood `key_equivalent` already exists; nothing for the host.
TYPE_INTO (u64, 0 = none; bn_wire.h:52, :1016): while nothing is focused, give that field focus when an input method begins composing. The core already handles plain letters with BN_OP_INSERT. Needs an invisible input client on the stage: simplest is BNStage adopting marked text like BNView does, or focus on the first keyDown that `interpretKeyEvents:` turns into setMarkedText (unverified; Mac only).

### H. Typing settings per field, Return, select on focus, colors (BN_OP_TYPING)
`bn_typing` (H/bn_wire.h:666-686). Keep a BnTyping on BNView; apply in `bn_set_field` (H/appkit_field.m:477) and again when the field editor attaches (`dress_editor`).
- correct/spelling: 0 system, 1 no, 2 yes. The core already forces no for passwords (native/fields.blood `typing_of`). nsh: correct = autoCorrect && !visible password; sets continuousSpellChecking, automaticSpellingCorrection, and quote/dash/replacement = correct && the user's NSSpellChecker setting (M/text_input.rs:4760-4778). Apply to the field editor AND to NSTextView (ours only sets completion at :384 and disables at :465). correct=yes on a code field still obeys the user setting.
- on_return (BN_DOES_AUTO 0, SEND, SEND_AND_LEAVE, BREAK; H/bn_wire.h:650-662). SEND: BN_EV_SUBMIT also from a multiline field; Shift or Alt+Return break (bn_wire.h:1008-1010). Do it in `textView:doCommandBySelector:` (H/appkit_field.m:616): insertNewline without Shift/Option -> SUBMIT; with -> `insertLineBreak:`/`insertNewlineIgnoringFieldEditor:`. BREAK: let AppKit insert. SEND_AND_LEAVE = SEND (core blurs). Single line always submits (:604).
  nsh (M/text_input.rs:1068-1095): with marked text Return only commits and never submits; Shift+Return breaks a multiline submitting input; default multiline = newline, single = submit (C/mount.rs:813-821); Option/Ctrl+Return are line breaks there (website/docs/macos.md:409).
- select_on_focus (nsh M/text_input.rs:608-615, :4228-4262): a click that focuses selects all after mouse tracking, only if clickCount 1, no Shift/Ctrl, and nothing got selected; other focus selects at once; a selection the app set before wins (ours `v->chosen`, `bn_edit_begins` H/appkit_field.m:525). Setting the caret at a press must not undo the select-all (M/text_input.rs:6649-6675).
- caret/selection colors: `insertionPointColor`, `selectedTextAttributes`; hide_caret: clear caret color. keyboard/capitals/label/look/autofill: no meaning on a Mac (autofill could map to `contentType`; unverified).

### I. What a field tells; insert; end composing
tells bits (bn_wire.h:665): CARET 1, COMPOSING 2, TYPING 4, PASTE 8, HOLDS_PASTE 16.
- CARET: BN_EV_CARET a b c d = x y w h in the node; only on change; coalesce to the next run-loop turn after edits, scroll or layout (M/text_input.rs:750-830, :2299-2344). TextKit 2's sync rect may be an estimate or zero: ensure layout first. Also send on focus.
- COMPOSING: BN_EV_COMPOSING with the marked text, "" when done. nsh order: start/update of composition before the text change that holds it; end after the committed text (M/text_input.rs:540-600). Field delegate: `textDidChange` + `setMarkedText`/`unmarkText` need a BNField field editor subclass or `NSTextViewDidChangeSelection` (ours has none).
- TYPING: BN_EV_TYPING name per insertion, before the change: "Enter" for \n or \r, else the inserted text, "Backspace" for a deletion with a range (M/text_input.rs:1119-1150, :6697). Put it in the `may_change` path (H/appkit_field.m:43); not for app-made changes (`silent`).
- Selection is already BN_EV_SELECT (H/appkit_field.m:215); leave it.
- BN_OP_INSERT u64 node, text: typed at the caret over the selection, one undo step; composing text is committed first (bn_wire.h:48, native/fields.blood:196-201). `bn_type` (H/appkit_field.m:491) does most: add undo grouping (`breakUndoCoalescing` before and after, M/text_input.rs:6581-6620), flatten newlines in a single line, respect max_len, do nothing if read-only; a field without focus gets the text at the remembered caret.
- BN_OP_END_COMPOSING: `[editor unmarkText]` + `[inputContext discardMarkedText]`; for BNView `bn_stop_composing` (:493).

### J. Paste of pictures and files
nsh (M/system.rs:1740-1800, M/text_input.rs:833-850, :2884): read only on the user's paste; report first (only if listened), then paste the text unless held. Goods: text, html, per pasteboard item: file URL wins if Finder put it (com.apple.finder.node/noderef), if it has no picture type, or the path is readable; else image png/jpeg/gif/webp as is, TIFF/BMP -> PNG; TIFF ignored when the item has a file URL. Paste is offered in the Edit menu for any type while the app listens (`validateUserInterfaceItem:`, M/text_input.rs:2437).
Here: when tells & PASTE (or a drawn editor with on_paste), override `paste:`/`pasteAsPlainText:` on the field editor, BNArea and BNView (:982): send BN_EV_PASTED with the goods string, then `super` unless HOLDS_PASTE. Fields never take files/pictures themselves (native/goods.blood:213-216). Drawn editors without it keep BN_EV_PASTE text.
Goods string (bn_wire.h:842-851, parsed native/goods.blood:232-260): parts joined by \x1e, first char t h l k f; files FIRST; a file = name \x1f path \x1f MIME \x1f size-in-bytes \x1f url \x1f flags (t temporary, b too large). Bytes are never sent: a picture in no file must be written to a file (flag t) in an app temp dir that lives until quit. `paste_most` > 0: bigger files are named with b and not read.

### K. Drops (BN_EV_OFFER, TAKE_DROP, DROP)
Ours: Copy only, no links/pictures/promises, DRAG_OVER only; registers file URL + String (H/appkit.m:378-382).
Register also public.url, public.png/jpeg/tiff/gif, org.webmproject.webp, `NSFilePromiseReceiver.readableDraggedTypes` (M/file_drop.rs:40-135).
Each drag update over a new node or place: BN_EV_OFFER (a b in node, text = kinds `k<mime>` plus what is already known: links `l`, file names) and keep BN_EV_DRAG_OVER (unverified whether Offer alone sets the hover look; check native/goods.blood `note_offer`). Accept if the node has BN_WANTS_DROP until BN_OP_TAKE_DROP (u8) says otherwise. Operation: Copy if the source allows, else Generic, else none; never Move/Link (M/file_drop.rs:202-213).
Item rules (M/file_drop.rs:349-375, :426-460, :568, :606-660): item with a file = the rule in J; no file and public.url that is http/https (at most the core's URL length, C/platform.rs:2225) = link; all-non-file items: a promise beats its web link; pictures named stem of the file or `image-N`; only regular files; at most MAX_PICKED = 100 files (`FilePickRequest::new(true,0).limit`, C/picker.rs:119-124). Read files off the main thread; promised files: receive into `NSTemporaryDirectory()/...-drop-pid-n`, a failed one is logged and left out, deliver BN_EV_DROP once all advertised counts have reported (tests :1094, :1137). nsh deletes the folder after reading bytes; here the paths must stay.
BN_EV_DROP: a b place, text = goods (all of it). Keep DROP_FILES/DROP_TEXT out when DROP is sent (the core derives `.Drop.what` from it).

### L. Menus: Look Up, Share, Speech, app items
Ours: selectable text menu is English "Copy"/"Select All" (H/appkit_input.m:710); fields get AppKit's own menu.
nsh system menu (M/text.rs:3999-4260, :4262-4275): [Look Up “text” (first 30 chars, then …) + separator, only with a non-blank selection], Cut (off), Copy, Paste (off), Select All; separator + Share… (NSSharingServicePicker, 1x1 rect at pointer, edge 1) when there is text; separator + Speech submenu (Start Speaking when text, Stop Speaking while speaking). Titles from com.apple.AppKit's MenuCommands strings table with English fallback. Look Up = `showDefinitionForAttributedString:atPoint:` (M/view.rs:1600-1618). Translate is not offered. Services: register the string send type and make the view the requestor (M/text.rs:3930-3995).
App items (BN_OP_MENU: u16 count, then bn_action, bn_wire.h:26): put them in this menu and in a field's (`textView:menu:forEvent:atIndex:`); choosing sends BN_EV_MENU_ITEM `name\x1fselected` to that node (native/fields.blood:255-268, signal.blood:132).
Edit menu at the pointer for a component's own selection (nsh M/edit_menu.rs, whole file: only the asked of Cut, Copy, Paste, Select All, separator before Select All, `autoenablesItems` NO, opened on the next run-loop turn, then the pointer press is cancelled): nothing on our wire asks for it (question 4).

## 4. Tests

nsh tests that pin behavior (input -> expected):
- M/keyboard.rs:1044 typing keys: letters/Option chars/dead key type; Cmd, Ctrl, Esc, Return, Tab, Space, arrows do not.
- M/keyboard.rs:1081 capture all: Cmd+Q/H/M, Option+Cmd+H, Ctrl+Cmd+F stay the menu's; Cmd+S, Shift+Cmd+Q, Ctrl+Q, Q are captured.
- M/keymap.rs:497 a shifted letter keeps the event's own char; :512 Cmd+digit is the US digit; :482 F keys; :468 a menu command is the key its binding names.
- M/file_drop.rs:1175 source mask Copy|Generic|Move -> Copy; only Move -> none. :1203 item: readable file beats its picture. :1337 TIFF drops as PNG. :1549 no more pictures than the limit. :1570 only regular files. :1737 link-only item -> links. :1788 promise beats web link. :1832 inline picture beats web link. :1858 ftp/plain text -> no drop.
- M/scroll.rs:4905 scroll keys (arrow 40, page 0.875 of view); :4830 zoom stays within limits unless fingers stretch; :4851 wheels move zoomed content both ways; :5300 fades (component here).
- M/input.rs:5484 other buttons follow AppKit numbers; :5092 shortcut keys on any layout.
- M/edit_menu.rs:211 menu layout order.

Checks to add to H/appkit_input_checks.m (helpers in H/appkit_checks.h: make, wants, field, mouse/key events, run, event, got, said, CHECK):
- other button 2 -> code button 1; button 1 -> button 2; held bits swapped; side button with no listener reaches node 1.
- slop: press 5 pt outside a slop-8 node hits it; a later sibling over that spot wins; a clipping parent cuts it.
- TYPING SEND in multiline: Return -> SUBMIT, Shift+Return -> newline; in marked text -> neither; BREAK -> newline; single line -> SUBMIT.
- INSERT over a selection, one undo restores; into a right-to-left text; empty; 1 MB; read-only; max_len; node removed in the same buffer.
- CARET only on change; none for a field without tells; field removed while queued (the run-loop callback must look the node up again).
- paste/drop: empty pasteboard; \x1e or \x1f in a file name (leave the file out) or in text (strip); a text that starts with `f` is not a file; 10000 files; picture only; HOLDS_PASTE leaves the field unchanged.
- TAKE_KEYS: "*" in a field -> key with c:4, PASS_KEY 1 -> the letter appears once, 0 -> not at all; two keys waiting keep order; focus removed while waiting; secret field never held.
- stick: header at top of a scrolled list stays; parent scrolled away takes it along; node removed while stuck; right-to-left (offsets count from the left).
- zoom: ZOOM_TO far past limits, NaN, 0 -> clamped; scroll offsets in shown points.
- truncated TOUCH/TYPING/TAKE_KEYS buffers do not crash (existing broken-buffer checks cover new ops only if added to the random trees; unverified).

## 5. Order of work (each lands alone)

1. Pointer: buttons, held, kind, pen, place text in PRESS, 130 ms active. (GNUstep for buttons.)
2. BN_OP_TOUCH slop/finds in hit testing; wheel latch 200 ms; Ctrl+wheel to PINCH nodes.
3. Keys: modifier held set and Fn, c:1 and c:2, then TAKE_KEYS/PASS_KEY with the FIFO, then Cmd chords (question 1), TYPE_INTO last.
4. TYPING: on_return, select_on_focus, spelling/quotes, colors.
5. INSERT, END_COMPOSING, CARET/COMPOSING/TYPING.
6. Goods writer (one function for paste and drop): PASTED, then OFFER/TAKE_DROP/DROP, links, pictures; promises separately.
7. MENU items, then Look Up/Share/Speech/Services.
8. Scroll: BnScroll fields, BN_EV_SCROLLING, stick + `can stick`, smooth wheel, zoom.
9. Magnify/rotate.

Verifying: `scripts/check-gnustep.sh` (needs GNUSTEP_ROOT), `--types` for `#ifndef GNUSTEP` code (add missing declarations to scripts/apple_declarations.h), `scripts/first-mac.sh` on a Mac.
Not verifiable on Linux: trackpad phases, momentum, elasticity, magnify/rotate, tablet, magnification, promised files, NSSharingServicePicker/speech/Look Up/Services, real input methods, TextKit caret rects, VoiceOver, key codes (empty on GNUstep). Say so in the report; factor the logic (button mapping, pinch accumulation, glide curve, sticky shift, goods string) into plain C that the checks call directly.

## 6. Questions the builder must decide

1. App shortcuts before menus: round-trip every Command chord (c:4, PASS_KEY) so that `when: Auto` shortcuts beat menu items as in nsh, or only honour TAKE_KEYS (cheaper; then an app shortcut that equals a menu key equivalent goes to the menu unless it is `.Always`). Proposed: round-trip.
2. Option+Return in a multiline field: bn_wire.h:1008-1010 says Alt breaks the line with BN_DOES_SEND; our host sends Option/Ctrl/Cmd+Return to the app (H/appkit_field.m:616, for-others note on multiline Enter). Proposed: with SEND, Shift/Option break and Cmd/Ctrl go to the app; otherwise as now.
3. Audit lists "snapping" and fades for the host; here they are the component's (section 1). Nothing to add to the wire.
4. "The system edit menu in an app's editor" (M/edit_menu.rs) has no command on the wire; drawn editors show their own menu from BN_EV_CONTEXT. Leave it, or a core change (not in this package's folders).
5. Temp files of dropped/pasted pictures and promises: when to delete (proposed: at quit, and at start old ones).
6. Services and Speech are "marginal" in the audit; cut them first if time is short.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **Text selection context menu is always in English** (marginal, defect). Right click on selectable text on a Japanese system shows 'Copy' and 'Select All'; nsh titles them in AppKit's words.
  nsh: crates/nsh-platform-macos/src/edit_menu.rs:153. Ours: desktop/host/appkit_input.m:712.
