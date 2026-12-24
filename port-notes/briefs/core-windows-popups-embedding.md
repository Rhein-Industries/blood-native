# Building plan: core: windows, popups, embedding (`core-windows-popups-embedding`, wave 5)

Deps of the package: "core: motion", "background work". Here: headless, plus a small C program that steps an app; real windows are wave 6.
Paths: ours are relative to the tree, nsh's are prefixed `nsh:`. Short names: `window.rs` = nsh:crates/nsh-core/src/desktop/window.rs,
`desktop.rs` = nsh:crates/nsh-core/src/element/desktop.rs, `windows.rs` = nsh:crates/nsh-core/src/core/windows.rs, `ehost.rs` =
nsh:crates/nsh-core/src/element/host.rs, `overlay.rs` = nsh:crates/nsh-core/src/core/overlay.rs, `hc.rs` = nsh:crates/nsh-engine/src/host_channel.rs,
`WD` = nsh:website/modules/nsh-desktop.md, `DEV` = nsh:docs/dev/embedding.md. "Unverified" marks what was not opened or checked.

## 1. What exists on our side

- One app = one window. `Session<S,Msg>{state, scene, later, ready, framed, end, heard, failures}` native/app.blood:6-20; `handle` :30
  (signals in native/signal.blood:5-28: Idle Input Env Locale Frame Close Quit Reopen Back Told Post), `catch_up` :157, `patience` :187,
  `needs_frame` :200. No window id in Session, Signal, Command, the wire or desktop/host/native_host.h:15-75.
- `Scene{nodes, mem, ...}` native/scene.blood:176-207; `Update{ops, commands, quit, code, restart, zoom, used}` :212-226.
- Overlays: `Anchor{to, side(Top Right Bottom Left Center), align, gap, along, margin=8, flip, fit, match_width, point, at_point}` native/node.blood:470-491,
  `Spot{placed, anchor}` :497. `View.open_overlay/close_overlay/overlay` native/view.blood:888-920. Placing: scene.blood `Tie` :437, `tie` :440, `Tie.place` :473
  (area = window minus safe area and keyboard minus margin, :442-447). Press outside: `follow_press` :769 (PASSIVE|PRESS_THROUGH do not hold);
  a `.Dismiss{outside:false}` passes Escape on first :1078. Flags MODAL, TAKES_FOCUS, PASSIVE, PRESS_THROUGH, NO_POINTER node.blood:374-382, WANTS_ESCAPE :347.
  `.Dismiss{outside, on}` has no button: native/event.blood:189-191.
- Two layer registries with window ids that the core does not use (seen only used by their tests; grep before adding a third):
  `placement.Stack` (OnPress Ignore/Tell/Close, OnEscape Ignore/EscapeOnly/Close, press/press_beyond/escape/back) packages/placement/stack.blood:9-57, :227, :265, :284;
  `surfaces.Layers` (escape_only, passes_secondary, secondary_click) packages/surfaces/layers.blood:8-31, :135, :159-176.
- `placement.cover(anchor,size,row,area,side)` packages/placement/place.blood:141-145; `anchor.at_point`, `anchor.beside` packages/placement/anchor.blood:6, :11.
- Window settings for the one window: `WindowOptions{framed, transparent, resizable, min}` native/event.blood:337-346, `Cx.window` :442, op BN_OP_WINDOW bn_wire.h:55.
  Commands Title, Resize, Minimize, Maximize, Fullscreen, Restore, Show, Appearance, Quit, CloseWindow, Stay, Linger event.blood:236-332. `Env.frame` surroundings.blood:149.
- `CAN_WINDOWS = 32` and `CAN_TRAY` exist (native/surroundings.blood:118-119, parsed :550 from facts "windows"); nothing outside surroundings.blood uses them.
- Wire: desktop/host/bn_wire.h version 4 :13, ops :22-56 (`BN_OP_FONT` last), unknown ops skipped with `bn_next_op` :171, events :813-838, facts :863-.
- Posts: `Post{of, bytes}`, service `native.Outside{opened, send, next, settled, shown, patience}` native/post.blood:10-31; `LETTER` :34; `letter` :42 (any thread).
  desktop/host/post.c: `bn_post` :17 (any thread), process-global queue :14-15, turn globals :58-60.
- Desktop loop: desktop/run.blood `run` :13, `run_in` :81, `open` :95, `go_on` :107, `round` :156, `carry_out` :195. desktop/host.blood: service `Host` :4, `Bell` :23, `next_signal` :59.
- The step-from-outside pattern to copy: mobile/android/run.blood `start` :56, `step` :92 (returns ms to wait, FOREVER -1, OVER -2), traps undone
  with `Session.backup` / `come_back` :105-127 (at most 3 in a row), `stop` :183; the app's `@export` file mobile/android/example/main.blood:104-133.
- Web: Tab leaves the app `Page.leave(back)` web/host.blood:184, web/page.blood:31; `onQuit` web/js/native.js:225, `onError` :255, `setTheme` :318, `send(name,data)` :351, `setAppearance` :422.
- App end: `Leave` native/life.blood:23, `Moment` :36, `Answer` :49, `QuitMode{Platform,Closed,Asked}` :58, `LONGEST_LINGER` 10000 :140.

Feature status (audit re-checked):
| # | feature | state |
|---|---|---|
| 1 | several windows, ids, focused | missing (only `CAN_WINDOWS`) |
| 2 | kinds, parent, modal, controlled open, placement, limits, content size | missing; one window has `min` |
| 3 | window attributes | framed/transparent/resizable only; hidden title bar drawn by app (`framed:false`); rest missing |
| 4 | rectangle anchor / cover / side+room / escape-only / by button | point only; cover as function only; side+room done by `View.spot_of` view.blood:313 (read in draw); escape-only and by-button in registries only |
| 5 | popups as surfaces, context menus | missing (system context menus: not verified in the hosts) |
| 6 | C interface, several apps | missing; Android shows the shape |
| 7 | host channel | one-way `Post` bytes; no params, no calls, no timeout |
| 8 | host settings and reports | text_scale fact, safe area in `Env.insets`, URL filter `may_open` scene.blood:945; zoom/appearance are app-set only (native/zoom.blood:22-29); no theme, data folder, height, title, failure report |
| 9 | Tab in/out, keys with focus, outside press | web only for leaving; `Env.core_keys` surroundings.blood:150-153 |

## 2. How nsh behaves

### 2.1 Windows (features 1, 2)
- Model: invisible app host plus equal window roots; `"main"` is only a usual id (nsh:docs/dev/window-model.md:49-71, WD:49-59). All share state (WD:51).
- One window per id: opening an open (or still pending) id focuses it and returns it (desktop.rs:1007-1018). Empty id becomes `window-N`, counting up (desktop.rs:997-1006).
  `open_window` ignores `.open` (desktop.rs:993-995); returns None off desktops/terminal (:989-991) or when not granted.
- `<Window>` is controlled: open while `open` is not false (default true). Closed by anything but the prop, it reports `onOpenChange{open:false, reason}`
  (WD:82). Causes: ClosePress (default), Escape, Blur, ParentClose, Close (window.rs:87-101). Close reasons: CloseButton (default), Shortcut, Menu, Taskbar, System (window.rs:69-82).
- A window the user closed stays closed while `open` stays true; it opens anew only after open went false then true
  (nsh:crates/nsh-testing/tests/testing/windows/App.test.tsx:125-143). Content is built each time it opens; while open, re-running `open` keeps it (:116-123).
- `close_on_press=false`: the window stays, app hears `closePress` and calls close (WD "Closing"; `close()` ignores closeOnPress). Order on allowed close: closePress, then close.
  The platform answers from the attribute without asking the app. Quit does not close windows one by one (no onOpenChange).
- Parent: resolved by id among open windows (windows.rs:149-154). Dialogs and panels default to the window that opened them; dialogs centre on it (WD kinds table).
  Modal: parent takes no input. Children close with the parent, cause ParentClose.
- State per window: mode Normal/Maximized/FullScreen, minimized apart so a maximized window comes back maximized (window.rs:51-65), visible, focused, bounds,
  contentBounds; `null` before shown and after close. Events closePress, close, focusChange, modeChange{mode,minimized}, boundsChange (settled), displayChange (WD "Events").
- `windows()` in opening order, `focusedWindow()` null while another app has focus (WD "currentWindow"). `currentWindow()` is the nearest around the caller, never the focused one.
- Requests return nothing; the platform may adjust or ignore. Commands to a closed window do nothing; before it shows they are kept and follow the opening in order
  (windows.rs tests: nsh:crates/nsh-core/src/core/tests/rust_windows.rs:324). setBounds: non-finite or <=0 width/height keeps the field (WD table).
  setPlacement: kept if the title bar can still be grabbed on a display, else centred on primary, no larger than it (WD table). "Grabbable" = at least 100x20 of the window's top strip of 40
  points on a display's visible area (nsh:crates/nsh-core/src/desktop/window_state.rs:159-168, :190-232). Placement key `nsh.window:<id>` (window.rs:1202-1204), used with `restoreBounds` (windows.rs:155-160).
- First window inherits launch defaults from config (windows.rs:90-124); a refused first window does not use them up (:143-145). Without default size/position
  a later first window takes the host window's (windows.rs:115-123).
- Root size before the platform reports it: the fitted or placement/default size, else the parent window's, else the viewport (windows.rs:347-365; bug #5124 noted there).
- Quit modes (WD Application table; nsh:docs/dev/window-model.md:272): platform (macOS stays; Windows/Linux quit on last close), lastWindowClosed, explicit. Listeners of lastWindowClosed run
  first; a Rust one may switch to explicit (windows.rs:242-269). Implicit single window defaults to quit-on-close everywhere (windows.rs:252-262).
- Shortcuts bound inside a window fire only there; app scope fires in every window (windows/App.test.tsx:51-66).
- Capabilities: per kind, max count, attributes and levels (nsh:crates/nsh-core/src/access.rs:2868-2920). Ours: skip unless the security package asks; note it.

### 2.2 Attributes (features 2, 3)
Defaults for `normal` (window.rs:542-570): title "", default title bar and frame, no min/max/ratio, sizeToContent off, resizable movable minimizable maximizable
closable focusable activate true, closeOnPress true, closeOnEscape false, closeOnBlur false, level Normal, taskbar true, workspaces Current, pointer Auto,
transparent false, backdrop None, shadow true, capture true, progress none. Overrides (window.rs:571-617):
- Dialog: not minimizable/maximizable, closeOnEscape, no taskbar.
- Panel: not min/max, level Floating, no taskbar, activate false.
- Popup: frame None, not resizable/min/max, closeOnEscape, closeOnBlur, Floating, no taskbar, all workspaces.
- Overlay: frame None, not resizable/movable/min/max/closable/focusable/activate, level AboveDock, no taskbar, all workspaces, pointer None, transparent, no shadow.
Kind is only defaults: any attribute the app sets wins (`resolve` :622-626).
Values: levels normal, floating, aboveDock, desktopIcon, screenSaver (WD attributes table). Backdrops None Window Sidebar Popover Hud (window.rs:141-153).
Workspaces Current/All (:105-111). Pointer Auto/None/box-none (:116-135). Progress value 0..1, state Normal Indeterminate Paused Error (:157-178).
TitleBarOptions {style default|hidden, height, controls_offset, controls system|app} (window.rs:182-207); height must be finite >0, capped at 200
(nsh:crates/nsh-core/src/desktop.rs:1509-1513). sizeToContent: false/true/"width"/"height" (window.rs:210-251). defaultPosition: point, center, parentCenter (:256-263).
`sanitize` (window.rs:641-): size or ratio not finite and positive is dropped; non-finite progress dropped.
Changes: one diff per window per commit, placed before the first request of that commit so `activate:false` holds for a show in the same commit (windows.rs:270-296).
sizeToContent: root laid out at content size on those sides, width/height `ceil`ed, sent only when changed (windows.rs:303-341).
Platform differences (WD): aspectRatio macOS and Windows only, not Linux; controlsOffset not on Linux; taskbar Windows; capture macOS and Windows 10 2004+;
backdrop macOS and Windows 11 22H2; positions, levels, taskbar are the window manager's on Linux; box-none on Linux takes input only in view boxes.

### 2.3 Anchors, overlays, outside presses (feature 4)
- Anchor kinds: none, node, point, bounds (a rectangle, `anchor_bounds` ehost.rs:1451, for a caret or word), content, beside{node,edges}
  (nsh:crates/nsh-core/src/overlay.rs:34). Placement default Bottom, align default Center (ours default Start); window margin 8 (overlay.rs:142); hint delay 500 ms,
  grace 300 ms (overlay.rs:181-186). Tests of placing: overlay.rs:354-500.
- Cover: list opens over its anchor with the chosen row on it (`cover` ehost.rs:1401; ours `placement.cover` already does the maths).
- `on_position` gives side, frame, room (ehost.rs:1602). Ours: `spot_of`.
- `escape_only` (ehost.rs:1544-1546): hears Escape but not back button or screen-reader escape; those go to what is under it (overlay.rs:1445, :2539). Used by toast stacks.
- `pass_secondary_press` (ehost.rs:1527-1529): for popover/menu with closeOnPressOutside=false: it is told of the press, and a secondary click outside still reaches the view
  under it. Otherwise a secondary click outside only closes (overlay.rs:1454, :2638-2646).
- Context-menu press outside counts for mouse only, not keyboard or long press (overlay.rs:2623-2632).
- `closing` overlay (exit animation) hears nothing; input goes under it.
- Cancel is per window: top listening overlay in the window where Escape was pressed; nothing under a dialog (overlay.rs:2525-2545).
- A press beyond the root view (frame, other app) tells only that window's overlays (nsh:crates/nsh-engine/src/lib.rs:2702-2710).

### 2.4 Popups as system surfaces (feature 5; nsh:crates/nsh-platform-linux/src/popup.rs, read to about :700)
- Every overlay that reaches past the root may become a popup surface (non-autohide GtkPopover :231), only on a composited display (:99), else stays inside the window.
- The core lays out in the room of the whole monitor (platform calls `set_root_overlay_room`, :211), compositor may flip or slide; the place actually used is told back
  `set_overlay_placed(id, origin, side, shown size)` (:633), which moves the overlay frame.
- Margin for shadow: reach = |offset| + spread + 1.5*blur (or outline offset+width), max of both axes + MOTION_ROOM 12, ceil (:489-506). Input region = overlay frame only;
  popup takes no keyboard; size at least 1x1 point (:323-324). macOS and Windows popups: unverified (not read).
- System context menus: desktop.rs:~1796 (audit; unverified). Ours has no menu op apart from BN_OP_MENU (items in the text menu), so a system menu needs one.

### 2.5 Embedding (features 6 to 9)
C interface (nsh:crates/nsh-platform-ios/include/nsh.h; C ABI is iOS only, desktop hosts are Rust): create(frame), view, destroy (NULL ok), load, set_locale :117,
set_appearance :123 (1 light 2 dark else system), set_font_scale :127 (0 = system), set_ui_scale :134 (0.5..3), set_theme_overrides :149, set_error_handler :159
(context + release), set_host_params :329, send_host_event :334, open_url :339, set_host_handler :350 (NULL removes), host_call_resolve/reject/free :357-363,
set_open_url_handler :371. Errors come back as strings freed by the caller. Main thread only. Several views = independent engines (DEV:273-281 "no globals").
Symbols: only `_nsh_*` exported, runtime made local (DEV:435-459).

Host channel (nsh:crates/nsh-core/src/host_channel.rs, nsh-engine host_channel.rs):
- Names non-empty, <=256 bytes (core :28, check :32-44). Data is JSON across the ABI (DEV "Threads").
- Start values: `set_params` (hc.rs:188), read once when the app starts, `{}` if none, fixed for life; later requests are events. Params alone do not "configure" the channel (DEV "Launch parameters").
- Host->app events: `send` any thread, never waits (hc.rs:205). With no app running, kept for the next: queue 256, oldest dropped and logged (core :21).
  In the app an event with no listener of that name is kept until the first is added, then delivered in order at end of that turn, after all listeners added together
  (nsh:crates/nsh-core/src/element/host_events.rs, DEV "Events"). If the last listener stops during delivery the rest stay queued in order.
- App->host: `post` (no answer; dropped without handler) and `call` (one answer: value or error message). Max 1024 waiting (core :25), default 30 s (core :104),
  timeout 0 = none. No handler fails at once; a handler that drops the call unanswered fails it ("did not answer"); a late answer is dropped.
- Errors (core :47-103): host error (handler's message; `host.call("x"): the embedding app handles no "x"`), timed out `nsh/host: {name} timed out after {ms} ms`,
  quota, unavailable, access denied, TypeError for a bad name. A call never throws; it fails.
- Caller-scoped events (`HostSender`, hc.rs:772-821): reach only the app that called; closed after it stops or reloads; never kept for the next app.
- Links: host is asked first (hc.rs:445) with only URLs that passed the URL check and grant; `handled` -> app sees opened:true, `decline` or drop -> platform opens.
- Test stand-ins do not make the app think it has a host; calls reach the real host first (nsh:crates/nsh-testing/tests/testing/host/*.tsx, hc.rs tests).
Host settings (DEV): locale and text size override system, app's own setting wins over host's; layout direction stays the system's. Appearance stands in for system;
app's own still wins. UI scale 0.5..3, non-finite or <=0 means 1, what the system draws keeps its size. Theme overrides: a theme file (shadcn cssVars with theme/light/dark);
host tokens win over the app's of the same name, derived ones follow; unreadable file = error and no change; None restores; in first frame of later apps.
Data dir: host gives a support dir, app gets `<support>/<app id>` or an explicit dir; cache likewise. Safe area: host's floating UI is added to the insets.
Reports: errors {kind Load, Uncaught (app goes on), Stopped (reported once), HotUpdate, Asset; message; stack; package} with fatal = Load|Stopped
(nsh:crates/nsh-engine/src/error.rs:9-25, :95-97; stack split at first line starting "at " :155-165).
Content height = largest bottom edge of the root's in-flow children; overlays, modals, absolute, fixed and hidden ones do not count; None without any (windows.rs:439-464).
No layout pass of its own (flex growth still follows the given viewport). Title and quit: an embedded view leaves lifecycle to the host; `quit` ends the app, not the host (WD "Application").
nsh has no host title callback in the AppViews read (our feature asks for one: simple).
Focus: Tab past the last field (Shift+Tab before the first) moves on to the host's widgets; Tab onto the view enters at first (last) stop; with no other stop the
fields wrap. Keys reach the app only while it has focus; a press outside a host surface closes its menus; overlays drawn only inside its bounds (DEV GPUI section).

## 3. Form in our library

### 3.1 Windows (native/window.blood, new)
Extend, do not replace: `WindowOptions` is a public `Copy` struct with defaults, so add fields behind the four (kind, max, ratio, size_to_content, movable, closable,
minimizable, maximizable, focusable, activate, level, taskbar, all_workspaces, click_through, backdrop, shadow, capture, title_bar, close_on_press/escape/blur).
Suggested:
    pub enum WindowKind { Normal, Dialog, Panel, Popup, Overlay }
    pub fn WindowOptions.of(kind: WindowKind) -> WindowOptions        // the table of 2.2; record which fields the app set only if `of` + struct update is not enough
    pub struct WindowSpec { kind, parent: str = "", modal, size: layout.Size, at: Option<Placement>, display: u32, mode, restore: bool, title: str, options: WindowOptions }
    pub fn View.scene_window<Msg>(mut v, id: str, spec: WindowSpec, move closed: fn-less Msg)   // controlled: open while declared; .Some(msg) on user close
    pub fn View.window(v) -> str            // "" or "main" for the first; `draw` branches on it (closures cannot be stored)
    pub fn Cx.open_window(cx, id: str, spec: WindowSpec), Cx.close_window_of(id), Cx.focus_window(id), Cx.window_set(id, options)
    pub fn View.windows(v) -> Vec<str>, View.focused_window(v) -> Option<str>, View.window_state(v, id) -> Option<WindowState>
The close cause goes with the message (enum CloseCause {ClosePress, Escape, Blur, ParentClose, Close}); `Cx.close_window` and `Moment.Closed` already exist
(life.blood:36, event.blood:322), so check names against them. Neighbour for "declared in draw, told by message": `View.overlay` view.blood:912.
Session: keep `scene` for the main window and add `others: Vec<(u32, str, Scene)>` (public names stay). One `state`, one `later`; after each signal, draw each scene.
`Signal`: add `.In(u32, Signal)`-like wrapper at the end (or a `window: u32` on Signal.Input via a new variant; do not change `.Input(Event)`). Node ids are hashes of
paths (packages/rig uses `native.id(path)`): the same path in two windows collides unless the scene keeps them apart, so every host table is per window.
A user-closed id must be remembered until `draw` stops declaring it (test 2.1). Per-window memory (focus, hover, scroll, modal) is per Scene already.
Messages/`Update`: `Session.handle` returns one `Update` today. Keep it, and add `Session.other_updates() -> Vec<(u32, Update)>` or a `windows` list appended at the end of Update.
Wire (only for hosts that said `can windows`, so old hosts never see it): ops BN_OP_TARGET(u32 window: what follows is for it), BN_OP_OPEN(u32, u32 parent, u8 kind,
u8 modal, f32 w h x y, u8 has_pos, u32 display, u8 mode, title), BN_OP_CLOSE(u32), BN_OP_ATTRS(u32 flags..., f32 min max ratio); events BN_EV_WINDOW(u32 window: events that
follow come from it), BN_EV_WINDOW_STATE, BN_EV_WINDOW_CLOSE_PRESS(reason). All at the end of their enums; version stays 4. Without `can windows`: show window content inside
the one window as nsh does off desktops (or ignore and log; decide, question 1).
The core, not the host, decides: ids, one-per-id, parents closing children, quit mode on last window, sizeToContent size, launch defaults, placement clamp.
Placement is state the app keeps (`kept` package, key `window:<id>`) rather than the core doing I/O.

### 3.2 Anchor and overlay
- `Anchor` add `rect: layout.Size` (with `at_point`, point+rect form the rectangle) and `cover: Option<layout.Rect>` (the row, in the popup) and use `placement.cover`
  in `Tie.place` (scene.blood:473). Also fix the RTL trap noted by sheets (for-others.md:97: at_point with Start goes left of the point in RTL): for rect anchors
  keep nsh's rule of the placement package, not the point rule. `wants` bits run to 0x80000000 (RESIZE_LEFT, node.blood:370); only 0x8000000 looked unused,
  so put escape-only and passes-secondary on `Anchor` or a new node field, not in `wants`.
- `.Dismiss` gets no new field in the variant if that breaks matches; add `secondary: bool = false` at the end of `Dismiss{...}` (a struct variant with defaults) and set it
  from hosts via a new BN_EV_DISMISS `b` value (b unused today: confirm in bn_wire.h). Then `follow_press` (scene.blood:769) holds/passes by button.
- escape-only: scene.blood:1078 area and `Scene.back` must skip it for `.Back` but not for `.Key Escape`.
- `spot_of` already covers side and room; add only a test with a flipped rect anchor.

### 3.3 Popups as surfaces
Core needs: a room per overlay bigger than the window (`Fact.OverlayRoom(rect)` or per-window reserved room), an op marking an overlay node as a popup surface
(BN_OP_POPUP u64 node, f32 rect, f32 margin), and an event giving the place used (BN_EV_PLACED node, x y w h, code side), fed into `spot_of`. Gate on a new CAN_POPUPS bit
(next free: 512) so headless behaviour is unchanged. Host code (GtkPopover) is wave 6; in wave 5 deliver the core side plus a rig test that feeds BN_EV_PLACED.

### 3.4 Host channel (native/host.blood, new; neighbour native/post.blood)
    pub struct HostError { kind: HostErrorKind, message: str }   // Host, TimedOut, Quota, Unavailable, BadName
    pub fn Cx.host_call<Msg>(cx, name: str, data: str, timeout_ms: f64 = 30000.0, then: (Result<str, HostError>) -> Msg)  // closures cannot be stored: use a tag instead
    pub fn Cx.host_post<Msg>(cx, name: str, data: str)
    pub fn View.host_event(v, name: str) -> Option<str>          // heard in draw, kept until some View asks
    pub fn View.host_params(v) -> str
Answers: Msg cannot be built by a stored closure, so take `key: str` and deliver `Input.Answer{key, result}` through `draw` (same way as `.Post`, native/post.blood:69).
Data as str (JSON text), no parsing in the core. The core owns: call ids, 1024 limit, deadline (a `later` timer, so `patience` covers it), 256-event queue per name order,
late-answer drop, name check. Reserve `of` = "host" in `Post`; `LETTER` stays. Events from any thread reuse `bn_post`. Caller-scoped sender: the call id is the address;
an answer or event for an unknown id returns false.
Wire: none beyond posts if the host side is a `native.Outside` layer; for C hosts, the embed interface below.

### 3.5 C interface (desktop/host/embed.h, embed.c; desktop/embed.blood new)
Generic functions cannot be exported (blood-src/docs/guide/ffi.md:21, :46-50), so the library gives `embed.start/step/stop/...` like mobile/android/run.blood and each app
has a short exports file like mobile/android/example/main.blood:104-133. Suggested C:
    BnApp *bn_embed_create(const BnEmbedHost *h /* apply, measure, post, call, log, wake, context */, const char *params, size_t n);
    int bn_embed_size(BnApp *, double w, double h, double scale); double bn_embed_step(BnApp *, const uint8_t *event, size_t len, double now);
    void bn_embed_send(BnApp *, name, len, data, len); int bn_embed_answer(BnApp *, uint64_t call, int ok, data, len);
    void bn_embed_set(BnApp *, const char *name, const char *value);   // the facts below
    void bn_embed_close(BnApp *);
"view" in wave 5 = the op stream handed to `apply`. Function pointers live in C; Blood calls plain extern functions that take the app handle first (an `@export` may need only
non-`@indirect` externs, ffi.md:21). No global in embed.c: everything hangs on BnApp; do not use post.c's process-global queue for it (post.c:14-15) or give `bn_post`
a per-app form. Trap: exported calls return zero on a trap; check `blood_last_trap_code()` on the same thread (ffi.md:25), undo with `Session.backup` as
mobile/android/run.blood:105-127, report BN_EMBED_FAILED with kind (Stopped after 3, Uncaught otherwise). `_msg` gives text; a stack is not available as far as read (unverified).
Symbols: `--emit cdylib --emit-header` hides the runtime; two libraries in one process: `--rt-prefix NAME` (ffi.md:50; unverified that two work together: test it).

### 3.6 Host settings and reports
New facts at the end of `Fact` (surroundings.blood:260-291) and of the facts list in bn_wire.h:863-: `locale` (exists as BN_EV_LOCALE), `zoom`, `appearance`,
`theme` (theme file text, read by packages/theme read.blood; core keeps text, app's theme layer applies: check that packages/theme can lay host tokens over, unverified),
`data_dir`, safe area is `BN_EV_ENV` insets. Precedence: app's `Cx.zoom/appearance/text_scale` wins, host over system, clamp_zoom (surroundings.blood:320).
Reports: outbound via post/call: `title` (also Command.Title), `height` (new `Scene.content_height() -> Option<f64>`: root's in-flow children, rules of 2.5), `quit`
(Update.quit + code; host drops the app, never exits the process), `error` {kind, message}. Links: `Command.OpenUrl` passes `may_open` (scene.blood:945) then goes to the
host first; `handled` consumes it, `decline` passes it to the platform op.

### 3.7 Focus
Tab out: when `tab` (scene.blood:821) would wrap and the host said `can leave`, do not wrap; emit Command `LeaveFocus(back)` (neighbour: web/host.blood:184 does it outside the
core) and clear focus. Tab in: a signal `EnterFocus(back)` focusing first/last stop. Keys: hosts send keys only with focus (document in bn_wire.h). Outside press:
host sends `.Dismiss{outside:true}` to each open overlay when a press lands outside the app view (document; the core already handles Dismiss).

## 4. Tests worth having
From nsh (dir nsh:crates/nsh-testing/tests/testing; `W` = windows/App.test.tsx):
- W:5 main is focused, one display; a window that is not open has state null.
- W:20 open notes: bounds 40,60 300x200, focused; press in notes goes to notes, press in main focuses main.
- W:40 open an open id again: focus moves, ids stay ["main","notes"].
- W:51 window shortcut fires in its window, app shortcut in both.
- W:68 popup closes on focus loss with reason blur; W:79 Escape closes dialog, focus back to main.
- W:88 close button closes with closePress; closeOnPress=false keeps it and reports reason closeButton.
- W:116 re-declaring keeps window and content; W:125 user-closed stays closed until open goes false then true.
- W:145/152 where there are no windows: content in the one surface, no windows list.
- W:157 quit is recorded.
- app-root/App.test.tsx:21-41: closing the only window quits by default, not with quit mode platform on macOS.
- hidden-main/App.test.tsx:5: hidden window at start is unfocused, the next takes focus.
- press-outside/App.test.tsx:3,9: outside told the press point (282,30); :15 secondary click only closes, no menu; :55 menu that stays lets one secondary click open row menu; :65 primary press only told; :46 keyboard menu is no outside press.
- host/Host.test.tsx:3 answers calls; :10 failure carries message; :18 posts; :32 events sent before start arrive in order; :49 no answer times out after the limit (test clock, 900 ms nothing, 1100 fails); host/NoHost.test.tsx:3 without host calls fail.
- embedding/App.test.tsx:3,10 params and events; :15 handlers, no handler -> `the embedding app handles no "nobody"`; :45 40 calls in a row each answered.
- nsh:crates/nsh-engine/tests/engine/host_channel.rs:221 events wait for next app; :243 no params reads {}; :260 params alone leave calls to platform; :415 events sent during quit reach next app in order.
- hc.rs tests (:1030-1316, names from the summary of the file; open before copying): queue limit 256 keeps newest; stand-ins do not count as a host; caller's events reach only it, not the next app.
- nsh:crates/nsh-core/src/core/tests/rust_windows.rs:46 attributes before first show; :1359/:1403/:1466 quit modes; :1500 a last-window listener may open the next.
- nsh:crates/nsh-core/src/desktop/window.rs:1212-1470 kinds defaults, overrides, out-of-range values dropped.
- nsh:crates/nsh-core/src/core/tests/overlays.rs:1515 Escape cancels top overlay of its window only.
- nsh:crates/nsh-platform-linux/src/popup.rs tests (~:890-970): popup at placed frame not its shadow; flipped menu keeps gap.
Attacks: id "" (gets window-N), 10000-char and non-ASCII id; 1000 windows; close a window while its own handler runs or a finger is down in it; close parent with
grandchildren; modal whose parent closes; parent naming itself or a cycle; declare and `open_window` the same id in one pass; answer after timeout, answer twice,
answer for unknown id; 257 events before start; name of 0 and 257 bytes; data 16 MB; size 0, NaN, 1e12; min > max; ratio 0; RTL anchor rect at both edges; rect larger
than window; overlay removed while its popup is placing (late BN_EV_PLACED); two embedded apps, one trapping, the other goes on; close from inside `apply`; step after close;
trap during first draw (no backup). Rig needs helpers: per-window `signal`, `frame(window, path)`, `answer(call, ...)`, `send_host(name, data)` (rig.blood:10-56, :234).

## 5. Order of work (each lands alone)
1. Anchor rectangle + cover + rtl rule; `Scene.content_height`; escape-only and by-button (core + BN_EV_DISMISS b). Pure core, rig tests.
2. Host channel in the core (params, send, event listeners, post, call with deadline, errors) with rig helpers; reuses Post.
3. Host settings facts (zoom, appearance, theme text, data_dir) with precedence; failure/title/height/quit reports; link ask.
4. Embed exports + embed.h/c + a C program that creates two apps, steps, sends, answers, closes, forces a trap; build both as cdylib and check `nm` for clashes.
5. Tab in/out signals and command.
6. Windows: ids in Session, declare/open/close/focus, parent/modal/quit mode, state facts, rig. No host.
7. Attributes, sizeToContent, launch defaults, wire ops behind `can windows`, document in bn_wire.h; native_host.h gets per-window forms (additive).
8. Popup surfaces: core side and `CAN_POPUPS`; system context menu op (menus package consumes).
Not possible or not verifiable on this Linux machine: macOS NSPanel, Windows taskbar/capture/backdrop behaviour, real window managers (Linux ignores position,
level, ratio); real popups and Tab between real widgets need a display and the GTK host (wave 6); controls offset. Say "not verified" in the commit for these.

## Open points (also in the builder's summary)
1. Window content where the host has no windows: inside the one window (nsh off desktops) or nothing. 2. `draw` branching on `v.window()` versus a second draw function.
3. Node ids per window: hash collision handling. 4. How host failure "kind and stack" is met when a trap gives no stack. 5. desktop/host/gtk*.c is not in `touches`:
embed stays op-stream only until wave 6. 6. Capability grants for windows: ours or the security package's. 7. `wants` has at most one free bit.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **A secondary click outside a popover or hover card closes it and also opens the context menu under the pointer** (useful, behaves differently). A popover is open beside a row that has a context menu, and the user right-clicks the row. nsh only closes the popover (with close_on_press_outside = false the menu opens and the popover stays). Ours sends PRESS_THROUGH for every button, so GTK closes the popover and the row's on_pressed also sends the context event, and the menu opens. A hover card behaves the same way.
  nsh: crates/nsh-base/src/popover.rs:254 (core/overlay.rs:2621-2660); hover_card.rs:311. Ours: base/popover.blood:73 and base/hover_card.blood:107 (PRESS_THROUGH); desktop/host/gtk_input.c:732-750.

- **Several windows, window kinds, popups past the window, anchoring to a rectangle, list laid over its trigger, size to content, kept placement** (useful, missing). All of core/windows.rs and the platform-placed and cover branches of overlay placement have no counterpart.
  nsh: crates/nsh-core/src/core/windows.rs:9-464; core/overlay.rs:2861-2896. Ours: native/node.blood Anchor; desktop/run.blood.
