# Building plan: linux: windows, popups, embedding

Paths. `L/` = nsh/src/crates/nsh-platform-linux/src, `N/` = nsh/src, `T/` = our tree (the fixed copy `read/`; line numbers are its, your trunk has moved on).
Nothing here was compiled or run. "unverified" marks what I did not check in code or reason out from GTK.

## 0. First: what the core package gave you

The dependency "core: windows, popups, embedding" (wave 5) had NOT landed in the tree I read: no window id in `T/desktop/host/bn_wire.h` (version 4, :13), no `embed.h`/`embed.c`, no popup operation or placed event, and there was no worktree for it. Before writing anything read, in the trunk:
`desktop/host/{bn_wire.h (end), native_host.h, embed.h, embed.c}`, `native/{app,scene,signal,wire,event}.blood`, `desktop/{host,run}.blood`, its report in `$S/reports` and the lines for hosts in `$S/for-others.md`.
Where this plan suggests names for wire or core things (section 3), the landed names win. You may not change `native/` or `bn_wire.h` from a host track: report missing items as `core_changes`.
`motion on linux` and `linux: looks / input` edit the same gtk files. Merge the trunk often.

Checklist of what you need from core (ask for each that is missing):
- a window id on each change buffer and event; open and close of a window; kind, parent, modal, attributes;
- which overlays may leave the window, with anchor rectangle, side and align; a way back for "placed at x,y, side, size"; the room of the display in `Env`;
- a step function that never blocks, plus "when to call me next";
- host settings (locale, text scale, zoom, appearance, theme), events/calls both ways, "Tab left the app".

## 1. What exists on our side

| Feature | State | Where |
|---|---|---|
| One window, opened by `bn_open`; a second call returns 0 | the only form | T/desktop/host/gtk.c:289-321, check at :290 |
| All host state in file globals | blocks embedding | gtk.c:7-20 (window, stage, views, events, births, shown, stage size), :218-220, :350; gtk_input.c:10-29, :228, :265, :917-918, :1015-1021; gtk_window.c:153-154; gtk_access.c:68, :161; gtk_view.c:143, :204 |
| `bn_window` used 42 times in gtk.c, 17 in gtk_input.c, 16 in gtk_window.c | the refactor's size | grep |
| Loop: `bn_next` turns the main loop itself | cannot be embedded | gtk.c:122-137 |
| Turn from inside system loops (`bn_wait`, `bn_turn`), callback set only while waiting | reusable idea | T/desktop/host/post.c:56-84, run.blood:110-140 |
| Session is boxed, handle is a `u64` | reusable as embed handle | run.blood:95-106 (`std.hot.box_new`, `box_take`, `box_put`) |
| Overlays are children of the stage, after the page, placed by core inside the window | no popups past the edge | gtk_input.c:688-716; T/native/scene.blood:278-400, :437-500 |
| Press outside / Escape close overlays | done, inside one window | gtk_input.c:732-750 (`on_stage_pressed`), :879-882 |
| Title, decorated, resizable, least size, transparent, size, maximize, full screen, show/hide, start hidden | done for the one window | gtk_window.c:159-200, gtk.c:607-614, post.c:53-54 |
| Close button asks the app | done (`BN_EV_CLOSE`) | gtk.c:280-284 |
| Ctrl+W, Ctrl+Q, F11, Escape leaves a field | done in the app loop, not in the host | T/desktop/keys.blood:10-17, run.blood (`round`, `window_key`) |
| Parent, modality, kinds, close on Escape/blur, input region | missing | no hit for them in gtk*.c |
| GtkPopover for overlays | missing (no `popover` in gtk*.c) | |
| Embed widget, C header, sample host | missing | |
| Documented call for dialogs | missing. `bn_window`, `bn_find` are only in the internal gtk_host.h:90, :98. The `system` package takes "the first toplevel" as the app's window | T/system/host/linux_window.c:400-405, used by linux_files.c:78 |

The last row is a bug as soon as there are two windows or a foreign host window: `bn_sys_opened` would grab whatever toplevel comes first. Fix it here or report it to the owner of `system/`.

## 2. How nsh behaves

### 2.1 Several windows (L/window.rs)
Kinds and defaults (N/crates/nsh-core/src/desktop/window.rs:541-618). Normal: decorated, resizable, minimizable, maximizable, closable, activates, `closeOnPress`, no close on Escape/blur, taskbar, shadow. Changes per kind:

| Kind | Differences from Normal |
|---|---|
| Dialog | not minimizable/maximizable, closeOnEscape, no taskbar |
| Panel | not minimizable/maximizable, floating level, no taskbar, `activate` false |
| Popup | no frame, not resizable/minimizable/maximizable, closeOnEscape, closeOnBlur, floating, all workspaces, no taskbar |
| Overlay | no frame, not resizable/movable/min/max/closable, not focusable, no activate, above all, click-through, transparent, no shadow |

GTK applies (L/window.rs:1189-1215, N/docs/dev/linux.md:155): title, `decorated = frame != none`, resizable, minimum size, deletable (= closable), CSS classes `nsh-transparent` (`background: none`) and `nsh-no-shadow` (`box-shadow: none`, L/system.rs:114-115, and no border on csd, :184-187), launcher progress. NOT applied: place, level, taskbar, workspaces, largest size, aspect ratio, backdrop, `Center` request (L/window.rs:1843). Leave them ignored and say so in docs.

Opening (L/window.rs:584-712): transient for the parent; `modal` only if there is a parent; initial size = placement, else `default_size`, else 480 x 360 (:46), whole points, at least 1 (:518). Maximized/full screen set before showing (full screen on the asked monitor). Window is shown only when its first frame is mounted, at the latest after 150 ms (`FIRST_FRAME`, :50, :705-711). Opening an open id does nothing (:586-588). `apply_scheme` for dark right at open (:675).
Title: an empty title takes the main window's title (:1107-1114).
Least size: `set_size_request` on the content; a not-resizable window adds its current size to it (:1229-1252).
Header (:1255-1300): hidden title bar -> own controls over the content; else if not minimizable or not maximizable -> a `GtkHeaderBar` with a decoration layout filtered to allowed buttons; else system. Filter rule (:1532-1568): split `gtk-decoration-layout` at `:` then `,`; keep minimize/maximize/close only if allowed; drop empty items; keep other items except over a hidden title bar.
Set size: merge with `default_size`, not the allocation (:1872-1893, N/docs/dev/linux.md:434-438). Content size = window size minus title bar (:1896-1915).
Show: activates if `activate` or a focus request came while pending (:1063-1082). `activate=false` -> `set_visible(true)` without `present`. A show/focus request while pending waits for the first frame (:1776-1800).
Activation token (XDG) is kept 30 s and used once by the next present (:59, :84-108).
Resize reports wait until the size has settled for 150 ms (`SETTLE`, :48).

Close (L/window.rs):
- Decision (:407-415): not closable -> ignore; `closeOnPress=false` -> only report `closePress`; else report `closePress` AND close.
- Reason is "close button" unless the Ctrl+W shortcut set it (:950-963). Ctrl+W is a bubble-phase shortcut, so the app's own binding wins (:937-950).
- Policy close (:1966-1985): hide, report `closed{cause}`, then every visible or pending child closes with cause `ParentClose`, recursively. The app then removes the window.
- App's `close()` request: hide, `closed{Close}`, children too; policies not asked (:1803-1815).
- Removed by the app: children closed first, then destroy (:2748-2772). Main window destroyed -> all windows destroyed (:856-863). Quit closes windows without asking (window.rs:963-970, app.rs:635-645).
- Escape (:886-904): only a key nothing used. Order: go back among modals/screens, then `closeOnEscape` with no Ctrl/Alt/Shift/Super. The IM composition is cancelled first (L/navigation.rs:1509-1514). Without `closeOnEscape` a focused field only loses focus (unless it is in a modal, which closes); with it, Escape in a field closes (L/navigation.rs:1515-1530).
- Blur (:1986-2005): closes only if it was active at least once since it was shown, is still visible, and `closeOnBlur`. `active_once` resets on each show.
- Mouse button 8 = back in that window (:722-734). F11 per window, bubble phase (:907-935).
- When a window loses `is-active` or hides: cancel held pointer/hover state of that window (:796-818).

Primary window = the oldest still open one that has a size; its size and scale are what the app sees as window size (:2786-2805).
Displays: id = hash of connector name, else model (:2844-2852).

### 2.2 Input regions (L/window.rs:1569-1760)
- `none`: empty region. `box-none`: union of the boxes of views that take the pointer. Otherwise GTK's own: set NULL and `queue_resize` to get it back (:1615-1620).
- GTK rewrites the region itself (client shadows): apply in an idle after `map` (:836-848) and again when the layout changed. For box-none the rectangles are recomputed while the root draws, only if a batch was applied or an allocation happened, and set only if different (:1695-1728).
- Surface coordinates = window coordinates + `gtk_native_get_surface_transform`; round outward (floor origin, ceil far edge) (:1742-1760).
- Which boxes (L/input.rs:2038-2130): every visible view that accepts the pointer (not `pointer-events: none`), its box plus hit slop, cut by clipping ancestors; the root and `box-none` containers add nothing; hosted widgets by their bounds. Ours: the same walk over views that `can_target` (gtk_view.c:698-703) and are not the stage.
- Embedded in a host's window: `box-none` does nothing there; `none` still empties the region (tests :4081, :4129).

### 2.3 Popups past the edge (L/popup.rs, N/crates/nsh-core/src/core/overlay.rs)
Which: anchored overlays only (menus, popovers, select lists, tooltips, context menus at a point), not dialogs or toasts (popup.rs:187-192, overlay.rs:3646-3652).
When: only while `gdk_display_is_composited()`; without a compositor they stay inside and everything works as today (popup.rs:12-27, :95-104). Follow changes of that property (N/docs/dev/linux.md:156).
Core side: it gets the size of the window's MONITOR as room (popup.rs:194-221); lays the overlay out in that room minus its margin and places it on the asked side with no flip or shift (reach 1e6, overlay.rs:96-108). The platform places; answer is `set_overlay_placed(id, origin in window coords, side, shown size)` (overlay.rs:2837-2905):
- origin/side hold while anchor and size are unchanged;
- if shown width or height is smaller than laid out by more than 0.5, that becomes the room of this anchor (it only shrinks while the anchor holds), so a list scrolls; a new anchor resets it;
- ignored for overlays the platform does not place.

GTK popover, one per overlay (popup.rs:223-279):
`has_arrow=false`, `autohide=false` (no grab, window keeps the keyboard), `cascade_popdown=false`, `can_focus=false`, direction forced LTR (the alignment is already mirrored), parent = the window's root widget, contents overflow visible.
CSS at priority `USER+1` (:36): `popover.nsh-popup, > contents { background:none; border:none; border-radius:0; box-shadow:none; margin:0; padding:0; min-width:0; min-height:0 }` and `> arrow { min-width:0; min-height:0 }`.
Child minimum size is 0 (natural = frame), else GTK drops a popover the compositor shrank (`PopupPainter` measure, about popup.rs:812-848). Frame at least 1 x 1.

Shadow room m (popup.rs:489-515): `x = max(outline offset+width, per outer visible shadow |offset_x| + spread + 1.5*blur)`, same for y, `m = ceil(max(x,y) + 12)` (MOTION_ROOM = 12, :58). It is declared to GTK as the popover's own shadow, so the compositor positions the frame and not the shadow: CSS `popover.nsh-popup-shadow-{m} > contents { box-shadow: 0 0 0 {m}px transparent; }`, priority USER+2, one provider per distinct m (:522-550).

Placement math (port as pure functions with their tests; popup.rs:370-488). `vertical` = side is top/bottom. a0, alen = anchor start and length on that axis; c0 = anchor start on the other axis; f0, flen, fc the same for the frame.
```
gap    = after ? f0 - (a0+alen) : a0 - (f0+flen)      // after = bottom or right
shrink = m - gap                                       // nsh passes m = 0 here: shrink = -gap
fits   = min(shrink, floor((alen-1)/2))
rest   = shrink - fits
start  = round(a0+fits);  end = max(round(a0+alen-fits), start+1)
main   = after ? -rest : rest
cross  = fc - mc - c0
vertical:   rect = (c0, start, clen, end-start), offset = (cross, main)
horizontal: rect = (start, c0, end-start, clen), offset = (main, cross)
rect w,h at least 1; all rounded; flag "has_rest" = round(rest) != 0
```
`halign=start, valign=fill` for top/bottom; `valign=start, halign=fill` for left/right; `set_position(side)`, `set_pointing_to(rect)`, `set_offset`, `gtk_popover_present` (:350-368). Note `frame_rect` (:370-388) calls it with margin (0,0).
`mirror(anchor, side, frame)`: same gap on the other side, e.g. bottom->top `y = ay - (fy - (ay+ah)) - fh` (:455-488).
Replace a popup's request only when anchor bounds or frame size changed; moving the frame to where it was placed is not a change (:328-337). A new anchor clears "flipped".
After placement (the surface's `layout` signal, popup.rs:553-655):
1. `x = popup.position_x + popover surface_transform.x + child origin in popover - window surface_transform.x - root origin in native` (same for y), rounded. `position_x` of GdkPopup is relative to the parent surface.
2. side from `gdk_popup_get_rect_anchor`: vertical: south gravities = bottom, else top; horizontal: east gravities = right, else left.
3. if side differs from asked AND has_rest AND not yet flipped: ask again for the mirrored side (once per anchor).
4. shown size per axis = `min(surface - child origin - m, frame)` (:656-658).
5. tell the core only if (origin, side, shown) changed.
6. input region of the popup surface = the frame rectangle only, set from an idle (after GTK's own).
Toplevel loses `is-active` while popups are open: every overlay of that window gets "pressed outside" (a point far away, popup.rs:751-792). Disconnect when the last popup closes.
nsh keeps the overlay's view in the window and only paints into the popover, forwarding events (`capture`, :729-745). Hosted GTK widgets in a popup get no pointer there (N/docs/dev/linux.md:156).

### 2.4 Embedding (L/app.rs)
- `AppView` = one app as a widget: `widget()` (a vbox: menu bar slot over an overlay holding the root) (app.rs:283-362). Several at once; each independent; `stop()` on destroy; the host's window destroy is the owner of the lifetime (app.rs:275-298 doc, N/website/docs/linux.md "Embedding").
- Settings, each at once and for later loads: appearance light/dark/system (app.rs:464; an appearance the APP sets still wins); locale, None = system (:489); font scale, None = system, texts only (:503); zoom 0.5..3, not finite or <= 0 means 1.0, system menus keep size (:521); theme override file, parse failure changes nothing, None restores (:536).
- A view embedded in another app: no login item, no quit/restart (request_quit returns false, about app.rs:620-633), no Ctrl+Q/F11 shortcuts (only `run_app` installs them, :903, :1129; N/docs/dev/linux.md:191). No process name, application or env changes (all in `run_app`, :649 on).
- A plain root renders inline and opens no toplevel of its own (test app.rs:1254-1285).
- Host channel (core's job, your sample exercises it): names <= 256 bytes, 256 queued events per name, calls time out after 30 s (N/crates/nsh-core/src/host_channel.rs:21, :28; N/crates/nsh-engine/src/host_channel.rs:104); events sent before an app runs wait for it.

### 2.5 Dialogs from native code (L/presenting.rs, window.rs:2686-2700)
`presenting_window()`: the main (host) window if it is visible and focused; else a focused visible app window; else the visible main window; else the app window shown most recently; else none.
`native_view(node)`: the widget of that node in whatever window; node 0 = root; none if the node is not mounted or a batch is being applied. Callers may parent popovers to it (and must unparent) but never change it.

## 3. Form in our code

### 3.1 State per app and per window (do this first, no behavior change)
In gtk_host.h:
```c
typedef struct BnWin BnWin;      /* one window, or one embedded stage */
struct BnWin { uint32_t id; BnApp *app; GtkWidget *top /* NULL when embedded */; BnView *stage;
  GHashTable *views; int applying; guint changes; guint64 births, known; int stage_w, stage_h;
  gboolean shown, frame_asked; /* focus and key state from gtk_input.c; least size from gtk_window.c */
  GPtrArray *popups; };
struct BnApp { GQueue events; GByteArray *current; GPtrArray *windows; /* settings, turn callback */ };
```
- Node ids are hashes of key paths: two instances of one app, or two windows, have EQUAL ids. `bn_find` must look up in one window's table; queued events must carry the window (`Queued` at gtk.c:41, compare window in `replaces` :48-52 and `take` :99-119).
- Smallest change: a "current window" pointer set on every entry (each C interface call and each GTK signal; pass the `BnWin*` as signal data, or `v->win` for view callbacks). Idles and timeouts too. A forgotten one acts on the wrong window: assert in `bn_find`, and test with two windows of the same tree.
- Stays per process: started time, pango contexts, CSS rules and sheet (gtk_text.c:649-759), pictures, D-Bus.
- post.c:14-15 is one queue for the process: with several instances a post needs a target (core's decision; report it).

### 3.2 Several windows
New `desktop/host/gtk_windows.c` (add it to `T/desktop/package.blood:10-14` and checks/host.sh's glob already covers `gtk*.c`). `bn_open` stays and becomes "make app + window 0". Suggested calls, to be matched with core's:
```c
uint32_t bn_window_open(uint32_t id, uint32_t parent, uint8_t kind, uint8_t flags, const uint8_t *title, size_t len, double w, double h);
void bn_window_drop(uint32_t id);
```
(or as operations in the stream if core made them so, like `BN_OP_WINDOW`, bn_wire.h:55, :58). Policies (closeOnEscape, closeOnBlur, closeOnPress, parent close) are best decided in the core from events `Close{reason}` / `Blur`, so all hosts share them; the host only does transient_for, modal, show-on-first-frame, filtered decoration layout, input region. If core put them in the host, follow 2.1 exactly.
Per window: install gtk_input's controllers (gtk_input.c:1056-1091) and the signals of gtk.c:305-316 on that window. `push_env` (gtk.c:166-184) per window. The portal's dark preference (gtk.c:222-238) stays process-wide in an own app.
Blocking loop unchanged: `bn_next` returns events of any window.

### 3.3 Embedding
- Host side: the stage is the widget. `bn_app_new_embedded()` makes app + window with `top == NULL`; `bn_widget(handle)` returns the stage as `GtkWidget*`.
- Everything that names `bn_window` must work from the stage: `gtk_widget_get_root(stage)` for focus, clipboard, settings, `is-active`; the surface only after realize (connect scale/state signals on `realize`, drop on `unrealize`; the widget may move to another window).
- Controllers that sit on the window (gtk_input.c:1062-1076: two key controllers, legacy pointer) go on the stage when embedded, so keys arrive only while focus is inside. Then the stage must be focusable and take focus on a press on an empty place; replace `gtk_window_set_focus(win, NULL)` (gtk.c:603, gtk_input.c:120, :727) with "focus the stage" when embedded. Never call `gtk_window_set_focus(NULL)` on a foreign window.
- Tab: our core moves focus itself (`BN_ENV_CORE_KEYS`, gtk.c:172). At the ends it must say so and the host calls `gtk_widget_child_focus(toplevel, GTK_DIR_TAB_FORWARD/BACKWARD)`; needs a core command (core_changes if missing). Entering by Tab: `grab_focus`/`focus` vfunc of the stage asks core for first/last.
- A press outside the stage must close its menus: capture controller on the host's root for presses, plus `is-active` false (2.3).
- Skip when embedded: `name_program`, `bn_before_start` (sets env vars, disables portals: gtk_window.c:46-55), portal dark writing `gtk-application-prefer-dark-theme` (gtk.c:233; use the value only for `BN_ENV_DARK`), window options/title/size operations (ignore `TITLE`, `RESIZE`, `MINIMIZE`, `FULLSCREEN`, `SHOW`, or report them to the host as events), Ctrl+W/Q/F11 (run.blood `window_key`: embedded must not apply them).
- Size: the stage measures minimum 0; `bn_root_resized` (gtk.c:186-194) already reports allocation. Host settings "content height" (report to host) comes from core.
- Stepping: replace the blocking loop by GLib sources in the host: an idle added when something is queued (in `bn_push`), a `g_timeout` for the core's "next wake" (`patience`), the existing tick callback for frames (gtk.c:160-164), and `g_idle_add` from `bn_wake` (any thread). Only one idle pending per app. A widget that is not mapped gets no ticks: the timeout must still fire.
- Re-entrancy: `work_queued` takes the session out of its box (run.blood:145-150); a nested main loop in a host handler (a dialog run from a call) must not step the same app again. Keep a "stepping" flag like `turning` (post.c:71-82).
- Lifetime: `close` from inside the app's own callback must be deferred to an idle; if the host destroys its window first (stage `unrealize`/`destroy`), the handle stays valid and `close` still works; after `close` every call with the handle does nothing. Handles with a generation number, not raw pointers.

Blood side (cite `T/desktop/run.blood` as neighbor):
```
pub struct EmbedOptions { pub locale: str = "" pub text_scale: f64 = 0.0 pub zoom: f64 = 1.0 pub appearance: native.Appearance = .System }
pub fn embed<S: Storable, Msg: Storable>(move state: S, move o: EmbedOptions) -> u64 needs { Host, native.Outside }
pub fn step<S: Storable, Msg: Storable>(app: u64, draw: ..., on: ...) -> f64   // ms until the next wake, negative: none
pub fn unembed<S: Storable, Msg: Storable>(app: u64)
```
An app for a C host is a library: concrete `@export` functions (`counter_new`, `counter_widget` returning the pointer as `u64`, `counter_close`, `counter_send`, setters) calling these generics, built with `blood build examples/embed_gtk --emit cdylib --emit-header counter.h -o libcounter.so` (`$S/blood-src/docs/guide/ffi.md`, "Exports" and "Builds"). Facts from there: `@export` is non-generic, no `fails`, needs only extern services (provide layers inside); buffers are `(ptr, size)`; a trap returns zero and `blood_last_trap_code()` must be checked; call `blood_thread_enter` as the header says. C calling back into Blood needs `@c_fn` (non-generic).
UNVERIFIED and to spike before all else: that a `--emit cdylib` of a package depending on `desktop` compiles `c_sources`, links GTK and lets the host use the pointer; whether C symbols are visible (assume not: go through `@export`); whether two apps' state and `std.hot.box` work when called from a foreign `main`. "Symbols that do not clash": two Blood libraries in one process each carry `bn_*` C code; hidden visibility or `--rt-prefix` (unverified).

### 3.4 Popups
Core/wire (suggestion if core has none): `BN_OP_POPUP {u64 node, u8 on, f32 anchor x,y,w,h, u8 side}`; event `BN_EV_PLACED {node, a x, b y, c w, d h, code side}` -> `Input.Placed`; `Env.room: layout.Size` (0 = stay in window), set from the monitor geometry. Core then skips flip/shift and margin clamping for these (scene.blood `Tie.place` :473-500, `Tie.limit`) and keeps the placed result (2.3 rules).
Components must follow or popups stay small: `T/base/popup.blood` computes room and picks the side from `env.height` (the `below`/`above` lines before the `native.Anchor`), so does `command.blood:124-126`; `menu_panel.blood` places submenus against window bounds (:325). Use room instead of `env.width/height` for anchored panels only (not sheets, dialogs, toasts).

GTK host: do NOT copy nsh's paint-only design. Our views get input through GTK controllers on each view, which never fire for a widget that is painted elsewhere. Instead move the overlay view INTO the popover (`gtk_widget_unparent`, `gtk_popover_set_child`): picking, fields, IM, hover, scrolling then work natively (better than nsh for fields). Spike this first (unverified). What it breaks and must be fixed:
- Sibling order of the stage is used as the layer list: `root_of`, `last_child`, `before`, `top_overlay`, `bn_update_reach`, `bn_is_reached` (gtk_input.c:688-716), `create`/`move_view` which compare `gtk_widget_get_parent` for `after` (gtk.c:366, :400-405), `dump` (gtk.c:715-744), `forget`/`remove_view` (:386-398). Keep an own ordered list of layer roots per window and walk that.
- `on_stage_pressed` x,y are stage coordinates and `gtk_widget_pick` on the stage does not see into a popover reliably: compute from the event's surface as `root_point` does (popup.rs:687-720).
- Popover child of the stage is a native: the allocate loop (gtk_view.c:520-548) skips it; call `gtk_popover_present` there on every allocation, unparent it in dispose (:765).
- Popover must be `can_focus = TRUE` then (nsh sets FALSE because nothing is inside); `autohide` stays FALSE. Check that pressing into it does not make the toplevel inactive (that would close it at once; nsh stops presses on its popups for this reason, L/input.rs popup_event, about :301-350).
- `gtk_widget_compute_bounds(v, stage)` across the popover (probe dump, `is_in_window` gtk_input.c:930, menus of fields, `type_at`, `bn_find` geometry): check, add the surface offset if needed.
- The stage-level gestures and `BN_EV_DISMISS` must still reach (capture controllers on ancestors see events of popover children; nsh relies on that, popup.rs:662-686).
- Overlay without anchor, MODAL centered ones, sheets and toasts stay in the stage. Modal overlay with a popup above: reach rules must count list order.
- RTL: popover direction is LTR for placement, but set the child's direction back to the window's (unverified need).
If reparenting fails in the spike, the fallback is nsh's design with own event dispatch: much larger; report rather than start it.

### 3.5 Input region, dialogs call
- `gtk_windows.c`: `bn_window_pointer(BnWin*, int mode /*0 all, 1 none, 2 box-none*/)`, per 2.2; box-none recompute from the stage's snapshot when `changes` moved or an allocation happened.
- New public header `desktop/host/bn_gtk.h` (no internal types):
```c
GtkWindow *bn_presenting_window(uint32_t window /* of the event or post, 0 = any */);
GtkWidget *bn_node_widget(uint32_t window, uint64_t node); /* NULL if not mounted; do not change or keep it */
```
Implement in gtk_windows.c, use it in `system/host` (report if not yours) and in `examples/own_widget` if it exists by then. Document in docs/ next to the native-code guide.

## 4. Tests worth having

From nsh (input -> expected):
- popup.rs:889-902 `room(176,66,66,44)` = 44; `room(332,66,66,300)` = 200.
- popup.rs:904-925 anchor (100,50,80,30), frame (100,88,120,60), margin 20, bottom -> rect (100,62,80,6), offset (-20,0), no rest; top with frame y -18 -> rect y 62..68; right with frame (184,50), margin 10 -> rect x 106..174, offset (0,-10).
- popup.rs:928-944 anchor (10,754,268,36), top, frames x 10/12/-30 -> no rest, rect.x+offset.x = frame x, rect.y-offset.y = 748.
- popup.rs:946-958 anchor (8,800,200,36), frame y 842, margin 20 -> rect.y+h+off+20 = 842 and rect.y+off-20 = 794.
- popup.rs:961-980 same with margin 37 -> has rest; mirror gives Top with bottom 794; mirror back gives y 842.
- overlay tests N/crates/nsh-core/src/core/tests/windows.rs:1054-1069 and overlay.rs:2562-2566 (beyond-root overlays hear a press beyond only of their own window; core's tests).
- window.rs:3507 close policy: Normal -> Close; closeOnPress false -> Report; closable false -> Ignore.
- window.rs:3522 dialog: not min/max but resizable; popup not maximizable; overlay not movable.
- window.rs:3266, :3281 decoration layout filtering (read the cases there); :3247 mode from flags; :3254 only moves/resizes settle.
- window.rs:3578 stop with open windows leaves no freed child; :3636, :3717, :3737 window hidden until first frame, focus waits; :3861 app shows while one window does; :3892/:3916 frames move to a window that still shows.
- window.rs:4081 box-none region follows moved and added views; :4129 box-none leaves a host window alone, none does not.
- window.rs:4152 Escape: field, dialog, IM composition, closeOnEscape.
- app.rs:1176 host appearance under the app's own; :1254 embedded app opens no toplevel; :1290 embedded has no login item.
- presenting.rs:110-160 node widget at (20,30,120,40) in the root, presenting window = root's window, stray node none, both none outside.

Ours to add:
- Two windows and two embedded instances of the SAME draw function (equal ids): press in one changes only that one; focus, hover, scroll, fields do not leak.
- Remove while open: window dropped with a popup open, a drag under way, IM composing, a queued event; parent dropped with modal child; anchor scrolled out or removed with its popup open; host destroys its window before `close`; `close` from inside an app callback; close twice; call with a dead handle; 1000 open/close rounds under ASan.
- Huge and empty: popup with 10,000 rows (room cut, scrolls), taller than the screen, anchor at all four edges, anchor height 1 and 0, frame 0x0, NaN/inf in anchor or size off the wire, window 0x0 and 30000, embedded widget allocated 0x0, two monitors (not on Xvfb).
- Right to left: menu lines up at the anchor's right edge, submenu opens left, `has_rest` flip in RTL; decoration layout; box-none rectangles mirrored.
- Zoom 0.5 and 3 with a popup open; dark/light override flips while open; scale change.
- Press outside: in the same window, in another window of the app, in the host's own widgets, on the desktop; Escape order with menu in dialog in window with closeOnEscape (menu, then dialog, then window).
- Posts/events from another thread while the app closes.

How to run here: Openbox is at /usr/bin/openbox; checks/window.sh and checks/window.c (a stand-in window manager, :17-73) are the pattern. Xvfb has no compositor, so `is_composited` is false and popups stay inside: either install one (`xcompmgr`/`picom` via apt, allowed by PORTING.md) or let the check own the `_NET_WM_CM_S0` selection as window.c stands in for a window manager (unverified that GTK 4 then reports composited). Test both states. Add an env override only if neither works. Pictures of popups need a whole-screen grab, not a window grab.
C sample `examples/embed_gtk/host.c` as the acceptance test: a GtkPaned with a host button and entry and TWO app views; drive with xdotool: press, type, Tab through host -> app -> host, menu past the window edge, call with answer and failure, event both ways, settings change, close one view and keep the other, quit; run under ASan and `G_DEBUG=fatal-warnings`-like log check as checks/drive.h does.

## 5. Order of work (each lands alone)

1. Spikes (no landing): (a) cdylib from a Blood package with `desktop`, called from a C `main`; (b) a BnView with a field moved into a non-autohide popover on Xvfb with a compositor: type, click, hover, IM, `is-active`.
2. Refactor: `BnApp`/`BnWin`, no behavior change; checks/host.sh passes (3.1). Biggest merge-conflict risk: do it early and land at once.
3. Public header: presenting window and node widget; fix the "first toplevel" assumption in `system` (2.5).
4. Several windows: open/close, parent, modal, first-frame show, header layout, close/Escape/blur, per-window env; example in gallery or counter with two windows.
5. Input regions.
6. Popups: placement functions + nsh's 5 tests, then popover per overlay, then placed feedback and room, then base component changes.
7. Embedding: stage as widget, stepping sources, keys/focus/Tab, process-wide skips.
8. `examples/embed_gtk/` with host.c, header, README, a script in checks/.

## Not possible or not verifiable here
- Wayland compositors: placement, flip/shrink by compositor, `position_x/rect_anchor` there, activation tokens, keyboard focus in popovers without grab, input regions. `checks/wayland.sh` uses labwc only if installed (checks/host.sh); otherwise say "only compiled".
- Window place, level, taskbar, workspaces, largest size, aspect ratio, hidden from capture, backdrops: GTK 4 has no call. Core's list contains them: report "not on Linux".
- Transparency without a compositor; multi-monitor; fractional scale; real IM in a popup; screen reader reading a popover (check the AT-SPI tree with checks/access.py instead).
