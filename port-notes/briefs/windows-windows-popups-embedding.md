# Building plan: windows: windows, popups, embedding (`windows-windows-popups-embedding`, wave 6, machine B)

Deps: "core: windows, popups, embedding" (not in the tree), "motion on linux, windows, terminal". Here: under Wine. Snap layouts, Mica, Acrylic and capture protection cannot be seen.
Paths: ours are relative to the tree (the fixed copy, HEAD 29d30ff). nsh paths are prefixed `nsh:`; short names are files of nsh:crates/nsh-platform-windows/src/:
`shell.rs chrome.rs window.rs app_window.rs app.rs popup.rs window_state.rs headless.rs box_none.rs backdrop.rs presenting.rs`.
Nothing here was compiled or run. "Unverified" marks what was not opened or checked. `briefs/core-windows-popups-embedding.md` (the core side) is a plan: its names and op codes may differ from what lands. Read what landed first.

## 1. What exists on our side

Host shape
- One window, one `BnHost bn_host` (desktop/host/win32.c:14, struct ends win32_host.h:125). `bn_open` returns 0 if a window is open (win32.c:763-766), class `BloodNative`, `WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN` (:787).
  `window_proc` sends every other HWND to DefWindowProc (:595). `bn_close` memsets `bn_host` and drains the whole thread queue (:816-836).
- State outside `bn_host`: view hash `table` (:21), queue `first/last` (:117), `ticking frame_wanted shown filled grown kept_back last_tick` (:201-206), fibers and `modal` (:268-270), `framed` (:311), `sent` (:439), `away laying` (:539-540), `answer` (:549).
  Also: swap chain and `screen` (win32_gfx.c:22-30), input holds (win32_input.c:20-29, :106, :242), UIA focus (win32_access.c:1038-1041), drop target `over` (win32_drop.c:19-22), `watched` HWND and cloak hook (win32_facts.c:235-237), control font (win32_control.c:17-20).
- The app's loop is `bn_next` on a fiber pair (win32.c:355-386); loops inside messages (size, menu) run the app with TIMER_MODAL 10 ms and `bn_yield` (:306, :646-653, :719). `desktop/run.blood` joins Session and host.
- Wire: desktop/host/bn_wire.h version 4; `BN_OP_WINDOW` (u8 BN_WINDOW_FRAMED/TRANSPARENT/RESIZABLE, f32 min w h) :55-57; `bn_next_op` skips unknown ops.
  `BN_ENV_BARE` and, after the safe area in BN_EV_ENV text, "height of the system's button bar, reach from left, from right" (end of the bn_wire.h events comment).
- Build lists: new .c files and libs go into `windows: Link` in desktop/package.blood:39-73 (no dcomp, no Windows Runtime lib there). scripts/win32-check/run.sh globs `win32*.c`, but its own `libs=` line must get new libs too.

Feature status (checked in the code, audit is older)
| feature | state on Windows |
|---|---|
| runs hidden | done: `start_hidden` desktop/host.blood:7, set by `App.starts_hidden` system/desk.blood:27; `kept_back` win32.c:204, :313-323; `bn_show_window` :972-990; fact `background` win32_facts.c:250 |
| min, max, restore, fullscreen, resize of the one window | done: win32.c:934-968, :1077-1085; told as BN_ENV_MAXIMIZED/MINIMIZED/FULLSCREEN :441-452 |
| place, centre, display, remembered size (one window) | done in package `system`: system/window.blood:18-78 (`Placement`, `Display`, `WindowChange.Mode/Minimize/Restore/Bounds/Put/Center`), `Placement.fitted_to` :88; system/host/windows_window.c:355-412 (port of nsh window_state.rs), uses `bn_window/bn_lies/bn_lay` (win32.c:971-1037) |
| taskbar progress and badge | done: system/host/windows_taskbar.c |
| resize edges and drag regions made by the app | done with the system frame: `BN_WINDOW_DRAG`, `BN_RESIZE_*` win32_input.c:634-652, :754-757; system menu on right click :654-666, :707 |
| overlays inside the window, dismiss, Escape | done: `bn_dismiss` win32_input.c:563-578, :691, :1115 |
| framed=false, transparent, resizable=false, min size | MISSING: no `BN_OP_WINDOW` case in any win32 file (carry_out ends with `default` win32.c:1104), no `BN_ENV_BARE`, no `WM_GETMINMAXINFO` |
| several windows, kinds, parent, modal, level, no taskbar button, max, ratio, size to content, switches | missing |
| hidden title bar, snap buttons, NC handling | missing: no WM_NCCALCSIZE / WM_NCHITTEST |
| Mica/Acrylic, transparency, corners, shadow, capture, click-through | missing (only dark title bar, `read_settings` win32.c:410); swap chain is `DXGI_ALPHA_MODE_IGNORE` win32_gfx.c:171-173 |
| popup windows | missing |
| embedding, C interface | missing (no examples/embed_win, no desktop/host/embed.*) |
| window handle / element place | `bn_window()` only, internal to C |
| background (shown, never activated), headless (cloaked) | missing |

Traps in the current code
- `bn_is_fullscreen` is "no WS_CAPTION" (win32.c:934), so a frameless WS_POPUP window would read as full screen: `push_env`, `size_window`, `move_window`, `size_by` and `bn_lies` all go wrong. `bn_fullscreen` strips and re-adds `WS_OVERLAPPEDWINDOW` (:948-954), `size_window` ORs it in (:739) and system/host/windows_window.c `frame_of` assumes it (:272-278). Keep a full-screen flag and the window's own style.
- Native controls are real child windows of `bn_host.window` (win32_control.c:151): a control inside a popup needs that popup as parent (SetParent when the overlay moves in or out).
- A window that is not visible gets no WM_PAINT and `step` clears `dirty` for it (win32.c:337-338): the first frame of a hidden new window or popup must be painted directly, as `show_window` does (:319-320).
- `bn_close` drains every message of the thread (:832-834): closing one of several windows must not.

## 2. How nsh behaves (open features)

### 2.1 Attributes, styles, changes
- Defaults and kinds: `Attrs` shell.rs:47-133 (resizable movable minimizable maximizable closable focusable activate close_on_press shadow capture taskbar true; close_on_escape/blur false; level Normal). Kind tables: core brief 2.2 (Dialog, Panel, Popup, Overlay).
  `frameless = frame None || transparent`; `hidden title bar = !frameless && Hidden`; `can_maximize = maximizable && resizable` (shell.rs, `impl Attrs` :135-180).
- `styles()` shell.rs:219-287: framed `WS_CAPTION|WS_SYSMENU`, frameless `WS_POPUP|WS_SYSMENU`; `+WS_THICKFRAME` if resizable; MINIMIZEBOX, MAXIMIZEBOX.
  Frameless + shadow + opaque + Normal/Dialog/Panel also gets WS_CAPTION (Normal drops WS_POPUP): that keeps DWM shadow, round corners, animations; WM_NCCALCSIZE still makes all of it client.
  Dialog with default frame: `WS_EX_DLGMODALFRAME`. Panel/Popup/Overlay: `WS_EX_TOOLWINDOW`. Not focusable: `WS_EX_NOACTIVATE`. click_through: `LAYERED|TRANSPARENT`; box-none: `LAYERED`. taskbar && (owned || toolwindow): drop TOOLWINDOW, add `WS_EX_APPWINDOW`.
  Restyle replaces only these bits (shell.rs:290-296), then SWP_FRAMECHANGED, keeping the content size of a window not yet shown (`restyle` :802). A layered window needs `SetLayeredWindowAttributes(255, LWA_ALPHA)` or shows nothing (`opaque_layer` :659).
- Transparent cannot change after creation (`apply` :709, warned). Changes are one diff per window applied together (`sync` :733-800): styles, box-none, frame, size clamp, level, taskbar, material, theme, progress, closable, capture.
- Level: Floating, AboveDock, ScreenSaver are all HWND_TOPMOST; DesktopIcon HWND_BOTTOM; Normal NOTOPMOST (`level_order` :649). For topmost call HWND_TOP first, then HWND_TOPMOST (:889-904, one alone was seen to do nothing).
- No taskbar button: `ITaskbarList::DeleteTab/AddTab`, only while visible; Windows forgets it on every show, so repeat after show (`set_tab` :909-928, `shown` :666).
- closable=false: `EnableMenuItem(SC_CLOSE, grayed)` (`set_closable` :1120); refused commands: WM_SYSCOMMAND with `wp & 0xFFF0` of SC_MOVE (movable), SC_SIZE (resizable), SC_MINIMIZE, SC_MAXIMIZE (can_maximize), SC_CLOSE (closable) returns 0 (shell.rs:427-437, window.rs:2240-2248).
- focusable=false: WM_MOUSEACTIVATE answers MA_NOACTIVATE (window.rs:2260). activate=false: show with SW_SHOWNOACTIVATE (window.rs:729-745).
- Capture off: `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)` (Win10 2004+, failure only logged); popups copy it (shell.rs:690, popup.rs:965).

### 2.2 Sizes
- Limits are points of the client area; WM_GETMINMAXINFO adds the frame: `outer = round(points*scale) + extra` (shell.rs:444-455; window.rs:2180-2202). With no min, the main window gets 200x150 points; other windows none.
  A change of limits resizes a free window (not zoomed, iconic, full screen) at once (`clamp_size` shell.rs:855-886, max never below 1 px).
- Ratio (content width/height), in WM_SIZING, return TRUE (window.rs:2209-2238; shell.rs:461-518): top/bottom edges derive width from height; sides and corners derive height from width; the held edge stays; a top corner moves the top; ratio not finite or <=0 leaves the rect; limits apply only if the range is not empty.
- SetContentSize: `ceil`, skipped while zoomed, iconic, full screen (shell.rs:1188-1213).
- First place (app_window.rs:625-661): a saved placement wins; else default mode, content default 480x360 (sizes < 1 ignored); position At / ParentCenter / Center / none; a Dialog with an owner and none is centred on the owner; with no position and no display the system places it, then it is pulled into the work area (1200x800 in work 1280x688 with frame (8,31,8,8) becomes 1200x649, window_state.rs:911 test).
- A window is created hidden and shown after its first frame or after 500 ms (SHOW_TIMER app_window.rs:69-71); Show/Focus before that wait; Hide before first show opens hidden (`command` :425). State reports: moves and resizes debounced 150 ms (`state_changed` :1379-1412), nothing while sizing; mode, focus, visible, display, scale at once.

### 2.3 Owner, modal, close
- Owner is the parent HWND. Modal = `EnableWindow(owner, FALSE)` while shown; with several modals the owner stays disabled until the last goes; an owner someone else disabled is left alone; re-enable BEFORE hiding so activation returns to it (app_window.rs:664-708).
- Closing a parent: first cut the owner link of children (`GWLP_HWNDPARENT = 0`) so the system does not destroy them behind the app (`release_children` :1305); order hide, release, report (`closed` :1288).
- Close reason (shell.rs:524-540): title bar button CloseButton; Alt+F4 key (WM_SYSKEYDOWN 0x73, window.rs:2251) Shortcut; SC_CLOSE from button CloseButton, from the menu Menu, elsewhere Taskbar; a bare WM_CLOSE System (`sys_close` window.rs:2360).
- Escape: no repeat, no modifiers, only after the app's bindings and overlays (app_window.rs:1335-1347). Blur: after activation settles; not if the new foreground window is this one or is owned (transitively) by it (:1352-1374).
- Main window close without app answer: destroyed after 250 ms (window_close.rs, FALLBACK).

### 2.4 Own title bar
- Numbers: caption height 32 pt unless the app says (chrome.rs:102, :357), button width 46 pt (:105). Buttons from the right: close, maximize if can_maximize, minimize if minimizable; none when the app draws its own (shell.rs:186-200).
  Told area (`title_bar_area` chrome.rs:418): top = height, right = n*46 (0 without buttons), all zero in full screen; told before the first state report.
- WM_NCCALCSIZE (chrome.rs:1063-1112; wparam 0: default). Frameless: whole window is client; zoomed: inset by `SM_CYFRAME+SM_CXPADDEDBORDER` at dpi (:383) on all sides, then 1 px on each auto-hide taskbar edge (:1017-1050).
  Hidden title bar: DefWindowProc, then `top = old top + (zoomed ? frame thickness : top_border)`; top_border = DWMWA_VISIBLE_FRAME_BORDER_THICKNESS capped at 8 (`thickness.min(8)`), 0 where the attribute fails (:1167-1183).
  Frameless zoomed also needs its rect fitted to the work area in WM_WINDOWPOSCHANGING (:1116).
- WM_NCHITTEST order (chrome.rs:1206-1266): click_through HTTRANSPARENT; DefWindowProc if not HTCLIENT; frameless+resizable+not zoomed: `border_code` (corner zone = 2*border, shell.rs:384-409); hidden: top strip `p.y < border` (corners when x < 2*border or >= right-2*border), then drawn buttons HTCLOSE/HTMAXBUTTON/HTMINBUTTON (not filtered by `allowed`), then the app's views (window control, drag, resize).
  `allowed` (shell.rs:411): resize codes become HTCLIENT when not resizable or zoomed; HTCAPTION when not movable.
- Snap layouts come only from HTMAXBUTTON. Then the button gets no client messages: handle WM_NCLBUTTONDOWN/UP and WM_NCMOUSEMOVE/NCMOUSELEAVE yourself (never pass button presses to DefWindowProc), act on release over the same button, SetForegroundWindow if focusable (chrome.rs:1866-1965). Touch is excluded from hold and context.
- App view with HTCAPTION that also wants clicks: hold the press, move past SM_CXDRAG/SM_CYDRAG (for dpi) starts `SC_MOVE|HTCAPTION` after moving by the offset; release before delivers the click (:2010; test :3483: slop 4, (104,24) is not past, (105,20) is). Right click on a drag view with a context handler eats down and up, else the system menu (:1967-2008).
  Hover over views in non-client areas needs TrackMouseEvent in both areas and a recheck timer 16 ms (:1280-1600, RECHECK_MS :1285).
- WM_NCACTIVATE: with a custom caption call DefWindowProc with lparam -1; repaint buttons dimmed (:2245).
- Drawing (:2268): close hover bg c42b1c, pressed same with alpha e6; other buttons light: black 0x12 hover, 0x1c pressed; dark: white 0x14 / 0x0c. Glyph white on hovered close, else black/white, alpha 0x70 when disabled or (inactive and not hovered), else ff. Fonts "Segoe Fluent Icons" then "Segoe MDL2 Assets", size 10: minimize E921, restore E923, maximize E922, close E8BB; without the font draw 10 pt lines. Not closable: close stays, dimmed, inert.

### 2.5 Material, corners, shadow, click-through
- `set_material` shell.rs:967-1013. Backdrops need build 22621 (:299): DWMWA_SYSTEMBACKDROP_TYPE none 1, Window(Mica) 2, Popover/Hud(Acrylic) 3, Sidebar(Mica Alt) 4 (:317-326). Set at open ALWAYS (type none, else Windows' auto tints the title bar, :957-964).
  Frameless+shadow+opaque+not zoomed: DwmExtendFrameIntoClientArea margin 1 px, else 0. bare = frameless && (!shadow || transparent): bare or zoomed sets NCRENDERING_POLICY 1 and corner preference 1 (square); "zoomed" counts only if frameless, or hidden title bar with a backdrop (:948). Re-run on zoom change (:1016).
- A backdrop set while hidden must be set again on show: frame changed, then none, then the type (`mark_hidden_backdrop` :1065, `shown` :666). After a theme change also by way of none (:1045).
- The client must be see-through for Mica: nsh composes with no redirection bitmap when transparent, backdrop, click-through, box-none, or a normal window where backdrops exist (app_window.rs `open` :500).
- nsh sets no border colour (no DWMWA_BORDER_COLOR in the crate): "border" is only what DWM draws with shadow and corners. Do not invent one.
- click_through: whole window passes. box-none: 16 ms timer, `WS_EX_TRANSPARENT` on where the cursor is over no view, not while a button is held, decision cached per (cursor, layout) (box_none.rs, FOLLOW_MS). Core has no box-none option planned (unverified).
- Per-view blur (backdrop.rs, Windows.UI.Composition host backdrop brush, build 22000+) is WinRT composition in Rust; from C it is large work. Recommend leaving it out and saying so.

### 2.6 Popups past the edge (popup.rs)
- Which: anchored overlays of a window's root that the core placed beyond it (`sync` :447; rules in module doc :1-40). Input of them stays the window's: same views, same focus and keys.
- Room: tell the core the monitor work area in root coordinates when the window shows, moves, changes display, scale or work area; during a user drag only once it ends (`window_moved` :518, `size_move` :529, `work_area` :784).
- Window: WS_POPUP, `WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_NOREDIRECTIONBITMAP`, owner = host window (top-level host for an embedded view), hidden until its first frame, then SW_SHOWNOACTIVATE (`open` :892, `paint` :538).
  Area = drawn area (shadows, outline, union with the untransformed box; floor/ceil, `needed_rect` :819) plus MOTION_ROOM 12 pt (:70, `roomy` :842); shrink only when the window is more than 4x the need (SHRINK_FACTOR :74); follow each frame (`follow` :500).
- WM_MOUSEACTIVATE MA_NOACTIVATE; hit test HTCLIENT over the overlay frame only, HTTRANSPARENT around (shadow) and, for other processes, layered+transparent while over another thread's window and no button held (`popup_proc` :1029, `pass_around` :131); `pointer_events: none` never takes (:634).
- Messages are mapped into owner coordinates, clicks counted against the owner, wheel forwarded, capture loss cancels (`popup_message` window.rs:3253). A WM_ACTIVATE inactive that is not to an own popup is a press beyond (`press_beyond` :667), sent for that window's overlays only. Mouse leaving the window into its popup is not a leave (:696).
- Each popup has its own UIA tree (WM_GETOBJECT); capture affinity follows the owner (:965).

### 2.7 Embedding and settings
- `AppView::new(parent, options)` app.rs:326-333: WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS (window.rs `create` :255); `None` = top-level hidden until show. Host runs the loop, calls OleInitialize once per UI thread, places the view with MoveWindow (nsh:website/docs/embedding.md:174-187). Several views are independent. No transparency for a child, no login item, restart or quit of the host.
- The child watches the host's top window (SetWindowSubclass, same thread only): activate-app, power, moved (popups follow), non-client press (popups close), query/end session; removed at NCDESTROY (window.rs:1341-1400; test :3877).
- Settings: load (replaces the running app) :482, set_appearance :562 (app's own wins), set_locale(None = system) :587, set_font_scale :601, set_ui_scale :619 (0.5..3, non-finite = 1), set_theme_overrides(json) :634 (bad input changes nothing), stop :642, `host()` channel :462.
- Foreign dialogs: `presenting_window()` = focused app window, else the visible top-level host, else another visible app window, else none; `element_bounds(node)` = (HWND, rect in client points, scale), none if not shown (presenting.rs; test there: anchor at (20,30,120,40)).

### 2.8 Background and headless
- Background: show with SW_SHOWNOACTIVATE, the app never counts as active; the window that would have the keyboard is still tracked (window.rs:722-800; nsh:docs/dev/windows.md:418-470).
- Headless (implies background): `WH_CALLWNDPROC` thread hook cloaks every top-level window (DWMWA_CLOAK) on WM_CREATE, WM_SHOWWINDOW, WM_WINDOWPOSCHANGING with SWP_SHOWWINDOW, so system dialogs and menus too (headless.rs); no flash, no banner, errors logged instead of a box.

## 3. Form in our library

Host, per window (desktop/host/win32.c, win32_host.h)
- Turn `BnHost` into an instance: `typedef struct BnHost {..., uint32_t id; BnView *table[BUCKETS]; shown filled grown kept_back framed sent away laying; BnGfxTarget gfx; ...}`; keep the name `bn_host` as `#define bn_host (*bn_cur)` so the other 12 files compile. `window_proc` sets `bn_cur` from GWLP_USERDATA and restores it on return (messages nest).
  Device, factories, text, the event queue, fibers stay shared. Queued events carry the window id; `bn_read` puts the core's window event (core brief: BN_EV_WINDOW) in front when the window changes.
- `bn_apply` honours the core's target op (core brief: BN_OP_TARGET) by switching `bn_cur`; open/close/attrs ops create and destroy. Send `can windows` (win32_facts.c:466-468) only when all of it works; `can hide`, `tray`, `announce` stay.
- New file `win32_window.c` (neighbour: nsh shell.rs + app_window.rs): `styles(kind, attrs, owned)` pure like shell.rs:219; owner/modal; place; close reasons. `win32_chrome.c`: NCCALCSIZE, NCHITTEST, button drawing with Direct2D after the tree. `win32_popup.c`. Put pure functions where replay programs can call them (declare in win32_host.h), like nsh tests them.
- `BN_OP_WINDOW` (exists today): framed, resizable, min; keep a `frameless` flag and send BN_ENV_BARE. Do not use `WS_CAPTION` to mean full screen any more (see Traps).
- Hidden title bar: needs a core option (core brief proposes `title_bar` in WindowOptions, event.blood:337). The host then sends bar=32, left=0, right=n*46 as the numbers after the safe area in BN_EV_ENV (push_env win32.c:441 sends no text today); `Env.frame` (native/surroundings.blood:39) already carries them.
- Popups: core ops/events as landed (core brief: BN_OP_POPUP node, rect, margin; room fact; BN_EV_PLACED; CAN_POPUPS). The host places and draws the subtree of that node into its own swap chain; drawing walks must skip it in the window. Transparency needs `CreateSwapChainForComposition` with premultiplied alpha and DirectComposition (C vtables may have to go to win32_com.h and be checked by scripts/win32-check/slots.cpp), or a layered window with UpdateLayeredWindow (no new interfaces, slower). Pick before step 6.
- Blood side: nothing new in the host's Blood unless the core adds calls; the app API is the core's (`Cx.open_window`, `View.scene_window`, ...). System calls that need an owner window (`system/host/windows*.c` use `bn_window()`) must keep meaning the main or focused window.
- Embedding: core scope defines the C interface (core brief 3.5: desktop/host/embed.h/.c, desktop/embed.blood; step-from-outside as mobile/android/run.blood). Windows adds `bn_embed_view(BnApp*, HWND parent) -> HWND`: a child window hosting one BnHost, no fibers and no `bn_next`; window_proc queues events and posts itself a step message; SetTimer for the returned wait; dispose on WM_NCDESTROY. `bn_embed_window`, `bn_embed_element_rect(id)` for dialogs. examples/embed_win/: a plain C Win32 program with two views, plus the app's export file (like mobile/android/example/main.blood). post.c's queue is process-global: do not use it for embedded apps.
- Core versus host: ids, one per id, parents closing children, quit on last window, size-to-content number, placement clamp, Escape/blur policy belong to the core; styles, owner/modal, limits, ratio, hit tests, drawing of buttons, popups' windows belong here. Placement memory already exists in `system` (keeps_window) for one window; do not add a second.

## 4. Tests worth having

In scripts/win32-check/replay_window.c (neighbour: `by_the_app`, `page_window` :732) or a new replay_shell.c (run.sh compiles `replay*.c`). Wine draws no DWM effects: assert styles and message answers.
From nsh:
- shell.rs:1272 frameless + not resizable + shadow: every border point hit-tests HTCLIENT and it keeps its caption style (#6329).
- shell.rs:1329 hidden window takes and leaves topmost. :1350, :1392, :1406 kinds and attributes give the styles. :1468 restyle keeps other bits. :1448 box-none is layered.
- shell.rs:1483 material applied at open with no backdrop. :1497 hidden title bar over backdrop goes bare when zoomed. :1515, :1526 backdrop set again by way of none / after hidden.
- shell.rs:1590 controls hit-test codes; :1608 400x300 border 8: (2,150) HTLEFT, (12,2) HTTOPLEFT, (200,299) HTBOTTOM.
- shell.rs:1635 min 300x200, scale 1.5, extra (16,39) gives (466,339). :1646 ratio 2, extra (16,39): right-edge drag (100,100,916,500) gives content 800x400; min 300x300 gives 600x300; NaN unchanged. :1675 close reasons. :1717 app-drawn controls draw no buttons.
- chrome.rs:3416 auto-hide edges only; :3456 800 wide, 3 buttons: left 662, height 32; :3483 slop; :3496 press delivers click; :3575 right-click; :4028 to :4515 hover and held press across non-client areas.
- app_window.rs:1750 hidden title bar known before show; :2543 no backdrop = DWMSBT_NONE; :2645, :2669, :2705 modal enable/disable; :2858 focus before first show; :3010 press in non-focusable window keeps keyboard; :3051 removed root opens no window; :3464, :3633, :3673 minimized/hidden drawing; :4124 focus per window modal scope.
- popup.rs:1135, :1182 (scale-in needs the untransformed frame, #6251), :1207 capture follows, :1372, :1385 pointer_events none.
- app.rs:1150, :1255 (hiding the title bar keeps content size), :1282; window_state.rs:911, :954, :1027, :1059, :1188; window.rs:3877 embedded view hears its root, :4893 popups dismissed once; headless.rs test: a system-class window is cloaked from creation.
Attacks:
- close a window from its own press while a finger or a drag is down in it; close the parent with a modal grandchild; modal whose parent closes; 100 windows; open/close 1000 times and check GDI/USER handle counts.
- BN_OP_WINDOW and attribute ops with NaN, negative, 1e12, min > max, ratio 0; op for an unknown window id; events queued for a window that closed (must be swept, as `sweep` win32.c:161).
- WM_DPICHANGED while popups are open; overlay removed before its popup's first frame; popup taller than the screen; right-to-left (caption buttons side: nsh always draws them right; unverified what DWM does with WS_EX_LAYOUTRTL; do not set it); 10000-character title.
- embed: parent destroyed first; two views, one app traps, the other goes on; close from inside `apply`; OleInitialize already done by the host (S_FALSE must still be balanced).

## 5. Order of work (each step lands alone)

1. No core needed: `BN_OP_WINDOW` (framed, resizable, min via WM_GETMINMAXINFO), BN_ENV_BARE, full-screen flag instead of WS_CAPTION, `transparent` logged as unsupported. Test with `WindowOptions` from a page.
2. No core needed: background (no-activate) and headless (cloak hook) start switches; run.sh may use them. Check that `background` fact stays right (only DWM_CLOAKED_SHELL counts, win32_facts.c:244).
3. No core needed: refactor to per-instance `BnHost` + swap chain per window, one window still. Run all of run.sh.
4. After core windows: open/close/target/attrs ops, kinds and styles, owner/modal, limits, ratio, content size, level, taskbar, close reasons, state events; UIA per window; send `can windows`.
5. Own title bar: NCCALCSIZE, hit test, button drawing and tracking, title bar area (needs the core option).
6. Popups (needs the core popup ops): windows, room, placed, passthrough, press beyond, UIA.
7. Material, transparency, corners, shadow, capture, click-through (needs step 6's composition swap chain).
8. Embedding (needs the core's embed interface and host channel): child view, example program, window handle and element rect.
Not verifiable here (say so in the commits): snap layouts flyout, Mica/Acrylic, round corners, shadows, exclusion from capture, taskbar tab, DirectComposition under real DWM, Narrator over popups, mixed-DPI monitors (screens.c fakes several displays only). Wine's window managers size and move windows themselves (see replay_window.c:756-759).

Decide first
- What `BN_WINDOW_TRANSPARENT` does before step 6: ignore with a log line, or wait.
- Popups: DirectComposition or layered windows (section 3).
- Per-view blur: leave out (recommended) or build on WinRT composition.
- Hidden title bar, max size, ratio, level and the other switches are in no core type today: confirm that the core package adds them before steps 4 and 5.
- How C hosts embed on Windows without the core's embed interface: if it has not landed, step 8 waits; do not invent a second one.
