# Plan: web view, Apple, Android, Windows

Paths: `T/` = scratchpad/read (our tree, HEAD 29d30ff). `N/` = scratchpad/nsh/src/crates. `C/` = N/nsh-core/src.
`E@` = commit 193304c (core native element), NOT in the trunk; read it with `git show 193304c:<path>`.
Shorthand: `I/web` = N/nsh-platform-ios/src/web.rs, `M/nat` = N/nsh-platform-macos/src/native.rs, `AP/` = N/nsh-platform-apple/src,
`AJ/` = N/nsh-platform-android/java/com/longbridge/nsh, `W/web` = N/nsh-platform-windows/src/native/web.rs.
"Unverified" = not opened or not run. Nothing here was compiled.

This plan is the second half. Props, events, commands, evaluate rules, grant and URL reading, schemes, the download
state machine, file name cleaning, suggested `webview/` names and nsh's core tests are in
`briefs/web-view-linux-and-web.md` (sections 2-4). Not repeated here. Read it first and use the same names.

## 0. Before anything

- Needs: the native element in trunk (`ls T/native/element.blood` fails today), the Linux web view package (`T/webview/`
  does not exist), and element hosting in each of the four hosts (the four "looks and own views/elements" packages).
- Check after they land what the element contract really became; names below are from E@.
- Decide question 1 (navigation decisions) before writing any host: all four depend on it.

## 1. What exists on our side

Done (packaging only; check of all four package features):
- macOS camera/microphone usage strings and entitlements from `web_media`: `T/packages/bundler/read.blood:99-106`,
  `macos.blood:131-134,244-248`, tests `macos_tests.blood:34-35`. Nothing reads `web_media` at run time.
- Features 1-4 (engines, messages/rules/downloads, pickers/permissions/full screen/dark, trusted input): none. No web
  view, no element class in any host.

To build on:
- E@ `desktop/host/bn_element.h`: `BnElementClass {name, make, set, command, placed, focus, end}`, `bn_add_element`,
  `bn_element_view/parent/keep/kept/tell/size/leave/string`. `make` returns NSView/UIView (host owns a reference) or a
  child HWND of `bn_element_parent`; NULL = empty box. Main thread only. A press on the element is its own.
- E@ tells turn U+001F and NUL into spaces and have no bytes kind: send page messages as a post (`T/native/post.blood:11-32`,
  C `bn_post`), as the Linux plan says.
- Windows host: `OleInitialize` is already called (`T/desktop/host/win32.c:770`); COM is declared by hand in C
  (`T/desktop/host/win32_com.h:1-9`, order checked by `scripts/win32-check/slots.cpp`). No `dcomp` among the Windows libs.
  A built-in child control is painted into the picture when covered (`win32_control.c:279,496`); an author's HWND cannot be.
- Android: Java host in `T/mobile/android/java/blood/host/` (`AppActivity`, `AppView`); `AppView.back()` :216-226; night
  is `AppView.java:266-269`. No `onActivityResult`, `requestPermissions` or content provider anywhere in it. The library
  manifest `T/mobile/android/AndroidManifest.xml` asks for nothing, not even INTERNET.
- Blood exports to C exist: `@export("bn_app_step")` `T/mobile/android/example/main.blood:112`; JNI is joined with
  `RegisterNatives` (`T/mobile/android/host/jni.c:184-207`).
- iOS: host `.m` files are compiled by the app build, not by `package.blood` (`T/mobile/ios/app.sh:18-20`, floor iOS 17
  simulator; `example/project.yml:14-18`). A new `.m` must be added there, with `-framework WebKit` or `dlopen`.
- Checks on Linux: AppKit via GNUstep and `scripts/check-gnustep.sh --types` with `scripts/apple_declarations.h` (no WK*
  declarations yet); Win32 via mingw and Wine (`scripts/win32-check/run.sh`); Android via Robolectric
  (`T/mobile/android/checks`). `T/scripts/first-mac.sh` is the pattern for "first run on a real device".

## 2. How nsh behaves, per platform

### 2.1 Which navigations pass (all platforms decide synchronously or in the delegate)
| | where | frames checked | notes |
|---|---|---|---|
| macOS | `M/nat:2208-2262`, rule `:2536-2552` | no (frames and `""` pass) | no target frame = new window = top level |
| iOS | `I/web:96-147` | no | same |
| Windows | rule `W/web:4386-4414` | NavigationStarting only (`:1729`), no frame handler seen (unverified) | |
| Android | `AJ/WebBox.java:340-353` | no (`isForMainFrame`) | consumed request = refused |
| Linux | sibling plan 2.4 | yes | |

- Rule: allowed = the app's own opened page, or (file rule, or grant plus `allowOrigin`) and, main frame only,
  `allowNavigation`. Refused: log, `onError {message: "navigation to {url} is not granted", code: ERR_ACCESS_DENIED, url}`.
- Android hands Java the check as `allowsWebview(url, origin, hosts lines)` into Rust (N/nsh-platform-android/src/host.rs:1191-1224):
  unreadable origin = none, unreadable hosts = refuse all.
- Windows also lets through the `data:text/html` URL of its own inline HTML (`W/web:4448`).
- New windows open nothing (Windows `SetHandled(true)` `W/web:1712`).

`file:` URLs (only macOS and Windows have the rule; iOS has none): allowed only inside the folder of the `file:` page the
APP loaded, no dot segment; macOS host empty or `localhost`, `?#` stripped (`M/nat:2562-2605`), loaded with
`loadFileURL:allowingReadAccessToURL:` that folder (`:3052`); a file at the root gives no scope. Windows needs `/X:/`,
refuses UNC and device paths, dot-or-space-only segments and control characters, compares lowercased, and needs a folder
below the drive root (`W/web:4558-4692`).

### 2.2 Apple (one ObjC file for both)
- Bridge (document start, main frame only): `window.nsh = window.nsh || { postMessage: function (data) {
  window.webkit.messageHandlers.nsh.postMessage(String(data)); } };` `I/web:32`. Scripts replaced as a set
  (`removeAllUserScripts` `:623`): bridge, before-content, injected (document end).
- Make (`I/web:520-590`): `allowsInlineMediaPlayback` (iOS only) true; `elementFullscreenEnabled` true if the selector exists;
  incognito = `nonPersistentDataStore`; zoomable = iOS `ignoresViewportScaleLimits`, macOS `allowsMagnification`
  (`M/nat:2999`); `inspectable` only in dev builds; schemes must be on the configuration BEFORE the view exists.
- macOS: the view is made on a later frame, and the load waits at most 500 ms while the surface moves
  (`M/nat:454-600`, `LOAD_WAIT` :558). `drawsBackground` false by key (transparent); an opaque node background turns it
  on and sets `underPageBackgroundColor` (macOS 12+) `M/nat:2879-2915`. iOS sets no colors.
- Props: `setCustomUserAgent`, iOS `scrollView.scrollEnabled`, `allowsBackForwardNavigationGestures`,
  `defaultWebpagePreferences.allowsContentJavaScript` (`I/web:640-650`). macOS `scrollable=false`: the root view's
  `hitTest:` keeps wheel and trackpad from the web view (`M/nat:1009-1019`).
- HTML: `loadHTMLString:baseURL:` (`I/web:672`). Source none keeps the page. `load()` with headers: request with
  `setValue:forHTTPHeaderField:` (`I/web:744`).
- postMessage and inject: `evaluateJavaScript`, `window.dispatchEvent(new MessageEvent('message', { data: ... }));` (`I/web:710`).
- Events: didStartProvisional = abort evaluations, LoadStart, state(loading true); didFinish = Load, state; process
  terminated = error "The web content process terminated" `ERR_NSH_WEBVIEW_TERMINATED` (`I/web:206-250`). Failures give the
  localized description; the one ignored is WebKitErrorDomain 102 while turning into a download (`:387`). Cancellations
  are NOT filtered (unlike Linux).
- Media: WKMediaCaptureType camera 0, microphone 1, both 2; every wanted one must be granted; decision Grant=1, Deny=2
  (`I/web:180-204`). The OS prompt additionally needs the Info.plist strings.
- File inputs: iOS needs no code. macOS needs `runOpenPanelWithParameters:` (multiple, directories) answering the
  completion handler once, nil on cancel (`M/nat:2297-2320`). Full screen and dark pages: WebKit does it.
- Evaluate (`AP/web_evaluation.rs`): the shared wrapper `C/platform/web_evaluation.js`, key `__nsh_evaluation_...` :86,
  poll 25 ms :31; errors "the web view went away", "the page runs no scripts", "the document navigated", "the web content
  process ended", "the page could not run the script", "the page gave no answer", "the script's result is too large"
  (over MAX+1024) `:76-286`.
- Schemes (`AP/web_scheme.rs`): skip those WebKit handles (`handlesURLScheme:`, warn "web view: WebKit handles `x:` itself,
  so the app cannot serve it" :273-280); 200 with Content-Type, Content-Length, `Access-Control-Allow-Origin: *`; failure
  `NSURLErrorFileDoesNotExist` :243; never answer a task after `stopURLSchemeTask:` (WebKit throws).
- Downloads (`AP/web_download.rs`): response policy download when main frame and (cannot show MIME or
  `Content-Disposition: attachment`) :603; action download when `shouldPerformDownload` (macOS 11.3, iOS 14.5) :635;
  policies Cancel=0 Allow=1 Download=2. Offer from `decideDestination` (final URL, cleaned name, mime, size unknown if
  Content-Encoding is not identity); accept = hand staging path to the completion handler; cancel while held = nil, while
  writing = clear delegate then `cancel:`; a refused redirect offers that URL (so the core refuses it) then cancels
  :432-450; "the download finished before it started" :517; view gone = `ERR_NSH_DOWNLOAD_TEARDOWN` :283. Id = lowercased
  UUID. Name cleaning :659-700 is the same list as Linux.
- WebKit is `dlopen`ed (`I/web` head); missing: "WebKit cannot be loaded", UNAVAILABLE (`:526`).
- Trusted input: macOS only (`M/nat:3226-3309`). First responder to the view; click = CSS px * pageZoom * magnification,
  mouseDown/Up clickCount 1, pressure 1.0/0.0; text = one key pair per char, `\n` sent as `\r`, US layout key and Shift,
  others without key code; Enter "\r" 36, Tab "\t" 48, Escape "\x1b" 53, Backspace "\x7f" 51.

### 2.3 Android (`AJ/WebBox.java`)
- Make: `new WebView` in try; failure = empty box and error "WebView is not available: {msg}"
  `ERR_FEATURE_UNAVAILABLE_ON_PLATFORM` :313-315. DOM storage true :160, media autoplay without gesture :163,
  `addJavascriptInterface(bridge, "nsh")` :164 (`@JavascriptInterface postMessage(String)`, runs on a binder thread, post
  to UI). So `window.nsh` exists in EVERY frame on Android.
- Touch: `requestDisallowInterceptTouchEvent(true)` on down :170-175; `scrollable=false` releases the drag to the outer
  scroll from `overScrollBy` :227-237. Style `html { overflow: hidden !important; }` id `nsh-no-scroll` :276-280.
- Incognito (:609, :726): only `LOAD_NO_CACHE` and no saved form data; cookies and DOM storage are shared and persist
  (document this). Incognito and zoomable read at creation; zoom = built-in controls without buttons.
- Before-content script: `WebStartScript.java` (API 28+, WebView feature "DOCUMENT_START_SCRIPT:1", by reflection on the
  support library glue; top window only). Without it run in `onPageStarted`; for inline HTML insert `<script>` after the
  doctype (`</script` escaped) :687-705. HTML = `loadDataWithBaseURL(base, html, "text/html", "UTF-8", null)` :677.
- Events: started = abort evaluations "The document navigated"; commit-visible reapplies no-scroll; finished = injected
  script then Load. Errors main frame only, message and url, no code :384. Renderer gone: return true, destroy the
  WebView, "The web content process crashed" / "The system ended the web content process"; next reload, load or new source
  makes a new one :392-408.
- Dark pages: a `ContextThemeWrapper` with `Theme_DeviceDefault` or `_Light` :207; on change toggle the media gesture
  setting twice to force a re-read :216-223.
- File inputs (:433-540): `ACTION_GET_CONTENT`, OPENABLE, `*/*`, `EXTRA_ALLOW_MULTIPLE`, `EXTRA_MIME_TYPES` from
  `accept` (`.ext` mapped; any unknown = no filter); answer exactly once (null on cancel); keep only URIs the picker
  granted (no `file:`, not our own provider) :533.
- Permissions :448-470: audio/video capture mapped to `RECORD_AUDIO`/`CAMERA`; needs the app grant AND the runtime
  permission; grant only those resources, else deny.
- Full screen :553-590: `onShowCustomView` covers the window in black, system bars hidden, Back leaves it first; refused
  if another web view is full screen or this one is detached.
- Commands: reload (revives), back, forward (all three abort evaluations), stop, inject, postMessage
  (`JSONObject.quote`), load = `loadUrl(url, headers)`.
- Evaluate: poll 25 ms :891; encoded answer over `(1048576+1024)*6+2`, or decoded over 1048576+1024 bytes = quota
  :875-886; "WebView returned an invalid evaluation response"; a generation string fences a replaced engine.
- Trusted input :783-860 and `WebKeys.java`: CSS px * `getScale()`, `ACTION_DOWN/UP` touchscreen through `onTouchEvent`;
  `requestFocus` first; US scan codes: letters a-z {30,48,46,32,18,33,34,35,23,36,37,38,50,49,24,25,16,19,31,20,22,47,17,45,21,44},
  0=11, 1-9=2..10, Esc 1, - 12, = 13, Del 14, Tab 15, [ 26, ] 27, Enter 28, ; 39, ' 40, ` 41, \ 43, , 51, . 52, / 53,
  space 57; chars needing Alt or not on the US layout are `commitText` through `onCreateInputConnection`.
- Downloads (`AJ/WebDownloads.java`): WebView cannot hand over its transfer, so the offer has source "request" and is
  fetched again by GET with cookies, UA, Referer (strict-origin-when-cross-origin), `Accept-Encoding: identity`; up to 20
  redirects :58, each checked ("the download was redirected to X, which is not granted" :262); connect 30 s, read 60 s;
  64 KiB buffer, progress every 100 ms; staging `CREATE_NEW` :189. `blob:` = source "none", cancel only ("the page holds
  this download's bytes: it can only be cancelled" :142). Ids `android-N`. Name `URLUtil.guessFileName`. No size or method.
- Removal: deleted during a leaving animation = a still picture replaces the view (:961); dispose order: leave full
  screen, abort evaluations "The web view was disposed", downloads, stopLoading, detach, destroy (:982-992).

### 2.4 Windows (`W/web`)
- nsh hosts WebView2 with a composition controller into its own DirectComposition visual, so dialogs and toasts cover the
  page, and it forwards mouse, touch and pen itself (module doc :1-100). See question 2.
- Loader: MSVC links it statically; windows-gnu does `LoadLibraryW("WebView2Loader.dll")` :309-343 and ships the DLL.
- One environment per data folder `%LOCALAPPDATA%\<app id>\WebView2` (empty id "nsh"; `\/:*?"<>|` to `_`) :4994.
- Unavailable :1262-1276: placeholder "WebView is not available on this system", error "WebView is not available: {why}"
  `ERR_FEATURE_UNAVAILABLE_ON_PLATFORM`, one warning. Whys: no environment (runtime missing), "... cannot create a
  WebView2 controller", incognito "needs version 101 or later" (`ICoreWebView2Environment10`).
- Settings :1459-1468: no monitor-scale auto detection, no status bar, dev tools only in dev; default UA kept.
- Script registration is async: queue commands and navigations until the bridge and user scripts are registered, and
  until the controller exists (`bridge_pending` :1476-1534). Without this the first page runs without `window.nsh`.
  Bridge `window.chrome.webview.postMessage(String(data))` :207. Document scripts run in ALL frames: wrap in
  `if (window === window.top)`; after-content waits for `DOMContentLoaded`; no-scroll style is `html, body {...}`; also
  do not forward wheel when not scrollable. Wheel delta = points / (notch points * 16) * 120.
- WebMessage: `TryGetWebMessageAsString`, else the JSON.
- Events: NavigationStarting cancels refused ones (no deferral exists here), else LoadStart+state; NavigationCompleted
  Load+state or a text per `COREWEBVIEW2_WEB_ERROR_STATUS` 1-18 (`web_error` :4927; 14 cancelled = nothing; default "The
  page could not be loaded."). ProcessFailed: renderer "The web content process terminated", browser "The browser process
  terminated", code TERMINATED; other kinds ignored.
- HTML: without base URL `NavigateToString` :3006; with base URL `Navigate(base)` and answer that one document request in
  `WebResourceRequested` (GET, `Sec-Fetch-Dest: document`, tied to the navigation id, `text/html; charset=utf-8`) :3170.
  Source none navigates `about:blank` (differs from the others).
- `load()` needs `ICoreWebView2_2` and `Environment2`, else "this WebView2 runtime cannot send request headers" :3383.
  Headers joined "Name: value\r\n".
- Background: only alpha 0 or 255 (below 1 = fully transparent, `:9634`). Dark: `Profile.SetPreferredColorScheme`
  (`ICoreWebView2_13`; older follow the system) :3467.
- Placement: bounds, visible, rasterization scale, `NotifyParentWindowPositionChanged`; hiding gives up focus. Focus:
  `MoveFocus` next/previous/programmatic; `MoveFocusRequested` = Tab left the page (post to UI thread, then
  `bn_element_leave`); `AcceleratorKeyPressed` for history :2369-2370.
- History: VK Left 0x25, Right 0x27 (with Alt), BrowserBack 0xA6, Forward 0xA7; mouse buttons 3 back, 4 forward; page
  history first, else app back; forward never goes to the app :209-300.
- Swipe: `IsSwipeNavigationEnabled` :2900. Media: only microphone and camera are decided (allow/deny), others default.
  Pickers, full screen request: WebView2 itself. Full screen: no `ContainsFullScreenElement` handling seen (unverified).
- Schemes (N/nsh-platform-windows/src/native/web_scheme.rs, head read): registered when the environment is created
  (`EnvironmentOptions4`), once per data folder; authority component, treated secure, allowed origins `*`; late schemes
  only load as images (warn). Deferral per request; cancelled on the next document's ContentLoading; 200 or 404.
- Evaluate: as Apple, `SetTimer` 25 ms.
- Downloads :1800-2300: `ICoreWebView2_4.DownloadStarting` with a deferral; offer id = lowercase GUID. No app listeners:
  WebView2's own UI only for `data:`/`blob:` (web views granted) or a URL the navigation rule allows, else cancel
  (:4428). App holds downloads but runtime cannot report them: load only `about:blank`, error "this WebView2 runtime cannot
  hold downloads for the app". Start: checks staging is absolute, parent exists, file absent; `SetResultFilePath`,
  `SetCancel(false)`, `SetHandled`, complete the deferral once. Interrupt reasons SERVER_NO_RANGE, FILE_HASH_MISMATCH,
  FILE_TOO_SHORT resume by themselves, USER_PAUSED is not a stop (`resumes_itself` :5321); texts `interrupt_message`
  :5345. View disposed: keep the controller (hidden) until writers stopped.
- File names add to the Linux rules :5140-5196: drop `<>:"|?*`, trim trailing dots and spaces, prefix `_` to CON PRN AUX
  NUL CONIN$ CONOUT$ COM0-9 LPT0-9 (also superscript 1 2 3).
- Trusted input :3849 and `web_input.rs`: click = MOVE, LEFT_DOWN, LEFT_UP at CSS px * scale * ZoomFactor after taking
  focus; text and keys via DevTools `Input.dispatchKeyEvent` keyDown/keyUp; US VKs `` ` `` C0, - BD, = BB, [ DB, ] DD, \ DC,
  ; BA, ' DE, , BC, . BE, / BF, space 20; shifted digits `)!@#$%^&*(`; Enter 0D (text "\r"), Tab 09, Esc 1B, Back 08;
  shift modifier 8.

Trusted input elsewhere: iOS, Linux, web ignore it (`C/element/element_ref.rs:750-757`); `web_input_available()`
(`C/element/ambient.rs:1464`) is true on macOS, Windows, Android AND only with grant `webview.input`; without the grant
the command is refused in the core (`C/core/commit.rs:671`).

## 3. Form in our library

Same `webview/` package, same Blood events and commands as the Linux host; only new host files and capability facts.

- `webview/host/web_apple.m` (macOS and iOS, `#if TARGET_OS_IPHONE`), class name `web/view`, `-fobjc-arc`, `dlopen`
  WebKit. macOS links through the package's `ffi` section; iOS is added to the app build (`app.sh`, `project.yml`).
- `webview/host/web_win32.c` plus `webview/host/webview2.h` (hand-declared COM interfaces in the manner of
  `win32_com.h`), loader by `LoadLibraryW`. The bundler must put `WebView2Loader.dll` next to the exe (new; nothing does).
- `webview/android/...java` element factory following the Android own-views plan, plus activity hooks in the host:
  `startActivityForResult`, `onRequestPermissionsResult`, custom-view full screen, Back first. Make these generic element
  context calls in the Android host so that the web view is not special-cased. App manifest: INTERNET, and CAMERA /
  RECORD_AUDIO when `web_media`; say so in `mobile/android/README.md`.
- Attributes down: url, html, base_url, scripts, user_agent, flags, background, night, grant/rules, scheme names,
  downloads mode. Commands: reload back forward stop inject post load(headers) evaluate cancel respond accept cancel_download
  input(kind,x,y,text). Up: the events of the Linux plan; messages and scheme request bodies as posts.
- Night: none of the hosts has to be told on Apple; Android and Windows need the app's scheme as an attribute (the element
  contract at E@ has no appearance call).
- Stays in Blood: URL/grant rules, limits, evaluate bookkeeping, download state, name cleaning (add the Windows rules
  behind the OS code of `BN_EV_ENV`).

Navigation decisions (question 1). WebView2 NavigationStarting and Android `shouldOverrideUrlLoading` need the answer
before returning; the Linux plan's "ref the decision, ask the app, answer later" cannot work there. Recommended: one pure
Blood function, exported once (`@export("bn_web_allows")`, input: rules bytes + url + main-frame flag, output 0/1), called
by every host with the rules it last got as attributes; Android reaches it through a `RegisterNatives` shim in C. One
parser, same tests. Verify first, with a 20-line program, that (a) an `@export` in a library package is linked into an
app and allowed by `ffi.symbols`, and (b) it may be called while the thread is already inside `step` (loads started from
a command can call back re-entrantly). If either fails: one C file `webview/host/rules.c` used by all hosts, run against
the Blood table.

Test seam without engines: keep in each host the pure mapping parts (payload building, key tables, error texts, script
wrapping) in functions that compile on Linux, and check them as `check-gnustep.sh` / `win32-check` do.

## 4. Tests

nsh's that pin host behavior:
- `M/nat:3353` background drawn only when opaque: alpha 1 yes, below 1 no.
- `M/nat:3386` `file:` folder: loaded file gives its folder only; siblings below allowed, parent, dot segments, other host not.
- `M/nat:3439` web-written `file:` links outside the app-loaded folder refused; `:3534` blob judged by embedded origin;
  `:3592` JS string quoting (U+2028/9, quotes, control characters).
- `W/web:6138` navigation table; `:6336` only the matching inline `data:` URI; `:6438,:6545,:6685` file scope, and cleared
  on source change; `:5970` `html, body` lock; `:6004` `con.txt` to `_con.txt`, ordinary stems kept; `:6072` resumable
  interrupts stay open; `:6119` cancel reported once; `:9119,:9261` history keys and routing; `:9658` translucent =
  transparent; `:8177,:8297,:8499` download guard and default-download grant; `:8901` queued navigations coalesce, command
  order kept; `:8990` pending evaluations aborted on disable/blank/close; `:9057` wheel round trip.
- `AP/web_download.rs:712` names: `../../etc/passwd` to `passwd`, `C:\x\y.csv` to `y.csv`, `.hidden` to `hidden`,
  `a:b\x07.txt` to `ab.txt`, `""`/`..` to `download`, x*300 to 200, `invoice\u{202e}fdp.exe` to `invoicefdp.exe`.
- N/nsh-platform-windows/tests/host/WebView.test.tsx: `1+1`, `Promise.resolve(title)`, throw = SCRIPT; `sendInput` types
  "a B" into a field with a trusted event.
- N/nsh-platform-android/tests/: `webview-download.test.tsx` data: download finishes `download.txt 13 request`;
  `web-view-appearance` light/dark/light, and a page made while dark; `webview-before-content` html runs the script once,
  first, keeps doctype mode (no doctype stays quirks), again after reload; `webview-document-start` URL page runs it once,
  not in frames, a changed script replaces it; `webview-input/App.tsx` US punctuation, `é中` and an emoji, Tab, Enter,
  Escape, Backspace, page at scale 0.5; `tests/java/.../WebBackdropRegression.java` and the file-input run.py (device only).

Attacks to add per host: empty url/html/script; 2 MiB script; NUL and U+001F in a message; right-to-left and emoji titles
and file names; view removed while: the loader/controller is still being made, a picker or permission prompt is open (the
callback must still be answered), full screen, a download, a scheme request, a pending evaluate; two views, one removed;
page redefines `window.nsh`; iframe posting a message (Android and Windows bridges); redirect to a refused host;
`file:///C:/..%2f`; renderer killed then reload; window DPI change and element hidden in a scroll.

## 5. Order of work, and limits

Each step lands alone once the element of that host is in.
1. Decision function (question 1) and its Blood tests; export trial.
2. Apple macOS: load, events, decisions, props, messages, scripts, evaluate. Check with `--types` (add WK* declarations).
3. Apple iOS from the same file; app build lines.
4. macOS rest: schemes, downloads, open panel, media, background, trusted input.
5. Android: load, events, decisions, messages, scripts, evaluate, dark, scroll. Robolectric with shadows (no engine).
6. Android rest: pickers, permissions, full screen, downloads, input, activity hooks.
7. Windows: header and loader, unavailable path first (runs under Wine and is the one thing testable here), then
   controller, placement, scripts, decisions, evaluate, focus.
8. Windows rest: HTML with base URL, schemes, downloads, history keys, input, dark.
9. A `first-device` script and a page that exercises everything, to run on a Mac, a phone, an iPhone and Windows.

Not verifiable here: any real page load on these four (no WKWebView; no WebView2 under Wine; Robolectric has no engine),
pickers, permission prompts, full screen, trusted events, downloads by the engine, the dark switch, airspace. No
`WebView2.h` was found in the mingw include folder (only `eventtoken.h`; nothing else was searched), so a hand-made
vtable order cannot be checked like `slots.cpp` does unless the header is obtained from Microsoft's WebView2 SDK package.
A wrong slot is a crash that only a Windows machine shows.

Questions for the builder
1. Decision path: exported Blood function (suggested) or a C parser. This also changes the Linux host.
2. Windows: child HWND with the plain controller (fits E@ `make`; dialogs, toasts, menus, rounded corners and opacity
   cannot cover the page) or nsh's composition controller (needs DirectComposition in our Direct2D host, input
   forwarding, and an element contract without HWND). Suggested: HWND now, written as a documented difference.
3. The Windows own-elements plan proposes `bn_element_win32.h` with its own class struct; the core has `bn_element.h`.
   Which one landed decides `web_win32.c`.
4. Android factories are Java, the other hosts' are C: how does `webview.install()` register on Android?
5. Is the app's `bwrap`-style "absence told" for Windows only an event, or also nsh's placeholder text in the box?
   (Feature 1 asks for "told"; suggested: event only, empty box.)
6. `window.nsh` in frames on Android (`addJavascriptInterface`): keep as nsh, or drop messages the bridge cannot
   attribute to the top frame (it cannot, so a token injected by a top-only script would be needed).
7. Android incognito keeps cookies: keep and document, or call it unavailable.
8. iOS `file:` URLs have no scope rule in nsh: apply the macOS rule there too (suggested).
