# Building plan: macos: windows, popups, embedding (`macos-windows-popups-embedding`, wave 6)

Goal: the AppKit host has windows of every kind, popups past the edge, the app's own title bar, and an NSView for other programs.

Paths. `H/` = our `desktop/host/`. `M/` = nsh `crates/nsh-platform-macos/src/`. `T/` = nsh `crates/nsh-platform-macos/tests/native/`.
`CORE-BRIEF` = `briefs/core-windows-popups-embedding.md` (the core package of wave 5: read its section 3, it fixes the names you consume).
"nsv" = not verified. Line numbers ours are of the read copy and will have moved after the wave 5 merge.

## 0. Read this first

- The core package is NOT in the tree yet: no window id in `native/`, no window ops on the wire, no `H/embed.*`, no `examples/embed_*`.
  Steps 1 to 3 below need none of it. Steps 4 to 7 do.
- The host is one window held in globals: `bn_window`, `bn_stage`, `views`, `births`, `shown`, `fonts`, `events` (H/appkit.m:16-22, :61).
  `bn_window` is used about 69 times outside checks (appkit.m 24, _app 20, _input 21, _field 2, _hint 2).
- Nothing here runs on a real Mac. `scripts/check-gnustep.sh` is the check; code under `#ifndef GNUSTEP` is only type-checked (`--types`,
  declarations in `scripts/apple_declarations.h`, which you extend for every new AppKit symbol).
- New `.m` files (say `appkit_window.m`, `appkit_popup.m`, `appkit_embed.m`) go into `desktop/package.blood:76-91` c_sources too.
  check-gnustep picks `appkit*.m` by glob (scripts/check-gnustep.sh:123).

## 1. What exists on our side

| thing | where | state |
|---|---|---|
| one window, fixed style Titled, Closable, Miniaturizable, Resizable; tabbing off; centred | H/appkit.m:344-386 | a second `bn_open` returns 0 (:346) |
| window shows with first content; hidden start honoured | H/appkit.m:612-619 | done |
| title, resize (content size clamped 1..30000) | H/appkit.m:578, :581 | done |
| minimize, maximize, full screen, restore, show/hide, full-screen transition queue | H/appkit_app.m:192, :214, :550; H/appkit_input.m:1147-1157 | done for one window |
| standard menus with a Window menu, `NSApp.windowsMenu` set (AppKit keeps the window list) | H/appkit_app.m:260, :329-331 | done; list is nsv with several windows |
| env facts: size, active, minimized, full screen, maximized | H/appkit.m:301-319 | never `BN_ENV_BARE`, never text (safe area, bar, left, right) |
| move by `WINDOW_DRAG` after 3 pt; double click minimises or zooms per `AppleActionOnDoubleClick` | H/appkit_input.m:734-738, :806 | done |
| close button -> `BN_EV_CLOSE` / `BN_CLOSE_WINDOW`, returns NO | H/appkit_input.m:1126 | done |
| press beside an overlay closes it and is swallowed | H/appkit_input.m:684-699, :1078-1088 | in-window only |
| tooltip of cut text in its own non-activating NSPanel (REST 600, AGAIN 300 ms) | H/appkit_hint.m:15, :40-52 | done; the only child panel; not a child window |
| `base` tooltips, menus, selects | drawn inside the stage | clipped at the window edge |
| context menu | base/context_menu.blood drawn in the window; NSMenu only for selectable text (H/appkit_input.m:710-716) | no app NSMenu |
| `BN_OP_WINDOW`, `BN_OP_FONT` | defined H/bn_wire.h:55-58; GTK H/gtk.c:624-625 | AppKit ignores both (falls to `bn_app_command`) |
| `BN_RESIZE_*` edges | H/bn_wire.h:80-84; GTK H/gtk_window.c:92-98 | AppKit does nothing |
| `can` facts | H/appkit_app.m:151: "hide haptics announce tray" | no "windows"; `CAN_WINDOWS` native/surroundings.blood:117 |
| embed, window/view getters, host channel | none (H/native_host.h) | missing |
| `base.title_bar` keeps clear of `env.frame.bar/left/right`, draws its own buttons only if bare and `bar == 0` | base/title_bar.blood:88-93 | ready for traffic lights |

Audit check: all six features are open. Done are only parts of feature 1 (window list menu, single-window modes), the drag half of
feature 2, and the hint panel of feature 4.

## 2. How nsh behaves

### 2.1 Window kinds and classes
- normal and dialog are an `NSWindow` subclass, panel/popup/overlay an `NSPanel` (M/window.rs:1-31 module doc, make_window :282, is_panel :355).
- canBecomeKey = `focusable`; canBecomeMain = focusable and main (M/window.rs:155-162, panel :256-263).
- `constrainFrameRect:` is skipped when the app asked to keep its size (M/window.rs:165).
- Defaults of a window: close_on_press true, close_on_escape false, close_on_blur false, activate true, level Normal, workspaces current,
  taskbar true, maximizable, resizable, minimizable, closable true (M/window.rs:397-435). Kind overrides: CORE-BRIEF 2.2 (core's job).
- Sizes: default 480x360 (:88), cascade step 24 pt, times (n % 8 + 1), from the parent's or main window's top left (:91, :2005-2050).
- Style mask (M/window.rs:1196-1225): frame none -> Borderless; else Titled + Closable / Miniaturizable as allowed, UtilityWindow for a panel,
  FullSizeContentView for a hidden title bar; Resizable if resizable; NonactivatingPanel if Popup, or a panel with activate false (:1231).
  Changing the mask later keeps the FullScreen bit (apply, :1000).
- Levels (:1257): floating = NSFloatingWindowLevel, aboveDock = NSStatusWindowLevel, desktopIcon = kCGDesktopIconWindowLevel,
  screenSaver = NSScreenSaverWindowLevel, else normal.
- Collection behaviour (:1270-1305): desktopIcon -> Stationary | CanJoinAllSpaces | IgnoresCycle. workspaces all -> CanJoinAllSpaces |
  FullScreenAuxiliary; else level not normal -> MoveToActiveSpace. taskbar false -> IgnoresCycle. If not "all":
  maximizable ? FullScreenPrimary : FullScreenNone. taskbar false also sets `excludedFromWindowsMenu`. maximizable false disables zoom.
- Limits (apply, :1000-1155): min None -> (0,0); max None -> (f64::MAX, f64::MAX); `setContentMinSize:`/`setContentMaxSize:`.
  Ratio finite > 0 -> `setContentAspectRatio:(r,1)`, else `setContentResizeIncrements:(1,1)` clears it (:2971). Ratio binds user resizes only.
  Sizes are at least 1x1.
- Also in apply: movable, `setHasShadow:`, `setSharingType:` (ReadOnly / None, popups follow, :1175), pointer none -> ignoresMouseEvents.

### 2.2 Opening, placing, showing, closing
- open_window (:1815-2000): skip if already open. Panels: hidesOnDeactivate NO, floatingPanel NO, becomesKeyOnlyIfNeeded only for overlay.
  Dialog: accessibility subrole Dialog, and `addChildWindow:ordered:Above` of its parent. modal = asked and has a parent.
  initialFirstResponder = the root, so nothing gets the focus by itself.
- The window shows with its first frame; at the latest after FIRST_FRAME_MS = 250 (:83). A focus asked before that is remembered (:1654).
- place (:2005-2067): screen = asked display, else parent's, else main window's, else mainScreen. Positions are y-down from the primary's top left.
  Opening position: explicit wins; dialog with parent -> centre on parent; popup/overlay -> centre; display given -> centre; else cascade.
- order_front (:1696-1755): a panel shows without the keyboard unless focus was asked; app inactive -> `orderFrontRegardless`.
  A window asked with activate and focus activates the app; a `show` without focus only asks.
- hide (:1584): a full-screen window leaves full screen first, then orders out; show() cancels a pending hide; a mode or placement asked
  during the transition is kept and applied after (M/window_state.rs tests :139-209: failed enter counts as left, failed exit as entered).
- Close press (:2606): blocked by a modal child -> bring it front, nothing else. Else report ClosePress{reason}, and dismiss if close_on_press.
  Reason (:2565): event key -> Shortcut, mouse in this window -> CloseButton, mouse elsewhere -> Menu, other -> System.
- Main window close (:2627-2675): ignored while one is pending; closes after the app had its turn, at most CLOSE_GRACE_MS = 250 (:86).
- dismiss (:2704): orderOut, children dismissed with ParentClose, then Closed{cause}. close_all :2805.
- Modal: parent input is refused; a press on it beeps and brings the modal front (:2856, :2876).
- close_on_blur is checked one main-queue turn later: close only if neither this window nor a child of it is key (:462-480;
  test T/window_blur.rs: resign then regain before the check must not close).
- close_on_escape (T/window_escape.rs): first unused Escape closes; an IME composition takes the first Escape; Cmd+. never closes;
  `false` keeps it; an inner modal or a key binding takes it first.
- Window state reports: own window move/resize reported once still for SETTLE_MS = 150 (M/window_state.rs:63). Minimized is not "hidden";
  visible = not hidden and not minimized; the windowed frame is remembered across maximize and full screen (same file, read_window).
- Sheets: an alert shows on the key titled window of the app, else the main one (M/window.rs:627). Ours has no native alert: not this package.
- Frames: one display link drives all windows and must hang on a VISIBLE one (T/window_frames.rs: 0 frames otherwise; needs >= 10 in 0.5 s).
  Our frame clock `beat` (H/appkit.m) has the same trap once the main window can be hidden.
- Resizes done by the app (set bounds, mode) must have their new layout before AppKit's animation draws (T/window_bounds_animation.rs,
  window_mode_layout.rs). We have `[BNTurn now]` on live resize (H/appkit.m:322-327): use it for these too.
- A window is laid out only at its own size, never once at the main window's (T/window_layout.rs).

### 2.3 Hidden title bar (M/chrome.rs)
- Constants: system bar 28 pt (:100), traffic lights width 78 (:102).
- apply_title_bar (:1381): toggle FullSizeContentView, `titlebarAppearsTransparent`, `titleVisibility` hidden; then place the lights,
  then re-sync the content size one turn later.
- Reported area (title_bar_area :374-440): nothing unless hidden. height = the app's height if it gave one (or draws its own buttons), else the
  natural one (frame height minus contentRect without FullSizeContentView). left = zoom button maxX + 8, else 78; right = 0.
  With `controls: "app"` height = given or 28, left 0, lights hidden (only unhide ones you hid).
- Full screen: AppKit keeps controls only if `screen top - window top >= 1` (:474); then top = height or 28 and left = the lights' width
  while they are revealed, else nothing.
- Lights (struct :540, place :1128): the container is `closeButton.superview.superview`; make it `max(height, system)` tall at the top; each button
  keeps its x, y = round((height - own)/2). Only when a height is given and there is no toolbar, or `controls_offset` is given
  (offset = close button's top left; no centring then; :1508 controls_origin). Re-place on the container's frame change (coalesced, async)
  and on DidResize (sync). AppKit's title bar view must still track hover there (T/title_bar.rs:177-240, clickable and tracked).
- Full-screen reveal (follow_full_screen :744, :1179): shown fraction = 1 - |container.y| / tall; AppKit's bar backdrop hidden, buttons moved,
  stand-ins drawn, alpha follows. This is the most fragile part of the file. Position: offset -> (left + x - close_x, y), else (0, round((h - own)/2)) (:1485).
- Test vectors: offset (16,15), height 48, button 14 -> shift 7, top 15, close = left + 9 at left = -1470 (chrome.rs tests from :2499).
- A press in the top strip of a hidden bar drags the window even without a drag view (M/input.rs window_drag, :4891: full screen never drags;
  a field, hosted view or anything with a press handler nearer than the drag view keeps the press).
- Non-activating panels cannot use `performWindowDragWithEvent:`: they follow the pointer themselves, top kept under the menu bar of the
  pointer's screen (M/chrome.rs:1545-1600).

### 2.4 Resize edges (M/input.rs:2992-3082)
A left press on an edge view runs a loop in NSEventTrackingRunLoopMode on LeftMouseDragged|LeftMouseUp; new frame = start moved by the screen
delta, opposite edges fixed, clamped to contentMin/Max (converted to frame size; max >= f32::MAX means none); y is up, so top adds dy and
bottom subtracts and moves origin. Cursors: left/right EW, top/bottom NS, TL/BR NWSE, TR/BL NESW. Cancel the pressed pointer first.

### 2.5 Transparency, materials, click-through, capture
- window_look (M/window.rs:1347): `opaque = !transparent`; clear background colour only when transparent; a backdrop alone keeps the window
  opaque so a standard title bar stays opaque (T/window_backdrop.rs:1-15).
- set_look (:1370-1445): an `NSVisualEffectView`, blendingMode BehindWindow, below all subviews, autoresizing; material window -> WindowBackground,
  sidebar -> Sidebar, popover -> Popover, hud -> HUDWindow (:1308); state Active for popover and hud, else FollowsWindowActiveState;
  switching material reuses the view; none removes it and restores the background; `invalidateShadow` when opacity changes.
- Embedded views never change the host's window (M/window.rs apply; website/docs/macos.md:285-296).
- box-none clicks through (M/box_none.rs): global + local monitors for mouse moved and ups only while such a window shows; not while a button is
  held; `ignoresMouseEvents = !pointer_over_a_view`, recomputed after each batch and on show. No op of ours asks for it yet.
- capture false -> NSWindowSharingNone from the first frame, popups too; on new macOS a later false after true may be refused
  (T/window_capture.rs:1-22).

### 2.6 Popups past the edge (M/popup.rs)
- Each anchored overlay reaching past the root gets a borderless NonactivatingPanel (make_panel :273ff), added as child window above the owner,
  then orderFront. Not opaque, clear, no shadow, hidesOnDeactivate NO, floating NO, becomesKeyOnlyIfNeeded, accepts mouse moved,
  behaviour Transient | IgnoresCycle | FullScreenAuxiliary. Appearance and sharingType copy the window's.
- Room (overlay_area :246): the screen's visibleFrame; window level above the Dock -> left/bottom/right from the screen frame minus safe insets;
  above the main menu -> top = frame top - safe top. Test: screen 1512x982, visible (0,70,1512,888); levels normal/floating/dock -> visible;
  status/screensaver -> frame; between dock+1 and main menu -> (0,0,1512,958); notch 37, status -> (0,0,1512,945). Tests from :1397.
- Margin for what draws outside the overlay (:571-584): per side, how far outline and shadow (offset + spread + 1.5 blur) reach, plus
  MOTION_ROOM = 12 (:68), ceil. Test: 200x100, drawn [-48,-36,w+48,h+60] -> [60,48,60,72] (left, top, right, bottom).
- The panel overrides `constrainFrameRect:` to return the frame unchanged (:1017), else a shadow margin over the menu bar pushes the menu
  down by 34 pt (T/overlay_menu_bar.rs:1-12).
- Clicks: the panel takes the mouse only over the overlay's own box (monitors, as box-none). A press beyond the root (title bar, other window,
  other app) tells the overlays of that window to close (press_beyond :979-1000, point -1e6,-1e6).
- Keyboard: the panel takes the first responder and becomes key only when the group has the keyboard; `canBecomeKey` YES, main NO; keys go to
  the root view while the panel itself is first responder; `_sharesParentKeyState` returns YES (:1038, a PRIVATE method) so the owner keeps
  its active look (T/popup_key_appearance.rs). initialFirstResponder is set so opening focuses nothing (T/overlay_open_focus.rs).
- The panel's view forwards mouse, scroll, magnify, rotate to the root view, acceptsFirstMouse, mouseDownCanMoveWindow NO.
  A text field moved into the panel must restart editing in the panel's field editor (T/popover_input.rs:1-24).
- Reuse: a closed click-through panel (tooltip) is kept SPARE_MS = 400 (:113) and the next one uses it (T/tooltip_panel_reuse.rs).

### 2.7 NSMenu for context menus (M/chrome.rs)
- popup (:2436): `popUpMenuPositioningItem:nil atLocation:inView:` of the root (flipped); place = given, else last pointer place, else mouse.
- Shown from the main run loop in common modes, never from inside a batch (it returns when the menu closes).
- After it closes: cancel the pressed pointer (the menu ate the release), then report the choice, then "closed". A close asked by the app uses
  `cancelTrackingWithoutAnimation` and reports nothing; a close before it showed prevents it.
- build_menu (:2131): no leading or doubled separators; disabled items; shortcut shown as key equivalent.
- `on_select` runs only after tracking ended, so it can open a panel (T/popup_menu_dispatch.rs).

### 2.8 NSView for other programs (M/app.rs)
- `AppView::new` (:402): container NSView (autoresizing, layer-backed) holding the root; options size is only the first size; it never sets
  the app's delegate or activation policy (those are `run_app`, :1521, :1532, :1541). Several are independent (T/multi_view.rs).
- view() :465, host() :475, load :495, set_appearance :622 (stands in for the system's; the app's own choice wins), set_locale :647,
  set_font_scale :661, set_ui_scale :679 (0.5..3, else 1), set_theme_overrides :694, stop :702. The host's menus, notifications
  and login item stay the host's (website/docs/macos.md:225-350).
- Another app loaded in a view starts without the last one's menu; one view cannot remove another's (T/menu_lifetime.rs).
- Tab past the last stop leaves to the host's views (key view loop walk, M/text_input.rs:1374, tab_walk below it; nothing inside `from` twice).
- Native code (M/presenting.rs): `native_view(node)` gives an element's NSView (root id -> root view; none for unknown node, during a batch,
  or outside a module call); `presenting_view` gives the visible window's content, or the view itself when embedded, else none.
  Modules only anchor to these views, never change them (website/docs/macos.md:350-357, T/presenting.rs).
- For comparison, standalone quit: system logout waits TerminateLater and is cancelled after 110 s (M/app.rs:1324); we have `bn_logout_seconds` = 110.

## 3. Form in our library

No new Blood names on the macOS side: it consumes CORE-BRIEF 3.1 (window ops), 3.3 (popups), 3.5 (embed.h). What must change:

### 3.1 Per-window struct (host only)
    @interface BNSurface : NSObject  // window (nil when embedded), stage, views, births, shown, fonts, events, last env, popups, parent id, uint32 wid
    BNSurface *bn_surface_of(NSView *v);   // walk up to the BNStage, which holds it
    BNSurface *bn_at(uint32_t wid);        // for the op stream after BN_OP_TARGET
- Replace `bn_window`/`bn_stage` by these step by step; `#define` shims keep the old checks building.
- Node ids can repeat between windows (hashes of paths, CORE-BRIEF 3.1): `bn_find` looks in the current target's table only.
- One app-wide thing each: menu bar, BNApp delegate, facts, post queue, fonts.
- Neighbour to copy for the look of the port: H/gtk_window.c:160-187 (BN_OP_WINDOW handling), H/gtk.c:624.

### 3.2 BN_OP_WINDOW now (no core needed)
    case BN_OP_WINDOW: u8 flags, f32 min w, f32 min h   (read it in appkit.m beside BN_OP_TITLE)
- TRANSPARENT -> opaque NO, backgroundColor clear, layer of the stage without background, invalidateShadow.
- RESIZABLE off -> remove that mask bit (keep the FullScreen bit). min -> `contentMinSize`.
- FRAMED off -> the hidden title bar of 2.3 (Titled + FullSizeContentView + transparent + title hidden, lights kept), NOT Borderless.
  Set `BN_ENV_BARE` and send `text` = "0 0 0 0 0, bar, left, right" joined by `\x1f` (format H/bn_wire.h:898-906): bar = 28 (or natural
  height), left = zoom maxX + 8, right = 0, mirrored if AppKit puts the buttons at the right (RTL: measure, do not assume). In full
  screen send bar 0 unless 2.3 applies. `base.title_bar` then needs nothing (base/title_bar.blood:81-93).
  Extend the `last` comparison in bn_push_env so a change of bar/left pushes (H/appkit.m:315).
- The lights can be centred in the app's bar only if the core tells its height. Ask the core for `WindowOptions.bar: f64 = 0.0` appended on the
  wire (op length lets old hosts skip it). Until then centre in 28.
- Borderless stays for popup and overlay kinds.

### 3.3 Edges
In the press walk of H/appkit_input.m:760-775: the nearest node with `wants & BN_RESIZE_ANY` (and no nearer field or pressable) starts the
loop of 2.4; `resetCursorRects`/cursor follows gtk_input.c:640-660. Note `BN_RESIZE_*` use all four top bits of `wants`.

### 3.4 Windows (after the core)
Ops as CORE-BRIEF 3.1: BN_OP_TARGET, BN_OP_OPEN, BN_OP_CLOSE, BN_OP_ATTRS; events BN_EV_WINDOW, BN_EV_WINDOW_STATE,
BN_EV_WINDOW_CLOSE_PRESS(reason). The core decides ids, one per id, parent closes children, quit mode, content size. The host does: classes,
masks, levels, behaviour, placing on screens (2.2), modal blocking, settle timer, reason from the current NSEvent, deferred blur check.
Add "windows" to the `can` fact (H/appkit_app.m:151) only when all of it works.

### 3.5 Popups (after the core)
CORE-BRIEF 3.3: room fact per overlay (from overlay_area), BN_OP_POPUP(node, rect, margin), BN_EV_PLACED(node, x y w h, side), a new CAN bit.
Host: reparent the overlay's BNView into a panel's content view and keep `up`/`nid` intact. Trap: press_outside, the tooltip check
`app_has_one` (H/appkit_hint.m:35) and `bn_hit` walk `bn_children(bn_stage)`; a moved view disappears from them. Keep a logical child
list apart from subviews, or iterate the surface's overlay list. Coordinates: every `bn_on_stage`/`bn_local` must go through screen space.

### 3.6 System context menu
Needs an op from the core ("popup menu": items, point; answer: chosen id or closed). The core brief lists it in its step 8; check the name
before writing. Host: 2.7; show with `performSelector` in common modes after the batch (`after` blocks, H/appkit.m:622-625).

### 3.7 Embedding (after the core's embed.h)
- `H/appkit_embed.m`: `@interface BNAppView : NSView` owning a BNSurface without window and implementing the `BnEmbedHost` callbacks of
  embed.h. Public C for the program:
      void *bn_appkit_view(BnApp *app);                 // the NSView* (bridged, owned by the app handle)
      void *bn_window_of(uint32_t wid); void *bn_view_of(uint32_t wid, uint64_t node);   // NULL if unknown; also for standalone apps (native_host.h)
- It must not call `bn_app_begin` (sets `NSApp.delegate`, activation policy, SIGTERM, finishLaunching: H/appkit_app.m:466-496), must not set
  the menu bar, and must not let BN_OP_APPEARANCE set `NSApp.appearance` (H/appkit_app.m:553): set the view's `appearance`.
  Split bn_app_begin into "observers" (safe) and "own the application".
- `bn_app_command` ops for window modes, title and quit: ignore or report to the host callback when embedded.
- Env ACTIVE = its window is key; observe the host window's notifications, not its delegate. Size from `setFrameSize:`
  (BNStage already pushes env there, H/appkit_input.m:1026-1060). `viewDidMoveToWindow` nil: stop the frame clock.
- Stepping: an NSTimer on common modes with the wait `bn_embed_step` returns; never a loop of its own.
- Sample `examples/embed_mac/`: a host `.m` with two views in one window, a button beside them, settings toggles, and a C callback log.
  Build it like `scripts/check-gnustep.sh --app` does so it runs on Linux.

## 4. Tests

nsh tests that pin behaviour (dir T/ unless said):
- window_dialog.rs:38-42 dialog declared in a window's first render, or mounted later, shows over that window and covers it, none left on main.
- window_frames.rs: window of its own gets >= 10 frames in 0.5 s with main hidden, and after it hides the clock moves back.
- window_layout.rs:140 two windows of different sizes are laid out only at their own size.
- window_blur.rs:228-274 key regained before the check: stays; real loss: closes with Blur once.
- window_escape.rs:25-60, :236-290 the seven Escape cases of 2.2.
- window_backdrop.rs:289-379 opaque/clear/effect-view matrix of 2.5.
- window_capture.rs:218-274 capture false from first frame, popup follows, back and forth.
- title_bar.rs:318-390 lights centred at 28/36/46/60 after resize and setTitle, x unchanged, clickable; system bar gets them back.
- title_bar.rs:491-508 app-drawn buttons: lights hidden, left 0, stays so after resize.
- M/window.rs:3210-3746 unit tables: opening position, style masks, levels, behaviours, activation, close reasons.
- M/window_state.rs:139-209 hide during full-screen transitions.
- M/popup.rs:1397-1502 margins and overlay_area numbers of 2.6.
- multi_view.rs:174-207 two views draw inside their own frames; second resized by the host.
- menu_lifetime.rs:126-152; popup_menu_dispatch.rs:267-298 item action after tracking ends.
- tooltip_panel_reuse.rs:221, :268 panel size follows the new tooltip; a gap keeps it for a while.

Attacks for `appkit_window_checks.m` (style of H/appkit_input_checks.m): open the same id twice; close a window from its own press while the
button is down; close a parent with a modal child and grandchild; close while full screen is animating; ops for an unknown or closed window
id; NaN, 0, negative, 1e9 sizes, min > max, ratio 0 or inf; 200 windows; title of 1 MB and RTL; an overlay removed while its panel is up, while
a field inside is being typed in, and while its NSMenu is open; popup wider than the screen; anchor at both screen edges in RTL; `bn_close`
with popups open; two embedded views, one removed during an event of the other; a view moved to another window; a view never put in a window;
embedded op BN_OP_APPEARANCE / quit / full screen must leave the host's app untouched (check `NSApp.delegate` unchanged).

## 5. Order of work (each lands alone)

1. BN_OP_WINDOW (transparent, resizable, min, hidden title bar with BARE and bar numbers) and BN_OP_FONT if the looks package has not. No core.
2. Resize edges. No core. (With step 1 this closes the window half of `title_bar` on macOS.)
3. Lights placement (2.3), full-screen part last and behind `#ifndef GNUSTEP`. No core; better with the bar height field.
4. BNSurface refactor with one window: pure restructure, all GNUstep checks unchanged.
5. Several windows, kinds, placing, modal, attributes, blur/Escape, state reports; then "windows" fact. Needs core windows.
6. Popups in panels, then NSMenu context menus. Needs core popups.
7. `appkit_embed.m`, window/view getters, `examples/embed_mac/`. Needs core embed.h; can precede 5 and 6 once 4 is in.

Not verifiable on Linux: traffic lights and full-screen reveal, levels over Dock/menu bar, spaces, materials and blur, sharingType,
non-activating panel behaviour, `_sharesParentKeyState`, VoiceOver, aspect ratio and child-window movement (GNUstep support for
`addChildWindow:`, `setContentAspectRatio:`, `standardWindowButton:` is nsv; `NSVisualEffectView` is not named in appkit_gnustep.h).
GNUstep runs under xvfb without a real window manager: modes and positions there prove little. Say "not run on a Mac" in the commits.

## 6. Open points

1. `framed: false` on macOS = hidden title bar keeping the lights (proposed), while GTK removes frame and buttons. Both fit `Env.frame`, but
   the docs of `WindowOptions.framed` (native/event.blood:337-339, "no title bar and no edge") must say so. Borderless otherwise needs its own field.
2. Bar height for centring the lights: add `WindowOptions.bar`, or keep 28.
3. `_sharesParentKeyState` is private API (App Store risk). Proposed: keep it behind `respondsToSelector`, or omit and accept the grey title bar.
4. nsh's app can hide the lights (`controls: "app"`): no option of ours. Skip unless the core adds it.
5. box-none pointer mode, progress on the Dock icon, desktopIcon level: in nsh, not in the core brief's op list except click-through. Ask.
6. Cut-text hint panel versus popup panels: keep the hint as is; do not merge in this package.
7. The `briefs/macos-input-and-fields.md` and `-looks-and-own-views.md` packages edit the same files (appkit_input.m, appkit_view.m); do
   step 4 after they have landed, or agree on the order, else the refactor conflicts everywhere.
