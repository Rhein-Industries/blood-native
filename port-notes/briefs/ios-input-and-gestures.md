# Building plan: ios: input and gestures

Package slug `ios-input-and-gestures`, wave 3. Nothing here runs on iOS: the host can only be type-checked and, as its
README says, run against a small imitation of UIKit (mobile/ios/README.md:6-9). Everything about real UIKit behaviour
below is unverified.

Paths: `nsh:` means /tmp/claude-0/s/582132403189/scratchpad/nsh/src/crates/nsh-platform-ios/src/, `core-nsh:` means
.../nsh/src/crates/nsh-core/src/. All others are our tree.

## 0. The one thing to know first

The wave 2 core is in the tree and speaks wire version 4 (desktop/host/bn_wire.h:13). The iOS host predates it.
`apply` (mobile/ios/uikit.m:558-623) handles ops up to BN_OP_TYPE_AT and falls to `default: break` for the rest, so
BN_OP_TOUCH, TYPING, MENU, CARRY, FINGER, TAKE_DROP, INSERT, END_COMPOSING, EDIT, TAKE_KEYS, TYPE_INTO, ZOOM_TO and
PASS_KEY are all dropped. None of the new events is sent. No host in the tree implements BN_OP_FINGER, BN_OP_TYPING,
BN_OP_TAKE_KEYS, BN_EV_PINCH or BN_EV_SCROLLING yet (grep; only mobile/checks/steps.c:111 names some, to skip them),
so there is no reference host to copy.

The specification is the header. Read these, not the core:
- desktop/host/bn_wire.h:979-1020 the host checklist (fingers, fields, drops, keys, zoom).
- bn_wire.h:620 bn_scroll, :641 bn_touch, :651-690 keyboard enums and bn_typing, :722 bn_action, :774 bn_stick,
  :829-837 new events, :840-856 their constants, :890-910 key, press, wheel and env layouts.
- native/signal.blood:122-157 how each event is read back.
- native/wire.blood:709-717 (WANTS_TOUCH also sets WANTS_POINTER on the wire; `for_good` is the node's own
  WANTS_POINTER) and :762-786 (command layouts).

Most of this package is Objective-C in mobile/ios/. No Blood change is needed: mobile/run.blood:108 passes host bytes
to native.read_signal, and new events go through as they are.

## 1. What exists now, and what is done

| Feature | State | Where |
|---|---|---|
| Focused field above the keyboard; page moves with it | done | uikit_scroll.m:189-257 (ABOVE=12, inset, move_up), uikit_controller.m:288-310 (UIKit's duration and curve) |
| Keyboard put away by drag | done | uikit_scroll.m:94,108 keyboardDismissMode from `drag_keyboard` |
| Keyboard put away by tap | partial | uikit_touch.m:347-352 blurs on a tap on nothing; `tap_keyboard` is not read |
| Content moving with the keyboard for app-drawn layout; bar over it | missing | uikit.m:343 sends 5 numbers; signal.blood:168-175 reads keyboard_ms at index 8 and the curve at 9-12 |
| Return key, autofill, capitals, correction, quotes, look, caret colors | by purpose only | uikit_field.m:262-307; BN_OP_TYPING ignored |
| Return sends | single line only | uikit_field.m:195 |
| Paste | text only | uikit_keys.m:527-529; native fields have no `paste:` override (uikit_field.m:47-57) |
| UITextInput for drawn editors | done, basic | uikit_keys.m:391-525 (marked text, insert, delete; caretRect is the bounds) |
| Caret, composing, typing events | missing | |
| Floating cursor | missing, and no core event | |
| Own menu entries | missing | edit menu uikit_touch.m:642-670 |
| Physical key and unmodified key | done | uikit_keys.m:141-203, push_key :211 |
| Shortcuts while a field has the focus | missing | is_for_text (uikit_keys.m:280-286) ignores modifiers, so Cmd+K stays in the field |
| Finger ids, button, kind, pressure, tilt, window place | missing | push_pointer uikit_touch.m:119-122 sends phase, place, clicks, mods only |
| Pan, pinch, rotation, long press with several fingers | core does them from BN_EV_POINTER; host must feed it | |
| Hit slop, `finds` | missing | hit_in uikit_touch.m:25-34 |
| Zoom, pinch from touchpad, scroll state, sticky | missing | uikit.m:343-351, uikit_scroll.m:38-60 |
| Press delay 130 ms in scroll views | done | uikit_touch.m:11, 291-299 |
| Long press 0.5 s: context, words, menu | done | uikit_touch.m:12, 210-230, 301 |
| Screen edge back | done | uikit_touch.m:602-619 |
| Drop of text and files | old events only (no offer, kinds, HTML, links) | uikit_touch.m:440-509 |
| Keyboard type by purpose, bounce, fling, bar insets | done | uikit_field.m:262, uikit_scroll.m:93-110 |

"ios: services and surroundings" has landed (uikit_system.m; `device` and `can` are sent, :92-96). `can` lacks `stick`.

## 2 and 3. Open features: how nsh does it, and our form

### 2.1 Fingers (do this first; pan, pinch, rotate, long press, pencil all follow)

Core does all gesture recognition (native/touch.blood; API native/gestures.blood:165 on_pan, :201 on_pinch). Do NOT
port nsh's PanActivation, PressRecognizer rules or gesture recognizers for pinch/rotate. Feed pointers.

Send BN_EV_POINTER (signal.blood:147-157, bn_wire.h:853-856):
- `code` = phase | button<<8 | kind<<16 | held<<24. Phase 0 down, 1 move, 2 up, 3 cancel, 4 hover. Kind 0 mouse,
  1 touch, 2 pen, 3 eraser.
- `a b` place in node, `c` clicks, `d` finger number, 0 for the mouse (so number fingers from 1, unique while down).
- `text` = "wx\x1fwy\x1fpressure\x1ftiltx\x1ftilty": window place, 0..1, degrees right and toward the user.
- nsh pressure: force/maximumPossibleForce clamped, 0.5 without force sensing; 0 on up is nsh's DOM habit, not needed.
  Tilt only for UITouchTypePencil (nsh:touch.rs `sample` and `tilt`): t=tan(altitudeAngle); (0,0) if t<=0 or not
  finite; x=atan(cos(azimuth)/t), y=atan(sin(azimuth)/t) in degrees; azimuth is azimuthAngleInView of the root.
- nsh also sends coalesced samples (touch.rs `report`). We have no field for that; skip.
- BN_EV_PRESS: add `b c` = place in node, `d` = 1+finger, text = window place (bn_wire.h:890-895).
- BN_EV_WHEEL (uikit_touch.m:583-590): add text = place in node and in window.

`replaces` (uikit.m:62-66) merges moves by kind, id and code. With several fingers it MUST also compare `d`, or one
finger's move overwrites another's.

The innermost node with BN_WANTS_POINTER hears every finger until it lifts, also outside; a mouse also hovers
(code 4) and its buttons 3 and 4 go to node 1 if nothing wants them. Today `BNFinger` has one `drag`; keep it per
finger (each already has its own BNFinger, uikit_touch.m:172). Tell every button down and up, including secondary:
today uikit_touch.m:277-283 turns it into BN_EV_CONTEXT and sends no pointer.

### 2.2 Who owns a finger: BN_OP_TOUCH and BN_OP_FINGER

Store on BNView from BN_OP_TOUCH (bn_touch): slop (4 sides), ways, leaves, for_good, long_ms, finds. A node with no
BN_OP_TOUCH and WANTS_POINTER behaves as today (its own alone).

Rules (bn_wire.h:984-1001):
- for_good = 0: presses, scroll views and menu work as if the node were not there, but a finger that goes one of
  `ways` must not scroll yet. BN_OP_FINGER(finger, 0): it may scroll, from where it is by then. BN_OP_FINGER(finger,
  node): everything else the finger did is over (no press, no scroll, no menu); send BN_EV_ACTIVE 0 and
  BN_EV_SCROLLING rest for what ended, and go on with BN_EV_POINTER. Both can come more than once.
- for_good = 1: the node's alone (current `f->drag` behaviour) until it has gone one of `leaves` AND something around
  can scroll that way; then the node gets cancel. Mouse stays.
- Current code is wrong for for_good=0: uikit_touch.m:259 takes it as the drag (no press around it), and bn_drags
  (:411-413, used at uikit_scroll.m:23) keeps every scroll view from starting.

The hard part is timing. UIScrollView's pan starts after a slop of about 10 points (unverified); the core's default pan
starts at 10 too (PanOptions.after, native/gestures.blood). The answer comes only after the app has stepped, and
call_soon (uikit.m, bn_push :88) is asynchronous. Plan:
1. A second recognizer on the stage (the "gate"), required to fail by every BNScroll pan
   (shouldBeRequiredToFailByGestureRecognizer, as nsh:touch.rs PanGate `holds_back`, but only for a finger on a node
   with for_good=0 and ways != 0, or for_good=1 with leaves != 0).
2. In its touchesMoved: if the finger has moved and its direction is not in `ways`, fail at once. Else push the
   pointer event and call `bn_run()` (uikit.m:211) right there, so BN_OP_FINGER is applied before the callback
   returns. This is not inside `apply`; `stepping` guards reentry (:213). Check that no caller of bn_run holds state
   that a synchronous step invalidates.
3. BN_OP_FINGER(0): gate fails. BN_OP_FINGER(node): gate begins (state Began), scroll pans fail with it.
4. A claim can come while the scroll view already drags (a pan that scrolled to its end, touch.blood `.Scrolls` then
   pan_begins): stop it by panGestureRecognizer.enabled = NO; YES. UIKit cannot hand that touch back to the scroll view
   afterwards; note this if the core later frees it (touch.blood hand_back).
Whether a scroll pan released by a failed gate starts from the current place as the header wants is unverified.

nsh's own answer for comparison: PanGate and ActivatedPan (nsh:touch.rs), pan_shares_scroll and pan_scroll_offset
(nsh:mount.rs:6757-6800): a sheet's pan runs with the inner scroll view and holds the scroll at -adjustedInset.top
while the sheet moves. Our core does that by taking the finger; no port needed.

Keep uikit_scroll.m:20-34 (which of nested UIScrollViews starts). nsh additionally hands a horizontal drag from inner
to outer mid-drag (nsh:scroll_handoff.rs, rules core-nsh:scroll/handoff.rs; only on the horizontal axis, inner held at
its edge, outer glides on release with velocity -pan.velocity.x/1000 points per ms, 0 if cancelled). Not in the audited
gaps; leave unless cheap.

### 2.3 Larger touch areas, `finds`, long press, BN_WANTS_PINCH
- slop: hit_in (uikit_touch.m:25-34) passes `contains(v, local, 0)`; use the four sides. "Unless something in front
  does; what clips it clips that": the current reverse-order walk and the `v->wrap` early return already give that.
  nsh: native_view.rs:1000 (half-open rect grown by each side).
- finds: AUTO; INSIDE (all but itself); ITSELF (nothing in it); ALL (all of it, whatever is around).
- long_ms: the menu by holding (uikit_touch.m:301) must not start where a node inside the context node has long_ms > 0.
  The core times the long press itself (default 500 ms, gestures.blood:40).
- BN_WANTS_PINCH: BN_EV_PINCH is for a touchpad's pinch only (a UIPinchGestureRecognizer with allowedTouchTypes of the
  indirect pointer, or numberOfTouches==0; unverified which works). code START/MOVE/END/CANCEL, a = scale since start,
  b = degrees turned, c d = place, text window place (signal.blood:122-125). Two fingers on glass come from pointers.
  Ctrl+wheel goes as BN_EV_WHEEL with the modifier.

### 2.4 Keyboard: tap, env, bar over it
- tap_keyboard (bn_wire.h:618): 0 platform, 1 Hides (tap puts it away, nothing is pressed), 2 HidesUnlessPressed,
  3 Stays. It belongs to the scroll view around the touched view, only for touches outside the focused field
  (nsh:mount.rs:3333 keyboard_tap). nsh's tap: moves at most 10 points (nsh:target.rs:685 TAP_MOVEMENT); long presses and
  drags still work (core-nsh:ops.rs:2218-2227, default "never" = our Hides); with no software keyboard up a tap ends the
  editing AND acts (target.rs:509-545). Implement in finger_up / bn_press path: for 1, give_up the press and blur.
- drag_keyboard: already done in host; the core also blurs on BN_EV_SCROLLING phase Drag when it is Hides
  (native/scrolls.blood, note_scrolling, :188-193), harmless together.
- Env: extend the edges text to 13 numbers: t r b l keyboard, 0 0 0, keyboard_ms, x1 y1 x2 y2, pushed when the move
  STARTS (UIKeyboardWillChangeFrame). Then `Env.keyboard_transition()` (surroundings.blood:25-36) moves app content and
  an app's own bar with the keyboard. That is our "bar over it": a view padded by insets.keyboard. UIKit's curve 7 has
  no published bezier; choose one and mark it unverified.
- nsh's InputAccessoryView (nsh:input.rs:2782-2804: inputAccessoryView + reloadInputViews) has no core concept. Do not
  build it host-side; see questions.

### 2.5 BN_OP_TYPING (keyboard, autofill, return, colors)
Read bn_typing, keep it in BNView, and make bn_set_field respect it: bn_set_field calls set_keyboard by purpose on
every content change (via set_line/set_area) and would overwrite. Once typing has arrived, it decides.
The core has already resolved defaults by purpose (native/fields.blood:96-135): just map.

| BN_KEYS_* | UIKeyboardType (nsh:input.rs:3043-3060) |
|---|---|
| TEXT, AUTO, SEARCH | Default (SEARCH: nsh has no own board) |
| EMAIL / URL / PHONE | EmailAddress / URL / PhonePad |
| DIGITS / DECIMAL / SIGNED | NumberPad / DecimalPad / NumbersAndPunctuation |
| NONE | inputView = empty view |
| secret field shown as text (password autofill, not masked) | ASCIICapable, no caps, no correction |

- capitals NONE/SENTENCES/WORDS/ALL -> None/Sentences/Words/AllCharacters.
- correct, spelling: 0 Default, 1 No, 2 Yes. Smart quotes and dashes follow `correct` (nsh:input.rs:3085-3092: off with
  autoCorrect). nsh turns spelling and inline prediction (iOS 17) off for a sink.
- label: AUTO/RETURN -> Default, DONE, GO, NEXT, SEARCH, SEND -> the UIReturnKeyType of the same name.
- look: Default/Light/Dark keyboardAppearance.
- autofill -> textContentType (nsh:input.rs:3127-3170): OFF -> @"", AUTO -> nil, NAME, GivenName, FamilyName, Nickname,
  Username, Password, NewPassword, OneTimeCode, EmailAddress, TelephoneNumber, OrganizationName, JobTitle (ours only),
  FullStreetAddress, AddressCity, AddressState, PostalCode, CountryName, CreditCardName, CreditCardNumber,
  CreditCardExpiration, CreditCardSecurityCode, Birthdate, URL. Deployment target is 17.0
  (mobile/ios/example/project.yml:9), so nsh's dlsym lookup for iOS 17 constants is not needed.
- Return (bn_wire.h:1008): with SEND or SEND_AND_LEAVE send BN_EV_SUBMIT also from a multiline field: intercept "\n" in
  textView:shouldChangeTextInRange (uikit_field.m:196), not while markedTextRange exists, and Shift/Option+Return insert
  the break (nsh:input.rs:819-855: UIKeyCommand with wantsPriorityOverSystemBehavior, flags 1<<17 and 1<<19, sets a
  `line_break` flag that never submits). The core removes the focus itself.
- caret, selection colors (0 = system): UIKit has one tintColor for both; nsh uses the caret color, else the selection
  color made opaque (nsh:input.rs:2636-2647). Use bn_color (desktop/host/appkit_shared.h:60).
- hide_caret: override caretRectForPosition: in BNField and BNArea to return CGRectZero (nsh:input.rs:209-216).
- select_on_focus: after begin editing, dispatch async; skip if the field lost focus or the selection changed to a
  non-empty one; else select all (nsh:input.rs:2186-2215). bn_edit_begins (uikit_field.m:415-420) knows nothing of it.
- Changing traits of the focused field: reloadInputViews, but not while composing (defer to its end); a `secret` or
  color change alone does not reload (nsh:input.rs:3746-3758, reload_keyboard). Secure toggle dance exists
  (uikit_field.m:286-295).

### 2.6 What a field tells (typing.tells) and is told
Only when the bit is set (bn_wire.h:665): CARET=1, COMPOSING=2, TYPING=4, PASTE=8, HOLDS_PASTE=16.
- CARET: BN_EV_CARET a b c d = caret rect in the node. Only while first responder, only when changed; after selection
  change, text-area scroll and relayout (nsh:target.rs:1113 caret_moved). Convert from the field to the BNView.
- COMPOSING: BN_EV_COMPOSING with the marked text, "" when it ends. Committed text (BN_EV_TEXT) comes first.
- TYPING: BN_EV_TYPING with the typed text, "Backspace" or "Enter" (nsh:input.rs:2238 key_of): empty replacement with
  range.length>0 is Backspace. Backspace in an EMPTY field: override deleteBackward (nsh:input.rs:397-408). Send before
  BN_EV_TEXT (may_change, uikit_field.m:170-187, is the place).
- BN_OP_INSERT(node, text): replace the selection as a user edit, one undo step (`[editor insertText:]`; insertText
  skips the delegate, so apply max_len yourself) and report text as usual. BN_OP_INSERT is a command: is_users
  (uikit.m:69-71) suppresses events sent while applying; TEXT must get through (dispatch it after apply).
- BN_OP_END_COMPOSING: [editor unmarkText]. BN_OP_TYPE_INTO(field): while no field has the focus, focus it when an input
  method begins composing (needs BNTyper or the stage to see marked text; unverified, may be skipped on iOS with note).
- BN_OP_EDIT(what, node or 0): undo, redo, cut, copy, paste, select all on the field, or on the selected text for 0.
- Own menu entries, BN_OP_MENU(node, count, bn_action name+label): add UIActions to the field's menu
  (textField:editMenuForCharactersInRange:suggestedActions: and the textView one, iOS 16) and to
  editMenuInteraction: (uikit_touch.m:644) for selectable text. On choice BN_EV_MENU_ITEM text "name\x1fselected".
  nsh differs: it offers only the app's chosen Cut/Copy/Paste/SelectAll (input.rs ~1540-1575); not our model.
- Floating cursor: nsh reports start/move/end with a point (input.rs:295-332, 1575-1620; only iOS 17 and when listened;
  while on, closestPositionToPoint: returns the caret). We have no event: UIKit's own floating cursor works in native
  fields. BNTyper gets none. See questions.

### 2.7 Paste of pictures and files (BN_TELLS_PASTE, BN_EV_PASTED)
- Override paste: and canPerformAction: in BNField and BNArea (nsh:input.rs:335-360). Offer Paste when listening and
  focused and (hasImages || hasURLs || (numberOfItems>0 && !hasStrings)) (nsh:input.rs ~1696-1710). Plain getters show
  no paste notice; read the board only on the user's paste.
- Send BN_EV_PASTED (all of it) in BN_EV_DROP's form: parts separated by \x1e, first letter the kind, FILES FIRST:
  'f' name \x1f path \x1f MIME \x1f bytes \x1f url \x1f flags; then 't' text, 'h' HTML, 'l' link, 'k' kind. Strip
  \x1e/\x1f from texts and addresses; leave out a file whose name has one (bn_wire.h:842-852; native/goods.blood:232-262
  drops a file that comes after another part). A picture in no file: write it to a file of ours (keep_file idea,
  uikit_touch.m:453) with flag 't'. Over paste_most (0 = no limit): do not read, flag 'b', path empty.
- Then insert the text unless HOLDS_PASTE. Within max_len, cut between user-perceived characters (nsh:input.rs:1451-1525).
  nsh does not call UIKit's paste: when it cuts, because a refused paste there leaves an undo step that crashes; use
  insertText: after asking may_change.
- nsh reading order (nsh:system.rs:998-1055): text without text files' content, HTML, images by item with bytes kept
  for png/jpeg/gif (others converted to PNG), other files, file URLs.
- Drawn editors: BN_OP_PASTE still answers with BN_EV_PASTE text (uikit_keys.m:527); if the node tells PASTE, send
  BN_EV_PASTED instead or as well (check native/goods.blood on_paste, :216).

### 2.8 Keys while a field has the focus (BN_OP_TAKE_KEYS, BN_OP_PASS_KEY)
nsh: the field asks its keymap first in pressesBegan; a fired key is consumed with its release; not while composing
(nsh:keymap.rs:166-229, 383-388). Ours is a list from the core (wire.blood:777-780: u16 count, then u32 mods, text;
"*" = all).
- In pressesBegan of BNField, BNArea (HEARS_KEYS, uikit_field.m:40-43) match the key: never when the field is `secret`
  or has marked text; a letter matches the key that types it, else the US place.
- On a match push BN_EV_KEY with c bit 4 (waits), then bn_run() synchronously; BN_OP_PASS_KEY(1) = call super,
  0 = swallow (and swallow the release). This needs the same synchronous step as 2.2. Answers come in order, one per key.
- Also: c bit 1 while composing, c bit 2 for all held keys when the window loses the keyboard (bn_let_keys_go exists).
- Software keyboard sends no presses; Command shortcuts are hardware only. UIKit's own menu commands (Cmd+C/V/Z, arrows)
  may run before pressesBegan; then a UIKeyCommand with wantsPriorityOverSystemBehavior per taken key is the way (as nsh
  does for Tab, input.rs:793-815). Unverified which is needed.
- Key repeat: ours 500 then 50 ms (uikit_keys.m:269,327); nsh 400/100 (keymap.rs:46-47). Leave ours.

### 2.9 Scrolling: state, refresh, zoom, sticky
- BN_WANTS_SCROLL_STATE: BN_EV_SCROLLING code 0 rest, 1 drag, 2 glide; a b = past the edge (negative left/top); c d =
  points per SECOND (native/scrolls.blood:18-25; UIScrollViewDelegate velocity is per millisecond). Send on phase
  changes and on every step while past an edge. UIKit hooks: willBeginDragging, didEndDragging(willDecelerate),
  didEndDecelerating, didEndScrollingAnimation (nsh:target.rs:614-682; a new drag during a glide ends the glide first).
  Keep BN_EV_SCROLL clamped (uikit_scroll.m:42-45); compute `past` from the unclamped offset.
- Pull to refresh: on_pull (scrolls.blood:50-57) needs exactly the above: fires on leaving Drag with past.y <= -far; the
  core sets bounce Always. nsh uses UIRefreshControl (mount.rs:4762, 7176); we draw ours, so no control. See questions
  for base/scroll_area.
- Zoom (nsh:zoom.rs, all of it): a zoom_max != 1 from bn_scroll (zoom_min/zoom_max, not read today). Put the node's
  children in one wrapper view; viewForZoomingInScrollView returns it; set min/max zoomScale; bounds of the wrapper =
  unzoomed content size, contentSize = scaled. After a zoom send BN_EV_ZOOMED (a = scale) and then BN_EV_SCROLL (offset
  in shown points). BN_OP_ZOOM_TO(node, zoom, x, y, smooth): nsh animates 0.3 s (zoom.rs:93), sets scale then offset,
  and reports the end itself; x y here are already the offset. Sharpen text and canvas after zoom: contentScaleFactor =
  max(screen, min(screen*max(scale,1), 4096/longest side)) (zoom.rs:211-230).
  Traps: wrappers must not break bn_parent/bn_children (uikit_touch.m hit_in, uikit_view.m place) or cover()'s inset.
- Sticky: BN_OP_FRAME may carry bn_stick behind frame and padding (read with bn_stick after set_box, uikit.m:548-554),
  and only for hosts that send `can stick` (uikit_system.m:92). Hold: per side bit top/right/bottom/left, distance from
  that edge of the scroll view, no further than the parent's content, only along scrolling axes, top beats bottom, left
  beats right. Rule in code: desktop/host/gtk_view.c:458-500; Blood twin native/stick.blood. Apply in scrollViewDidScroll
  and after every frame change; also bring the stuck view to front only if drawing order demands it (nsh
  front_sticky, mount.rs:7279). Add `stick` to `can` in the same step, never before.
- Paging/snapping: nsh uses scrollViewWillEndDragging:targetContentOffset (target.rs:642, core-nsh:mount.rs:338-400:
  slow release below 0.3 pt/ms goes to nearest; faster goes to the next point at or past the projection, or one step for
  paging; snapping deceleration 0.99, else 0.998, mount.rs:2106). The wire has no snap field. See questions.
- Soft edge under bars (nsh:scroll_edge.rs, iOS 26 UIScrollEdgeElementContainerInteraction): no prop in our core. See
  questions.

### 2.10 Drop and drag (only if cheap; not in the feature list)
BN_EV_OFFER / BN_OP_TAKE_DROP / BN_EV_DROP replace the old drop events in version 4 (bn_wire.h:1003-1006). uikit_touch.m
:440-509 sends the old ones. Share the goods encoder of 2.7.

### Public names
No new Blood API. In C (declare in uikit_host.h): BNView gets `BnTouch touch; BOOL has_touch; BnTyping typing;
BOOL has_typing; menu entries; BnStick stick; zoom wrapper`. Suggested functions, in the manner of bn_set_field/
bn_set_scroll: bn_set_touch(BNView*, BnIn*), bn_finger_owned(uint32_t finger, uint64_t node), bn_set_typing(BNView*,
BnIn*), bn_set_menu(BNView*, BnIn*), bn_take_keys(BnIn*), bn_pass_key(BOOL), bn_zoom_to(BNView*, BnIn*),
NSData *bn_goods(UIPasteboard*, double most). BN_OP_TOUCH/TYPING/MENU are below BN_OP_FOCUS, so `v` is already looked
up in apply; strings in bn_typing/bn_action must be copied before apply returns.

## 4. Tests

Host C/ObjC has no runner for iOS. What can be checked on Linux: type-check, the imitation UIKit run if the builder
rebuilds it (not in the tree as far as found), `blood test mobile`, and mobile/checks/run.sh (steps.c drives the library
from C as a host does; add cases there for what the host must encode, since it includes bn_wire.h).

nsh tests that pin behaviour (file:line, input -> expected):
- nsh:input.rs:3827 each of keyboard, look, return, caps, correct, autofill, sink changed -> reload; placeholder, color,
  max length, secure changed -> no reload.
- nsh:input.rs:3862 focus asked before the view has a window -> taken in didMoveToWindow.
- nsh:input.rs:3885 value set during composition -> applied at its end.
- nsh:input.rs:3800 sink -> no text rect unless composing.
- nsh:input.rs:4134 trackpad reported only when listened and iOS 17.
- nsh:keymap.rs:453-486 keypad usages match their bindings; a key types one printable character.
- nsh:keyboard.rs tests (from :1193) press has no text and release names the same key; two Shifts keep the mask until both
  are up; clearing forgets held keys silently.
- nsh:mount.rs:8572, 8593 refresh control identity (not needed: we draw our own).
- core-nsh:scroll/handoff.rs:249-325 nested handoff (only if handoff is built).
- core-nsh:mount.rs:1376+ paging 300 in 1000: (at 100, proj 900, v 1) -> 300; (650, 900, 1) -> 700; (250, 0, -1) -> 0
  (only if snapping is added).
Ours that already pin the core side: native/fields_tests.blood:99-103 (keyboard transition from 13 numbers),
native/zoom_tests.blood, native/stick_tests.blood, native/wire_tests.blood:117,551-562.

steps.c cases worth adding: a pan node gets BN_OP_TOUCH with for_good=0; two fingers with ids 1 and 2 move -> a pinch
message; a pointer move past 10 points -> BN_OP_FINGER{id,node}; BN_EV_KEY c=4 -> BN_OP_PASS_KEY; BN_EV_PASTED with a
file part -> the app sees it.

Attacks (for code review and the imitation): node removed between BN_OP_FINGER and the next move (take() drops events of
dead views, uikit.m:127); BN_OP_FINGER for a lifted finger; touchesCancelled mid-pan (send cancel for every finger);
10 fingers; field removed while composing or while its menu is open; key waiting for PASS_KEY when the field loses focus;
zero-size zoom content and zoom_min > zoom_max; empty and huge paste (100 MB file, 1e6 characters into max_len=1);
file name containing \x1e or \x1f; right-to-left (caret rect, ways are physical left/right, scroll offsets); rotation of
the device during a pan.

## 5. Order of work (each lands alone)

1. Wire readers and state: BNView fields, BN_OP_TOUCH/TYPING/MENU cases that store, and nothing else. Type-check.
2. Pointer events in full (ids, buttons, kinds, pressure, tilt, window place), press `b c d`, wheel text, `replaces` by
   finger. Gives pinch, rotation, long press, pencil, multi-touch.
3. Hit slop, finds, long_ms, for_good=1 with leaves.
4. Sharing: the gate, synchronous bn_run, BN_OP_FINGER, scroll and press cancel. Largest risk.
5. BN_OP_TYPING: keyboard traits, autofill, return, colors, hidden caret, select on focus.
6. Field events: caret, composing, typing, insert, end composing, edit, menu entries.
7. Paste goods (then drop, if wanted).
8. Keys: TAKE_KEYS / PASS_KEY, c bits.
9. Env 13 numbers, tap_keyboard.
10. BN_EV_SCROLLING; then stick + `can stick`; then zoom and touchpad pinch.
Update mobile/ios/README.md with each step, and say what has only been compiled.

Not verifiable on Linux: every gesture arbitration (step 4 above all), keyboard appearance and autofill, AutoFill of
codes, pasteboard notices, IME composition, hardware key priority, zoom feel, pencil values.

Licence: files under mobile/ios that take from nsh carry the "Ported from ... (Apache-2.0 ...), changed." line, as
uikit_system.m:1 does; extend the list of sources in that line for each file touched.
