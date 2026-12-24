# Building plan: embedding on android and web

Wave 6. Touches `mobile/android/`, `web/`, `examples/embed_android/` (new), `examples/embed_web/` (new).
Depends on "core: windows, popups, embedding" and "motion on web, android, apple".
Read with `briefs/core-windows-popups-embedding.md` (below "CB"): section 2.5 (host rules and limits), 3.4 (host channel),
3.6 (host settings), 3.7 (focus). None of that core work was in the read tree (no `host_call`/`host_params` in `native/*.blood`).

Short names: `AV` = mobile/android/java/blood/host/AppView.java. `NV` = nsh:crates/nsh-platform-android/java/com/longbridge/nsh/NshView.java.
`MH` = the same folder's ModalHost.java. `JS` = nsh:crates/nsh-platform-web/web/nsh.js. `T` = the same folder's nsh.test.mjs.
`WD`/`AD`/`ED` = nsh:website/docs/web.md, android.md, embedding.md. Nothing here was compiled or run. "Unverified" = not opened or checked.

## 1. What we have

### Android
- `AppView` is a public `ViewGroup` (AV:53, constructor AV:84-100). It goes into a layout. It is only ever tested as `AppActivity`'s whole window (checks/java/blood/host/Stage.java).
- Host to app: `tell(of, bytes)`, any thread, dropped if closed (AV:148). App to host: `setPostListener`/`post`, delivered on a later UI turn, warns if nobody listens (AV:517-522). Tests: checks/java/blood/host/PartsTest.java:584-587.
- Start bytes and save: `NativeProgram.load(context, library, saved)` (NativeProgram.java:25-27), `save()`, `handle()`. Exports side: mobile/android/run.blood:44-85 (`StartOptions`, `start`, `peek`, `tend`).
- Safe area is already measured per view (SafeArea.java); the app chooses to be kept clear (default) or told the insets (AV:299-319, `if (!avoids)`).
- Text size is a fact from `config.fontScale` (Surroundings.java:31); language is pushed at start from `config.getLocales()` (AV:321-328).
- Android library module `com.android.library`, minSdk 28, arm64 only, consumer keep rules (build.gradle, proguard.pro, README.md). No AAR is built by a tool; that is "tool: android packages" (briefs/tool-android-packages.md:160).
- Core can already take `Cx.zoom/text_scale/appearance` (native/zoom.blood:17-29) and `Cx.add_font(path)` (native/event.blood:447, GTK only so far; `BN_OP_FONT`, desktop/host/bn_wire.h:56, :1046).

### Not in place (checked)
- Embedded view acts on the host activity: `quit()` calls `activity.finish()` (AV:547-550), `TITLE` sets the activity title (AV:751), bar icon colors are set on every overlay change (AV:943), `STATUS_BAR` (AV:805-810), orientations (AV:811), fullscreen (AV:771), minimize (AV:767).
- Focus is taken on attach: `if (!isInTouchMode() || findFocus() == null) requestFocus();` (AV:971). `findFocus()` looks only inside this view, so in touch mode it is almost always true.
- One library per process: `bn_jni_load` registers its natives on the one class `blood/host/NativeProgram` (mobile/android/host/jni.c:186-209). A second library's registration replaces the first's.
- `setFolders` uses `setenv`, process-wide (NativeProgram.java:38-41, jni.c:126-138).
- No host setters for theme, locale, text size, zoom, fonts, safe area, links; no scroll handle (`Scrolling` is package-private); overlays are children of `AppView`, cut off by it.
- No example, no guide.

### Web
- Present: `run(source, root, options)` (web/js/native.js:487-530): `onQuit`, `onError`, `onTitle`, `onResize`, `onMessage`, `theme`, `id`, `imports`, `embedded`, `selection`, `notices`, `words`, `signal`; one app per element; several apps per page, shadow roots (checks/run.cjs:1204 `checkTwo`); `app.close()`; `app.send(name, data)` (:351); Tab leaves and enters (guards, web/js/input.js:80, :661); hidden/scaled hosts (run.cjs:1116 `checkEmbedded`).
- `embedded` default is "root does not fill the window, or we are in a frame" (native.js:76, :548-551). This is better than nsh's frame-only rule. Keep it.
- Missing: start params, idiom/device option, zoom, history, asset lookup, fonts, dialogs over the page or out of an iframe. No use of the History API anywhere in web/js. Images are loaded with the app's URL as it is (images.js:30, view.js:386).
- Defect for embedding: without `onTitle`, an embedded app renames the host page (`document.title`, native.js:416-419).

## 2. How nsh behaves, and what to build

### 2.1 View in a layout, host left alone
- Focus (NV:173-178): request focus only if `hasWindowFocus() && !isInTouchMode() && getRootView().findFocus() == null`. Called on attach (NV:1559-1594), on window focus gain (NV:158-170) and on leaving touch mode. A host dialog closing must not move the host's scroll; an already focused host input keeps its keys; the first hardware key fills an empty focus path.
- Test of this: nsh:crates/nsh-platform-android/tests/java/com/longbridge/nsh/EmbeddedFocusRegression.java (view partly visible in a ScrollView: no focus, no `requestChildFocus`, same scrollY after a dialog; Tab then reaches the view; a focused EditText gets `a`; D-pad Down from a control above goes into the field below).
- System bars (NV:366): only standalone activities call `ownSystemBars()`. Embedded, the bars are the host's; they change only if the app asks for a status bar style (nsh Mounter.java:122-127).
- Quit/exit (NV:1615-1622): nsh's `exitApp()` does what back would have done without the app (`activity.onBackPressed()`). CB asks that `quit` end the app, never the host, and tell the host.
- Title: CB: left to the host, reported.
- Back: `handleBack()` returns whether the app took it; the view registers a system callback only while the app wants back (AD "Activity setup", about :600-630). Ours: `back()` in AV exists and Android 13 listening is per view; document what a host activity must forward below API 33.
- Activity setup to document (AD:600-625): `configChanges="orientation|screenSize|screenLayout|smallestScreenSize|keyboard|keyboardHidden|navigation|uiMode|density|fontScale|locale|layoutDirection"`, `windowSoftInputMode` unset or `adjustResize`, call `close()` in `onDestroy`.
- Read at start (EmbeddedEnvironmentRegression.java): a view added to an already laid out window reads OS, API level and phone/pad (>= 600 dp smallest width) correctly at start.

### 2.2 Several libraries in one process
nsh has one library and many independent views. Ours must allow one app per `.so`, several `.so`.
- Blocker is the single-class `RegisterNatives`. Recommended: each library's `bn_jni_load` passes Java a pointer to a static table `{version, set_environment, start, step, save, stop}` (static call `NativeProgram.register(long)`), and the natives take that pointer first. Then whichever library registered the natives last, the call goes through the right library's functions, `methods` and thread-local `now` (jni.c:52-56). `NativeProgram.load` holds a lock, keeps `name -> table` (a second `loadLibrary` does not run `JNI_OnLoad` again). Android never unloads, so pointers stay valid. The app's `main.blood` exports do not change.
- Unverified and to be tested by building two libraries: symbol clashes of two Blood runtimes (`--rt-prefix`, blood-src/docs/guide/ffi.md:50), interposition of the WEAK `bn_app_*` (jni.c:40; consider hidden visibility or `-Bsymbolic`), both `bn_log_open` redirecting the same descriptors.
- Folders: give one process-wide value. Distinct apps in one process need their own names under it; check how packages/appdata/dirs.blood builds the path before adding a per-view directory.

### 2.3 Host settings (public Java on `AppView`, UI thread unless said)
| nsh | rule | our form |
|---|---|---|
| `setLocale(Locale)` NV:471 | null = system; applies at once and to later apps; direction of layout stays the system's | keep field; push `Events.LOCALE` and the `languages` fact |
| `setFontScale(float)` NV:484 | 0 (or infinite) = system; only texts grow | field used in the `text_scale` fact (Surroundings.java:31). App's own `Cx.text_scale` wins (core) |
| `setUiScale(float)` NV:501 | default 1, held to 0.5..3, non-finite or <= 0 is 1; everything grows, app lays out smaller; keeps state, focus, scroll; with font scale text grows by both | CB 3.6 `zoom` fact (core divides width and insets, surroundings.blood:320-335). Scaling `Units.density` (Units.java:27, final) instead would need new views |
| `setAdditionalSafeAreaInsets(l,t,r,b)` px NV:520 | negatives 0; added to bar insets; keyboard still measured from the view edge; all 0 removes | add in `tellEnv`. Order on our wire is top,right,bottom,left,keyboard in points (AV:312). With `avoids` true the area is empty today: send the host's part anyway, or the content cannot scroll under the host's tab bar |
| `setThemeOverrides(String)` NV:425 | theme file (shadcn `cssVars` with `theme`/`light`/`dark`); host tokens win over same names, others stay; a `light`-only color is also dark; `dark`-only keeps app's light; bad file throws `IllegalArgumentException` and changes nothing; null restores; applies at once and in first frame of later apps | `Tokens.from_json` + `Theme.with` (packages/theme/theme.blood:128-138) do exactly this. See question 1 |
| `registerFont(byte[])` NV:443 | TTF/OTF/WOFF/WOFF2; before or after load; same file twice is a no-op; not a font throws; apps name the family | see below |
| `setStorageDirectory(File)` AD "NshView" table (:246) | null = `<files>/nsh/<app id>`, for apps loaded next | before load only, `data_dir` of CB 3.6; else per 2.2 |
| `setOpenUrlHandler` NV:859, :72-89 | UI thread, synchronous `boolean openUrl(url)`; true: host took it, app sees opened; false: `ACTION_VIEW`; only URLs that passed the check; null restores | in `case Wire.OPEN_URL` (AV:764) ask first. Core already filters (`admit_open_url`, event.blood:412). The `system.Ask.OpenUrl` answer path on Android must report opened too (unverified) |

Fonts: the host draws with `Typeface`, which gives no family name and does not read WOFF. `registerFont` needs either a name-table reader for TTF/OTF (write bytes to a cache file, `new Typeface.Builder(file)`), or the signature `registerFont(String family, byte[])`. Register into the process-wide `families` of Fonts.java (or per view), then raise the fonts counter that goes into ENV so text is measured again. "android: looks and own views" also raises that counter for `BN_OP_FONT` (briefs/android-looks-and-own-views.md:209): share one counter.

### 2.4 Start values, events, calls
Semantics and limits are CB 2.5 and are the core's job: params read once, `{}` if none; events kept until a listener asks, 256 queued, oldest dropped, waiting for the next app when none runs; names non-empty, <= 256 bytes; at most 1024 calls waiting; 30 s default, 0 none; no handler fails at once with `the embedding app handles no "<name>"`; data is JSON text.
Java form, following NV:785-870 and NshHostReply.java:
```java
boolean setParams(String json);                  // apps loaded next; false if not a JSON object (NV:785)
boolean send(String name, String json);          // any thread, never waits; false if closed or name/data invalid (NV:801)
void handle(String name, HostHandler handler);   // UI thread; null removes; calls and posts (NV:844, :931-943)
interface HostHandler { void handle(String json, HostReply reply); }
final class HostReply { boolean isPost(); void resolve(String json); void reject(String message); }
```
`HostReply` answers once, from any thread; later answers are ignored; a reply collected unanswered fails the call; a null reject message is `""`. Keep `tell`/`setPostListener` as the raw layer: the channel is a post with `of = "host"` (CB 3.4) framed by name, id and data.
Web form: `run` options `params` (object) and `host: { call(name, args), post?(name, args) }`, `app.hostEvent(name, payload)` (WD:456; JS:12639). Rules from nsh: `call` returns a value or promise; throw/rejection fails the app's call with its message; a post without `post` goes to `call` and its result stays with the page; non-JSON result or payload is an error (`hostEvent` throws); events sent before the app runs are delivered in order. Ours creates `app` only when `run` resolves, so early events need either a `ready` callback or an `events` queue in options.
Work from other threads and the loop: for-others.md says the Android host should run a loop with `work.Desk`; `send` from a thread depends on that or on the Java `handler.post` AV:148 already uses (enough for Java threads).

### 2.5 Following a scroll view (Android)
nsh (NV:747-771, AD:317-360, NshScrollHandle.java, NshScrollListener): `watchScroll(nativeId, watcher|null)`; one watcher per id; with several equal ids the newest; `onAttached(handle)` at once if it exists, again with a new handle after replace or reload; `onDetached()` on delete, id change or stop. Handle: `isAlive`, `getScrollX/Y`, `getContentWidth/Height` (>= viewport), `getViewportWidth/Height`, `getContentView`, `scrollBy(dx, dy, animated)` clamped to the range and heard by the app's scroll handler, `stopScrolling`, add/remove listener (once each). Pixels. Dead handle reads 0 and does nothing. Listener `onScroll(x, y, dx, dy)` in the frame of the scroll, positive dy = content moved up; `onContentSizeChange(w, h)`.
Ours: our id is `test_id` (native/node.blood:294), which already reaches Java (Access.java:63, :125, :286) - keep it on the node. Expose a public `ScrollHandle` over `NodeView` + `Scrolling` (`maxX/maxY/to/stop/glideTo`; scroll callback NodeView.java:652). `Scrolling.to` returns early when nothing moves, which gives the clamp. Check that the access op arrives when no screen reader runs (unverified).

### 2.6 Dialogs in their own windows
nsh (MH:195-254): `Dialog` with `Theme_DeviceDefault_Light_NoActionBar`, MATCH_PARENT both ways, transparent background, window animations 0, `SOFT_INPUT_ADJUST_RESIZE`, draws system bar backgrounds, no navigation contrast on API 29+, `setCancelable(false)`. Back/Escape (MH:439-456): act on release; `requestClose("cancel")`, and dismiss if `closeOnEscape` (default true). Dialog window takes the activity's bar icon colors (about MH:403); exit 250 ms (MH:662); the dialog's keyboard height is reported (MH:824) and 0 on dismiss (MH:626); it is re-shown after activity recreation (MH:277-298).
Ours: core lays every overlay out inside the one size the host gives. A dialog larger than the view needs the core to know the window rect besides the view rect (CB 3.3 proposes a per-overlay "room"; a modal layer needs the same). Once it does: a `Dialog` window hosting that overlay's `NodeView` tree, with keys, touch, back and accessibility routed to `AppView`'s handlers. Without the core part, do not do this step; document that dialogs cover the view.

### 2.7 App inside a native element of another
nsh Rust hosts have `AppView` inside a native component (nsh:crates/nsh-platform-android/src/view.rs, doc at :80-85; test tests/app-view: greet call answers, locale fr-FR, fontScale 1.5, extra bottom 24 read back, app stops ticking when removed). Ours: nested `AppView` as a native view type of the outer app, which needs the native element kind (native/node.blood:6 has none) from "core: looks, texts, pictures, native elements" and the registration suggested in android-looks-and-own-views.md:213-219. After that: the factory makes an `AppView`, props are bytes sent with `tell`, its posts go to the outer app, removal calls `close()`. Works only with 2.2 if the inner app is another library; the same library twice is two `bn_app_start` handles.

### 2.8 Web options
| nsh (WD:400-437) | rule | our form |
|---|---|---|
| `idiom` "phone"/"pad"/"desktop" | forced; else desktop = fine hovering pointer and container >= 600 wide | option `device`, sent as `Fact.Device` |
| `uiScale` 0.5..3, default 1; `setUiScale` | container is the window, app sees it divided by the scale | `options.uiScale`, `app.setUiScale`, the `zoom` fact of CB 3.6 (not CSS zoom) |
| `history` | pages and dialogs are browser history entries; default only when the app is the page | see question 2 |
| `assetBase` (default "./", resolved against `baseURL` = page URL at start), `assets` map, `readAsset(uri)` | `asset:/p` -> `assets[p]` else `assetBase + p` with leading slashes stripped; data:/other schemes unchanged; relative against `baseURL` (JS:3816-3831) | `options.assets` (map or function `(uri) => url`), `options.assetBase`, one `asset(uri)` used by images.js:30, view.js:386, fonts and media |
| `dark`, `setDark` | force, else follow system | have `theme` and `setAppearance` |
| `dialogs: "viewport"`, `overlays: "viewport"` | top layer (`popover="manual"`), Chrome 114, Safari 17, Firefox 125; else stays in container with `console.warn` (JS:2072-2081) | below |
| `embedded` | swipes the app does not take scroll the page; page keeps overscroll; no media session | have |
Also: host page title untouched by default when `!full`.

Viewport dialogs (WD:428): the app keeps the container as its window, but the dialog lays out at the window's size and safe area, slides in from the window's bottom edge, covers the whole page, wheel over it does not scroll the page; alerts stay above dialogs; popups move with the page and close on a press anywhere outside. Ours: same core need as 2.6 (window rect around the view, so overlays can have negative origin); then put `popover="manual"` + `position:fixed` on top-level overlay elements (they are `.bn-stage` children, view.js `overlays()` :94, `shutOut` :119) and translate by the root's rect.
Note that moving a popover in the DOM takes it out of the top layer (T:4026 fixture): re-show after `insert`/`move`.

Out of an iframe (JS:1819-1846, frameViewport :1892-1950): `hostPlayerFrame(frame)` returns `disconnect()`. The child posts `{type: "nsh:viewport", colorScheme}` with a `MessagePort`; the parent accepts only `event.source === frame.contentWindow`, lifts the iframe (popover, fixed, full window, transparent, parent's color scheme), makes the rest of the page `inert` and `overflow: hidden`, answers the rect or `{error}`; `"release"` restores style, popover, focus; counted leases; all released on frame `load` or removal. Same-origin: no registration, walks up the chain. Cross-origin without a host: stays in the document and warns (WD:435-452). Ours: `web/js/frame.js`, export `hostFrame(iframe)`, message type `bn:viewport`.
iframe guide: `<iframe src=... style="width:390px;height:844px;border:0">`, its size is the app's window (WD:303-309).

## 3. Names and files
- Java: `AppView.setEmbedded` is better as a default: a view created by a host is embedded; `AppActivity` calls a package-private `ownsActivity()` (nsh NV:366). Embedded: no finish, no title, no bar colors unless the app asked for STATUS_BAR, no orientation change (question 3). Add `setHostListener(HostListener { default void onQuit(); default void onTitle(String); default boolean openUrl(String); default void onError(String) })`; keep `setTrapListener`.
- New: `HostHandler.java`, `HostReply.java`, `ScrollHandle.java`, `ScrollWatcher.java`, `ScrollListener.java`; keep rules for any of them that native code names (none should).
- Core side (CB 3.4/3.6, not ours): `native/host.blood`; facts `zoom`, `theme`, `data_dir`. Settings go to the app as facts/posts, so no new wire ops except what 2.6 needs.
- Web: `web/js/native.js` options and `App` methods `setUiScale`, `hostEvent`; `web/js/frame.js`; `web/page.blood` only if the channel needs imports (neighbour `request`/`post`). `build.sh` must copy a new file.
- Examples: `examples/embed_android/` (Gradle app, `main.blood` app side, `README.md`) and `examples/embed_web/` (host page + iframe page). nsh has no embed-web example; model it on the Android one.

The Android sample to copy (nsh:examples/embed-android, MainActivity.java and README.md): vertical LinearLayout, padding 20/48/20/20 dp, white; title "Native host app" 24sp; buttons "Reload", "Send a message" (event `message` `{text: "Hello from Android at <time>"}`), "Brand" (toggle overrides: radius 1rem, light primary #e11d48 on #ffffff, dark #fb7185 on #1c1917; off = null); "loaded N×"; "the app's page: X of Y dp scrolled" from `watchScroll("embedded.scroll")`, "the app's page is gone" on detach; "Back to top" (`stopScrolling`, `scrollBy(0, -y, true)`); app in a 2dp #8250df bordered frame; params `{user: "Ada"}`; `handle("time")` answers `{time}`; post `tapped` shows "the app posted tapped: N"; back forwarded; `close` in `onDestroy`.

## 4. Tests
nsh's, to carry over (Robolectric `mobile/android/checks`, Chromium `web/checks`):
- EmbeddedFocusRegression.java: see 2.1; expected no focus and unchanged scrollY in touch mode.
- EmbeddedEnvironmentRegression.java: view added late -> app reads os, version, phone/pad in its first call.
- AppViewRegression.java:50-54: call answered "hello mini app, from Rust"; locale fr-FR; fontScale 1.5; bottom inset 24. :67 no ticks after removal.
- T:1615 post goes to `post` else `call`, nothing returns. T:1809-1848: value ok; throw/reject -> its message; non-JSON result fails; no host fails; reply for a replaced app is dropped.
- T:9741: default embedded per frame and top page; explicit option wins (our default differs: also test a non-filling root).
- T:4026 dialog over window reports window size and safe area, slides from window bottom. T:4136 press there reports window-relative place. T:4348 wheel on it is prevented, only with viewport dialogs.
- viewport-browser.test.mjs:22 same-origin and sandboxed iframe: frame in top layer, transparent, parent inert and not scrolling; size restored at close; removing the iframe unlocks; no reload. :141 dialog goes and returns with the view that holds it.
- T:6695, :7096 nothing written to history in an iframe (only if history is built).

Attacks:
- Two views of one app and two libraries side by side; one traps, the other goes on; `close()` in the middle of `step` (from a post listener), double close, `send`/`tell`/`handle` after close, watcher set from inside `onDetached`.
- `send` from 8 threads during close; 100 000 events with no listener (256 kept); 10 MB JSON; name of 0 and 257 bytes; invalid UTF-16 (lone surrogate) in a name; reply twice, reply never, reply from a thread after the app restarted.
- Settings before first layout, with 0x0 size, NaN/Inf/-1 scales, huge insets (content size must stay >= 0), theme file that is empty, `null`, deeply nested, or with unknown tokens; same font twice, truncated font, random bytes.
- Right-to-left host locale with `setLocale` (direction must not change); RTL app in LTR host with the safe-area left/right asymmetric.
- View detached and re-attached (ViewPager/RecyclerView): focus, clock receiver and back callback registered once; detach while a dialog is open; activity recreated with a dialog open.
- Web: two apps with `dialogs: "viewport"` open at once (lease restore order); container in `transform: scale`; iframe removed while a popup is open; forged `bn:viewport` from another window ignored; `signal` aborted while loading.

## 5. Order of work (each lands alone)
1. Android embedded mode: focus rule, no finish/title/bars, quit and title told to the host; web: no `document.title` when not full. Robolectric test with AppView beside host views. No core dependency.
2. Java setters that need only existing events: locale, font scale, extra safe area, link handler.
3. Several libraries (table registration) + two-library test.
4. Scroll handle and watcher.
5. Web `assets`/`assetBase`, `device`; iframe guide.
6. After CB lands: params, events, calls (Java and JS), then theme overrides, UI zoom, folders.
7. Fonts at run time (with android/web "looks" packages).
8. Samples with READMEs, used as acceptance tests.
9. After core has window rect around the view: Android dialog windows, web viewport dialogs, `hostFrame`.
10. After native element kind: app inside an element.

Cannot be verified on this Linux machine: no device or emulator (README: never run on a device; no x86 emulator since only aarch64 is built). Robolectric runs Java with a stand-in library; touch mode, window focus, real `Dialog` windows, predictive back, two real `.so` in one process and the soft keyboard are not proven by it. Say so in commit messages. Chromium covers web popovers and iframes; Safari and Firefox are not covered.

## Questions for the builder
1. Theme overrides: apps pick colors themselves (`v.use_colors`, native/view.blood:213-218) and core cannot depend on packages/theme. Either the theme package offers e.g. `theme.hosted(v, base) -> Theme` reading the `theme` fact (apps must call it; unlike nsh, not automatic), or core holds parsed host tokens. The first is simpler; say so in the guide.
2. The package lists a web `history` option, but our web host has no history integration at all. Build pages-as-history first (who?), or leave the option out and record it.
3. Orientations/status bar asked by an embedded app: nsh applies a status bar style the app asks for; what it does with orientations when embedded was not checked. Suggest: ignore orientations unless the host opts in.
4. "Quit told to host": should the view close itself and call `onQuit` (suggested), or stay until the host removes it?
5. `send` with JSON `String` (as above) or Java objects as nsh does? Strings avoid a JSON writer in the library.
6. AAR and baseline profile are listed by gap.py under this package and also by "tool: android packages". Leave the AAR there.
