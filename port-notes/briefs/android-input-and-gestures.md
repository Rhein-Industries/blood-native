# Building plan: android: input and gestures

Path roots used below:
- A = scratchpad/read/mobile/android/java/blood/host
- N = scratchpad/read/native
- C = scratchpad/read/mobile/android/checks
- H = scratchpad/read/desktop/host (bn_wire.h is the reference for every byte)
- S = scratchpad/nsh/src/crates/nsh-platform-android
- J = S/java/com/longbridge/nsh

Everything here was read, nothing was built or run. "Unverified" marks guesses.

## 0. The one-paragraph picture

The core side of this package is almost all there: wire.blood encodes the ops and commands, signal.blood reads the
events. The Android host drops the new ops silently (`default: break`, A/AppView.java:605-668) and never sends the
new events. So most of the work is Java. Core changes are needed only for aimed flings and for one bug in
drag-to-hide (section 2.5).

## 1. What exists, and what is already done

### Already done (the audit is older than the code; do not rebuild)
- Larger touch areas, box-none, box-only: A/NodeView.java:252 setFingers reads slop/finds; at() A/NodeView.java:618.
  Tested: C/java/blood/host/PartsTest.java:310.
- Two-finger pinch and turn: the core makes it from POINTER events (N/touch.blood:543 join, :686 pinch_moves,
  N/gestures.blood:207 pinch_at). Tested: PartsTest.java:293. The host must NOT send BN_EV_PINCH for fingers.
- Pans, long press, finger claim (FINGER 47, Touch.belongs A/Touch.java:470), several fingers with ids.
- Pen and eraser kind: A/Touch.java:586 toolOf.
- Back to the previous page (BACK op, listenForBack): A/AppView.java (services package).
- Focused line above the keyboard, mostly: A/AppView.java:402 keepInSight already uses FieldBox.line()
  (A/FieldBox.java:266) and the typer's caret box; 48 points is only the fallback. Gap left: section 2.8.
- Decimal comma and number/phone keyboards: A/FieldBox.java:153 setKind. Autofill only password, email, phone.
- Per-text selection with the platform menu: A/NodeView.java:844 SelectBox. Selection ACROSS texts is the
  component base.selectable with its own handles (scratchpad/read/base/selectable.blood:309,330), which gets
  plain POINTER events. Not host work, except see question 4.
- Pull to refresh, snapping after rest, edge fades, scroll bar inset, sticky fallback live in base/scroll_area.blood
  (:149 snapping, :239-260 next_rest at rest, :235 fade) and packages/scrolling. The fades and the pull need
  nothing from the host.

### Missing in the host
- A/Wire.java:18-22 has no op TYPING=11, MENU=12, CARRY=13 and no commands 48-57; wants constants end at
  WANTS_TEXT (:40), so no WANTS_PINCH 0x2000000 (N/node.blood:354) or WANTS_SCROLL_STATE 0x4000000 (:356).
- A/Events.java:15 stops at ACTION=31: no PINCH 34, SCROLLING 35, PASTED 36, CARET 37, COMPOSING 38, TYPING 39,
  MENU_ITEM 40, ZOOMED 41. (OFFER 32, DROP 33, CARRIED 42 are drag and drop, see question 3.)
- A/Scrolling.java:35 show() reads 3 bytes of the scroll content (x, y, bars) and ignores the rest.
- FRAME's trailing sticky bytes are ignored (A/AppView.java:630-633).

## 2. Features still open

### 2.1 TYPING op (keyboard, return key, capitals, correction, autofill, colors)

Body: u64 node, then (N/wire.blood:633-646; struct H/bn_wire.h BnTyping):
u8 kind, u8 capitals, u8 correct, u8 spelling, u8 label, u8 look, u8 autofill, u8 on_return,
u32 caret, u32 selection, u8 flags (1 hide caret, 2 select on focus, 4 secret), u32 tells, f64 paste_most.

The core already resolves all defaults for fields (N/fields.blood:100 typing_of; called at N/view.blood:533), so the
op arrives for every field and the host only obeys. For a drawn editor (WANTS_TEXT) it arrives only if the app
called use_keyboard, and fields may be 0 = Auto: keep today's behaviour (A/Typing.java:36-39) for 0.
It comes after CONTENT on create (N/diff.blood:126-136). setKind() runs again when purpose/multiline change
(A/FieldBox.java show), so keep the Typing values and apply them on top, whichever came last.

Values (nsh: J/InputBox.java:511-600 configure; S/src/encode.rs:2022-2115):
- kind: 1 text; 2 TEXT|EMAIL_ADDRESS; 3 TEXT|URI; 4 CLASS_PHONE; 5 CLASS_NUMBER (digits only);
  6 NUMBER|DECIMAL; 7 NUMBER|DECIMAL|SIGNED; 8 text; 9 none: setShowSoftInputOnFocus(false).
  Secret: TEXT_VARIATION_PASSWORD, or NUMBER_VARIATION_PASSWORD for number class. Secret but purpose is not
  password (shown): TEXT_VARIATION_VISIBLE_PASSWORD, no caps, NO_SUGGESTIONS (J/InputBox.java:543-565).
- Number types need a key listener that keeps the comma (ours does it: TextKeyListener + setRawInputType;
  nsh J/InputBox.java:504 NumberKeys).
- capitals (only for TYPE_CLASS_TEXT): 1 none, 2 CAP_SENTENCES, 3 CAP_WORDS, 4 CAP_CHARACTERS.
- correct: 2 AUTO_CORRECT, 1 NO_SUGGESTIONS. nsh has one flag for both; if correct=2 and spelling=1 Android has no
  separate switch (unverified): prefer AUTO_CORRECT.
- label: 0 keep the default; 1 Return IME_ACTION_NONE; 2 DONE; 3 GO; 4 NEXT; 5 SEARCH; 6 SEND. Keep
  IME_FLAG_NO_FULLSCREEN|NO_EXTRACT_UI (nsh does not; ours does).
- on_return: 1 send, 2 send and leave (host treats as 1; the core blurs), 3 break.
  Multiline with send: Android keeps an Enter key on a MULTI_LINE type, so intercept it: a commitText of "\n"
  submits (nsh KeyConnection does exactly this, J/InputBox.java; unverified line). Hardware Enter submits;
  Shift or Alt+Enter break the line (N bn_wire.h notes; website docs forms-and-keyboard.md:331).
  Return that only commits a composition must not submit (docs :331).
  Before SUBMIT remove composing spans so the app may empty the field at once (J/InputBox.java submit()).
- autofill code to hint (nsh strings, encode.rs:2084 on): 0 AUTO and null hints; 1 IMPORTANT_FOR_AUTOFILL_NO; else
  YES plus: 2 personName, 3 personGivenName, 4 personFamilyName, 5 nickname, 6 username, 7 password, 8 newPassword,
  9 smsOTPCode, 10 emailAddress, 11 phone, 12 organization, 13 (job title: nsh has none, leave unhinted),
  14 postalAddress, 15 addressLocality, 16 addressRegion, 17 postalCode, 18 addressCountry,
  19 creditCardHolderName, 20 creditCardNumber, 21 creditCardExpirationDate, 22 creditCardSecurityCode,
  23 birthDateFull, 24 url. Which autofill services honour which string is unverified.
- look (light/dark keyboard): ignore; Android keyboards follow the system (nsh docs :290).
- colors: 0 = system. caret: setTextCursorDrawable 2 dp wide, API 29+ (minSdk is 28: guard).
  selection: setHighlightColor (translucent) and tint the handles, API 29+ (J/InputBox.java:638 area,
  tintHandles). hide caret: setCursorVisible(false). select on focus: setSelectAllOnFocus.
- Restart the input method ONLY when input type, multiline, editability or IME action changed, else a composing
  word (pinyin) is destroyed (J/InputBox.java:567-575 and the `restart` flag). This is the main trap.
- max_len: nsh counts code points and cuts at a grapheme boundary (J/InputBox.java:785 CharLengthFilter); ours
  cuts at code points (A/FieldBox.java:89). Small fix, optional.
- Read-only: selectable text, no keyboard, focus kept (J/InputBox.java:600-630).

Form in our code: a small `final class Keyboarding { static Keyboarding read(Wire in); void apply(FieldBox f);
void apply(EditorInfo info) }`; NodeView keeps it (field and drawn editor read the same one); add
`case Wire.TYPING:` in change(). Typing's constructor already takes the node, so it can read node.keyboarding.
If it changes while focused: keyboard().restartInput(view) as in AppView.typingChanged.

### 2.2 What a field tells (bits of `tells`)
1 caret, 2 composing, 4 typing, 8 paste, 16 hold paste (N/fields.blood:75-80). Send only when the bit is set.
- CARET: a b c d = x, y, width 2, line height in points of the field, padding and scrolling applied; only on change
  and only while focused (J/InputBox.java:712-740). Call from onSelectionChanged, text change, layout, scroll.
- COMPOSING: the composing text, "" once at the end. Not the COMPOSE event 25 (that one is for drawn editors,
  A/Typing.java:51).
- TYPING: each key to the field from any keyboard: the text typed, or "Backspace", "Delete", "Enter", sent before
  TEXT (N/fields.blood on_typing). Needs a wrapping InputConnection on FieldBox (commitText, setComposingText: the
  last char, deleteSurroundingText) plus hardware keys. Soft keyboards often send no key event for Backspace.

### 2.3 Paste, pictures, GIFs, stickers
- With bit 8, send PASTED (kind 36) with `text` in goods form (N/goods.blood:232 read_goods): parts joined by
  \x1e, first letter t text, h html, l link, k MIME kind, f file; a file is
  name \x1f path \x1f mime \x1f bytes \x1f address \x1f flags (t temporary, b too large). Files come first.
- With bit 16 the host inserts nothing; with 8 only, it also inserts the text (never images or files)
  (J/InputContent.java:25-40, J/InputBox.java:247-270).
- A content URI is a file (image always; other URIs without own text, not vnd.android.cursor rows);
  file: URIs become links; anything that cannot be opened gives its text (J/InputBox.java:436-478).
- paste_most > 0: do not read bigger files, mark them b (N/fields.blood:96).
- Sources: onTextContextMenuItem(paste, pasteAsPlainText) on FieldBox; OnReceiveContentListener for "image/*",
  API 31+, only clipboard and input method sources (J/InputContent.java:18). That is nsh's whole keyboard-GIF
  path; below API 31 nsh takes no pictures from the keyboard either.
- Copy to cache with Dropped (A/Dropped.java:22 copy, :49 name sanitizes). Do large copies off the UI thread.
- Drawn editors and Command.Paste keep sending PASTE (26) as today (A/AppView.java:861). Without bit 8 change
  nothing.
- API-gated code goes in Newer.java like its neighbours (Back, Softened).

### 2.4 Commands and the own menu
- INSERT 49 (u64 id, str): read-only ignores (log); end composition first; CRLF/CR to LF; single line: drop
  trailing newlines, others become spaces; replace the selection; caret after what maxLength let in; close the
  text action mode (J/InputBox.java:1017-1040). The text comes back as TEXT, undo takes it back.
  Also used by the core for keys typed with no field focused (N/scene.blood:1130).
- END_COMPOSING 50 (u64): remove composing spans, apply the app's held value, restartInput
  (J/InputBox.java:1047; ours putHeld A/FieldBox.java:191).
- EDIT 51 (u8 0 undo 1 redo 2 cut 3 copy 4 paste 5 select all, u64 node or 0 = the selected text):
  onTextContextMenuItem(android.R.id.*) on the field or SelectBox.
- MENU op 12 (u64 node, u16 n, n x (name, label)): own items in the menu of the node's selected text; add them
  through setCustomSelectionActionModeCallback on FieldBox/SelectBox; a choice sends MENU_ITEM (40) with
  "name\x1fselected text". nsh shows cut/copy/paste/selectAll floating toolbar for its drawn editors, paste hidden
  when the clipboard is empty (J/InputBox.java:923-995); ours draws its own menus there, so no op exists for it.
- ZOOM_TO 54: see 2.6. TAKE_KEYS/PASS_KEY/TYPE_INTO (52, 55, 53; app shortcuts) are described in bn_wire.h
  from line 1000 on; check which package owns them before doing them (question 3).

### 2.5 Scroll settings and SCROLLING
Content bytes of a Scroll node (N/wire.blood:455-461): x, y, bars, by_user, u8 bounce (0 auto 1 always 2 never),
smooth_wheel, f32 wheel, f32 fling, 4 f32 bar_inset (t r b l), f32 zoom_min, f32 zoom_max, u8 drag_keyboard
(0 stays 1 hides 2 follows), u8 tap_keyboard (0 auto 1 hides 2 hides unless pressed 3 stays).
- by_user=0: fingers, wheel and keys do nothing; SCROLL_TO still works.
- bounce: never = no EdgeEffect. always = can be pulled even when content fits; Touch.taker (A/Touch.java:320)
  only picks nodes that can move or have maxX/maxY > 0, so this needs a change.
- wheel: points per notch, 0 = system (A/Touch.java:782). smooth_wheel: use glideTo.
- fling: speed kept per ms, 0 = platform. OverScroller has no such rate: compute distance v*r/(1-r)
  (v in px/ms) as nsh does (J/ScrollBox.java:699-716) and drive it, or approximate with setFriction (unverified).
- bar_inset: ours draws platform bars; nsh maps the canvas (J/ScrollBox.java:602-660). Lowest value item.
- SCROLLING (35): code 0 rest 1 drag 2 glide; a b = past the edge in points (negative past left/top), c d =
  points per second. Send on phase change, and with every step while pulled past (bn_wire.h:1000).
  Drag begins at the first movement of the content by a finger, after presses were cancelled; on lift: Glide if a
  fling starts, else Rest; Rest when it stops (nsh waits 120 ms of quiet: J/ScrollBox.java:266-285, 1266-1285,
  1666-1680). A new touch that stops a glide ends it with Rest or Drag.
  The pull: Android does not move content, so keep a virtual `past`; nsh's pull is half the finger's way
  (J/ScrollBox.java onTouchEvent near :2477) and refreshes at 64 dp. N on_pull compares -past.y at the end of the
  Drag (N/scrolls.blood:49-55).
  Coalescing: add SCROLLING to Events.replaces (A/Events.java:52) only for equal code.
- CORE BUG to fix (read from code, unverified by run): drag_keyboard .Hides is handled by the core on a
  Scrolling event (N/scrolls.blood:186-192), but nothing sets WANTS_SCROLL_STATE for such a node, and
  note_scrolling returns false then, so N/scene.blood:1071 returns an empty update and the Blur waits for the
  next one. The rig test (packages/rig/scrolls_tests.blood:123) passes because its view also listens.
  Fix in core: set WANTS_SCROLL_STATE where drag_keyboard != .Stays (scene.blood:560 area), or have
  note_scrolling return true when it asked for something.
- drag_keyboard .Follows: host only, API 30+: J/KeyboardDrag.java. Begin only if the IME is visible and the
  finger's rawY >= window bottom - ime height (:60-71); controlWindowInsetsAnimation(ime, -1); place clamps
  between hidden and shown; release: |v| > 300 dp/s decides by direction (up shows), else more than half stays;
  settle 250 ms scaled by distance, decelerate (:30-32, :112-150). Hold the layout's keyboard height during the
  drag (:86). Gone = field loses focus (J/ScrollBox.java:2273). Below API 30: hide and requestFocus on AppView
  once the drag passes slop.
- tap_keyboard: the core does not handle it (no use besides wire.blood). nsh (J/ScrollBox.java:2380-2400): applies
  only if a field is focused, the keyboard is up and the touch is not on a field; if any scroll node outside this
  one says "stays", inner ones do nothing. 1 hides: the tap only dismisses, nothing is pressed (long press and
  drags still work: keyboard-taps.test.tsx:18,29). 2: hide unless something tappable took the tap; a drag or a
  touch moved past slop is no tap. 0 auto: do nothing (Android default; nsh's default is "never", ours is not).
  Catching a glide is not a tap (:2307).

### 2.6 Zoom
Only if zoom_min or zoom_max != 1. The node zooms its children itself (bn_wire.h:1002): pinch with two fingers,
Ctrl+wheel; send ZOOMED (41, a = factor) then SCROLL, offsets counted in shown points.
nsh (J/ScrollBox.java:1760-1900 ZScroll): scale around the top left, keep the content point under the focus
fixed; beyond the limits resistance max*(s/max)^0.35 (:1812); no double-tap scale; while zoomed no snapping.
The core's pinch gesture must not also fire on the same fingers (unverified how a zoom node and on_pinch nest).
ZOOM_TO: u64 id, f32 zoom, f32 x, f32 y (where to), u8 smooth (N/wire.blood ZoomTo arm).
Form: in Scrolling, a `float zoom` applied in NodeView.dispatchDraw as a canvas scale of the children, and
divided out in at()/local()/toOuter. Every coordinate path must agree: biggest risk of the package.

### 2.7 Sticky
FRAME may carry after the 8 floats: u8 sides (1 top 2 right 4 bottom 8 left) and 4 f32 (points). Read if
in.more() (A/Wire.java:78), else clear. Shift per axis, port of H/gtk_view.c:458-464 (= N/stick.blood:31-37):
near: min(max(start+near-from,0), max(room_to-size-from,0)); far: max(min(start+page-far-size-from,0),
min(room_from-from,0)). start = scroll offset + scroller border; page = scroller size - borders; room = parent's
border and padding box, or the whole extent if the parent is the scroller (H/gtk_view.c:465-482).
Apply as translation in draw AND in at()/toOuter, recompute on scroll. The core already orders sticky after
siblings (N/diff.blood:244). Then add "stick" to the facts "can" (A/Surroundings.java:28): without it the core
assumes boxes scroll along (N/stick.blood:40-43). Zoom changes the offsets (divide by zoom, stick.blood).

### 2.8 Keyboard motion and behind the bars
- By default the view avoids the keyboard itself (A/AppView.java:73, :392): content shrinks at once. Then insets
  are not told, and nothing else is needed for "stays above".
- Real gap: with avoids=false (drawing behind the bars) `covered` stays empty, so onLayout's condition never calls
  keepInSight when the keyboard comes (A/AppView.java:390-400). Call it when the keyboard height changes too
  (nsh margin 12 dp, J/Mounter.java:4572 revealFocused).
- Motion, API 30+: WindowInsetsAnimation.Callback, DISPATCH_MODE_CONTINUE_ON_SUBTREE, onPrepare for the ime type,
  ignore duration < 0 (J/KeyboardAnimation.java:20-30). Tell it in the ENV insets text: today 5 numbers
  (A/AppView.java:299 tellEnv, avoids=false only); N/signal.blood:168-174 reads n[8] = ms and n[9..12] = bezier,
  so send 13 numbers with 0 for 5..7 (frame bar, left, right). The system interpolator has no readable control
  points: send (0.2, 0, 0, 1) (unverified). Apps use Env.keyboard_transition (N/surroundings.blood:32).

### 2.9 Pinch from touchpad and Ctrl+wheel
A node with WANTS_PINCH (it also has WANTS_TOUCH) needs, with Ctrl held, a WHEEL event even without WANTS_WHEEL
(bn_wire.h:998; core turns it into a pinch, N/touch.blood:990-1000). One branch in Touch.wheel (A/Touch.java:782).
A real touchpad pinch (API 34 motion classification) is unverified; if done, send PINCH (34): code 0 start 1 move
2 end 3 cancel, a scale since start, b degrees clockwise, c d place in node, text "winx\x1fwiny".

### 2.10 Pen data
POINTER text is "winx\x1fwiny" today (A/Touch.java:595). Core reads
"winx\x1fwiny\x1fpressure\x1ftiltx\x1ftilty" (N/signal.blood:147-156; missing pressure = 0.5).
nsh: pressure = clamp(getPressure(i), 0, 1) for every tool (J/TouchTracker.java:370); tilt only for stylus/eraser
(:376-386), degrees: t = tan(AXIS_TILT), o = AXIS_ORIENTATION;
tiltX = atan(sin(o)*t), tiltY = atan(-cos(o)*t).
Side button: nsh reports it as pen "barrel" (BUTTON_STYLUS_PRIMARY, :369). Ours sets button 0 for a stylus
(A/Touch.java:112). Suggest button 2 (question 2). Samsung pens use actions 211-214 while the button is held:
translate in AppActivity.dispatchTouchEvent; a button change mid-stroke sends a new DOWN, end the old one with UP
(J/SamsungPen.java, whole file, about 120 lines: port it). say()/place() need the MotionEvent and pointer index, or keep
pressure/tilt on the Gesture. Historical samples: nsh sends them; our core has no place for them. Skip.

### 2.11 Aimed flings (paging, snapping)
Today: base.scroll_area snaps AFTER the fling rests (base/scroll_area.blood:239-256) on every host. nsh aims the
fling: projected = offset + v*r/(1-r), r = fling rate or 0.99 when snapping, 0.998 paging (J/ScrollBox.java:699-716);
target rule in J/ScrollBox.java:718-757 = S/../nsh-core/src/mount.rs:338: points are k*interval - align shift (center
(view-interval)/2, end view-interval), or offsets, or pages; all clamped to [0,max]; |v| <= 0.3 dp/ms takes the
nearest; else the next point in that direction from projected, or from offset for pages / one_step; none left =
the end. Ours in Blood: packages/scrolling/behavior.blood:141 snap_target.
The host cannot know the points: ScrollAxes has no snap fields. Needs a core addition, e.g.
`ScrollAxes.snap: Snap` (interval, offsets or pages, align, one step) appended to the scroll content bytes, and
scroll_area passing it so that the host aims and next_rest finds itself already there. Question 1.

## 3. Shape in the library
Keep the style of the neighbours: one op = one `read(Wire)` class or one `setX(Wire)` method on NodeView
(setFingers is the model); API-gated code in Newer.java; events through NodeView.send(kind, a, b, c, d, mods,
code, text). New files worth having: Keyboarding.java (2.1), Fields.java or inside FieldBox (2.2-2.4),
KeyboardDrag.java (2.5), Stick math inside NodeView. Nothing in mobile/android/run.blood changes for new events:
it passes the bytes to native.read_signal.

## 4. Tests worth having
Host checks run under Robolectric (C/run.sh; `run.sh -Dtest=FormTest`), sdk 28 and 36 (FormTest.java:28).
C/java/blood/host/Stage.java has finger(), fingers(), mouse(), wheel(), swipe(). Add pages to C/parts.blood or
fields to C/form.blood that log what arrives (draw_gestures parts.blood:47 is the pattern).
Pinned by nsh:
- mount.rs:1376 snap_targets: pages of 300 in 1000: (100, proj 900, v 1) -> 300; (650, v 1) -> 700; interval 120
  center: (200, proj 700, v 2) -> 750, one_step -> 270; offsets [0,500,900]: (520, v 0) -> 500.
- tests/covered-slop.test.tsx:7 a touch in a slop passes views that take none -> counted (done; keep).
- tests/handled-taps.test.tsx:8 tap "handled" on a view keeps focus and keyboard.
- tests/keyboard-drag.test.tsx:16 drag above the keyboard leaves it; :25 drag into it takes it, field blurs.
- tests/keyboard-insets.test.tsx:9 keyboard leaves safe area unchanged.
- examples/gallery/tests/insert-text-android.test.tsx:4 insert "a\nb" after "x" in one line -> "xa b".
- examples/gallery/tests/keyboard-taps.test.tsx:8,18,29,36 tap only hides; long press and menu still work.
- nsh-core/src/core/tests/inputs.rs:51 caret and selection colors are separate.
Ours to add:
- For each TYPING kind/label: assert EditorInfo from onCreateInputConnection (imeOptions, inputType).
- TYPING changes while composing: composing span survives a color-only change.
- multiline + send: commitText("\n") gives SUBMIT and no newline; with break gives a newline.
- SCROLLING order: Drag, Glide, Rest; pull: past.y negative, on_pull fires once; content smaller than view.
- hides-keyboard drag on a node with NO on_scrolling (the core bug).
- ctrl+wheel on parts "picture" logs pinch:Start/Move.
- stylus MotionEvent with pressure/tilt -> the app sees them; rotate the orientation four ways.
- sticky: header at offset 0, mid, past the section end; hit test on the stuck header presses it.
Attacks: node removed while keyboard drag / fling / menu open / pinch on; huge paste (10 MB text, 100 URIs,
unreadable URI, file name with \x1e \x1f or "../": strip the separators, else the goods form breaks); NaN/0/negative
zoom_min > zoom_max; MENU with 0 and 65535 items; truncated TYPING/FRAME body (AttackTest.java:75,92 style);
RTL: insert and caret x in Arabic text, horizontal scroll in an RTL window (bar side, pull direction), pinch
angle unaffected; fling with zero velocity or content empty.

## 5. Order of steps (each lands alone)
1. TYPING op for fields and drawn editors (2.1). Largest user value, pure Java.
2. Commands INSERT, END_COMPOSING, EDIT and MENU/MENU_ITEM (2.4).
3. Tells: CARET, COMPOSING, TYPING (2.2), then PASTED and keyboard pictures (2.3).
4. Scroll bytes: by_user, bounce, wheel, smooth_wheel; SCROLLING; the core fix; tap and drag keyboard (2.5).
5. Pen data and Ctrl+wheel pinch (2.9, 2.10). Tiny.
6. Sticky + "can stick" (2.7).
7. Keyboard motion / keepInSight behind bars / Follows drag (2.8, 2.5).
8. Zoom (2.6). 9. Aimed flings with the core addition (2.11).

Cannot be checked on Linux: real keyboards (which layout, autofill offers, GIF insertion, composition with CJK),
IME animation and KeyboardDrag (needs a device or emulator), stylus hardware, Samsung actions, touchpads, fling
feel. Say so in the handover. Robolectric can check EditorInfo, events, geometry.

## Questions for the builder to decide
1. Aimed flings need a new core field in ScrollAxes (all hosts' decoders must skip or read it). Add it, or leave
   snapping as it is (after rest)?
2. What button should a pen's side button be? nsh keeps a separate flag; ours has only button numbers.
3. Who owns drag and drop events (OFFER/DROP/CARRY, TAKE_DROP) and TAKE_KEYS/TYPE_INTO/PASS_KEY on Android?
   Not in this package's list; assumed elsewhere.
4. "Selection across texts ... system menu": base.selectable shows its own menu. Is a floating system toolbar for
   it wanted? That needs a new core op.
5. Should apps avoid the keyboard by default (current) or be told insets and animate (nsh)?

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **Pasted-file size limit is left to hosts, and no host applies it** (useful, missing). on_paste with PasteOptions { most_bytes: 1e6 }: a 50 MB pasted file should come as too_large. Nothing enforces that in the core, and I found no host that reads the field.
  nsh: crates/nsh-core/src/core/input.rs:10-24 (the core applies pasteMaxSize for every platform). Ours: native/goods.blood:220 sends paste_most; desktop/host/bn_wire.h:683 decodes it; no use found under desktop, mobile or web.

- **Android: a tap on empty space leaves the keyboard up and the field focused** (useful, behaves differently). A scroll view holds a text field and some plain space. Focus the field so the keyboard is up, then tap the plain space. nsh (default keyboardShouldPersistTaps "never"): the keyboard goes away, and even a tap on a button only dismisses it. Our iOS host blurs on a tap on nothing. Our Android host only ever moves focus to a focusable node, so the keyboard stays; on both of ours a tap on a button presses it with the keyboard still up, and there is no setting for it. The open input packages name putting the keyboard away by drag (and by tap on iOS only).
  nsh: crates/nsh-platform-android/java/com/longbridge/nsh/ScrollBox.java:2374-2391; website/elements/scroll.md:69. Ours: mobile/android/java/blood/host/Touch.java:166-177 (compare mobile/ios/uikit_touch.m:351-352).
