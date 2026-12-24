# windows: input and fields - building plan

Paths: ours relative to the fixed copy `/tmp/claude-0/s/582132403189/scratchpad/read`; nsh paths relative to
`/tmp/claude-0/s/582132403189/scratchpad/nsh/src`. W = `crates/nsh-platform-windows/src`, C = `crates/nsh-core/src`.
"UNVERIFIED" = not opened or not provable by reading. Nothing was compiled or run.

The core side (wave 2) is in the tree. This package is almost all C: `desktop/host/win32*.{c,h}` plus
`scripts/win32-check/`. The contract is `desktop/host/bn_wire.h` ("What a host has to do", :980-1031).
The GTK host implements none of TYPING, TAKE_KEYS, OFFER, PINCH (grep of `gtk_*.c`), so sticky is the only
item with a reference host. NOTE: `CORE.md` is not in the fixed copy and the version it describes is older; go by `bn_wire.h`.

## 0. Traps (read first)

- Button numbers differ. Ours: 0 main, 1 middle, 2 secondary, 3 back, 4 forward (`native/event.blood` Pointer).
  nsh: 0 left, 1 RIGHT, 2 MIDDLE, 3, 4 (W/window.rs:2923-2939). Do not copy nsh's tables without swapping 1 and 2.
- `push_pointer` (win32_input.c:416) sends `code` = phase only. The core then reads button 0 and, on down/move,
  held = 1<<button (`native/signal.blood:147-156`). Text is window place only, so pressure reads 0.5, tilt 0.
- `bn_edit_key` returns early on Alt (win32_field.c:1017); Alt+Enter must be handled above that line.
- RichEdit checks spelling only for characters that follow a WM_KEYDOWN. Our letters reach it as WM_CHAR only
  (win32_input.c:1187-1189). nsh forwards the key down to the control (W/text_input.rs:4870-4877, test :6571).
- Handled WM_POINTER (`break` in the window proc) is not promoted to mouse; `DefWindowProcW` promotes it
  (win32.c:682-686). Once pen is handled, return 0 for every pen pointer message or clicks double.
- `bn_touched` is called directly by `replay_attack.c:197`, `replay_frame.c:200-213`, `replay_pages.c:312-322`;
  a signature change must update them.

## 1. What exists, and what is already done

DONE (do not rebuild; add a check where noted):
- Drop with place: node-local a,b are sent (win32_drop.c, drop_done). The audit is older. Links/HTML/pictures are not.
- Announce: command win32.c:1094, `UiaRaiseNotificationEvent` win32_access.c:1204-1215, fact `announce`
  win32_facts.c:467.
- AutomationId from the app's key: `test_id` (Access.test_id, `native/node.blood`), stored win32_access.c:1196,
  answered :625 (falls back to the node number). nsh is the same (W/access/uia.rs:1431).
- Reader focus (`bn_access_go_on_from`), key code/base and Cyrillic/Greek shortcuts (`place_name` win32_input.c:1046,
  `base_text`), TextPattern on NATIVE fields (win32_access.c:605 + win32_range.c).
- Single finger: tap, scroll, coast, long press = context, app drags via `ways` (win32_input.c:888-1000).

PARTLY:
- Kind of input: only `BN_ENV_TOUCH` from the machine (win32.c:435-446). No `last_input` fact anywhere.
- Touch: one finger, primary pointer only (win32.c:687), id always 1. `BN_OP_TOUCH` keeps only `for_good`/`ways`
  (win32.c:1068); slop, leaves, long_ms, finds are dropped.
- Enter: Enter breaks / Ctrl+Enter goes to app in multiline; `BN_OP_TYPING` ignored (win32_field.c:1037-1043).
- Spelling: switched OFF for every field (win32_field.c:345).
- Paste: `CF_UNICODETEXT` only (win32_field.c:980-985).
- Caret: drawn by us from `host_caret_at` (win32_field.c:139-146, :656-661), never told to the app.

MISSING (the window proc default ignores, win32.c:1104): BN_OP_TYPING, MENU, CARRY, FINGER, TAKE_DROP, INSERT,
END_COMPOSING, EDIT, TAKE_KEYS, TYPE_INTO, ZOOM_TO, PASS_KEY, the stick bytes of BN_OP_FRAME. Middle button is
dropped in `bn_mouse_down` (:711 `if (button != 0) return`) and `bn_mouse_up` (:782); no WM_XBUTTON*.
Snapping: nothing, not even in the core (see Questions).

## 2. How nsh behaves, per open feature

### 2.1 Mouse buttons, Back, media keys
- Messages: L/R/M/X BUTTONDOWN, UP and DBLCLK (W/window.rs:1915, :1960). XBUTTON1 = back, 2 = forward
  (`HIWORD(wp)`), X messages must return TRUE (:1982-1984). SetCapture at the first button, release at the last
  (:1935, :1974). Held bits from wParam MK_*: L 0x1, R 0x2, M 0x10, X1 0x20, X2 0x40 (:2996-3001).
  Capture lost = Cancel (:1985-1996). Swapped buttons: the message names are already logical (test :4769).
- Click count: same button, within GetDoubleClickTime and half SM_C?DOUBLECLK (ours does this; test :4623).
- Aux click (middle/back/forward): down and up over a common ancestor, cancelled by travel; test W/input.rs:6772.
  Our core does that itself from pointer events (bn_wire.h:984-986: tell every button down and up).
- A drag reports the first held of left, right, middle, back, forward (test W/input.rs:5633).
- Back keys: Escape or VK_BROWSER_BACK with no modifier, Alt+Left (W/navigation.rs:261-268, test :2067).
  Our core: `goes_back` takes GoBack/BrowserBack/Escape (`native/back.blood:86-91`); an unused pointer down with
  button 3/4 becomes key BrowserBack/BrowserForward (`native/scene.blood` goes_aside, :1177). So the host sends
  POINTER for side buttons (to node 1 when nobody wants them), never a synthetic key. nsh's own XBUTTON1 does
  not navigate (it only reaches aux click) - the core's choice differs, keep the core's.
- Key names (W/keyboard.rs:980-1012): 0x29 Select, 0x2A Print, 0x2B Execute, 0x2C PrintScreen, 0x2F Help,
  0x5D ContextMenu, 0x5F Sleep, 0x6C Separator, 0x5B/5C Meta, 0x90 NumLock, 0x91 ScrollLock, A6 BrowserBack,
  A7 BrowserForward, A8 BrowserRefresh, A9 BrowserStop, AA BrowserSearch, AB BrowserFavorites, AC BrowserHome,
  AD AudioVolumeMute, AE AudioVolumeDown, AF AudioVolumeUp, B0 MediaTrackNext, B1 MediaTrackPrevious,
  B2 MediaStop, B3 MediaPlayPause, B4 LaunchMail, B5 LaunchMediaPlayer, B6 LaunchApplication1,
  B7 LaunchApplication2, FA MediaPlay (distinct from PlayPause).
- Physical codes for these (W/keyboard.rs:1442-1490, extended = 0xE0xx): E010 MediaTrackPrevious, E019
  MediaTrackNext, E020 AudioVolumeMute, E022 MediaPlayPause, E024 MediaStop, E02E AudioVolumeDown, E030
  AudioVolumeUp, E032 BrowserHome, E065 BrowserSearch, E066 BrowserFavorites, E067 BrowserRefresh,
  E068 BrowserStop, E069 BrowserForward, E06A BrowserBack, E06B LaunchApp1, E06C LaunchMail, E06D MediaSelect,
  E021 LaunchApp2, E05D ContextMenu. Ours (`place_name`) has no media entries - add them.
- Ours loses these keys today: `ToUnicodeEx` gives nothing, `key_name` returns NULL, `bn_key` returns FALSE.
  After naming them: still return FALSE when the app did not use the key, so Windows keeps volume/media working
  (the `WM_APPCOMMAND` path through DefWindowProc; `bn_key` already returns FALSE for non-SYS keys - check).

### 2.2 Keys taken first, typing that jumps into a field
nsh (docs/dev/windows.md:~340-356):
- Rules come from the focused view and its enabled ancestors. Never taken: Alt+F4, VK_PROCESSKEY (tests
  W/keyboard.rs:3901, :4027). Ctrl+Q and F11 can be taken. A modal alert stops capture in its window (:4088).
- A taken key is consumed before app menu shortcuts and before every native default (Tab, Return/Space press,
  context menu, scrolling), and its WM_CHAR is never made (test W/window.rs:4068).
- Single-line field passes captured Tab and function keys (test W/keyboard.rs:4413). AltGr text bypasses
  Ctrl+Alt rules (:2578).
- Typing jumps: printable, dead, AltGr or VK_PACKET keys; not Space, named keys or shortcuts; only when focus is
  not in an input; the queued WM_CHAR or pending dead key goes to the newly focused field (tests :3582, :3799).
Ours (bn_wire.h:1014-1018, `native/captures.blood`): the core does the choosing; TakeKeys gives the host a list
(mods + name, "*" = all); matched keys come as BN_EV_KEY with c bit 4 and wait for PASS_KEY; a letter matches
the key that types it, else the US position. Never hold keys of a `secret` field or while composing.
TypeInto(id) is for IME composition only; plain letters come back as BN_OP_INSERT.
Key up: BN_EV_KEY with a=0 for every key; on focus loss send all held keys with c bit 2 (bn_wire.h:1022).
Ours sends key down and up from `send_key` but keeps no held set and sends nothing on WM_KILLFOCUS.

### 2.3 Fingers, pen, pinch, zoom, press areas, box-none
- WM_POINTER decode (W/window.rs:2435-2622, test :4984): touch: DOWN, UPDATE, UP (CANCELED flag 0x8000 =
  cancel), CAPTURECHANGED = cancel, no hover. Pen: ENTER = move (hover), LEAVE, UPDATE with `ButtonChangeType`
  1..10 = down/up of button 0..4, contact with no button flag = primary, or secondary (nsh button 1) with barrel.
  INCONTACT 0x4, INRANGE 0x2, button flags 0x10..0x100.
- `GetPointerInfo` may fail on capture loss/leave: still cancel the known id (:2638-2668).
- Pen: `GetPointerPenInfo`, pressure/1024 clamped 0..1 if PEN_MASK_PRESSURE 0x1; tiltX 0x4, tiltY 0x8 in degrees,
  else 0; eraser = PEN_FLAG_ERASER 0x4 or INVERTED 0x2; barrel 0x1. Touch: pressure/1024 if TOUCH_MASK 0x4
  (:2778-2857). Up, leave, cancel report pressure 0 (W/input.rs:574-589). Merged history via
  `GetPointerPenInfoHistory`, oldest first (:2861-2915); we coalesce moves anyway (`replaces` win32.c:123).
- Pen down gives the window the keyboard (:2706-2715) and counts clicks; cursor is set by hand on pen
  moves, since no WM_SETCURSOR comes (nsh issue 6362, :2743-2766).
- A pen pans scroll views like a finger (nsh treats every non-mouse pointer as touch in `down`, W/input.rs:2540-2580);
  a mouse drag never scrolls.
- Constants (C/input.rs:22-49): PAN_SLOP 6, PRESS_SLOP 10, TOUCHPAD_IDLE 150 ms, ZOOM_STEP 1.1,
  ZOOM_NOTCH 48 pt, ZOOM_IDLE 300 ms, SCROLL_PRESS_DELAY 130 ms, LONG_PRESS 500 ms. Ours: SLOP 8, 500
  (win32_input.c:890); the core's own gesture numbers are in `native/touch.blood` - the core makes pinch,
  rotation, pan and long press from BN_EV_POINTER, the host only reports fingers.
- Host duties, ours (bn_wire.h:983-999): innermost BN_WANTS_POINTER node hears each finger (and mouse hover)
  to its end; 130 ms before BN_EV_ACTIVE for a finger in a scroll view, none if it scrolls (ours sends none of
  this delay today: UNVERIFIED how `set_active` is reached for touch); shared node (BN_OP_TOUCH without
  for_good): its `ways` must not scroll until BN_OP_FINGER(finger, 0 = scroll; node = end press/scroll/menu,
  send ACTIVE and SCROLLING end, continue POINTER); `leaves`: POINTER_CANCEL once the finger goes that way and
  something around can scroll (never for a mouse); `slop` widens hit area per side, clipped by clipping
  ancestors, behind anything in front; `finds` AUTO/INSIDE/ITSELF/ALL (box-none = INSIDE); long press context not
  where an inner node has long_ms.
- nsh hit area: C `input::hit_area(at, size, hit_slop, overflow, clips)` gives inside / in_slop / children
  (W/input.rs:2340-2365); tests `hit_slop_extends_the_view` :5348, box-none :5315. Ours `pick` win32_view.c:244-260
  ignores slop and finds.
- Pinch/rotate: on Windows a precision touchpad pinch arrives as Ctrl+wheel. nsh has no other touchpad gesture.
  Ours wants exactly that: for BN_WANTS_PINCH send Ctrl+wheel as BN_EV_WHEEL (bn_wire.h:998); do not send
  BN_EV_PINCH. BUT our WHEEL event has no `text` (win32_input.c:864); `signal.blood` case 8 reads node place
  and window place from it, so the pinch center would be 0,0. Fix this first.
- Ctrl+wheel zoom of a scroll view (BnScroll zoom_min/max, BN_OP_ZOOM_TO): factor = 1.1^(-dy/48)
  (W/input.rs:3621-3624, test :5678: dy -48 gives 1.1, +96 gives 1/1.21); gesture ends 300 ms after the last
  step (:3600-3610); the zoomable scroll view or pinch view nearest under the pointer wins (:3575-3590); two
  fingers zoom too. Keep the content point under the pointer: new = (old + c) * z1/z0 - c (my formula,
  compare C/scroll.rs:1967 `zoom_at`). Report BN_EV_ZOOMED then BN_EV_SCROLL; offsets are in shown points.
  nsh clamps to limits, rubber-bands past them only while pinching (C/scroll.rs:1943-1960, bouncesZoom, which our
  wire does not carry: clamp). Zoomed content does not snap.

### 2.4 Snap points, sticky, pull, rubber band
- Sticky: shift = (offset - start).clamp(min(travel,0), max(travel,0)), travel = end - start (C/scroll.rs:409).
  Ours must use the rule in `native/stick.blood` Along.shift and copy `held_along`/`held_by`
  (gtk_view.c:460-484); sticky draws above unstuck siblings (`Node.depth`); zoom divides offset and page.
  Host steps: push fact `can ... stick` (win32_facts.c:467), read `bn_stick(in)` in BN_OP_FRAME (gtk.c:574,
  safe when absent), shift in drawing AND hit test (`to_parent` win32_view.c:194). The core only records sticky
  nodes if the host says `can stick` (stick.blood:43), so today Win32 has no sticky at all.
- Rubber band (C/scroll.rs:351-357): shown = (1 - 1/(over*0.55/dim + 1)) * dim, dim = viewport, per axis; applies
  to finger and pen drags only; wheels and touchpads stop at the edges (:27-28; docs/dev/windows.md:224).
  Wheels past an edge only move back (:2410). Release past an edge: animate back over 300 ms (ANIMATION :62),
  cubic ease out 1-(1-t)^3 (:415).
- Fling: MIN_GLIDE 0.05 pt/ms, STOP 0.01, deceleration 0.998 per ms (:52-54, header :20-25). Ours: start 0.05,
  stop 0.02, exp(-dt/325), needs last move under 60 ms; leave unless a test needs it.
- Pull: only with a touchscreen. Ours: `on_pull` sets bounce .Always (`native/scrolls.blood:50-56`) and reads
  BN_EV_SCROLLING `a b` negative past the top. No spinner is the host's job (the app draws its own).
- BN_EV_SCROLLING (bn_wire.h:831): code REST/DRAG/GLIDE, a b past edge (negative left/top), c d pt/s; only for
  BN_WANTS_SCROLL_STATE: on phase change and each step while past an edge. `bounce`: 0 platform, 1 always
  (also when content fits), 2 never. What 0 means when content fits is UNVERIFIED in nsh; rubber only if the
  view can scroll that way.
- Wheel: notched mouse step glides 150 ms, notches add to the goal (C/scroll.rs:2487-2538), not with reduced
  motion, not on snap/page/zoom views. Ours already glides 120 ms.
- Snapping (nsh): `snap_target` C/mount.rs:338-372 (interval with start/center/end alignment, else offsets, else
  pages), snap time clamp(3*d/v, 180..600) ms else 300 (C/scroll.rs:423-434), mouse notches settle with speed 0.6
  after 150 ms idle (WHEEL_IDLE, WHEEL_SNAP), a touchpad settles on the NEAREST point (`wheel_settle` :2451).
  Ours has no wire field: see Questions.

### 2.5 Fields
- Return (W/text_input.rs:3854-3862, test :6857): multiline and Shift or Alt: line break, whatever the mode.
  Else Newline+multiline: break (Ctrl too); Submit: send, keep focus; BlurAndSubmit: send and leave. Single
  line always sends, Shift included. Composing: Enter only commits (:4757-4764). Read-only: consumed, nothing.
  Ours: BN_DOES_SEND = SEND_AND_LEAVE = send BN_EV_SUBMIT (the core blurs), BREAK = today's path, no TYPING = today's.
- Spelling on = autoCorrect (default true, C/mount.rs:849) and not secure, not visible password, editable
  (W/text_input.rs:1985). Flags `IMF_SPELLCHECKING | IMF_TKBPREDICTION` via EM_SETLANGOPTIONS only when changed
  (:1425-1433); forward WM_KEYDOWN of typing keys, lparam 1 | scan<<16 | extended<<24 | repeat<<30, never for
  Ctrl/Alt/AltGr (test :6571-6630). Ours: spelling != 1 sets SPELLCHECKING, correct != 1 sets TKBPREDICTION,
  `secret` clears both. UNVERIFIED that 0 = "system" should mean on; nsh's default is on.
- Keyboard type, capitals, return label, autofill, look: no effect on Windows in nsh (docs/dev/windows.md text
  inputs note). Optional extra, not nsh: `ITfInputScope` / SetInputScopes for the touch keyboard. Skip.
- select_on_focus (default off, C/mount.rs:858), hide_caret (no caret drawn, win32_field.c:656).
- Selection color (W/text_input.rs:1395-1415, :1436-1460): translucent as written, opaque at 30%, blended over the
  field's background; needs SES_EX_NOACETATESELECTION via EM_SETEDITSTYLEEX and `host_color` (win32_field.c:185)
  answering COLOR_HIGHLIGHT/HIGHLIGHTTEXT; transparent = keep system's. Test :5126, :6633. Caret color is ours
  to draw.
- Paste (W/text_input.rs:4940-4995): only in editable and not composing. If the app listens: read text, HTML,
  files (CF_HDROP as file URLs) and a picture, report, then insert the text unless paste is held. Line breaks
  become spaces in single-line; max length applies. A picture is offered only when there are no readable files;
  unreadable paths are replaced by the picture (W/system.rs:3298-3336, tests :3850-3885). Paste is enabled in
  menu/shortcut for text, or (listening) CF_HDROP, HTML, image (`clipboard_has_paste_payload`).
  Ours: tells & BN_TELLS_PASTE -> BN_EV_PASTED in BN_EV_DROP form, then insert text unless BN_HOLDS_PASTE;
  files larger than paste_most (0 = none) come with letter `b`, unread; a picture in no file is written to a
  temp file, letter `t`. Readers for HTML/PNG/DIB exist in `system/host/windows_clipboard.c` (:16, :98-270) and
  WIC in `windows_pictures.c`; desktop/ and system/ are separate link units, so share by copying or moving
  (UNVERIFIED which the build allows; run.sh links both into replay.exe).
- insert (W/text_input.rs:2368-2385): replaces selection like a paste, one undo step; nothing if read-only or
  composing; empty text with a selection deletes it.
- Events: BN_TELLS_CARET -> BN_EV_CARET a b c d in node points (from caret_x/y/w/h, divide by scale, only when
  changed). TELLS_COMPOSING -> BN_EV_COMPOSING text, empty at end (we see EN_START/ENDCOMPOSITION,
  win32_field.c:198; reading the composed string with SES_USECTF is UNVERIFIED - `ImmGetCompositionStringW` on
  WM_IME_COMPOSITION first). TELLS_TYPING -> BN_EV_TYPING: inserted text, "Backspace", "Enter" (nsh onKeyPress,
  W/text_input.rs:3388, :4750-4770; Escape too, :4780). The same tells apply to editors that draw themselves
  (`native/fields.blood:74-78`): send from win32_type.c as well.
- BN_OP_END_COMPOSING: `end_composing(CPS_COMPLETE)` exists (win32_field.c). BN_OP_EDIT: `act()` :987-996; node 0
  = the selected text. BN_OP_MENU: items before the system ones in `edit_menu`; answer BN_EV_MENU_ITEM
  "name\x1fselected text" (`signal.blood` case 40).

### 2.6 Drops
Offer while hovering, decide with TakeDrop, then drop (bn_wire.h:1009-1012; form :843-851).
- Parts joined by \x1e, files first; 't' text, 'h' html, 'l' link, 'k' MIME kind, 'f' file
  name\x1fpath\x1fMIME\x1fbytes\x1furl\x1fletters. Strip \x1e/\x1f from texts; skip files whose name has one.
- nsh (W/file_drop.rs, docs/dev/windows.md:~855-900): CF_HDROP absolute paths, local only (:405-440); URL from
  `UniformResourceLocatorW` then ANSI, max 16 KiB (C/open_url.rs:27), decode tests; `file:` URLs only with empty
  or localhost host become files (:614-640); links only http/https (`classify` :671, javascript:/ftp: refused).
  Inline pictures: registered PNG, image/png, JPEG, image/jpeg, image/gif, image/webp (HGLOBAL or IStream), then
  CF_DIBV5, CF_DIB -> PNG by WIC off the UI thread; max 512 MiB (C/picker.rs:53), larger = too large.
- Precedence (`read_drop_limited` :878-960): readable files win; else file: URL; else picture (with the web
  link as fallback if it does not decode); else files; else link. Name = stem of the single file, else
  `image-1.<ext>`. During hover do not fetch the data of pictures (only QueryGetData) and only probe disk when
  an image is also offered. No FILEDESCRIPTOR (virtual files). Effect Copy only. Drops stop at a modal's root.
- Ours: change `set_over`/`drop_done` (win32_drop.c:44-169): BN_EV_OFFER on every node or place change with
  what QueryGetData says (kinds, link, text if cheap), effect from the last BN_OP_TAKE_DROP, until then allowed
  if the node has BN_WANTS_DROP; replace DROP_FILES/TEXT by BN_EV_DROP (the core still takes the old two,
  `native/goods.blood` goods_of, so this can land alone). Fields keep taking dragged text.

### 2.7 Screen readers
- Drawn editors: nsh has TextPattern only for inputs (W/access/uia.rs:1382-1391); its editor sink has no
  geometry. Ours has more data: `AccessText` (`native/node.blood:295-310`), wire `has_text, text, text_skipped,
  text_from, text_to (bytes of the part), text_caret, lines{from,to,box}` (bn_wire.h:707-716). `bn_access_set`
  (win32_access.c:1164) ignores them. Give TextPattern when has_text and no edit: units character (UTF-8 to
  UTF-16, never split a pair or cluster), word, line (from `lines`), paragraph, document; GetBoundingRectangles =
  line boxes (x within a line unknown: whole line width, or text_caret for an empty range at the caret);
  Select pushes BN_EV_SELECT a,b in BYTES (the core clamps, `native/scene.blood:1031-1036`); raise
  TextSelectionChanged and TextChanged on update. `win32_range.c` is written against `bn_edit_*`: put a small
  vtable (text, selection, select, rects, lines) under it and give it two backings.
- Context menu from a reader: `IRawElementProviderSimple2::ShowContextMenu` (W/access/uia.rs:1665-1674; on text
  spans too :2199). Returns UIA_E_NOTSUPPORTED when nothing opens, UIA_E_ELEMENTNOTENABLED if disabled; not
  behind a modal. nsh walks from the element upward to the first that listens or is a field
  (W/input.rs:1516-1540). Ours: add to the INTERFACES list (win32_access.c:49-65; new X line, GUID
  a0a839a9-8da1-4a82-806a-8e0d44e79f56 - UNVERIFIED, take it from the MinGW header), then what `open_context`
  does (win32_input.c:1095) from that node, `bn_edit_menu` for fields. MinGW may lack the interface
  declaration (UNVERIFIED).
- Actions: we answer activate/increment/decrement/expand/collapse only (win32_access.c:383-397). `longpress`,
  `escape`, `magicTap` have no UIA pattern; longpress can be reached through ShowContextMenu when the node
  has no context menu (suggestion, not nsh).

### 2.8 Kind of input used last
nsh `inputModality` is "keyboard" | "pointer" (pen and finger count as pointer; modifiers and Ctrl/Alt
shortcuts do not count; reported before the event acts) (website/modules/nsh.md:1336-1342).
Ours (bn_wire.h:868): fact `last_input` `touch` or `pointer`, sent BEFORE the ACTIVE and PRESS of the other
kind; `keyboard` is also parsed (`native/surroundings.blood:600`). Keyboard focus rings are already handled by
`show_focus`. Keep one `last_input` variable; push BN_EV_FACTS "last_input\x1f..." on change only, from mouse
down (not from synthetic moves), finger down, pen down (pointer).

## 3. Form in our library

No new wire ops, no Blood API: everything exists (`native/{captures,fields,goods,scrolls,stick}.blood`).
Blood changes only if snapping is taken on (Questions). C, by file:

- `win32_input.c`: replace the finger singleton with a small table (say 10) keyed by pointer id:
  `typedef struct { uint32_t id; uint8_t kind; int state; uint64_t node, pan; ... } Contact;`
  `void bn_pointer(uint32_t id, int kind, int phase, int button, uint32_t held, float x, float y,
  float pressure, float tilt_x, float tilt_y);` (kind = BN_POINTS_*, phase = BN_POINTER_*), with `bn_touched`
  kept as a wrapper for id 1 or replay updated. `push_pointer` fills `code = phase | button<<8 | kind<<16 |
  held<<24`, `d` = finger number (0 mouse), text = "wx\x1fwy\x1fpressure\x1ftiltx\x1ftilty" (bn_wire.h:853-857;
  confirm the split of window place against `place_of`/`point_in_list(n,0)`). BN_EV_PRESS `d` = 1 + finger
  number (:894). `bn_wheel`: add text "nx\x1fny\x1fwx\x1fwy". `key_name`/`place_name`: rows above.
  `bn_take_keys(list)`, `bn_pass_key(uint8_t)`, held-key set for c=2.
- `win32.c`: WM_XBUTTON{DOWN,UP,DBLCLK} (button 3/4, return TRUE); WM_POINTER* for pen and non-primary fingers;
  `step()` (:322-332) is the one place that calls TranslateMessage: ask `bn_key_taken(&m)` there and skip
  Translate for a held key (no hook needed; nsh needed one, docs/dev/windows.md:~340). Modal loops (menus,
  sizing) do not pass through `step` - keys are not held there, which is fine. `carry_out` cases for the
  ops listed in section 1.
  PASS_KEY: keep a FIFO of held MSGs; 1 = TranslateMessage+Dispatch it then with a "do not hold" mark; keys that
  arrive while one waits must queue behind it (order; test W/window.rs:4153 pins that nsh keeps queued messages
  in place).
- `win32_field.c`: `void bn_edit_typing(BnView *v, BnTyping t);` (keep the struct on BnView: TYPING may arrive
  before the RichEdit exists), `void bn_edit_insert(BnView *v, const WCHAR *t);`, `bn_edit_do(BnView*, int
  BN_EDIT_*)`, `bn_edit_end_composing`.
- `win32_drop.c` (and a shared `goods` builder for paste): `bn_goods(IDataObject*, BOOL read, double most)`;
  clipboard paste can go through `OleGetClipboard` and use the same builder (my suggestion: one code path).
- `win32_view.c`: slop/finds in `pick`, sticky shift and zoom in `to_parent`, rubber-band offset beyond room
  (`put_scroll` :283-288 clamps to the room today), scroll phase events.
- `win32_access.c`, `win32_range.c`: 2.7. `win32_facts.c`: `stick`.
- `win32_host.h`: BnView gets `BnTouch touch; BnTyping typing; BnStick stick; double zoom; BnScroll` zoom limits
  (`bn_view_set_content` already reads BnScroll, check which fields it keeps).

## 4. Tests

nsh tests that pin behavior (input -> expected):
- window.rs:4623 second press other button or too late -> count 1 again.
- window.rs:4793 MK bits L,R,M,X1(0x20),X2(0x40) -> held by logical button.
- window.rs:4984 pen hover/contact/barrel/CANCELED; touch hover ignored; PT_MOUSE (4) left to mouse path.
- window.rs:4068 captured key -> no WM_CHAR. window.rs:4153 other queued messages keep their order.
- keyboard.rs:3901 capture all -> Alt+F4 still closes. :4027 VK_PROCESSKEY never. :2578 AltGr text not Ctrl+Alt.
- keyboard.rs:4413 single-line field with capture -> Tab and F-keys go to app.
- keyboard.rs:3582 captureKeys text, "a" on a button -> field focused and contains "a"; :3799 not over dialogs,
  explicit captures, focused inputs.
- navigation.rs:2067 Esc, BrowserBack, Alt+Left back; Ctrl+Esc, Ctrl+Alt+Left not.
- text_input.rs:6857 the return table of 2.5. :6571 key forwarded for spelling only when on, not password.
- text_input.rs:5126, :6633 selection color blend and acetate off.
- system.rs:3850-3885 readable file beats bitmap; unreadable paths replaced; bitmap alone pasted.
- file_drop.rs tests (:1190 on): files beat links; javascript:/ftp: dropped; unterminated or lone-surrogate URL
  buffers rejected; PNG (HGLOBAL, IStream) -> one file; bad image bytes + http link -> link; DIB -> PNG with
  alpha; unreadable HDROP + image -> image named after stem; oversize -> too large.
- input.rs:5348 hitSlop 10 hits 5 pt outside. :5315 box-none passes between children. :5633, :5678, :6772.
- input.rs:5810, :5958, :6209, :6270, :6296, :6381 view removed while pressed, long-pressed, pulled, wheel
  latched, pinched, over-zoomed -> state cleared, zoom clamped, no events to the dead node.

Attacks (add to replay_attack.c / replay_rules.c): 20 contacts, repeated ids, UP without DOWN, coordinates NaN
and 1e30; FINGER for an unknown finger or node; remove a node with fingers, a held key, an open drag offer, a
composing field; TAKE_KEYS count 65535 with truncated bytes; PASS_KEY with nothing waiting; drop of 10,000
files, 1 GiB claimed medium, texts containing \x1e/\x1f and a fake 'f' part behind text; paste of a huge HTML;
INSERT of 10 MB, lone surrogates, into secret/read-only; RTL text in the drawn-editor TextPattern, text_from >
length, lines overlapping or out of range; zoom_min > zoom_max, zoom 0; sticky bigger than its parent.

Harness: `scripts/win32-check/run.sh` (MinGW, -Werror, Wine+Xvfb, `setxkbmap de` :107); helpers in `replay.h`
and `replay_wire.c`; add cases to `page_rules` (replay_rules.c:636) beside `focus_and_keys` :124, `typing` :347,
`pasting` :445, `readers` :539. `hand` page uses real X input (xdotool) for side buttons (X buttons 8/9) and
media keys (XF86AudioPlay) - whether Wine maps them is UNVERIFIED; fall back to SendInput MOUSEEVENTF_XDOWN.

## 5. Order of work (each lands alone)

1. Pointer event completeness: code bits (button, held, kind), pressure/tilt text, WHEEL text, PRESS d, middle
   and X buttons, Ctrl+wheel to PINCH nodes. Small, unblocks core gestures. Check the old mouse tests.
2. Keys: media/browser names and codes, key up with c=2 on focus loss.
3. TYPING: on_return (essential gap), spelling, select_on_focus, hide_caret, secret; then CARET, COMPOSING,
   TYPING events, INSERT, END_COMPOSING, EDIT, MENU.
4. Paste with files/HTML/picture (PASTED, hold).
5. Drops: OFFER, TAKE_DROP, DROP with goods (reuses step 4's builder).
6. TAKE_KEYS, PASS_KEY, TYPE_INTO.
7. Sticky (`can stick`), then `last_input`.
8. Contacts table: several fingers, pen via WM_POINTER, slop/finds/ways/leaves/long_ms, FINGER, 130 ms delay.
9. Rubber band, SCROLLING events, then host zoom (drawing, hit test, fields inside, ZOOM_TO).
10. ShowContextMenu, drawn-editor TextPattern (largest access item).

Hard parts: 8 (contacts interact with mouse capture `held.from`, which is a single holder, win32_input.c:681);
9's zoom through native fields and the damage code; 6's message ordering; 10.

Not verifiable here: real touch, pens, precision touchpads, Narrator/NVDA, IME composition strings,
spell-check underlines (Wine's msftedit has none, UNVERIFIED), WebP drops. Wine's InjectTouchInput /
InjectSyntheticPointerInput are UNVERIFIED (likely stubs): put the decode in a pure function
(`pointer type, flags, change, barrel -> phase/button/held`, as nsh's `pointer_step`) and test that and
`bn_pointer` directly. Explorer/browser drags: test with an own IDataObject that offers each format.

## 6. Questions for the builder

- Snap points are listed in this package, but neither `ScrollAxes` (`native/node.blood`) nor BnScroll has them;
  only the pure rules in `packages/scrolling/behavior.blood:7-160`. Either add fields in core+wire (outside
  `touches`) or declare snapping the package component's business and drop it here. Decide before step 9.
- "Selection and caret colors" are also listed in "windows: looks and own elements" (wave 4), but arrive in
  BnTyping. Suggest: do them in step 3 and tell that package.
- "Sticky headers": core sticky (`can stick`) is enough; the GTK host is the reference.
- MENU, CARRY, EDIT are not named in this package's features and no Windows package names them. MENU and EDIT are
  cheap (step 3); CARRY (drag files out, needs IDropSource) - leave, and say so.
- Ctrl+Enter in a BREAK field: today it goes to the app as a key (win32_field.c:1041); nsh breaks the line.
  Keep ours (apps send with it).
- Shift+Enter in a single-line SEND field: nsh sends; ours passes it to the app (`mods` at :1041). Follow nsh.
- `correct`/`spelling` = 0 ("as the system does"): take as on (nsh default), except `secret`.
- Right button on a WANTS_POINTER node: send POINTER down/up (button 2) as well as BN_EV_CONTEXT; ours returns
  after CONTEXT (win32_input.c:692-706). Order assumed pointer first - UNVERIFIED against the core's tests.
