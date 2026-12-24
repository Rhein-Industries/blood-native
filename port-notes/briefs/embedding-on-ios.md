# Building plan: embedding on ios (`embedding-on-ios`, wave 6)

Deps of the package: "core: windows, popups, embedding", motion (web/android/apple), "tool: apple packages". Here: Blood + C side with a small
Linux program; UIKit and Swift not. Read by eye only; nothing compiled.
Paths: ours relative to the tree. `nsh:` = nsh's tree. Short: `NS.swift` = nsh:crates/nsh-platform-ios/swift/NativeShell.swift,
`embed.rs`, `view.rs`, `scroll_watch.rs`, `system.rs`, `presenting.rs` = nsh:crates/nsh-platform-ios/src/, `hc.rs` = nsh:crates/nsh-engine/src/host_channel.rs.

## 0. First: what the core dep brought
In the tree read for this plan the core package had NOT landed (no native/host.blood, window.blood, desktop/host/embed.{h,c}).
Its plan (briefs/core-windows-popups-embedding.md, parts 3.4-3.6) proposes exactly these. After merging, `ls` for them. If there: use its
names and limits, build only the iOS face (parts 3.2-3.4 below) and skip 3.1. If not: build 3.1 in mobile/, small enough to be replaced.
"embedding on android and web" is the same machine's sibling and also touches mobile/: agree on names (AppView has `tell`, `setPostListener(of)`,
`setTrapListener`, `close`: mobile/android/java/blood/host/AppView.java:110-242).

## 1. What exists on our side

- Library side: mobile/run.blood `start` :52, `step` :84 / `step_in` :92, `carry_out` :158 (posts go to `native.Outside.send`), `stop` :191, `save`.
  Returns: wait ms, FOREVER -1, OVER -2. Trap recovery: backup per event, `come_back`, 3 in a row (MOST_FAILURES), `StartOptions.recovers`.
  Lives behind a handle, no globals in Blood.
- Host service: mobile/host.blood:5-13 (apply measure want_frame quit keep posted read_post), `Bell` :16, `tell` :24. `Alone.send` DROPS posts (:62): an app's
  `cx.post` cannot reach the host app on iOS today. Android has it: `Host.post` = `bn_post_out` (mobile/android/host.blood:10, run.blood carry_out, jni.c bn_post_out).
- C border: mobile/host/mobile_host.h (bn_app_start/step/save/stop; bn_apply etc; BN_EV_FAILED 201, BN_OVER), no_host.c (weak stubs, includes desktop/host/post.c).
- Posts in: `bn_post` any thread, desktop/host/post.c:17, queue process-global :14-15; app reads `v.post(of)` native/post.blood; delivered only after first draw (run.blood work_off).
- UIKit host: one `BNController` (mobile/ios/uikit_controller.h) a host may present; README says "leave uikit_main.m out". One app per process: globals in
  uikit.m (`bn_stage`, `app`, `views`, events), `shown` and `asked` uikit_controller.m:8-21. State survives the controller going away (dealloc :73-77 closes the stage only).
  Never run on iOS (mobile/ios/README.md); compiled against hand-made declarations (those stubs are not in the tree).
- Tests: mobile/run_tests.blood (posts order :155, outside hears start/posts :184, trap tests :222-266); mobile/checks/{run.sh,steps.c} drive the example library from C.

Feature check (audit re-checked):
| feature | state |
|---|---|
| UIView + view controller | controller only; no UIView |
| start values | only `saved` bytes into `start`; no params |
| events host->app | `bn_post` works from ObjC; no ObjC method |
| calls/posts app->host, answers | missing (posts dropped on iOS) |
| theme | missing (packages/theme can lay tokens over: `Theme.with` theme.blood:138, `Tokens.from_json` :128) |
| language, text size, appearance | no host call; all three have a host-only way (part 3.3) |
| zoom | missing: `Zoom` is app-only (native/zoom.blood:22, surroundings.blood:473) |
| data folder | `appdata.AppDirs.of(id, .Ios, data)` packages/appdata/dirs.blood:79 takes a folder; nothing passes it in |
| cache limits | no disk cache on iOS: images are data: or files, memory NSCache of 256 (desktop/host/appkit_canvas.m:34-56). Nothing to limit |
| links app->host | `open_url` calls UIApplication directly, uikit.m:543 |
| links host->app | missing; `appdata.LinkInbox.receive` link_inbox.blood:82 is the app side |
| failures, host lives on | recovery done; the rest RAISES `BNAppFailed` (uikit.m:155, used :168 and :231) - must not in embedded use |
| status bar, orientations | work only through our BNController (`[shown ...]` uikit_controller.m:225-234); a host's controller gets nothing |
| scroll watch/drive | missing; node names reach the host already: `access.test_id` (node.blood:294, wire.blood:596,613; uikit_access.m:223 sets accessibilityIdentifier) - no wire change |
| system screens at a node | missing |
| sample + guide | missing |

## 2. How nsh behaves

### 2.1 View and life (NS.swift, view.rs, embed.rs)
- `NshAppView: UIView` (:151), `init(frame: = .zero, trace:)`, also from storyboard (:166). Content view fills it, flexible size. Main thread only.
  Destroyed with the view (:179). The view's size is the app's window, laid out again on every bounds change.
- Load again replaces the running app; state reset. `limits`, `handoff`, `grantCapabilities`, `storageDirectory`, `cacheOptions` apply from the NEXT load;
  a change drops the running surface (view.rs:397-404). Locale, appearance, fontScale, uiScale, theme apply at once AND to later loads (view.rs:248-299, set_host).
  `registerFont` also both (view.rs:309).
- Several views = independent apps. (Ours: one; say so.)
- Errors (`onError(String)`, view.rs:326, NS.swift:~200): fatal app errors on main thread; always logged; replaced handler releases the old one once
  (embed.rs tests `an_error_handler_keeps_its_context_until_it_is_dropped`, `replacing_or_clearing_..._releases_it_once`, `..._without_release_still_dispatches`).
  The handler may configure or reload the same view from inside itself (view.rs `load`: state borrow dropped before report). NUL in the message becomes a space.

### 2.2 Start values, events, calls (NS.swift:683-730, hc.rs, nsh:crates/nsh-core/src/host_channel.rs)
- `params: [String: Any]`: read synchronously at start as `host.params`; `{}` if none; a running app keeps what it started with (hc.rs `set_params`).
  Not JSON: a line is printed, nothing changes.
- `send(name, data)` never waits. No app running: kept for the next one. App without a listener for the name: kept until it listens. Limit 256 (MAX_QUEUED_EVENTS
  core :21), oldest dropped and logged. Name 1..256 bytes (MAX_NAME_LEN :28), else error.
- `handle(name, handler)` replaces the old one; on the main thread; `removeHandler`: its calls fail at once, posts dropped silently (debug log).
- Reply: `resolve(value=nil)` / `reject(message)`, once, any thread; a second is ignored; released unanswered -> call fails; `isPost` reply goes nowhere.
  Non-JSON resolve value -> reject "the embedding app's answer is not JSON" (NS.swift ~:480).
- async handler variant: thrown error -> reject(localizedDescription) (NS.swift:~700).
- Calls: default timeout 30 s (core :104; 0 = none), at most 1024 waiting (core :25). Messages (core :45-100): no handler `host.call("x"): the embedding app handles no "x"`;
  timeout `nsh/host: x timed out after 30000 ms`; over limit `host.call("x"): 1024 calls already wait for the embedding app's answers`. A late answer is dropped.
- Events sent on a call's `sender` reach only the app that called, never the next one (hc.rs:772-830). So an answer for an old app must not reach a reloaded one.
- Events sent while an app quits go to the next one, in order (hc.rs Drop for HostAttachment).

### 2.3 Host settings (view.rs:205-299, embed.rs, system.rs)
- appearance: .light/.dark/.unspecified; C values 1/2/anything else = system. An appearance the APP set wins (system.rs:236-240, :253-261; set on the container
  so presented modals follow too).
- locale: `Locale?`, nil = system; `zh_Hans_CN` forms accepted; bad tag -> error. Layout direction stays the system's (docs/dev/embedding.md, unverified here).
- fontScale: relative to 1, nil/0/non-finite = system's (embed.rs nsh_app_set_font_scale). Only texts grow; lengths stay.
- uiScale: default 1, held to 0.5..3, non-finite or <=0 -> 1 (nsh:crates/nsh-core/src/platform.rs clamp_ui_scale ~:772). System UI keeps its size. Ours: `clamp_zoom`
  surroundings.blood:320 has the same rule.
- theme overrides: shadcn file `{"cssVars":{"theme":{},"light":{},"dark":{}}}`; host tokens win over the app's same names, derived ones (`var()`, `calc()`) follow,
  unreadable -> throws and nothing changes, nil restores. In the first frame of later apps (view.rs:283-299, surface.rs:1635).
- storageDirectory: nil = `<Application Support>/nsh/<app id>`, id `default` without one; set = that directory itself (embed.rs:~262-290).
- cacheOptions: location system (Caches/nsh/<id>) | directory | off; images default 256 MiB | maxSize(MiB) | off (NS.swift:~45-95).

### 2.4 Links (NS.swift:727-830, hc.rs:436-470, embed.rs:~1680-1720)
- In: `openURL(url)`; before an app runs, kept and given to the next (view.rs `urls`). The app gets only schemes/links it claims.
- Out: `onOpenURL: (URL) -> Bool`, main thread, asked before the system, only with URLs that passed the URL check and grant. true: app sees opened;
  false / no handler: `UIApplication.open`. nil removes.
- A host passes `openURLContexts`, launch `connectionOptions.urlContexts`, `continue userActivity.webpageURL` (examples/embed-ios/main.swift SceneDelegate).

### 2.5 Status bar and orientations (NS.swift:381-400, system.rs:311-480)
- Class properties, the host returns them from its overrides: `preferredStatusBarStyle`, `prefersStatusBarHidden`, `preferredStatusBarUpdateAnimation`
  (fade or none), `supportedInterfaceOrientations` (nil = controller's own).
- Style "default" follows the APP's appearance: dark -> lightContent, light -> darkContent, none -> default (system.rs:311-320).
- On a change: `setNeedsStatusBarAppearanceUpdate` on the window's root and every presented controller, inside 0.25 s animation if asked (system.rs:339-362).
- Orientations: `setNeedsUpdateOfSupportedInterfaceOrientations` on the same chain. NSH turns the screen back by itself ONLY if the window's root controller
  is its own; "a host app's turns as its controllers say" (system.rs:405-430). So embedded: never call requestGeometryUpdate.
  Watching device orientation starts while a page has a mask, ends when it empties.

### 2.6 Scroll watch (scroll_watch.rs; NS.swift:850-950)
- `watchScroll(name, watcher|nil)`; one watcher per name, kept until replaced; nil stops (no onDetached call).
- Registered after the scroll view exists: `onAttached` at once. Several scroll views of one name: the newest; the older handle is killed and `onDetached`
  then `onAttached`. When the newest goes, the older one is NOT taken up again (`key` :~95, `unkey` :~110).
- onDetached when deleted, name changed/removed, or app stopped. Again `onAttached` with a new handle after reload. Callbacks run outside locks (may re-watch).
- Handle: `isAlive`, `scrollX/Y` = contentOffset + adjustedContentInset.left/top; `contentWidth/Height` = max(contentSize, viewport); viewport = bounds - insets
  (>=0); `contentView` (the scroll view in Rust: `into_super`; nil when dead). Dead handle: reads 0, rest does nothing.
- `scrollBy(dx,dy,animated)`: x clamped to [-inset.left, max(content.w + inset.right - bounds.w, -inset.left)], y likewise; `setContentOffset:animated:`;
  the app's onScroll hears it.
- `stopScrolling`: setContentOffset(current, NO); if it was decelerating, tell the app it stopped.
- `onScroll(x,y,dx,dy)` only when offset changed (delta positive = content moved left/up); `onContentSizeChange(w,h)` only when size changed, without a scroll.
  Each returns a remover; adding to a dead handle returns id 0; listeners cleared at death; a listener may scroll or remove itself (list copied first).

### 2.7 Presenting (presenting.rs, website/docs/ios.md "Presenting from Rust")
- controller = top presented one of the window of the app's view (skip one being dismissed, system.rs:487-497), else of the key window of any scene; nil if none.
- view of node: the UIView of that element; nil when not there or while changes are being applied; may have no window. For anchoring only: never modify it.

## 3. Form in our library

### 3.1 Channel (only if the core dep did not bring it)
Keep the call logic in portable C so Linux tests it: new mobile/host/embed.h + embed.c (compiled into the iOS host and into the Linux program).
  state: handlers by name, pending calls {serial, app generation, id, deadline}, limits 256 name bytes / 1024 calls / 30000 ms; no clock inside: `now` is passed in.
  `bn_embed_out(e, of, of_len, bytes, len, now)` (from bn_post_out), `bn_embed_answer(e, serial, ok, data, len)`, `bn_embed_expire(e, now) -> next deadline`,
  `bn_embed_reset(e)` (generation++; answers of the old app are dropped), `bn_embed_send(e, name, data)` = `bn_post`.
Blood side, new mobile/channel.blood (neighbour native/post.blood; names are suggestions):
  `pub fn call<Msg>(mut cx: native.Cx<Msg>, name: str, id: u64, data: str)`  -> post of="blood.call", bytes [u64 id LE][u32 n][name][data]
  `pub fn answer<Msg>(v: native.View<Msg>) -> Option<Answer>` with `pub struct Answer { pub id: u64, pub result: Result<str, str> }` (of="blood.answer")
  events: host `bn_post(name, data)` -> app `v.post(name)`; app posts: `cx.post(name, bytes)` -> handler of `name`. Reserve names starting "blood.".
  Add `fn post(of: [u8], bytes: [u8]) = "bn_post_out"` to mobile.Host (same as android.Host), call it in `Alone.send`; weak `bn_post_out` in no_host.c;
  declare in mobile_host.h; steps.c and uikit define it. Check the `Echo` test (run_tests.blood:170-196) still holds: it provides its own Outside.
State the differences in the README: data is bytes (JSON by convention); an event nobody reads with `v.post` in the draw that gets it is LOST (nsh keeps it
until a listener) unless the core dep added a kept queue.
Host callbacks run inside `bn_app_step` (from bn_post_out): copy the bytes and `dispatch_async` to main; never call an export from inside
(mobile_host.h:4-5). `bn_post` from there is fine (queue).

Start values: an export `bn_app_start_with(saved: [u8], params: [u8]) -> u64` in the app's exports file; the app builds its State from params
(`mobile.start` already takes a state). ObjC takes it as a weak symbol, else `bn_app_start`. A post cannot do this: posts arrive after the first draw.
If the core has `View.host_params`, use that instead.

### 3.2 The view (mobile/ios/uikit_embed.{h,m}, new)
Write it in Objective-C with `NS_SWIFT_NAME` / `NS_ASSUME_NONNULL`, imported by a bridging header (and a module.modulemap). No Swift wrapper to maintain
that cannot be compiled here; the sample's main.swift is the only Swift. (Deviation from nsh, say so.)
    @interface BNAppView : UIView          // NS_SWIFT_NAME(BloodAppView)
    - initWithFrame:params:(NSData *)saved:(NSData *)          - (void)reload   - (void)close   @property state
    - (void)send:(NSString *)name data:(NSData *)               - (BOOL)openURL:(NSURL *)
    - (void)handle:(NSString *)name with:(void (^)(NSData *, BNReply *))   - (void)removeHandler:
    @property onError (BOOL fatal, NSString *), onQuit, onTitle, onOpenURL (BOOL (^)(NSURL *))
    @property appearance, locale, fontScale, themeJSON, uiScale, dataDirectory
    + preferredStatusBarStyle / prefersStatusBarHidden / preferredStatusBarUpdateAnimation / supportedInterfaceOrientations
    - presentingController, - viewForName:(NSString *), - viewForNode:(uint64_t), - watchScroll:watcher:
    @interface BNAppController : UIViewController   // holds one BNAppView, forwards the four status/orientation overrides
`BNReply`: resolve:/reject:, any thread (hop to main), once; `dealloc` unanswered -> reject (that is Swift's deinit rule).
Move out of BNController into the view: the notification observers and `registerForTraitChanges` (uikit_controller.m:38-66; UIView has the same
`registerForTraitChanges:`), keyboard following (:108-140, `self.view` -> self), `bn_begin` on `didMoveToWindow`. BNController then = a controller around the
view, so uikit_main.m keeps working (standalone: keep the old life rule, app survives the view; embedded: dealloc/close calls `bn_app_stop`).
Set `clipsToBounds` on the view: keyboard_covers moves `bn_stage.bounds.origin` (uikit_scroll.m move_up), which would draw outside.
Second BNAppView while one is attached: refuse with onError ("one app per library"), do not let `bn_begin` steal the stage silently (uikit.m:397 closes the old one).
Host events before the view is in a window: `bn_push` drops events while `!bn_stage` (uikit.m:88), but `bn_post` queues them: use posts. openURL before start: a post, so also kept.
`close`/dealloc: stop timer and display link, `bn_close_stage`, `bn_app_stop`, reject nothing (app gone), `bn_embed_reset`, reset `asked`, `told`, `back`.
Posts left in post.c's queue go to the next app (that is nsh's rule for events) - but drop queued "blood.answer" ones (generation in the payload or drain).

Failures (uikit.m:147-258). Embedded mode replaces `give_up_on`: over = YES, `clear_stage`, `bn_app_stop`, then `onError(YES, why)` via dispatch_async;
never raise, host lives. A recovered trap (`recover`) -> `onError(NO, why)` once. `failure()` also belongs after bn_app_start(_with) and bn_app_save.
Trap during `recover`'s own step, OVER, and recovers=false all end in the same fatal path. `bn_app_step` must not be called again after it.
`- reload` = close + start, works after a fatal error (bn_begin already restarts when `over`, :397).
Standalone (BNScene) keeps raising. Note uikit.m:360: coming to the front with `over` set restarts the app by itself; embedded, only after quit if at all, never
after a fatal error (the host calls `reload`).
Quit: `bn_quit` (:260) -> onQuit, deferred; the host removes the view; never exit.
Title: `bn_set_title` writes the HOST's windowScene (uikit_controller.m:224) - embedded: call onTitle only.
Appearance, `dress:` (:159-166) touches the window if we are root - embedded: stage only.

### 3.3 Host settings (mostly host-only)
- appearance: `self.overrideUserInterfaceStyle` on BNAppView; the app's `cx.appearance` goes on the STAGE (child), so app wins by UIKit inheritance; unspecified
  inherits the outer one. `bn_surroundings_changed` follows from the trait observer -> BN_ENV_DARK. Reapply `asked.style` to a new stage.
- locale: replace `NSLocale.preferredLanguages` at uikit.m:354, uikit_system.m:90, uikit_access.m:94 by one `bn_languages()`; turn `_` into `-`;
  then `bn_push_language` + `bn_push_facts`. nil restores.
- text size: replace the "text_scale" value (uikit_system.m:97, body/17) with the host's when set, then `bn_push_facts` (core grows texts, bn_wire.h:866).
  An app's own `cx.text_scale` still wins (surroundings.blood:358).
- zoom: needs core: fact "zoom" -> `Fact.Zoom(f64)` in `fact_of` (surroundings.blood:586) with `same_kind`, stored apart from the app's zoom; precedence
  app's `cx.zoom` over host's, clamp_zoom. Own commit, report as core_changes. (How nsh combines app zoom and uiScale: not verified.)
- theme: the core does not know themes (native has no `packages/theme` dep; colors are `v.colors()` / `use_colors` view.blood:215-219). Smallest honest way:
  host posts "blood.theme" = file text; helper in the APP (`theme.Theme.with(tokens)` -> `palette(.Dark|.Light)` -> `use_colors`), kept in State; the sample shows it.
  That is app cooperation, nsh needs none: report as a gap, or use the core dep's way if it has one. Validate JSON in the host so bad files error early.
  In the first frame only via params.
- data folder: put `dataDirectory` (default `<Application Support>/<bundle id>`) into params; app passes it to `AppDirs.of(id, .Ios, .Some(dir))`
  inside `provide { std.sys.SystemEnv, ... }` as mobile/android/example/main.blood does in start. No cache option: say why (no disk cache).
- fonts registration (`registerFont`) is not in the goal list; CoreText registration would do it (unverified); skip unless cheap.

### 3.4 Status bar, orientations, links, presenting, scroll
- `asked` must be written even with no controller: make `fill:`, `bar:`, `turn:` plain functions that store, then update. For a host's controller: from
  `bn_stage.window.rootViewController` walk presented ones: setNeedsStatusBarAppearanceUpdate, setNeedsUpdateOfSupportedInterfaceOrientations.
  Embedded: no requestGeometryUpdate, no window override. Keep the wire->UIKit landscape swap (uikit_controller.m:231-234). Style default maps to
  asked.style as 2.5. Hidden = `full || hides` (:136).
- links out: `open_url` (uikit.m:543) asks `onOpenURL` first (URL already passed `may_open`, native/event.blood:420); dispatch_async, as it runs inside bn_apply.
  In: post "blood.link" = URL bytes; app: `if v.post("blood.link") is .Some(p)` -> `LinkInbox.receive` (claims filter, link_inbox.blood:82).
  Give it a helper `mobile.link(v) -> Option<str>`.
- presenting: `bn_find(id)` gives the view (nil while `bn_applying`); name -> search views for `accessibilityIdentifier`, newest `born`. Controller as 2.7.
  An app asks for a system screen with a post carrying the id (`v.next_id(key)` / `native.id(path)`) as 8 bytes LE.
- scroll (new mobile/ios/uikit_watch.m): names = `test_id` (app: `v.describe("list") { mut a => a.test_id = "page" }`). Re-evaluate at the end of `bn_apply`
  (after all ops: names set, removed), in `clear_stage` (all detach, includes trap recovery) and on watch. Keep registry outside the stage so watchers survive reload.
  `scrolled` hooks scrollViewDidScroll (uikit_scroll.m:38); size changes in `bn_place_scroll` (contentSize set ~:135). scrollBy must also zero `v->glide_since`
  (else a running smooth scroll overwrites it); stopScrolling likewise. `contentView` = `v->holder` (positions relative to it; nsh returns the scroll view - note it).
  Our keyboard cover sets `contentInset.bottom`, which enters viewport and clamp.

### 3.5 Sample and guide
examples/embed_ios/ (new; workspace picks up `examples/*`): package.blood like mobile/ios/example/package.blood (deps native, mobile allow_ffi, layout, style,
theme; `ffi: Ffi { symbols: ["bn_*"] }`), main.blood (params name, call "time", post "tapped", event "message", link, theme, scroll named "page", data dir,
exports incl. start_with), tests, host/main.swift (port of nsh:examples/embed-ios/main.swift: header with Reload, Send, Brand, Top; offset label),
project.yml (copy mobile/ios/example/project.yml; source paths change), Info.plist (no BNScene), README.md = the guide (table of members, what differs).
It must build on Linux (no_host.c). Add a paragraph to mobile/ios/README.md "To show the app inside another one" (now wrong).

## 4. Tests worth having
From nsh:
- nsh:crates/nsh-testing/tests/testing/embedding/App.test.tsx:3 params "Ada" -> "Hello, Ada"; send message{text:"hi"} -> "message hi".
- same :10 no params -> "guest". :15 handlers answer "answer Ada 7" / fixed "Grace"; throwing handler -> "failed offline"; no handler ->
  `failed host.call("nobody"): the embedding app handles no "nobody"`; post recorded once, not answered.
- same :45 forty calls in a row each answered. :58 URLs opened are handed out in order (https, mailto). :67 open failure reports not opened (ours has no result).
- host/Host.test.tsx:32 events sent before start arrive in order; :49 no answer: nothing at 900 ms, failed by 1100 ms with a 1000 ms limit (use passed-in clock).
- embed.rs tests: error handler released exactly once on replace/clear; message with NUL -> space.
- hc.rs tests (~:1030-1316, not opened): queue keeps newest 256; a caller's events never reach the next app.
Ours, Linux (extend mobile/run_tests.blood and a new C program next to mobile/checks/steps.c, e.g. mobile/checks/embed.c):
- post out reaches `bn_post_out` with name and bytes; call -> answer -> app state; reject; timeout at 29999 vs 30000; 1025th call refused; unknown serial,
  double answer, answer after reset all ignored; name of 0 and 257 bytes; empty and 16 MB data; non-UTF-8 name; truncated "blood.call" payload (0..len).
- start_with: empty, garbage, huge params do not trap. Two apps via two handles with the sample: one traps, the other goes on. Step after stop returns at once.
- trap on a post: the post is gone, app restored, `on_failure` heard; fourth in a row -> OVER, host program does not abort.
Attacks only a device can do (list in README as unverified): view removed while the keyboard is up / a call pending / a fling / an overlay or system screen
open; `close` from inside a handler, onError or onOpenURL; watcher that replaces itself in onAttached; two BNAppViews; right-to-left host (scroll x from the
left, swipe back edge); host view not full screen (safe area of the VIEW: `bn_stage.safeAreaInsets` already does that; keyboard overlap via `covered`); rotation
with host's own mask; nil locale after a set; NaN fontScale/uiScale.

## 5. Order of work (each lands alone)
1. `bn_post_out` in mobile.Host + Alone + no_host.c + header + steps.c; Blood channel helpers (or adopt core's); rig-free tests in run_tests.blood.
2. embed.c/h (calls, timeout, limits, reset) with the C program on Linux, driven against the sample's library; `bn_app_start_with`.
3. Sample package examples/embed_ios (Blood part + tests), theme helper, link helper; core zoom fact in its own commit.
4. BNAppView/BNAppController (move from BNController), failures without raising, quit/title/link hooks, BNReply.
5. Host settings (appearance, locale, text size, zoom, data folder); status bar and orientations for the host's controller.
6. Presenting and view-of-node; scroll watch.
7. main.swift, project files, guide, README of mobile/ios.

Not possible / not verifiable here: no Xcode, UIKit, Swift. Steps 4-6 can at best be type-checked against hand-made declarations (the earlier stubs are not
in the tree; extend or rewrite them) and must be committed as "compiled against stand-ins only" or "only read". Never run: the view in a host's hierarchy,
status bar/rotation, trait inheritance for appearance, presenting, UIScrollView behaviour, Swift import names, project.yml, `xcodegen`.
Two Blood libraries in one app would clash on `bn_*`/runtime symbols (nsh exports only `_nsh_*`); `--rt-prefix` not tried: document "one".

## Open questions for the builder
1. Theme: app-cooperation helper (3.3) or a core change that lays host tokens over `v.colors()`?
2. `test_id` doubles as the native name (nsh keeps `nativeID` apart from `testID`): acceptable, or a new Access field + wire bit?
3. ObjC instead of a Swift module: acceptable? (Goal says "through Objective-C and Swift".)
4. Embedded view deallocated: end the app (nsh) - while standalone keeps it. Confirm the two rules.
5. nsh keeps an event until the app listens; our posts do not. Core's job; if it did not, add a kept queue in mobile or document.
6. JSON: hosts get bytes; no typed values. nsh's "not JSON" errors then do not exist.
