# Plan: web view, Linux and web

Paths: `T/` = scratchpad/read (our tree, HEAD 29d30ff). `R/` = scratchpad/nsh/src/crates. `C/` = R/nsh-core/src. `L/` = R/nsh-platform-linux/src/native. `E@` = commit 193304c (core native element), NOT in the trunk; read with `git show 193304c:<path>`.
"Unverified" means nobody ran or opened it. Nothing here was compiled.

## 0. Before anything

- The package is built on the native element. Check `ls T/native/element.blood` and `grep -n BN_KIND_NATIVE T/desktop/host/gtk*.c`. Today the first is missing, `T/native/node.blood:5-18` has no `.Native`, and `T/desktop/host/element.c` does not exist. The branch (7e5bc87, ac4f5f1, 193304c) met a conflict with the trunk (land.log 20:58). GTK hosting of elements belongs to "linux: looks and own widgets" (its plan: briefs/linux-looks-and-own-widgets.md).
- Web element hosting belongs to "web: looks and own elements" and is not in the tree. Step 9 waits for it.
- "requests and sockets" is in: `T/net/hosts.blood` (`net.Hosts`).
- `libwebkitgtk-6.0` was not in /usr/lib/x86_64-linux-gnu when looked (only `libwebkit2gtk-4.1`, the old API). The builder installs 6.0.

## 1. What exists on our side

Done already (both are only packaging):
- Camera and microphone declaration: `web_media` in app.toml, `T/packages/bundler/read.blood:99-106`, fields `T/packages/bundler/app.blood:159-161`, used for macOS at `T/packages/bundler/macos.blood:131-134,247-248`. Nothing reads them at run time on Linux.
- A .deb whose binary names `libwebkitgtk-6.0.so.4` depends on `libwebkitgtk-6.0-4`: `T/packages/bundler/deb.blood:57,78-85`.

Everything else in features 1-8 is missing: no web view, no element class, no `webview/` folder, no host list for pages.

Things to build on:
- Element API at E@ `native/element.blood`: `native.element("x/y").text(..).flag(..)`, `View.element(key, e, style, ElementOptions { label, focusable }) -> u64`, `View.told_by(id, name) -> Option<Data>`, `Cx.tell(path, name, data)`. Values: Flag, Number, Text, Color, Bytes, List, Fields (depth 16 on the wire).
- C side at E@ `desktop/host/bn_element.h`: `BnElementClass { name, make, set, command, placed, focus, end }`, `bn_add_element` (called before the app runs), `bn_element_tell(e, BnTell)`, `bn_element_size`, `bn_element_leave`. Names starting `bn/` are reserved. A press on an element is its own (no BN_EV_PRESS) but still dismisses overlays. Main thread only.
- Test stand-in: E@ `packages/rig/elements.blood` (`ElementKind`, `StandIn`, `Rig.knows`, `Rig.element`, `Rig.element_tells`).
- Posts, binary safe: `T/native/post.blood:11-32` (`Post {of, bytes}`), `v.post(of)`, `Cx.post(of, bytes)`; C `bn_post` from any thread.
- Model of an optional package with its own C host: `T/system/package.blood`; a test layer over a service: `T/system/provider.blood` (`Provider`, `NoProvider`).
- Timers: `Cx.after(ms, msg, key)` `T/native/moments.blood:20`, `View.wake(at)` `T/native/view.blood:270`.
- `dlopen` precedent: `T/net/host/curl.c:73`.
- `T/workspace.blood` lists top folders one by one: add `"webview"` (and `"webview/checks"` if made).

Trap in the element's news channel: `bn_tell_put` (E@ `desktop/host/bn_wire.h`, "What parts them stays out") turns every U+001F and NUL into a space, and there is no bytes kind for tells. JSON from JSON.stringify is safe (controls are escaped). Page messages are arbitrary strings: send them as a post (binary safe, carry the node id in the bytes) or accept and document the loss.

## 2. How nsh behaves

### 2.1 Props and creation (features 1, 7)
`web_view(url)` and `web_view_html(html, base_url)`: `C/element/host.rs:727,735`. Builder methods `C/element/host.rs:1806-2046`:
- `injected_java_script` :1820 (after each page load), `injected_java_script_before_content` :1850.
- `user_agent` :1857. `scrollable` :1864 (default true). `java_script_enabled` :1871 (default true). `back_forward_gestures` :1878.
- `incognito` :1888 (read at creation only). `zoomable` :1896 (default false, read at creation; the Linux web.rs does not use it, so do not build it unless wanted).
- `url_scheme` :1917 (read at creation; the same scheme again replaces; a bad one is warned about and left out).
- `allow_origin` :1832 (one exact origin added at run time; needs `capabilities.webview.runtimeOrigin`). `allow_navigation` :1844 (host patterns `*`, `*.example.com`, `host`; only narrows, never widens; an empty list refuses all web pages).

Linux apply order (`L/web.rs:419-470`):
1. Store allow_origin and allow_navigation before the source loads.
2. If scripts changed: remove all, then add bridge (document start), before-content (start), injected (document end).
3. `scrollable: false` adds user stylesheet `html, body { overflow: hidden !important; }` (`L/web.rs:111`) and CSS class `nsh-unscrollable`, so wheels go to outer scroll views (`R/nsh-platform-linux/src/input.rs:3962-3966`).
4. user agent, `enable-javascript-markup`, `enable-back-forward-navigation-gestures`.
5. A node background with alpha >= 1 becomes the web view's background, else the default.
6. Reload the source if first, or source changed, or scripts changed.

Creation (`L/web.rs:274-406`): incognito gives an ephemeral NetworkSession, else one shared per app (weak ref, ends with the last view, :1291-1320). Data `$XDG_DATA_HOME/<app id>/webkit`, cache `$XDG_CACHE_HOME/<app id>/webkit`; id empty, "." or ".." becomes "nsh"; `/` and NUL become `_` (:1265); cookies persisted to cookies.sqlite. Developer extras (Inspect Element) only in the `dev` build (:355-357).
Load waits until the widget is mapped (:474-487): with the DMA-BUF renderer a load before mapping stays blank about 1 time in 6. Keep this.
Source `None` keeps the page that `load()` opened (:489-499).
Light or dark: nothing per view; pages see `prefers-color-scheme` through `gtk-application-prefer-dark-theme` set from the app's scheme (R/nsh-platform-linux/src/system.rs, near :670, line unverified).

### 2.2 Events and commands (feature 2)
- `WebNavigation { url, title, loading, can_go_back, can_go_forward }` `C/element/events.rs:220-231`; host keys url,title,loading,canGoBack,canGoForward (`L/web.rs:1119`).
- load-changed Started: clear `failed`, abort evaluations, send LoadStart and NavigationStateChange(loading true). Finished and not failed: Load and NavigationStateChange(false) (`L/web.rs:705-728`).
- load-failed (:729-747): cancellations are not reported (network error 302, policy error 102). Otherwise an error with the message; return TRUE so WebKit shows no error page.
- Process ended (:350-376): error `The web content process terminated (<reason>)`, code `ERR_NSH_WEBVIEW_TERMINATED`; pending evaluations abort; no page until reload, load or a new source.
- Where no engine or no grant: `on_unavailable` with `ERR_FEATURE_UNAVAILABLE_ON_PLATFORM` at once (`C/core/nodes.rs:404`, `C/element/host.rs:1972`); refused access is `ERR_ACCESS_DENIED`.
- Commands: `reload :689, go_back :694, go_forward :699, stop_loading :704, inject_java_script :709, post_message :748, load :765` in `C/element/element_ref.rs`. `send_input` :756 is not in this package and Linux ignores it.
- `load(WebLoad { src, headers })`: headers go on that document request only. `WebLoad::new` returns None if a header name is not an HTTP token (alnum or ``!#$%&'*+-.^_`|~``) or a value has CR, LF, NUL (`C/ops.rs:3095-3114`). Never log header values.
- History keys over the page, capture phase (`L/web.rs:1137-1210`): modifiers masked to Ctrl/Alt/Shift/Super; `Back`/`Forward` keys with none; Alt+Left or KP_Left back, Alt+Right or KP_Right forward; mouse button 8 back, 9 forward. Back with no page history goes back in the app; Forward with none is left alone.
- A press in the page is reported so open menus see "press outside" (:1212); our element contract already does this.

### 2.3 Messages, scripts, evaluate (feature 3)
- Page to app: `window.nsh.postMessage(data)` is `String(data)` through script handler `nsh` (`L/web.rs:105,108`). App to page: `window.dispatchEvent(new MessageEvent('message', { data: "..." }));` (:1257) with the string escaped (:1237-1256): `"`, `\`, `\n`, `\r`, U+2028, U+2029, other < 0x20 as `\u00XX`. Keep U+2028/9.
- Evaluate: default timeout 30 s (`C/element/element_ref.rs:997`); result `Evaluation { value: JSON }`.
- Limits (`C/platform/web_evaluation.rs:17,19`): result 1,048,576 bytes; 64 pending. Script over 1 MiB or a 65th request: `ERR_NSH_QUOTA_EXCEEDED` "WebView evaluation exceeds the script or pending request limit".
- Refusal order (`C/core/web_evaluation.rs:63-134`): unavailable ("web views evaluate no scripts here"); not a web view (`ERR_NSH_WEBVIEW_ABORTED` "the ref names no web view"); access denied; quota. Timeout (:183): "the web view's script did not answer in time", and the host is told to cancel. A reply from another node is ignored (:135). Node removal cancels (:197).
- Host (`L/web_evaluation.rs`): wraps the script with `R/nsh-core/src/platform/web_evaluation.js` (copy it; it is the whole JS side), key `__nsh_evaluation_{request}_{serial}`, polls every 25 ms (:28) while a promise is pending. JS off: `ERR_NSH_WEBVIEW_SCRIPT` "the page runs no scripts". Aborts: "the document navigated", "the web content process ended", "the web view went away". No answer or garbage: SCRIPT "the page gave no answer" (:228). Over MAX+1024 bytes: QUOTA.
- JS rules: budget 1,048,576 over node count + string lengths + key names; depth 64; only finite numbers, plain objects, arrays, strings, booleans, null; cycles refused; failure messages cut to 512 chars; over 1 MiB UTF-8 is "result exceeds 1 MiB"; indirect eval.
- Native side checks again: nesting over 64 invalid, and from the page only the codes SCRIPT, ABORTED, QUOTA, TIMED_OUT are accepted (`C/platform/web_evaluation.rs:29-84`). The page is hostile: keep this check.

### 2.4 Which pages (feature 4)
Grant is `capabilities.webview { hosts, input, runtimeOrigin, media }` in nsh.json (`C/access.rs:1685-1718`). No capabilities section at all means any host, no media, no input.
- `allows_webview(url)` `C/access.rs:2806`: `about:blank` whenever web views are granted; `blob:` judged by the embedded origin, `blob:null/...` refused; only http and https are narrowed by host (:2086); ambiguous URLs only by a `*` grant.
- URL reading `C/access.rs:1166-1230`: userinfo ends at the LAST `@`; backslash or control before the query is ambiguous; host with `%`, space, `<>^|` ambiguous; lowercase, trailing dots trimmed.
- Host pattern (`C/access.rs:88-116`): `*`; `*.x` matches subdomains only, not `x`; else exact. Chars alnum `.-:[]`, lowercased.
- What is checked where (`C/core/props.rs:320-384`): src url ("the web page ... is not granted", source dropped); html needs only the webview grant ("web views are not granted: add `webview` to capabilities in nsh.json"); base URL needs the host grant, else dropped and the HTML still loads; `load()` likewise, so headers go nowhere (`C/core/commit.rs:675-685`).
- Each navigation on Linux (`L/web.rs:573-636`, `:687-703`): allowNavigation first; `""` and `about:srcdoc` pass; else grant or allowOrigin, or a page of the app's own scheme. FRAMES are checked too. New-window requests open nothing. Refused: ignore, error `navigation to {url} is not granted`, `ERR_ACCESS_DENIED`, with the url.
- Response policy (:637-652): main-frame main resource with unsupported MIME or Content-Disposition attachment becomes a download if the app listens, else ignored.
- Media (:653-686): enable-media-stream only if mic or camera granted; screen capture always denied; other permission kinds keep WebKit's default.

### 2.5 The app's own schemes (feature 5) `C/web_resource.rs`, `L/web_scheme.rs`
- Scheme: a letter then letters, digits, `+-.`, lowercased, not a reserved one (`C/url_scheme.rs:196-212`; RESERVED_SCHEMES list there).
- Only the scheme of the page the APP opened last (src, base URL, load) is navigable (`:136-175`). A web page cannot reach `app-assets://`.
- `WebResource { mime_type, bytes }`; empty or control-char MIME becomes `application/octet-stream` (:189). `WebResourceRequest { url, method, is_cancelled, respond, fail }`; dropping it fails it; an answer after cancel is dropped (:220-277).
- Linux: register each scheme once per WebKitWebContext, mark secure and CORS-enabled; route to the view that asked, else NotFound "the app does not serve it"; 200 with Content-Type, Content-Length, `Access-Control-Allow-Origin: *`; pending ones are cancelled on load COMMITTED (:116) and on view drop (:72,88); answers from other threads go to the main loop.
- Origin is stable (`app-assets://app/`). Only the webview grant is needed, no host entry. Web and Android do not serve schemes.

### 2.6 Downloads (feature 6) `C/webview/downloads.rs`, `downloads/coordinator.rs`, `L/web.rs:748-1117`
- Modes: app listens to "download pending" means the app decides (`accept(path, overwrite=false)` or `cancel()`); listens only to "download" means automatic into `<data dir>/downloads/<id>/<name>`; neither means cancel silently. Id in the path: first 64 chars, non `[A-Za-z0-9-_]` to `_`, empty `_` (:617).
- States started, finished, failed, cancelled; cancel reasons app, timeout, teardown, noListener; sources transfer (default), request, page, none. Payload fields state,id,url,filename,path,source,bytes?,message?,code?,reason? (`coordinator.rs`, `download_payload` :1360). Offer fields id,url,filename,source,mime_type?,bytes?,method?.
- Times: command reply 30 s (`downloads.rs:444`), undecided offer 60 s (:449) then cancelled.
- Texts: "this download decision is not bound to a pending download" (:435), "the web view is not mounted" (:438), "the download listener was removed" (`coordinator.rs:44`). Codes `ERR_NSH_DOWNLOAD_{DISCARDED,DESTINATION,NETWORK,SIZE,STATE,TEARDOWN}` (`C/element/system.rs:709-721`; TEARDOWN from `L/web.rs:1074`).
- An offer from a host not granted is never offered or staged: failed `ERR_ACCESS_DENIED`, transfer released (`coordinator.rs:434-495`). The URL judged is the final one after redirects. `data:` and `blob:` of the page need no host.
- Whole files only: staging dir `.nsh-download-<id>`, mode 0700, beside the destination, identity kept (dev, inode). Stage refuses a relative path, no file name, missing parent (automatic creates it), a directory, an existing file without overwrite ("`X` exists; pass overwrite to replace it") (`downloads.rs:812-915`). Publish: staged must be a regular file, declared size must equal actual; overwrite uses rename, else `renameat2(RENAME_NOREPLACE)`, fallback link+unlink on ENOSYS/EINVAL/EOPNOTSUPP (:916-1011). Cleanup removes the directory only if the identity still matches (:1012).
- Cancel answers only after the writer is confirmed stopped AND staging is cleaned; silence is not proof; a published file is never removed. Finish arriving before the start reply reports started then finished.
- Host: id is `{time:032x}{n:016x}` (:1067); decide-destination always returns TRUE; `set_allow_overwrite(false)`, destination is a path not a URL, staging must be absolute UTF-8 without NUL (:971); declared size unknown if content-encoding is not identity or length 0 (:1042); name is the suggestion else the last URL segment without `?#` (:1056).
- File name cleaning (:1081-1117): last component after `/` or `\`; drop controls, `:`, bidi U+061C, U+200E-200F, U+202A-202E, U+2066-206F; trim; strip leading dots; max 200 bytes keeping the extension; empty becomes `download`.

### 2.7 Keys, focus, inspector, full screen, wheel (feature 7)
- A focused page gets keys first; Escape that the page does not use comes back to the window and leaves the page as it leaves a text field (`L/web.rs:67-74`). WebKit treats arrows as used, so only the history keys are taken before it.
- Full screen: nsh's Linux web.rs has no full-screen code, and its docs speak of element.requestFullscreen for Apple and Android only. There is nothing to copy. WebKitGTK's own default is unverified.
- Tab into and out of the page: nsh code for this was not found/read on Linux. Ours must answer the element's `focus(how)` and call `bn_element_leave`; how WebKitGTK reports "Tab left the page" is unverified.

### 2.8 Loading WebKit (feature 8) `L/webkit.rs`
- `dlopen("libwebkitgtk-6.0.so.4")` :44-70; error "WebKitGTK 6.0 is not installed: ... install it (libwebkitgtk-6.0-4) to show web pages". The `api!` list :90-180 is the exact set of symbols needed; copy it.
- Before the first view (:196-250): run `bwrap --ro-bind / / --die-with-parent true`, skipped if `WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS` or `SNAP` is set or `/.flatpak-info` or `/.dockerenv` exists. On failure report an error that names AppArmor `kernel.apparmor_restrict_unprivileged_userns`; WebKit would otherwise abort the process (g_error).
- Built without the feature, nsh shows "WebView is not available on Linux" in #8c8c8c (our element draws an empty box instead).

### 2.9 Web: the iframe (`R/nsh-platform-web/web/nsh.js`)
- Create :4187-4191 (load listener calls webLoaded :11346). `op_web` :11279-11339.
- Sandbox :11291: allow-forms, allow-popups, allow-popups-to-escape-sandbox, allow-modals, allow-downloads; allow-scripts if JS on; allow-same-origin only for a URL of ANOTHER origin (:11301). Never give it to same-origin or srcdoc pages.
- HTML goes to srcdoc with `<base href>`; bridge only if JS; no-scroll style; before/after scripts with `</script` escaped, after the doctype. URL goes to src with `scrolling="no"` when not scrollable. LoadStart queued as a microtask (:11337).
- Bridge :1584-1606: a MessageChannel with a token; postMessage queued until the port arrives; eval and history.go go through the port.
- canGoBack/Forward always false. Reload resets src/srcdoc. postMessage to `"*"`. injectJavaScript, goBack, goForward work for HTML sources only, else warn once (~:11603-11626).
- No headers, no schemes, no evaluate, no downloads events, no navigation refusal inside the frame.

## 3. Form in our library

New folder `webview/`, namespace `webview`, optional like `system/`: apps that do not name it link no WebKit code.

Names (suggested):
```
pub struct Page { url | html + base_url, headers, user_agent: Option<str>, javascript = true, scrollable = true,
    incognito = false, history_gestures = false, before_scripts: str, after_scripts: str,
    allow_origin: Option<str>, allow_navigation: Option<Vec<str>>, schemes: Vec<str>, downloads: .Off|.Auto|.Ask }
pub struct Grant { hosts: Vec<str>, runtime_origin = false, microphone = false, camera = false }   // net.Hosts is the model, T/net/hosts.blood
pub enum Event { LoadStart(Navigation), Load(Navigation), Navigation(Navigation), Failed { message, code, url },
    Unavailable(Failure), ProcessEnded, Message(str), Evaluated { tag, result }, Download(Download), Offer(Offer), Resource(Request) }
pub fn web_view<Msg>(mut v, key, grant: Grant, page: Page, move s: Style) -> Option<Event>
pub fn reload/back/forward/stop/inject/post_message/load/evaluate/respond/accept_download/cancel_download<Msg>(mut cx, path, ...)
```
- Commands are `cx.tell(path, "reload", data)`. `evaluate(cx, path, tag, script, timeout_ms = 30000)`; the answer comes back as an event with the tag (no closures can be stored). The neighbour for "ask, answer with a tag" is `T/system/event.blood` with `system.Ask`.
- The host list is passed by the app (a `const` grant), since our app.toml has only `web_media`. See question 1.

What stays in Blood (testable without GTK): URL reading and host patterns, grant decisions, scheme check, "which scheme did the app open", header check, evaluate counter/limits/timeouts, download state machine and file name cleaning.
What goes to C: WebKit calls, signals, the schemes, download writing.

Navigation decisions: keep one URL parser, in Blood. Ref the WebKitPolicyDecision in C, tell `navigate {ticket, url, kind}`, and answer with use/ignore through an attribute or command; drop all pending refs in `end`. This relies on WebKitGTK allowing a ref'd decision to be answered later (documented API, from memory: verify first). If it does not, the rule has to be a second C parser with the same table of tests, run against both.
Pitfall: `told_by` is consumed inside draw, after the element was declared, so an attribute holding the verdict is set only in the next pass. Keep it with `v.keep` and call `v.wake(now)`, or make sure the event already causes a second draw (unverified).
Also: an element only speaks while its view is declared. Downloads cancelled by teardown cannot report a stop to the core, so C must own stop-then-clean in `end` (cancel, wait for `failed`/`finished`, delete staging), and the app's "cancelled (teardown)" event must be produced by Blood when it sees the view gone, or not at all (question 4).

Host package: `webview/host/{web.c, webkit_api.h}` with `webview.install()` extern that calls `bn_add_element` for `web/view`. Symbols `bn_web_*`, c_flags with the GTK list as `T/system/package.blood` has it, libs without WebKit (dlopen). Ask for the library only when the first view is made. All signals on the main thread.
Big payloads (scheme resource bytes, html): element attributes are fine for html; resource bytes go by `cx.tell` with a Bytes value.
Web: a JS element factory of the same name inside the web host's registry (from the web looks package), or app-supplied through `run(.., { imports })` `T/web/js/native.js:475-520`; decide when the registry exists.

## 4. Tests

nsh's, to port (file:line, input, expected):
- `C/web_resource.rs:322` scheme check: `App-Image` becomes `app-image`; `https`, `data`, `1app`, `app image` refused.
- `:334` opened `app-assets://app/`: allowed `app-assets://app/other.html?q#f`, `APP-ASSETS://app/`, `app-assets://elsewhere/`, `blob:app-assets://app/0b5c`; refused `app-image://img/1`, `app-assets2://app/`, leading space, `blob:app-image://..`, `blob:blob:..`, `blob:null/..`, `https://app-assets/`, `file:///app-assets:/x`, `app-assets`, empty. Inline HTML without base opens nothing.
- `:400,:416,:426` answer once; dropped request fails; cancelled one drops the answer.
- `C/core/tests/web.rs:45` HTML without webview grant: ACCESS_DENIED. `:90` allowOrigin grants that exact origin only (`HTTPS://Name.Example.net:443/` equals `https://name.example.net`; other port, scheme, subdomain, userinfo refused). `:173` invalid origins `http://h/path`, `?q`, `#f`, `u@h`, `*`, `ftp://h`, `http://*.h`, non-ASCII, `h:80`. `:225` applies to load(). `:277` base `https://bank.example/`, `file:///etc/`, `not a url`, `https://bank.example\@docs.example.com/` dropped, HTML loads; `about:blank` and empty kept. `:398,:454,:523` read at creation. `:711` foreign or late reply ignored. `:750` disposal and timeout free the request (ETIMEDOUT, ABORTED). `:780` order kept with inject and reload. `:855` `["127.0.0.1","*.localhost"]` works; `http://127.0.0.1:*` refused, not narrowed to nothing.
- `C/platform/web_evaluation.rs:116,144,153` null differs from failure; oversized and too deep replies refused.
- `L/web.rs:1327` JS escaping; `:1336` folder names; `:1372` navigation decisions; `:1410` history keys; `:1433` names: `../../etc/passwd` to `passwd`, `..\..\boot.ini` to `boot.ini`, `.profile` to `profile`, `a\0b\7.txt` to `ab.txt`, spaces or `/` to `download`, long é*400 `.gz` to 200 bytes or less ending `.gz`, U+202E removed; `:1461` staging paths; `:1478` `report.pdf?token=1#page` to `report.pdf`, `https://example.test/` to `download`.
- `C/webview/downloads.rs:1080-1160` cleanup removes contents, leaves a renamed replacement, verifies identity.
- `C/core/tests/download_decisions.rs`: `:281` stage on accept, publish on finish; `:362` cancel waits for stop and cleanup; `:397` offer times out; `:431` destination appeared meanwhile is kept; `:480` overwrite, size mismatch fails; `:548` automatic; `:613,:662` host not granted stages nothing; `:712` data/blob need no host; `:743` teardown; `:790` duplicates and foreign replies change nothing; `:945` finish before start reply; `:991` rejected destination keeps the offer; `:1095` finish before cancel reply.
- `R/nsh-platform-linux/tests/host/WebView.test.tsx`: evaluate `1 + 1` gives 2, `Promise.resolve(document.title)` gives the title, throw gives SCRIPT.

Attacks worth adding: empty url/html/script/message; 2 MiB script; 65 evaluates; result just under and over 1 MiB (multi-byte); page redefines `JSON.stringify` or `window.nsh`; message with NUL, U+001F, lone surrogate; right-to-left and emoji titles and file names; view removed during a load, a pending evaluate, a held policy decision, a download, a scheme request; node re-keyed (new view, old ticket ignored); two views with one scheme; redirect to a refused host; iframe in the page to a refused host; process killed, then reload.

## 5. Order of work, and limits

1. `webview/` package with the pure parts (URL/grant/scheme/header/name rules) and their ported tests. Lands alone, needs nothing.
2. Element interface plus rig stand-in tests (events in, tells out, evaluate timeouts). Needs the native element in trunk.
3. GTK host: dlopen, sandbox probe, unavailable event, url/html load after map, load events, reload/back/forward/stop, process ended.
4. Navigation and permission decisions, per-app and incognito session, user agent, JS off, scrollable.
5. Messages, user scripts, evaluate.
6. App schemes.
7. Downloads.
8. History keys and buttons, focus in and out, inspector (only in development builds; we need a way to know the build is one), full screen, wheel.
9. Web iframe.
Each of 3-8 can land alone after its predecessor 3; add a check like `T/checks/host.sh` (Xvfb, a local file and `load_html`, no network needed).

Not verifiable on this machine: camera and microphone capture, the DMA-BUF blank-page race, the AppArmor failure (only the message, by a fake `bwrap` on PATH), touch history gestures, screen reader, a real GPU. If the container cannot run WebKit's sandbox, tests need `WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1` (unverified whether needed).

Questions for the builder
1. Where the grant comes from: a Blood value in the app (suggested) or new app.toml keys compiled in. A runtime value can be widened by app code; nsh's file cannot. If it is in code, `runtime_origin` hardly means anything.
2. Full screen elements: nsh has nothing on Linux. Take the GTK window full screen on `enter-fullscreen`, or leave to WebKit's default?
3. Messages: element tell (lossy for NUL, U+001F) or post?
4. After a view is removed, does the app hear "download cancelled (teardown)"? nsh says yes (`coordinator.rs`, teardown :906, cancel_node :944). Our element cannot tell it from a gone node; a post can.
5. Zoom: in nsh's builder but not in the package's features or the Linux host. Leave out.
6. Download file work in C (suggested, because of teardown and renameat2) or Blood (testable, `T/work/files.blood` has no renameat2).
