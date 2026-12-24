# Building plan: requests on apple, android and web

Paths: ours are relative to the fixed copy `read/`, nsh's to `nsh/src/crates/`. "(unverified)" = from memory or inference, not seen in either tree. Nothing was compiled or run for this plan.

## 0. Four things to know before you start

1. **`net/` is complete above the host.** Redirects, limits, streams, WebSocket framing, TCP, allow-list and test layer are Blood. A platform only has to implement `net/host/net_host.h` (or the `Net` service). Do not port nsh's Rust flow logic again.
2. **Phones cannot run jobs yet.** Every `net` call blocks inside a job, and only `desktop/run.blood` has a `work.Desk`. `mobile/`, `mobile/android/` and `web/` have none. Without step 1 below no Android or iOS app can make a request, whatever the host does.
3. **A browser has no threads.** `Desk.step` runs a job inline and nothing can arrive meanwhile (`work/desk.blood:547`, for-others "Without threads the app stands still"). `net.Net.next` cannot wait there. The web gets the same *types* through a message-based call, not the blocking one.
4. **Android and iOS get no network host at all today.** Android is its own OS to the toolchain (`blood-src/compiler/codegen/target_profile.blood:833-834`: linux + android env becomes `TargetOsKind.Android`), and the linker adds only `common` for anything that is not Linux, macOS or Windows (`compiler/drive_core/workspace/native_link.blood:474-478`). `net/package.blood:11-13` puts hosts under `linux`, `macos`, `windows` only, so `bn_net_*` stays undefined on both phones (inferred from the sources; not built). `@target(os = linux)` does include Android in Blood code (`target_profile.blood:451-457`), so do not let that mislead you about the C side. A phone host has to come in through `common` (guarded C) or through the app's own build (Xcode).

The package says `touches: net/`, but it needs small commits in `mobile/`, `mobile/android/`, `web/`, maybe `work/`.

## 1. What exists

### net (trunk)
- `net/net.blood:34` service `Net` (begin/next/write/finish/end/forget_cookies/random); `:54` Kind {Request, Connection, WebSocket}; `:70` `Call`; `:100` `Proxy` {System, None, At}; `:111` `Event`; `:139` `MOST_WAITING = 1048576`.
- `net/fetch.blood:26` `Request.fetch`; `:174` `prepare` (adds Content-Type, Basic auth, no-cache headers, `User-Agent: blood-native/0.1`); `:208` `drive`; `:232` `one_hop` (redirects and time limits are here); `:220` `.OnlyCached` fails at once.
- `net/socket.blood:89` `WebSocket.open`; `:121` `greet` accepts either `.Head 101` (platform speaks WebSocket) or `.Reached` then raw bytes (core speaks it, `net/frames.blood`); `:160` `Socket.next`; `:308` `say`; `:334` `talk`. `net/tcp.blood:30` `Tcp.open`.
- `net/hosts.blood:49-110` `Hosts.allows`, `layer Only`; `net/scripted.blood:60` `layer Scripted`.
- `net/live.blood:17` `Live = {Wire, System}`; `:33` `spec_of` (letter, u32 length, bytes); `:131` `read_head` (status = second word of the first line; UTF-8 else Windows-1252).
- `net/host/net_host.h`: spec letters `K M U H B F O T P C L Z`; events REACHED 1, SENT 2, HEAD 3, DATA 4, END 5, FAILED 6, TEXT 7, BINARY 8, CLOSED 9; why OTHER 0, NAME 1, CONNECT 2, REFUSED 3, TLS 4, TIME 5, DROPPED 6, ASKED 7, MISSING 8, PROXY 9, LARGE 10.
- `net/host/calls.h` (reuse it): call list, spec parsing `:120`, `say2` `:91`, `read_body` over memory, files and written pieces `:208`, `bn_net_next/read/write/finish` `:271-340`. A host defines `LOCK/UNLOCK`, `open_file/seek_file/tell_file`, `signal_on/off`, `struct host_part`, `wake_host`, and `bn_net_begin/signal/end/forget`. `curl.c` is the model.
- Back pressure contract: the host stops reading while `c->waiting >= MOST_WAITING`; `bn_net_read` sets `c->kicked` and calls `wake_host` when it drops below.

### Web (partial)
- `web/page.blood:130` `web.request(name, url, options)`, `cancel`; `:107` `Message {name, status, body}`; `web/js/page.js:129` `request`: fetch, whole `arrayBuffer`, status and body only. No response headers, stream, limits, WebSocket. A second request of one name does not replace the first.
- `web/host.blood:57` `step_with(..., hear)` delivers the messages.

### Android and mobile
- `AppView.tell(of, bytes)` is thread-safe and becomes a post (`AppView.java:147-160`; `mobile/android/run.blood:145` `read`). `setPostListener` `:143`; app-to-Java posts `:517`.
- `mobile/host/mobile_host.h:42-57`: iOS has `bn_post` (any thread, via `desktop/host/post.c`, `mobile/ios/uikit_post.m`) and `bn_wake`; `mobile.next_post` `mobile/host.blood:49`.
- `mobile/android/host/jni.c:186` `bn_jni_load` caches method ids and registers natives. No `JavaVM` is kept.
- `mobile/android/example/AndroidManifest.xml` has **no INTERNET permission**; `mobile/android/AndroidManifest.xml` is empty on purpose.

### Feature status
| Feature | State |
|---|---|
| NSURLSession on macOS and iOS | open (macOS uses libcurl; iOS has nothing) |
| HttpURLConnection, permission, posts | open (posts exist, see above; rest not) |
| fetch/WebSocket on web with the same types | open (only the untyped `web.request`) |
| Linux's test list on the others | open |

`web: services and surroundings` and `android: services and surroundings` (dependencies) have no entry in `land.log`. The web one also lists "WebSocket, streamed answers, response headers, credentials and redirect options, upload progress". **Check the trunk before step 6** so nothing is built twice.

## 2. How nsh behaves

### Shared numbers
- Chunk 64 KiB (Android `Net.java:25`; ureq `nsh-engine/src/net.rs:55`); Apple bound stream pair 64 KiB (`nsh-platform-macos/src/net.rs:44`).
- Redirects 20 (`nsh-engine/src/net.rs:58`). Connect 30 s, read/response 60 s (`Net.java:109-110`; engine `:88-97`). Deadlines only for connect and head; long bodies are never cut (`nsh-engine/src/net.rs:1-20`). Ours already does this in `one_hop`.
- Error statuses are answers. No events after cancel. Cancel closes the connection.
- nsh follows redirects itself (up to 20), leaves out `Authorization`, `Cookie`, `Proxy-Authorization` for another origin (`website/docs/networking.md:376`). Ours too. **So every host must refuse to follow**.

### Apple (NSURLSession), `nsh-platform-macos/src/net.rs`, `-ios/src/net.rs` (almost the same)
- `defaultSessionConfiguration` (shared cookies and cache), one delegate on the session's serial queue (ios `:112`, macos `:112`). Two sessions, follow and manual; we need only the manual one.
- Redirect refused: `willPerformHTTPRedirection` completes with nil, the 3xx itself is delivered (macos `:341`, ios `:345`).
- Cache: Default → UseProtocolCachePolicy; NoStore/Reload/NoCache → ReloadIgnoringLocalCacheData; ForceCache → ReturnCacheDataElseLoad; OnlyIfCached → ReturnCacheDataDontLoad (`:64-75`). NoStore also answers nil in `willCacheResponse`.
- Pause = `[task suspend]`/`resume` (`:150`).
- Streamed body: `getBoundStreamsWithBufferSize`, a writer thread blocks in `write:maxLength:`; a failed write ends the writer (macos `:246`, ios `:250`).
- `needNewBodyStream` answers nil: a streamed body cannot be sent twice (macos `:358`, ios `:362`).
- Head: URL = final URL else requested; headers from `allHeaderFields`; no status text (HTTP/2, 3); redirected = URL differs.
- Failure text = `localizedDescription` (ios `:374`).
- **Differences between the two:** iOS adds `Content-Type: application/octet-stream` to a POST that has a body and names no type, because CFNetwork would call it a submitted form (ios `:180-192`, test `:449-514`); macOS wraps the start of each request in an autorelease pool, or upload bodies pile up (macos `:173`). **Do both on both.**
- WebSocket on Apple and Android is **not** the platform's in nsh: tungstenite + rustls, Android with `rustls-platform-verifier` (`nsh-platform-android/Cargo.toml:52-53,70-73`, `src/host.rs:713`). The package asks for NSURLSession's WebSocket: a deliberate step beyond nsh.

### Android, `nsh-platform-android/java/com/longbridge/nsh/Net.java`, `src/net.rs`
- Cached thread pool, daemon threads `nsh-net`; one thread per request.
- `openConnection()` (system proxy, system trust); `setInstanceFollowRedirects`, `setRequestMethod`, `addRequestProperty` per header (`:105-112`).
- Body without a Content-Type gets `application/octet-stream`, any method (`:113-116`).
- Streamed: `setChunkedStreamingMode(0)`, asks for each chunk, flushes (`:117-129`). Fixed: `setFixedLengthStreamingMode(len)` (`:130-135`).
- Status `>= 400` reads `getErrorStream()` (may be null) (`:148`). The status line (null key) is skipped.
- Pause blocks the reading thread (`awaitResumed`, `:153`). Cancel: flag, notify, offer END, `disconnect()`.
- `OnlyIfCached` fails "no cached response" (`src/net.rs:119`). No cookie handling is installed anywhere in nsh's Android host (searched `CookieHandler`, only the web view's `CookieManager`).
- INTERNET is in the library's manifest (`xtask/src/android.rs:784`); cleartext only when configured (`nsh-cli/src/android.rs:1301-1305`). nsh does nothing for user-installed certificates.

### Web, `nsh-platform-web/src/{net,websocket}.rs`, `web/nsh.js`
- `fetchStart` (nsh.js:12878): `redirect: follow ? 'follow' : 'manual'`, `cache`, AbortController. A header the browser refuses is skipped silently.
- Network error text: "fetch M URL failed: ... (a network error, or a cross-origin server that does not allow this page's origin)".
- `opaqueredirect` fails: a redirect that must not be followed, or must be checked, cannot be on the web.
- Body: `getReader()` loop, waits while paused; broken body → "the body broke off".
- Streamed upload is collected to a Blob, then sent (browsers cannot stream it).
- Cookies, CORS, forbidden headers are the browser's (`src/net.rs:1-14`). Relative URLs resolve against the page (`website/docs/web.md:546`).
- WebSocket: custom headers are an error, "Browser WebSockets do not support custom handshake headers" (`src/websocket.rs:36-50`). Message over 8 MiB: error, then close 1009, not clean (`websocket.rs:~125`, nsh.js ~12820 checks before copying). `binaryType` arraybuffer (unverified line). While the app pauses, events are held in JS and replayed in order, one task later (nsh.js:12833-12860). Cancel nulls all handlers, then `close()`.

## 3. The form in our library

### 3.1 Jobs on phones (needed first)
The desk must live in one long-running Blood function, as in `desktop.run_working_in` (`desktop/run.blood:38`), because forks are scoped. So give it its own host thread, and pass only bytes between it and the UI thread:
- UI → worker: in `carry_out` of `mobile/run.blood` and `mobile/android/run.blood`, posts with `of == work.NAME` go to a C queue (job boxes are `box_new_shared`, so they cross threads).
- Worker → UI: each `native.Post` from `desk.next` goes through `bn_post` (iOS) or a new Java sink that calls `view.tell`. `LETTER` posts already reach `on` (`native/app.blood:83`).
- Suggested: `@export("bn_app_work") pub fn work(app) { mobile.serve<Job, Msg>(do_job) }` with `mobile.serve` needing `{ mobile.Orders, std.tasks.Tasks, std.sys.Clock, std.sys.Env }`; `Orders { fn next(ms) -> what; fn ring(); fn tell(post) }`.
- The loop is `go_on_at` + `run_working_in` in other words: wait for an order or a ring up to `desk.patience`; `desk.heed` it; drain `desk.next`; `sweep`; fork a hand while `desk.wants_hand()`; `desk.begin()`; on end `desk.end()`, join, `close`. `toll`'s ring pushes a ring into the same queue.
- `Desk.heed` is not `pub` (`work/desk.blood:333`): put the loop into `work/` or add one `pub` function there.
- **Trap: keep the bound.** `desk.next` frees one of `room = 64`. If the worker forwards everything at once, a fast stream grows the UI queue without end. Let at most about 32 forwarded posts be untaken (counter lowered when the UI takes one), and ring when it drops.
- `Options.within` needs `desk.look(scene)`, which the worker cannot see. Send the ids, or document it as not honoured on phones.
- The thread belongs to the program, not the view: `AppActivity` keeps the program across recreation (`AppActivity.java:33-40,158`), so the sink must be re-pointed in `AppView.show` (`:110`).
- A trap inside a job ends that export; the host restarts it, or says that work is gone.

### 3.2 Android host
Do **not** call Java from Blood's pool threads. Keep the shape of `curl.c`:
- `net/host/android.c` with `calls.h`: one pthread, attached to the JVM once, takes new, written-to, resumed and ended calls and calls static `blood.host.Net` methods; Java's pool threads report through registered natives that `LOCK(); say(...)`.
- Get the VM: `jni.c` declares a weak `bn_net_java(JavaVM*, JNIEnv*)` and calls it from `bn_jni_load`; there, `FindClass("blood/host/Net")`, keep a global ref (`FindClass` from a native thread cannot see app classes), `RegisterNatives`.
- Linking: put `android.c` in `common` of `net/package.blood` (the only key Android gets), body empty without `jni.h` (the `__has_include` ladder of `jni.c:8-22`; `common` then needs the JDK include flags of `mobile/android/package.blood`, and must still compile with MinGW and for iOS). It defines `bn_net_*` only under `__ANDROID__`. On desktop Linux, where the JVM tests run, `curl.c` is linked too: have it forward to a table of functions that `android.c` registers once a VM is handed over (weak symbol). So the Java path is testable on the JVM and Android links one host.
- Java `mobile/android/java/blood/host/Net.java`, port of nsh's, changed:
  - `setInstanceFollowRedirects(false)` always.
  - connect timeout = the call's `T`; **no read timeout** (core times the head, SSE must live).
  - proxy: `P` absent → `openConnection()`; empty → `Proxy.NO_PROXY`; URL → `new Proxy(HTTP or SOCKS, InetSocketAddress.createUnresolved(h, p))`, with user:password as `Proxy-Authorization`.
  - body: C keeps it (`read_body`), Java pulls through `nativeBody(id, byte[]) -> n / 0 later / -1 end`; closed bodies use `setFixedLengthStreamingMode(long)`, open ones chunked. Report SENT from `say_sent`.
  - headers in order: loop `getHeaderFieldKey(i)/getHeaderField(i)`, not the map. Write them as ISO-8859-1 bytes into the HEAD text.
  - compression: set `Accept-Encoding: gzip` yourself when `Z` is not 0 and the app named none, and unwrap with `GZIPInputStream`; then the headers stay, as with curl, and the JVM behaves like the phone.
  - cookies: one `java.net.CookieManager` used by hand (`get(uri, ...)` before, `put(uri, headers)` after) when `C` is not 0; `forget` → `removeAll()`. Not `CookieHandler.setDefault` (process-wide).
  - `nativeData` returns whether to wait; wait on the call's monitor until C says resume.
  - errors: UnknownHostException → NAME; ConnectException with "ECONNREFUSED"/"refused" → REFUSED else CONNECT; NoRouteToHostException → CONNECT; SSLException family → TLS; SocketTimeoutException → TIME; EOFException or an IOException after the head → DROPPED; proxy tunnel failure (407, "CONNECT") → PROXY; cleartext refused ("Cleartext HTTP traffic ... not permitted") → TLS with those words.
- Risks to test early: `setRequestMethod("PATCH")` throws on the desktop JVM, Android's accepts it (unverified); a GET with `doOutput` turns into POST; non-ASCII header values may be rejected (`live_tests.blood` sends `X-Own: ä`); an empty POST may get a form Content-Type, which curl does not send.
- `proguard.pro`: keep `blood.host.Net` natives and static methods.
- Example: `<uses-permission android:name="android.permission.INTERNET"/>`; `res/xml/network_security.xml` with trust-anchors `system` and `user` plus `android:networkSecurityConfig` (needed for "user certificates": apps targeting API 24+ ignore them otherwise; a debug-only `<debug-overrides>` is the cautious form, see Questions). Give the example one request.

### 3.3 Android raw connections (Kind Connection and WebSocket)
- `java.net.Socket`, for TLS `SSLSocketFactory.getDefault()`, with SNI and **`SSLParameters.setEndpointIdentificationAlgorithm("HTTPS")`**: a bare SSLSocket does not check the host name.
- Proxy: own `CONNECT host:port` exchange (curl.c does `HTTPPROXYTUNNEL` for both kinds); `.System` via `ProxySelector.getDefault().select(URI("https://host:port"))`.
- REACHED once connected (the URL may be `ws/wss/http/https`); then DATA both ways; END when the peer is done; `finish` = `shutdownOutput` for plain sockets only. One reader and one writer thread per connection. The core does the WebSocket protocol.

### 3.4 Apple host: `net/host/apple.m` (ARC, on `calls.h`, pthread mutex as curl.c)
- `net/package.blood` macos: `c_sources: ["host/apple.m"]`, `c_flags: ["-fobjc-arc"]`, `frameworks: ["Foundation"]` (`desktop/package.blood:75-99` is the model). iOS gets neither `macos` sources nor frameworks: add the file (and Foundation) to `mobile/ios/app.sh` (compiles `"$here"/*.m` only) and `example/project.yml` (`sources: path: ..`), or to `library.sh` (check whether a staticlib carries package C; unverified).
- One `NSURLSession`, delegate with serial queue, map task → call id. `timeoutIntervalForRequest` very large (its default 60 s of silence would cut SSE; unverified). Connect limit is the core's.
- Delegate: response → HEAD (build `HTTP/1.1 200 X\r\nName: value\r\n`), data → DATA and suspend at `MOST_WAITING`, resume on `kicked`; redirect → nil; `didSendBodyData` → SENT (write the 16 bytes from its numbers, not `say_sent`, whose `c->sent` counts what was read); complete → END or FAILED.
- `allHeaderFields` is a dictionary: order lost and repeated headers joined with ", " (also `Set-Cookie`), so `headers_of` differs. Split Set-Cookie with `NSHTTPCookie` or document it.
- Body: always a bound stream pair fed from `read_body` when there is a body (files stay in C); closed bodies also set `Content-Length` (unverified that NSURLSession honours it). POST without a type: `application/octet-stream`. `@autoreleasepool` around each start.
- Proxy: System → default; None → `connectionProxyDictionary = @{}`; At → keys `HTTPEnable/HTTPProxy/HTTPPort/HTTPSEnable/...` or SOCKS. The dictionary is per configuration, so keep one session per distinct proxy. Proxy credentials come through `didReceiveChallenge` with `protectionSpace.isProxy` (unverified).
- Cookies: `HTTPShouldHandleCookies = !no_cookies`; forget → remove all from `sharedHTTPCookieStorage`.
- WebSocket: `webSocketTaskWithRequest:` / protocols in the `Sec-WebSocket-Protocol` header; on open HEAD `HTTP/1.1 101 X\r\nSec-WebSocket-Protocol: p`; messages TEXT/BINARY; close CLOSED (2 bytes code + reason); `maximumMessageSize = L` (default is 1 MiB, ours 8 MiB); answer LARGE with the number as text; `bn_net_write` kinds TEXT/BINARY are queued in `c->out` with `o->kind`. Receive next only while `waiting < MOST_WAITING`. Ping is answered by the system. Redirect refused.
- Connection kind: `streamTaskWithHostName:port:` + `startSecureConnection` (deprecated in new SDKs, unverified) or Network.framework `nw_connection` (already linked for desktop/iOS). Pick the latter for TLS and proxies if it builds; otherwise say `.Unsupported`.
- NSError → why (codes from memory, unverified): -1001 TIME; -1003, -1006 NAME; -1004 REFUSED if the underlying POSIX error is ECONNREFUSED else CONNECT; -1005 DROPPED; -1009 CONNECT; -1022 (App Transport Security) and -1200..-1206 TLS; -1002, -1000 ASKED; proxy CFNetwork errors 306, 307, 310 PROXY; else OTHER with `localizedDescription`.
- ATS refuses `http://` to real hosts; keep it, and say so in the doc comment of `net/net.blood:1-30` with the Info.plist key for local testing (`NSAllowsLocalNetworking`).

### 3.5 Cache modes
`Call` (`net.blood:70`) has no cache field, and `drive` fails `.OnlyCached` itself (`fetch.blood:220`). nsh's Apple and web hosts use the platform cache; ours would cache silently with NSURLSession's default policy. Smallest form: `pub cache: Cache = .Default` in `Call`, a spec letter (`A`) in `net_host.h`/`spec_of`; Apple maps it as nsh does (OnlyCached → DontLoad, miss → NotCached needs a new why or words); curl, WinHTTP, Android ignore it, and `drive` keeps failing OnlyCached except where the host says it has a cache. Minimum acceptable instead: Apple sets `URLCache = nil` and `net/request.blood`'s `Cache` doc stays true.

### 3.6 Web
`web/package.blood` gets `Dep { name: "net" }` (check that `net` type-checks for wasm32 and leaves no `bn_net_*` import; `native.js` also lets page authors use no `bn_` names; unverified). New `web/net.blood`, names beside `web.request`:
```
pub fn fetch(name: str, r: net.Request, only: Option<net.Hosts> = .None) needs { Page }
pub fn Message.answer(m: Message) -> Option<Result<net.Answer, net.Failure>>
pub fn Message.piece(m: Message) -> Option<(net.Answer, Vec<u8>)>   // if streaming: fetch_stream(name, r)
pub fn connect(name: str, w: net.WebSocket) needs { Page }
pub fn Message.said(m: Message) -> Option<Result<Heard, net.Failure>>   // Said(net.Said) | Closed(net.Closed)
pub fn say(name: str, text: str)  pub fn say_bytes(name, bytes)  pub fn hang_up(name, code = 1000, reason = "")
```
- `web.cancel(name)` also ends sockets. `fetch`/`connect` of a used name cancels the old one first (nsh and `work.start` semantics).
- Get method, address, headers and body bytes from the same code as the desktop: `prepare` (`fetch.blood:174`) is `priv` and needs `Net` only for the multipart mark; split it into a pure function taking the mark and make it public. `Body.parts` is package-visible. `.File` bodies → `.Unsupported`. `data:` answers in Blood (`address.blood:97`).
- Through the byte stream (page imports, not the node wire): spec = method, url, headers, body, `most`, limits, redirects, cache → `bn_fetch`; back: one `MESSAGE` event (kind 101) whose body is tag + status + final URL + redirected + header block + bytes (helpers `pack`/`parts` exist in `page.js`/`page.blood:181`). `web.request` stays as it is.
- JS: `credentials` = cookies ? 'same-origin' : 'omit'; `cache` Default/reload/only-if-cached (`only-if-cached` needs `mode: 'same-origin'`); redirects Follow → 'follow'; Refuse/ByHand, or `only` set → 'manual', and an opaque redirect fails (`.Redirected("")` for Refuse, `.Unsupported` for ByHand). Check the list before sending (`Hosts.allows`, and `allows` with "GET" for sockets). Since a followed redirect cannot be checked, `only` implies manual.
- Limits in JS timers: `connect_limit + answer_limit` until the head, `limit` for all; `most` enforced while reading with `getReader()` (abort, `.TooLarge`), and early from Content-Length. Fetch throws `TypeError` for everything: `.Unreachable(text)`.
- `set-cookie` is hidden from pages; `headers_of("set-cookie")` is empty. Document it.
- WebSocket: headers non-empty → `.Unsupported(nsh's sentence)`; validate URL, protocols, close code (1000 or 3000..4999) and reason (≤ 123 bytes) in Blood as `socket.blood` does; `binaryType='arraybuffer'`; drop messages over `most` with close 1009 before copying; `close_limit` 5000 ms then report `NO_CLOSE` 1006; detach handlers on cancel; `bufferedAmount` over 8 MiB → refuse to queue more. No pause: messages queue in `App.queue`; say so.

## 4. Tests

### nsh's
- `nsh-platform-ios/src/net.rs:500` POST bytes/streamed without type → server sees `application/octet-stream`; named type kept; PUT and empty POST get none.
- `nsh-engine/tests/engine/fetch.rs:106` PUT echo through the platform seam; aborting a slow URL reaches the network as cancel.
- `.../fetch.rs:176` engine dropped → fetches in flight are cancelled (for us: app closed, `desk.end`).
- `.../websocket.rs:277` handshake answered by a redirect → fails, the target is never contacted.
- `.../websocket.rs:315` messages sent before the peer's close (code 4000) are all read, then the end.
- `.../websocket.rs:352` pending writes are capped (server that never reads).
- `.../websocket.rs:382` 64 × 1 byte and 24 × 1 MiB with a slow reader: peer held back, nothing lost.
- `.../websocket.rs:421` connection dropped without close frame → read fails.
- `.../net.rs:95` socket ping/pong and limits; `:154` close ends a pending read and write; `:212` app gone closes sockets; `:247` refused port → the right error.
- `nsh-testing/src/headless/net_fetch_tests.rs` chunked SSE across the real network: events arrive while the server still speaks.

### The Linux list to run against each host
- `net/live_tests.blood:27,56,90,117,131,146,174,187,249,290,303,380,401,431`, `net/checks/drive.c` (C host alone) and `checks/main.blood` + `server.py` (TLS 1.3, 1.2, wrong name, proxy, WS/WSS direct and tunnelled).
- Android: a Robolectric test in `mobile/android/checks` whose library export runs these against `server.py` (maven and javac are installed; whether maven's cache holds Robolectric offline is unverified). The JVM's `HttpURLConnection` is not Android's: say which differences remain unproven. Also run `drive.c` if you can create a JVM in it.
- Web: extend `web/checks/run.cjs` (its server at `:26`; request checks near `:789-814`) with status, headers, stream, limit, cancel, replace, redirect modes, CORS refusal, WebSocket echo/close/large.
- Mobile jobs: in `mobile/run_tests.blood` and `mobile/android/run_tests.blood`: a job's answer reaches `on`; cancel; 10,000 `tell`s stay bounded; app stopped mid-job; view replaced mid-job.
- Core without network: keep `scripted_tests.blood` as is.

### Attacks
- Empty: empty body, header value, WebSocket message, 204 with no error/input stream (Java null).
- Huge: 100 MB answer with `most` default → TooLarge without holding it; 1 GB file upload from C without loading it; header block over 1 MiB; 8 MiB + 1 message.
- Non-ASCII and right to left: UTF-8 path, query and header values, Arabic text in `stream_text` cut inside a letter, IDN host.
- Removed while open: cancel during DNS, TLS handshake, proxy CONNECT, upload, a paused (full) download; `bn_net_end` racing a delegate or Java callback (check `call_of` under the lock, never keep `struct call*` in Java or ObjC); activity recreated or destroyed mid-request; page closed (`Page.close`); 1,000 calls started and dropped.
- Allow-list: redirect to a host not listed; `https://ok.com@evil.io`.

## 5. Order of work (each step lands alone)
1. Jobs on phones (3.1) with the no-VM run tests. Provable here.
2. `net/` link layout: the `common` entry for Android, curl forwarding, confirm that an Android cdylib that uses `net` links (needs the NDK). Existing tests stay green on Linux.
3. Android requests (3.2) + permission + example. JVM-provable.
4. Android connections and WebSocket (3.3). JVM-provable.
5. Cache field (3.5) if wanted.
6. Web (3.6), after checking what "web: services and surroundings" landed. Chromium-provable.
7. Apple (3.4). Type-check only: `scripts/check-gnustep.sh --types` with `scripts/apple_declarations.h` as the pattern (GNUstep's NSURLSession headers here: unverified); add a step to `scripts/first-mac.sh` that runs `net/checks/run.sh`. Note that NSURLSession ignores `SSL_CERT_FILE`, so those checks need the test CA trusted by hand or a test-only hook (never in release builds).
8. Docs: `net/net.blood` header and `Proxy.System` comment for Apple and Android; a list of differences per platform.

Not verifiable on Linux: anything run on Apple (delegates, ATS, proxies, HTTP/2/3, iOS build); Android's own HTTP stack, network security config, user certificates, PAC/system proxy, VPN, cleartext policy, NDK link, thread attach on a device; browsers other than Chromium.

## Questions the builder has to decide
- Web: message-based calls as in 3.6 (recommended) or leave `web.request` to the web package and only add `Message.answer`? The blocking call cannot exist without threads.
- User certificates on Android: trust them in release (as the feature line reads) or debug only (safer; nsh does neither)?
- Apple WebSocket/TCP: the system's (as the package says) or the core's frames over a connection (one code path, what nsh effectively does)? Connection kind is needed either way.
- macOS: drop libcurl entirely (recommended) or keep as fallback?
- Cache modes: field in `Call`, or caches off on Apple and leave web's `cache` only?
