# Building plan: web: input and fields

Paths: ours are relative to `scratchpad/read`; nsh's to `scratchpad/nsh/src/crates/nsh-platform-web/web` (a bare `:123` or a
function name with a line means `nsh.js` there).
Nothing was compiled or run. "unverified" marks what was inferred and not opened or tried.

The main fact: the core side of wave 2 has landed (wire v4: ops 10-13, commands 44-57, events 29-42, touch/typing/scroll settings).
The page reads almost none of it. So this package is mostly "carry out `desktop/host/bn_wire.h`" in `web/js/`.
Read first: the comment "What a host has to do about fingers, fields and drops" at the end of `desktop/host/bn_wire.h`,
`native/signal.blood` (`read_signal`, event layouts), `native/wire.blood` (`typing` :633, op writer :686-740, commands :740-785, scroll content :455-465).

## 1. What we have

| Part | Where | State |
|---|---|---|
| Wire reading | `web/js/wire.js` (:9 Wants, :19 Ev, :139 readField, encodeEvent) | version 4; lacks ESCAPE 0x400000, END 0x800000, TOUCH 0x1000000, PINCH 0x2000000, SCROLL_STATE 0x4000000, events 29-42 |
| Ops | `view.js:143` change(); `:177` falls through | ops 10 TOUCH, 11 TYPING, 12 MENU, 13 CARRY ignored; commands 44-57 ignored |
| Pointer | `input.js:192` | `!e.isPrimary` returns (:193), `e.button !== 0` returns (:197); one `drag`, one `press`; capture at once (:212); `sendPointer` :224 sends no button, id, kind, held, window, pressure, tilt |
| Press | `input.js:315` | clicks and mods only: no place, window, finger |
| touch-action | `view.js:293` `if (v.wants & Wants.POINTER) css += 'touch-action:none;'`; `sheet.js:25,29,30` | wrong for shared nodes, see 2.2 |
| Long press menu | `input.js:351` holdStart, HOLD=500, SLOP=10 | ignores `Touch.long` |
| Wheel | `input.js:395`, :431 | ctrlKey: preventDefault only if `host.full`; no `text` places; WANTS_PINCH unknown |
| Scroll | `view.js:352` reads only x, y, bars; `input.js:448` sends SCROLL | no by_user, bounce, fling, insets, zoom, keyboard settings |
| Fields | `view.js:423-460` setField | type/inputMode/autocomplete/autocapitalize/spellcheck guessed from purpose; enterKeyHint only `search` (:437) |
| Drawn editors | `typing.js` (hidden textarea, composition, TYPED/COMPOSE/PASTE) | works; keyboard settings not applied (:28-30 all off) |
| Keys | `input.js:537` | code/base sent; no `c` flags (composing returns early) |
| Drops | `input.js:714-750` | DRAG_OVER, DROP_FILES, DROP_TEXT with a b place; no Offer (32), Drop (33), kinds, TakeDrop |
| Insets | `native.js:338` | top,right,bottom,left,keyboard (keyboard only if scale==1 and covered > 80) |
| Facts | `native.js:327-336` | `can: 'announce restart'`: no `stick`, no `back` |
| Readers | `access.js`, `wire.js` readAccess | does not read ACCESS_TEXT (0x100000); it is the last field, so it is only skipped |
| Queue | `native.js:18` replaces() | coalesces POINTER MOVE/HOVER by kind+id+code: would merge two fingers |

Already done, keep: Escape closes the top overlay (`input.js:560`); Alt+Left, Alt+Right (rtl), Cmd+[, BrowserBack are turned into back by the core
from the key events the page already sends (`native/back.blood` `Key.goes_back`), and `used` gives preventDefault; Enter submits a one-line
field (`input.js:568-575`); Tab into a field selects all (`view.js:609`); drop position (the audit's "no position" is out of date);
Ctrl+wheel does not zoom a full-page app; click counting 400 ms / 5 px (nsh: 500 / 5); keyboard height is told.

"web: services and surroundings" is NOT in the read tree (no popstate/pushState in `web/js`, `can` as above).

## 2. What is open, and how nsh does it

### 2.1 Buttons, pointers, pinch (feature 1)

Encoding of kind 7: `code = phase | button<<8 | kind<<16 | held<<24`; a b place in node; c clicks; d finger id;
text `wx\x1fwy\x1fpressure\x1ftiltx\x1ftilty`; mods.
- button: core numbering equals DOM `e.button` (0 main, 1 middle, 2 secondary, 3 back, 4 forward; `native/event.blood:30`).
- held: core bit is `1<<button`. DOM `e.buttons` is 1 left, **2 right, 4 middle**, 8 back, 16 forward: swap bits 1 and 2.
- kind: 0 mouse, 1 touch, 2 pen, 3 eraser (`buttons & 32`, nsh `penButtons` :16252; barrel is `buttons & 2`).
- id: "A mouse is always 0" (`event.blood:36`). For others map `pointerId` to a small counter (u32, `count()` caps at 4e9).
- pressure: `e.pressure`; 0.5 if the device does not tell.
- phases: DOWN per finger or first button; a second mouse button arrives as `pointermove` with `e.button >= 0`
  (nsh `installInput` :13544, "pointermove" listener): report DOWN if `buttons` has it, else UP. The core treats a mouse
  DOWN with another button as "more" (`native/touch.blood:422`), and ends a finger only on UP/CANCEL of the button that began it (:451).
- Innermost node with WANTS_POINTER hears each finger until up or cancel. A mouse also hovers. Buttons 3 and 4 go to node 1 if nobody wants them.
- Window blur: cancel every pointer (nsh `installInput`, "blur").
- ACTIVE: a finger inside a scroll view holds ACTIVE back 130 ms or until lifted; none if it scrolls (bn_wire.h).
- Press (kind 1): a clicks, b c place in node, d `1+finger id` for a finger else 0, text `wx\x1fwy`.
- Finger tap counting as nsh: same view, previous finished tap went down <= 500 ms before and within 24 px (`tapCount` :15699);
  long press, scroll, cancel, second finger restart. Mouse/pen: 500 ms, 5 px each axis (:15725).
- Do not compute pan, two-finger pinch, rotation, long press or aux click in the page: the core does, from POINTER events.
- Touchpad pinch: Chromium/Firefox send ctrl+wheel: send it as WHEEL (mods CTRL, a b = dx dy, c=1 precise) to the innermost
  WANTS_PINCH node also when it lacks WANTS_WHEEL; the core makes the pinch (`touch.blood:988`: factor `1.1^-(dy/48)` precise,
  `1.1^-dy` for steps; ends after 300 ms rest). preventDefault (today only if full; `if (e.ctrlKey) return` in wheel() swallows it).
- Safari: `gesturestart/change/end` -> kind 34: code 0 start, 1 move, 2 end, 3 cancel; a `e.scale`, b `e.rotation` (degrees),
  c d place in node, text window point; preventDefault. iOS also sends these for two fingers: if a touch pointer is down, ignore them
  (nsh `gesturePinch` :8659), or the pinch counts twice (the core already pinches from POINTER).
- Wheel (kind 8) text is `x\x1fy\x1fwx\x1fwy` (local, window); today missing.

### 2.2 touch-action by direction (feature 2)

Op 10 (after its u32 length): u64 node, 4 f32 slop, u8 `ways | leaves<<4` (1 left, 2 right, 4 up, 8 down), u8 for_good, f32 long ms, u8 finds
(1 inside, 2 itself, 3 all). Sent when Touch is not default, or the node wants TOUCH without POINTER (`native/diff.blood:108,119,133`).
The Wants op adds WANTS_POINTER to every WANTS_TOUCH node (`wire.blood`, `.Wants`). So the `view.js:293` rule blocks scrolling on
every row with a pan or long press. Right rule:
- no op 10, or for_good=1 and leaves=0: `touch-action:none` (as today).
- for_good=1, leaves != 0: the finger is the node's until it went a `leaves` way and something around can scroll; allow those axes.
- for_good=0 (shared): the finger must not scroll only when it goes one of `ways`; the browser may have every other direction.
  CSS one-way words name the scroll, not the finger (nsh :459-464): `pan-right` lets a finger move LEFT. So, by bit of `ways`:
  left -> leave out `pan-right`; right -> leave out `pan-left`; up -> leave out `pan-down`; down -> leave out `pan-up`.
  Both of a pair out: only the other axis (`pan-y` / `pan-x`); both pairs: `none`; ways=0: set nothing at all.
  Declare the two-value form after the plain one, as nsh does, for browsers without one-way words. Test all four ways.
  Whether to add `pinch-zoom` (embedded page, nothing wants PINCH) is open.
- CSS touch-action is intersected only up to the nearest scroll container: a rule on a box outside a scroller does not limit
  panning of that scroller's content, a rule on a row inside does. Good for rows, bad for pull boxes (2.3).
- When the browser takes a finger it sends `pointercancel`: send POINTER CANCEL, end press/hold, and start scroll phases.
- Command 47 Finger (u32 id, u64 node): node 0: "may scroll" (nothing to do with CSS). Node != 0: cancel press, hold timer and the
  coming click for that finger, send ACTIVE false and SCROLLING rest for what ended, keep sending POINTER (add the node as the drag
  target; `setPointerCapture` then). Do NOT capture at pointerdown on a shared node: it would retarget the click of buttons in it
  (unverified, Chromium sends click to the capture target). Touch pointers have implicit capture anyway.
- nsh also stops the browser with a non-passive `touchmove` preventDefault while a claimer holds (`installInput` :13544, "touchmove").
  Use the same for a finger given to a node after its touch-action allowed panning.
- A panning box yields to an inner scroller that can still move that way (nsh `scrollTakes` :15924; test table in 4).
- nsh contains overscroll only along the scroller's axis and releases it when content fits (`scrollOverflow` :7760,
  `scrollFits` :7774, CSS :572-579). Ours contains both axes only when full (`sheet.js:30`), so a sideways swipe over a vertical
  list cannot reach a pager around it. Set per axis from op 6 and op 9.
- `slop`: a hit area outside the node (pseudo-element, clipped by ancestors). `finds` (1 inside only, 2 itself only, 3 all):
  map to pointer-events. Both small, do them last.

### 2.3 Scrolling (feature 3)

Scroll content (op 6): flags x, y, bars, by_user; u8 bounce (0 auto, 1 always, 2 never); u8 smooth_wheel; f32 wheel; f32 fling;
4 f32 bar_inset (t r b l); f32 zoom_min, zoom_max; u8 drag_keyboard; u8 tap_keyboard.
- by_user=0: `overflow:hidden`, commands still move it. bar_inset: move our overlay bars. tap_keyboard: preventDefault the
  mousedown/blur of a tap while the keyboard is up (Hides / HidesUnlessPressed / Stays as `node.blood:142-160`; unverified detail).
  drag_keyboard Hides is done by the core from SCROLLING drag (`scrolls.blood:186-192`); Follows: a page cannot.
- **Phases** (kind 35, only for WANTS_SCROLL_STATE): code 0 rest, 1 drag, 2 glide; a b past (negative left/top); c d speed pt/s.
  nsh: drag starts at `pointercancel` of a touch in a scroller (axis = larger of dx/dy, `touchScroll` :16086), ends at `touchend`
  with no touches left; a scroll within 150 ms of release = glide (`scrolled` :8274); `scrollend` ends it, else 200 ms after
  release with no scroll (:16086, `scrollEnded` :8305); scrollend within 200 ms of a browser wheel is ignored (:8305);
  commanded smooth scroll = glide, `waitCommandEnd` 200 ms. Bar drag = drag. Browser emits no phases for touchpads: glide only.
- **Pull** (bounce Always, set by `View.on_pull`, `scrolls.blood`): browsers report no overscroll (Safari alone gives negative
  offsets). nsh `installPull` :8715: one touch only, at top, slop 6 (PAN_SLOP), lock axis (sideways: give up for this touch), only
  downward, non-passive touchmove preventDefault (if not cancelable, give up), content translated by half the overshoot
  (`dragPull` :8769), return in 250 ms cubic-out (:8802). Report past.y = -shown pull and phase drag, then rest; the core compares
  with `far` on let go. Spinner and threshold (64, room 56, :179-180) are nsh's; ours draws its own, do not add one.
- **base/scroll_area does not use that**: it has a box with WANTS_POINTER around the scroller, only while at the top, with
  `leave_ways(.Horizontal)` (`base/scroll_area.blood`, `pulls`), and reads POINTER. On the page the inner scroller pans natively and
  sends pointercancel. Suggested generic rule: in the non-passive touchmove, preventDefault when a pointer node around the finger
  has not left this direction and no scroller between finger and node can still scroll that way. Keep it working with a finger
  going UP at the top (the list must scroll).
- **Snap**: `base/scroll_area` and carousel snap by `ScrollTo` after rest (`close_scroll_area`, `.User(by)`); no snap data is on
  the wire. nsh uses CSS `scroll-snap-type: mandatory` plus 1x1 markers, `scroll-snap-stop: always` for paging/intervals
  (`snapMarkers` :7780, CSS :581-585) and one point per wheel gesture (|sum| >= 20, `wheel` :14710). Page-side CSS snap needs a new
  wire field (core_changes). Without it: check in the browser that the command does not fire while a finger rests on the list.
- **Sticky**: send `can stick`. Then op 4 has, after the 8 floats, u8 sides (1 top, 2 right, 4 bottom, 8 left) + 4 f32
  (`view.js:271` setFrame gets only floats(8) today). Semantics `native/stick.blood` InSight: stays `d` from the start of what
  scrolls (or far edge), within its parent's content room (the whole extent if the parent is the scroller). Core computes the same
  shift for hit tests only when `can stick`. nsh way (`op_sticky` :7819, `placeTrack` :7932, CSS :541-549): wrap the node in an
  absolute `track` spanning its room of travel; the node inside is `position: sticky; top: d`; `margin-right:auto`; container
  `isolation: isolate`; far-edge sticking needs a spacer before the node (`_trackLead`). `.bn-scroller` is `direction:ltr` already,
  tracks too. The wrapper breaks `view.js:227` insert / :251 move (they use `el.nextSibling`) and remove: give View an `outer`.
- **Zoom** (zoom_max != 1 or zoom_min != 1): the page zooms. Scale the holder (origin 0 0), extent times zoom, touch-action none
  on it, pan by own drag. Events: kind 41 ZOOMED (a = zoom), then SCROLL; offsets count in shown points. Command 54
  ZoomTo (u64, f32 zoom, f32 x, f32 y offset, u8 smooth). nsh :8480-8700, :16148-16230: pinch keeps the content point between
  the fingers; past limits `limit*(s/limit)^0.3` while pinching (:8505), back in 250 ms cubic-out (:8515); ctrl+wheel
  `deltaMode 1: dy*33; |dy|>=50 ? 1.25^-sign : exp(-dy*0.01)`, settle after 200 ms (:8572); pan glide above 80 pt/s, decay
  0.995/ms, stop below 0.02 pt/ms (:16113); at an edge the rest of a drag goes to the scroller around, and back first (`chainDrag`
  :15848). Lists inside use `zoomOf` (:8480). Canvases redraw after zoom (:8540).

### 2.4 Fields (feature 4)

Op 11: u64 node, u8 kind(0 auto,1 text,2 email,3 url,4 phone,5 digits,6 decimal,7 signed,8 search,9 none), u8 capitals(0 auto,1 none,
2 sentences,3 words,4 all), u8 correct, u8 spelling (0 unsaid,1 no,2 yes), u8 label(0 auto,1 return,2 done,3 go,4 next,5 search,6 send),
u8 look, u8 autofill, u8 on_return(1 send,2 send and leave,3 break), color caret, color selection,
u8 flags(1 hide_caret,2 select_on_focus,4 secret), u32 tells(1 caret,2 composing,4 typing,8 paste,16 holds paste), f64 paste_most.
The core resolves Auto from the purpose (`native/fields.blood:100-135`), so the page maps values and stops guessing.
Op 11 is sent only when typing is non-default; it may arrive before or after op 6: keep it on the View and apply in both.
- kind -> input type/inputMode: email email/email, url url/url, phone tel/tel, digits text/numeric, decimal text/decimal,
  signed text/text, search search/search, none -/none; `secret` -> type password. (nsh maps :9203ff: number-pad numeric, decimal
  decimal, numbers-and-punctuation text, phone tel.) Email inputs have no selection API: nsh `setFieldSelection` (above keyCode).
- capitals: none `off`, sentences `sentences`, words `words`, all `characters`. correct: attribute `autocorrect=on|off`
  (Chrome on Android needs it besides spellcheck, nsh :9203ff). spelling: `spellcheck`.
- enterkeyhint: return `enter`, done, go, next, search, send; auto = remove. Set it on a textarea too unless on_return is break.
- autofill 1..24 -> `off, name, given-name, family-name, nickname, username, current-password, new-password, one-time-code, email,
  tel, organization, organization-title, street-address, address-level2, address-level1, postal-code, country-name, cc-name,
  cc-number, cc-exp, cc-csc, bday, url` (nsh `../src/encode/input.rs:11-37`; organization-title and country-name are HTML's names,
  nsh uses `country`); 0 = attribute removed. Put it on textarea as well.
- **Enter sends** (on_return 1 or 2): in keydown, Enter with no Shift/Alt, not `isComposing`/229, preventDefault, SUBMIT once (not on
  repeat). Shift/Alt+Enter breaks in a textarea (nsh wireInput :9252, "keydown"). SendAndLeave: the core blurs. Break in a one-line
  field is sent by the core as send.
- select_on_focus: on focus select all; the press's mouseup selects again unless it made its own selection; not on Shift-click
  (nsh wireInput "focus"/"mouseup"). caret/selection colors; hide_caret `caret-color: transparent`. readField also needs the
  letters bits (selection 64, caret 128) that may trail op 6.
- **Focus at start**: nsh focuses after the batch that put the field in the page, in the same turn, never on a timer (iOS raises
  the keyboard only inside a gesture); skipped if disabled, out of tab order or inert; a tap must not steal it back
  (`focusAppeared` :3870, `mouseDown` :15387). Ours: no such field setting in `native.Field` or base (grep found none); command
  `Focus` (`Cx.focus`, `event.blood:383`) is the only way. See questions.
- **Tells** (WANTS via tells): kind 37 Caret a b c d rect (nsh measures with a mirror div, `caretBounds` :9515, only while focused,
  only on change), 38 Composing text (empty at end), 39 Typing, 36 Pasted goods (holds paste: preventDefault; size limit paste_most).
  Pasted/clipboard goods may belong to "services"; check before writing twice.
- Also due with core input (not in the feature list, cheap, same files): commands 49 Insert (u64, text; `execCommand('insertText')`
  keeps undo), 50 EndComposing (blur+focus), 51 Edit (u8 undo,redo,cut,copy,paste,selectAll; u64), 52 TakeKeys (u16 n, u32 mods,
  text each) with 55 PassKey (u8): hold the key back and send KEY with c=4, never for `secret` or while composing; 53 TypeInto;
  KEY on key up, and with c=2 for all held keys on blur. KEY `c`: 1 composing, 2 cancelled, 4 waits.

### 2.5 Drops (feature 5)

Ours sends old DROP_FILES/TEXT. New: kind 32 Offer at a b whenever node or place changes, text = goods; command 48 TakeDrop (u8)
says if it may drop (until then: allowed if node has WANTS_DROP); kind 33 Drop = goods. Goods: parts joined `\x1e`, first letter
`t` text, `h` html, `l` link (one each), `k` MIME kind, `f` file = `name\x1fpath\x1fmime\x1fbytes\x1furl\x1fflags` (t temporary,
b too large); files first (`goods.blood` read_goods). Put the blob URL of `keepFile` (`native.js:456`) in `path`: `drop_of`
(`goods.blood:184`) makes `Drop.Files` from paths, so today's apps keep working. While hovering only `items[i].kind/type` and
`types` are readable: send `k` parts. nsh: accept Files and text/uri-list, not plain text alone, for its file receivers
(:15188); leave delayed 50 ms; directories left out (`webkitGetAsEntry`), at most 100 files and 512 MiB a drop (:86-87), comment
lines of uri-list dropped. Ours also accepts plain text (goods `t`), keep that and "text on a field is the field's".

### 2.6 Back (feature 6)

- Keys: done via core. Check only that an unused Alt+Left is not prevented (browser leaves, as on any page; nsh :14011 leaves the
  keys to the browser when it keeps history).
- Mouse button 3: DOM navigates on `mouseup`. nsh without history: preventDefault and back() (`installInput` end); with history it
  does nothing and popstate handles it; `takesBack` :13405 says when it is consumed for aux click.
- Core: with fact `can back` it sends command 36 (u8 wanted) whenever that changes (`native/ask.blood:85`); the host answers with
  kind 29 (code 3 commit, a progress 0, b 0). So: send `can back` only when something implements it. With services' history: keep
  one extra entry while wanted, `popstate` -> kind 29, ignore own `history.go` pops, put the entry back if the app still wants it
  (nsh `../../../docs/dev/web.md`, "History"; code `installHistory` :9979, `popState` :10597 (not read in full)). That is services' code; do not
  write a second history.
- Without history (embedded): mouseup button 3 with `wanted` -> preventDefault, send kind 29 commit. This needs `can back` too.
- Core does not turn pointer button 3 into back by itself; `on_aux_click(.Back)` gets it from POINTER events.

### 2.7 Bar above the keyboard (feature 7)

nsh's web runtime has none: `InputAccessory` is encoded as kind `accessory` (`../src/encode.rs:950`) and only iOS shows it
(`../../nsh-platform-ios/src/input.rs:2782`). The gap's `nsh.js:9625` is a screen header, not this. Ours: `base/safe_area.blood` with
`keyboard: true` already lifts a bar by insets.keyboard. Web work left: check insets in a page shorter than the window and after
iOS scrolls the visual viewport (nsh `keyboardHeight` :3676: 0 if scale > 1.01, else root.bottom - (vv.offsetTop + vv.height);
no 80 px threshold); optionally keyboard_ms/easing stay unset. Likely this feature is one test and a demo screen.

### 2.8 Drawn editors for readers (feature 8)

ACCESS_TEXT is the last field of op 8: text, u64 skipped, u64 from, u64 to, rect caret, u32 n, n x (u64 from, u64 to, rect)
(`wire.blood` access, `node.blood:299-314`). No component sets it yet (only `native/fields_tests.blood`; wave 5 "touch and readers
in drawn editors" fills it), so set it by hand in `checks/main.blood`. nsh has no counterpart to copy (its editors give text through
their rows; unverified). Our Typing textarea holds two NBSP (`typing.js:8`) so readers hear nothing. Form to try (unverified):
keep the typing textarea as the focused element and give its value the AccessText window with selection from/to (bytes ->
UTF-16 with `indexOfByte`), mapping user caret moves to SELECT (kind 10) and edits to TYPED; rest/EDITS logic (`typing.js`) then
must diff against that text instead of `REST`. Cheaper first step: a visually hidden mirror with `role=textbox`,
`aria-multiline`, one element per line, named from the textarea. Decide after trying with Chromium's accessibility tree.

## 3. Form in our library

- `web/js/wire.js`: add Wants bits, Ev 29-42, `readTouch`, `readTyping`, `readScroll`, `readAccess` text; `pointerCode(phase,
  button, kind, held)`. Keep all decoding here as now.
- `web/js/view.js`: `change()` cases 10-13 (store `v.touch`, `v.typed`), commands 47, 48, 49-55 -> `this.host.input.*`; `View.outer`
  for tracks; `style()` calls `touchAction(v)`.
- New modules in the style of `bars.js` (one class per scroller, `close()`): `web/js/pointers.js` (map id -> {press, drag, hold,
  taps}), `scroll.js` (phases, pull, touch-action/overscroll per view), `zoom.js`, `sticky.js`, `drop.js`. `input.js` is 761 lines.
- `field.js`: `applyTyping(el, typing)`; `typing.js` takes the same record.
- Core keeps: gestures, back routing, pull threshold, typing resolution, autofill choice. Host sends raw facts only.
- `native.js`: replaces() also compares finger id `d` for POINTER, and Ev.SCROLLING is replaced only within the same phase;
  facts `can` gains `stick` (and `back` with history).
- `web/host.blood` needs nothing for new events (`read_signal` reads them all; unverified that `.Back` passes `work`, by reading it
  does: `session.handle(signal)`).
- Files with ported behavior keep the header line `// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, ...), changed.`
- `native/`, wire: core track. Report snap points and focus-at-start as core_changes if wanted. `base/` settings: component track
  (`base/input.blood` passes no keyboard/autofill/on_return today).

## 4. Tests worth having

Add to `web/checks/run.cjs` (helpers `check` ~:59, `open` :157, CDP touch as in `checkTouch` :1252; `ONLY=touch`), views in
`checks/main.blood`. CDP `Input.dispatchTouchEvent` takes several touch points with `id` for two fingers.

nsh's pins:
- `touch-browser.test.mjs:74` zoomed image in pager: drag 250->70 not zoomed: pager 180, image 0; zoomed x2, at image edge 300 the
  pager moves (200), back first (100), release settles 0.
- `:166` one-axis scroller: overscroll contain on own axis, auto across. `:218` fitting content: swipe goes to the outer one.
- `:619` drawer(right) around horizontal table: table scrolled 200, swipe right -> table; at 0 -> drawer; mouse drag always pans;
  list scrolled 120 in sheet, swipe down -> list; at 0 -> sheet; panning card inside a scroller still pans.
- `:284` tap on field/padding presses after focus. `:406` quick taps count up, pen as mouse. `:487` tap keeps the focused field.
- `scroll.test.mjs:1171` pull: mostly sideways swipe prevents nothing; 101,103..106,260 pulls 80 (half of 160), 3 moves prevented;
  turning sideways after start keeps pulling; two fingers never pull.
- `scroll.test.mjs:327-464` sticky: ranges [0,460],[500,inf] give track heights 500; last track grows with content.
- `scroll-browser.test.mjs:339` rtl: sticky and offsets from the left.
- `mouse.test.mjs:177` aux: middle click reaches inside out; moving > 10 px cancels for good.
- `file-drop-browser.test.mjs` (one test): no receiver -> default kept; child drop goes to receiver; leave fires once; comment-only
  uri-list ends in leave.

Ours:
- Two fingers on two pointer pads at once: both report, moves not merged while the app is busy. Middle/right/back button: button and
  held bits right (the right/middle swap).
- Row with horizontal pan in a list: vertical swipe scrolls the list and sends CANCEL; horizontal drags the row, list still.
  All four one-way values. A button inside such a row still presses on tap and not after a drag.
- Removed while: finger down, pull in progress, sticky node's list scrolled, composing, hovering with a drag, hold timer running:
  no events for the gone id, no leftover capture, no exception (`forget` `input.js`, `view.js` forget).
- Huge: 100k-character field with max_len; 10 000-row list with sticky headers; drop of 1000 files (limit 100); zoom extent times
  zoom beyond browser limits; 64+ pointers (core MOST_FINGERS 64).
- Empty: AccessText "" with no lines; Offer with no kinds; scroller of size 0 with pull.
- RTL: pan-left/right mapping under `dir=rtl` (physical, not logical), Alt+Right goes back, Hebrew AccessText byte offsets.
- Enter with composition (CDP `Input.imeSetComposition`) does not send; Shift+Enter breaks; held Enter sends once.

## 5. Order of work (each lands alone)

1. Decode: wire.js bits, ops 10, 11, full scroll content, trailing letters; no behavior change. Fix replaces() finger id.
2. touch-action from op 10 (2.2), per-axis overscroll. Highest user value; fixes scrolling over rows today.
3. All buttons and fingers, Press place/finger/window, ACTIVE delay, capture only for owned pointers, command 47.
4. Ctrl+wheel for PINCH, Safari gestures, wheel places.
5. Fields: op 11, enterkeyhint, capitals, correction, autofill, Enter sends, select on focus, colors. Then tells and commands 49-55.
6. Drops: Offer, Drop, TakeDrop.
7. Scroll phases, by_user, bar_inset, keyboard settings, pull under a finger.
8. Sticky (`can stick`). 9. Zoom (largest after 2). 10. Back button and `can back` (after services). 11. AccessText. 12. Keyboard bar check.

Not possible or not verifiable on Linux: iOS Safari (keyboard on focus, rubber band, gesture events, touch-action keyword
support, `-webkit-touch-callout`), Android keyboards (keycode 229 typing, enterkeyhint and autocorrect showing, one-time code),
real autofill and password offer, real pen pressure/tilt/eraser, real screen readers. Chromium emulation checks events and
CSS only. Safari supports only `pan-x`/`pan-y`, not `pan-left` etc. (unverified; hence nsh's two declarations). A page cannot:
move the keyboard with a finger (`drag_keyboard Follows`), add items to the browser's selection menu (op 12), know file
contents or names during a drag, or veto the browser's own back gesture.
