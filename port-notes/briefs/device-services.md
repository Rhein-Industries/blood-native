# Building plan: device services

Paths: `N:` is nsh (`scratchpad/nsh/src/`), `X:` is `N:crates/nsh-extra/src/`, everything else is our tree (`scratchpad/read/`).
"Unverified" means read from no source here, or not run. Nothing was compiled or run for this plan.

## 1. What we have today

No `device/` or `packages/device` exists. State of the eight features:

| # | Feature | Today |
|---|---------|-------|
| 1 | Share with answer | macOS only, in package `system`: `Ask.Share` system/ask.blood:112, type `Share` :122, checks :139-154, `Event.ShareEnded` system/event.blood:35, host system/host/macos_media.m:104-156. Windows refused (windows.c:425), Linux refused (linux.c:383). Android, iOS, web: none. |
| 2 | Photo picker | Rules done: packages/pickers/files.blood (`ImagePick` :20, `plan` :52, `scaled` :73, `dialog` :87, `finish` :96, `PickedFile` :141), tests files_tests.blood. macOS host: `Ask.Pictures` system/ask.blood:35, `PicturePick` :193, host macos_files.m:173. Linux refused (linux.c:385); no Windows case found. No phone or web request, no in-page picker. |
| 3 | Take a photo | none |
| 4 | Position | none |
| 5 | Push | none. appdata/notifications.blood:39-180 is local notifications only. |
| 6 | Speech, photo library | none |
| 7 | Permissions, usage texts | Desktop bundler only: `Macos.info`/`entitlements` packages/bundler/app.blood:94-98, read from TOML read.blood:148-149; web_camera/microphone macos.blood:132-134, :244-249. The bundler writes no Android or iOS app. Android library manifest is empty (mobile/android/AndroidManifest.xml). iOS apps bring their own Info.plist (mobile/ios/app.sh:4-25). |
| 8 | Ask and fake | The pattern exists: `system.Provider` system/provider.blood:19-35, `Ask.of`/`Event.post` system/ask.blood:242-246, system/event.blood:130-133, window-less app test system/desk_tests.blood:175-198. Nothing for device services. |

Pieces to use:
- Posts: `native.Post{of,bytes}`, `native.Outside`, `View.post`, `Cx.post` (native/post.blood:11-86).
- Android: posts go straight to Java (mobile/android/run.blood:151-156 calls `Host.post`, not `native.Outside`). Java: `AppView.setPostListener(of, l)` and `tell(of, bytes)` from any thread (AppView.java:142-160); delivery is queued with `handler.post` (:517-521). A post nobody takes is only logged.
- iOS: posts go to the `native.Outside` around `mobile.step_in` (mobile/run.blood:158-167); `Alone` drops them (mobile/host.blood:60-62). ObjC talks back with `bn_post` (mobile/ios/README.md:49-53).
- Web: posts go straight to JS (web/host.blood:101 -> page.js:102-106, `options.onMessage(name, text, bytes)`); JS answers with `app.send(name, data)` (native.js:351, :471-477), which arrives as `.Post` (web/host.blood `work`, `MESSAGE` branch :73).
- `Cx.app_settings` (native/ask.blood:28, `CAN_APP_SETTINGS` surroundings.blood:113) is what an app offers after a refusal.
- `appdata.admit_open_url` (appdata/open_url.blood:10) refuses the same seven schemes as nsh's share (:5 vs X:share/mod.rs:133-141).
- `LinkInbox.receive_text` (appdata/link_inbox.blood:111-116) is the other direction of share; leave it.

Consequence: on web and Android no Blood layer sits between the app and the platform. Rules that must hold everywhere therefore belong in a pure Blood model that the app keeps (section 3), not in a host layer.

## 2. How nsh behaves (the parts to port)

Every service: `available()` asks whether it is there; a backend can be set that replaces the platform; nothing works in a terminal host.

### 2.1 Share (X:share/mod.rs)
- Limits: title and text <= 1 MiB each (:117), URL <= 16 KiB (:120), files <= 100 (:123). Request: title, text, url, files (absolute paths), anchor (:147). Empty title/text count as absent (:202-206).
- Check (:213-238): needs text, url or files; title alone is refused; URL (:254-269) absolute, no whitespace or control characters, scheme not javascript, vbscript, data, blob, file, about, asset. Our `share_mistake` (system/ask.blood:139-154) matches this; `admit_open_url` refuses space and control characters (appdata/url.blood:32-42).
- Text+URL as one string is `text\nurl` (:310-317). File type for the chooser: same type; else same kind `kind/*`; else `*/*` (:324-334).
- Answer: `shared` or `dismissed` (default), plus target app if known (:339-373). Errors: failed (no code), unavailable, denied (:396-430).
- Order in `show` (:608-642): permission, check, then the new request replaces the open one (the earlier is answered dismissed). A rejected request does not replace. A dismissal wins over a late answer of the replaced sheet.
- None on Linux, terminal, headless (:680-702): "this platform has no share sheet".
- Android (X:share/android.rs): `ACTION_SEND`, `ACTION_SEND_MULTIPLE` for >1 file (:32-33, :296-298); `EXTRA_TEXT` = combined, `EXTRA_SUBJECT` and `EXTRA_TITLE` = title, chooser title = title; type = common type or `text/plain`; files as `content:` URIs, only files in the app's own storage (else unavailable), `ClipData` + read grant 0x1. The chosen app comes by an `IntentSender` broadcast `{pkg}.nsh.SHARE.{code}` (:144), codes from 0x5300, flags UPDATE_CURRENT 0x08000000 | MUTABLE 0x02000000 (SDK >= 31) (:44-46), RECEIVER_FOREGROUND 0x10000000 (:42); target from `EXTRA_CHOSEN_COMPONENT` (:38). Chooser closed and no broadcast within 100 ms (:51) = dismissed. No chooser = "share: no share sheet is installed" (:104).
- iOS (X:share/ios.rs): `UIActivityViewController`; iPad popover at the anchor. A sheet that vanished without a callback is looked for every 500 ms (:405) = dismissed. Waits for a busy presenter 120 looks of 16 ms (:480-484). Saving to Photos needs `NSPhotoLibraryAddUsageDescription`. Target = activity type.
- macOS (X:share/macos.rs): watches every 250 ms (:97); title = subject; shared when the service reports, or the person is back in the window for 2 looks (:106), or after 8 looks without ever leaving (:101); dismissed after 10 min away (:111). Ours (macos_media.m) only answers from delegate callbacks, so a silent service never answers: add the watch.
- Web (X:share/web.rs): `navigator.share`; files refused "share: a page shares no local files" (:121). Available: `share` exists and `canShare({text:"share"})`, else permissions/feature policy `web-share` (:72-101). `canShare(data)` false = unavailable. Resolve = shared, no target. `AbortError` = dismissed (:17); `NotAllowedError`, `InvalidStateError` = unavailable; else failed "share: <message>". Needs a user gesture.
- Windows (X:share/winrt.rs): `DataTransferManager`; poll 250 ms (:29), no request within 12 polls = "share: the share sheet did not open" (:32), destroyed grace 1 (:36), back 4 (:40), stayed 8 (:44), give up 10 min (:48). URI type http/https web, else application; title fallback: title, window title, first file name, URL host or URL, "Share". Read the whole file before porting; its tests are in it.

### 2.2 Camera (X:camera/mod.rs)
- Request: max side (none), quality (default 0.9, always set) (:57-75). It is a pick with limit 1, format Compatible: so always re-encoded as JPEG (unless scaled PNG), upright, without metadata. Cancel = `None`, not an error.
- Name `IMG_<unix seconds>.jpg` (:198-205). Codes denied `EACCES` (:48), unavailable. Desktop, web, headless: unavailable "there is no camera to take a photo with here" (:218). TS refuses maxDimension < 1 and quality outside 0..1.
- Android (X:camera/android.rs): `android.media.action.IMAGE_CAPTURE` with extra `output` = a content URI of cache `photo.jpg` (:29-30, :141), grant 0x1|0x2 (:32) and `ClipData`. Ask `CAMERA` only if the manifest declares it (undeclared needs none). One at a time: "the camera is already showing for another photo" (:75). OK with empty file: "the camera app wrote no photo" (:95). Not OK = cancel. No app: "no camera app is installed" (:99). Delete the file always.
- iOS (X:camera/ios.rs): `UIImagePickerController`, source camera (:45), full screen; needs `NSCameraUsageDescription` (:126-130); none in simulator or Catalyst; asks authorization; one at a time (:149); dismissed by others = "the camera was closed without a photo" (:293).

### 2.3 Position (X:location/mod.rs)
- Authorization: NotDetermined (default), WhenInUse, Always, Denied, Restricted; reading allowed for WhenInUse/Always (:116-139).
- Accuracy: Best, High (~10 m), Balanced (default, ~100 m), Low (~1 km) (:143-154). Request: accuracy, distance filter (watch only), timeout (once only) (:158-169). Filter must be finite and >= 0, "`distanceFilter` must be a number of metres, not X"; timeout > 0 "`timeout` must be longer than zero" (:172-183). A timeout too large for the clock means never (:192-205).
- Position (:212-258): latitude, longitude, accuracy, altitude?, altitude accuracy?, heading?, speed?, timestamp (ms since 1970). Unknown is none, never 0. Distance: haversine, radius 6_371_008.8, `2R*asin(min(sqrt(a),1))`.
- Errors (:264-338): `EACCES` "the user does not let the app read the device's location"; unavailable "this platform reports no location (macOS, iOS, Android, Windows and the web do)"; `ERR_POSITION_UNAVAILABLE`; timed out "no position came in time".
- Watch (:546-612): once clears the filter, watch clears the timeout. Drop a position whose distance from the last REPORTED one is strictly less than the filter; the first passes; errors pass; an error ends the read; stop = nothing more, not even queued ones at our side. `authorization()` with no platform = NotDetermined; `request_authorization` errors.
- Android (X:location/android.rs): permissions FINE, COARSE, BACKGROUND (:39-41). Any foreground granted = WhenInUse, with background = Always; never asked = NotDetermined; refused = Denied (:112-138). Fix is fresh if <= 10 s old (:52): a kept fresh fix answers at once; a once-read ignores older ones; same timestamp is not repeated. Interval 1000 ms Best/High, 5000 Balanced, 10_000 Low (:303-305). SDK >= 31 fused provider with quality 100/102/104; else GPS (with fine only; if Best/High or no network) plus network, min distance 0. Messages "location is off in the system's settings" (:205), "no location provider is on" (:271). Altitude only with MSL altitude (SDK >= 34). Timeout counts the time of the permission prompt. One listener for all reads, most precise accuracy wins, removed with the last.
- Apple (X:location/apple.rs): nsh polls `manager.location` every 250 ms (:30); fresh 10 s for once (:34); accuracy -1 (best), 10, 100, 1000 m; services off = position unavailable "location services are off in the system's settings"; available only with `NSLocationWhenInUseUsageDescription` or `NSLocationUsageDescription`; negative accuracy/speed/course = unknown. A CLLocationManager delegate would do as well.
- Windows (X:location/winrt.rs): denied 0x80070005 (:20), timeout 0x800705B4 (:22); access 3 = Restricted; desired meters none/10/100/1000 (:65); movement threshold = filter if > 0; fresh 10 s (:170); max op timeout 24 h (:174); only geoid altitude; duplicate timestamps skipped.
- Web (X:location/web.rs): high accuracy for Best/High (:160); timeout clamped to u32 ms (:165); a watch goes on after errors other than denial (:185), a once-read ends with any error (:172); codes 1 denied, 2 position unavailable, 3 timed out (:16-20); permission state granted = WhenInUse, denied = Denied, prompt = NotDetermined (:90-125); request = one read. Secure page only.
- Linux: nsh has nothing. GeoClue is our goal. From memory, unverified: system bus `org.freedesktop.GeoClue2`, `/org/freedesktop/GeoClue2/Manager.GetClient`; on the client set `DesktopId` (app id, required), `RequestedAccuracyLevel` (Best/High 8 exact, Balanced 6 street, Low 4 city), `DistanceThreshold`; `Start`, signal `LocationUpdated(old, new)`, `Stop`; location properties Latitude, Longitude, Accuracy, Altitude (-DBL_MAX unknown), Speed and Heading (-1 unknown), Timestamp (seconds, microseconds). Check against the installed XML before writing.

### 2.4 Photo picker and library
- Pick (N:crates/nsh-core/src/picker.rs): ported already (section 1). Missing: cancel = empty list; a host that cannot code gives only what needs no coding. Note `system.PicturePick` (paths) and `pickers.ImagePick` (bytes) are two shapes of one thing.
- Android reference N:crates/nsh-platform-android/java/com/longbridge/nsh/Picker.java:27-38: system Photo Picker (`ACTION_PICK_IMAGES`, API 33, or 30+ with the extension), else `ACTION_GET_CONTENT`; no permission; result to a headless fragment the host adds itself; reading and coding on its own thread.
- Embedded picker (X:photos/picker.rs): iOS 17+ only, elsewhere takes no room; selection limit 100 (0 = system's most) (:213-214); filter images (default), livePhotos, screenshots; `Change(ids in selection order)` on each change; `deselect(id)` (:241); an id reads only while selected and shown, else not found "no photo {id} is selected in a photos picker" (:61). No preselection if limit is 1. N:website/docs/nshm.md:325-367.
- Library (X:photos/mod.rs, iOS only): Access Full, Limited, NotDetermined, Denied, Unavailable (default) (:92-114); recent limit <= 1000 (:87), TS default 30; thumbnail default 256, max 2048 (:788-794); `recent` (:326-345) checks access first, limit 0 = empty; not determined = denied "the user has not let the app read the photo library yet: request access first"; choose-more only when Limited, Full = denied "the app reads the whole library: there is no selection" (:407-424); changes are coalesced into one notice. iOS statuses 0 not asked, 1 restricted, 2 denied, 3 full, 4 limited (X:photos/ios.rs:50-54, :105-109).

### 2.5 Push (X:push/mod.rs)
- Token: iOS bytes as lowercase hex (:100-136). Notification: id (empty for background), thread id (`aps.thread-id`), payload JSON (:151-170).
- In-front presentation: banner, list, sound, badge, all true (:197-248); a per-thread override (empty thread = none); a decider function last.
- Background result NoData (default), NewData, Failed; merged NoData < Failed < NewData (:252-284); answered once, when the last holder lets go (:286-335).
- Events (:388-412): Token, RegistrationFailed, Notification, Background, Press.
- `register`: unavailable "there are no remote notifications here" without platform or provider; failure "the device was not registered: {m}" (:701); the answer may wait while offline. Token is told to listeners only when changed.
- Waiting: presses wait for the first listener, at most 16, oldest dropped (:94, :933); background deliveries wait 5 s (:87), must be done 25 s after arrival (:91); tokens and in-front arrivals do not wait.
- `close_thread("")` fails "a thread is named by a non-empty id" (:574); closes that thread's remote notifications, not the app's own local ones.
- Android has no push of the system: a `PushProvider{register()}` binding (:456-471) feeds `provide_token/...` (:640-661). Press extras become the payload with empty id/thread (X:push/android.rs). iOS: `registerForRemoteNotifications` (X:push/ios.rs). Desktop, web: none.

### 2.6 Speech (X:speech/mod.rs)
- Request: lang (none = the person's), interim (true) (:133-150). Events Start, Result{whole transcript, is_final}, End{error} (:155-175). Errors: not-allowed, no-speech, audio-capture, network, language-not-supported, unavailable, failed (:198-226). Nothing after End.
- `stop` = finish: a final result then End. `abort` = End at once, unreported text dropped. Dropping = abort.
- One session: a new one ends the old without error (other engine: audio-capture) (:431-446). A refused one does not touch the running one. Stop asked before listening = End without Start (:506).
- Lang (:698-710): non-empty, <= 35 bytes, parts split on `-`/`_`, each non-empty ASCII alphanumeric.
- Web (X:speech/web.rs): `SpeechRecognition`/`webkitSpeechRecognition`, continuous (:127), transcript = best results concatenated, trimmed; `aborted` none; `no-speech` while stopping after hearing = none; `service-not-allowed` = not-allowed (:32-45); unknown while stopping none else failed; on finish a final result if no error and text non-empty.
- Android (X:speech/android.rs): `RECORD_AUDIO`; `android.speech.action.RECOGNIZE_SPEECH`, model `free_form`, extras LANGUAGE, PARTIAL_RESULTS (:39-47); stop limit 3000 ms (:51). Error codes: 5..=7 while stopping after hearing = none; 6,7 no-speech; 1,2,4,11 network; 3 audio-capture; 9 not-allowed; 8,10 unavailable; 12,13 language; else none if stopping else failed. Empty final results = no-speech.
- Apple (X:speech/apple.rs): 3000 ms stop timeout fails a session without final result (:465-469); `kAFAssistantErrorDomain` 1110/203 no-speech, 1107 network, `kLSRErrorDomain` 102 language, `NSURLErrorDomain` network, else failed (:423-439). Read that function for the stopping/cancel cases.
- Windows (X:speech/winrt.rs): HRESULT table :25-53, completion statuses :59-95, stop limit 3 s (:170). Not named in the feature list; leave for last.

### 2.7 Declarations (N:crates/nsh-extra/Cargo.toml:165-231)
| Service | iOS / macOS Info.plist | Entitlement | Android |
|---|---|---|---|
| camera | NSCameraUsageDescription "The app takes photos with the camera." | | query `IMAGE_CAPTURE` |
| photos | NSPhotoLibraryUsageDescription "The app shows your recent photos so you can add them quickly." (iOS) | | |
| location | NSLocationWhenInUseUsageDescription "The app shows where you are." (macOS also NSLocationUsageDescription) | com.apple.security.personal-information.location | ACCESS_FINE_LOCATION + ACCESS_COARSE_LOCATION |
| push | UIBackgroundModes [remote-notification]; no aps-environment | | |
| speech | NSMicrophoneUsageDescription "The app listens to what you say.", NSSpeechRecognitionUsageDescription "The app turns what you say into text." | com.apple.security.device.audio-input | RECORD_AUDIO, query `android.speech.RecognitionService` |

## 3. Form in our library (suggestion)

Packages: `device/` (pure Blood, deps native, pickers, appdata), then adapters `device/android` (Java, manifest), `device/ios` (.m + a layer), `device/web` (device.js), `device/linux` (GeoClue C + layer). Each needs a line in workspace.blood, as `mobile/android` has. No GTK in `device` itself, so do not depend on `system` there.

`device` mirrors `system` (system/ask.blood:29, :235-246; event.blood:117-141; wire.blood): POST name "device", `Ask` and `Event` enums, byte codec with a tag per request, one answer per tag.

```
pub const POST: str = "device"
pub enum Service { Share, Photos, Camera, Position, Library, Push, Speech }
pub enum Ask {
    Has { tag, service }
    Permission { tag, service, ask: bool = false }
    Share { tag, share: Share }                 // fields as system.Share
    Pick { tag, pick: pickers.ImagePick = pickers.ImagePick {} }
    TakePhoto { tag, max_side: Option<u32> = .None, quality: Option<f64> = .None }
    Position { tag, request: PositionRequest = PositionRequest {} }
    Watch { tag, request }          StopWatch { tag }
    Recent { tag, limit: u64 = 30 } Thumbnail { tag, id, max_side: u32 = 256 }
    Load { tag, id, pick }          ChooseMore { tag }
    Register { tag }                Presentation { thread: Option<str>, show: Option<Presentation> }
    CloseThread { tag, thread }     BackgroundDone { delivery: u64, result }
    Listen { tag, lang: str = "", interim: bool = true }
    StopListening { tag }           AbortListening { tag }
}
pub enum Event {
    Has { tag, has }   Permission { tag, state: Permission }   Failed { tag, why, reason: Refusal }
    ShareEnded { tag, shared, with: str = "" }
    Picked { tag, files: Vec<pickers.PickedFile> }      // empty: cancelled; also the photo taken
    Position { tag, position: Position }
    Recent { tag, assets }   LibraryChanged
    Token(str)  Notified(RemoteNotification)  Background { delivery, note }  Pressed(RemoteNotification)
    Heard { tag, text, is_final }   Listening { tag }   ListeningEnded { tag, error: Option<SpeechError> }
}
pub fn ask<Msg>(mut cx: native.Cx<Msg>, a: Ask)
pub fn listen<Msg>(mut v: native.View<Msg>, message: |move Event| -> Msg)
pub fn heard<Msg>(v: native.View<Msg>) -> Option<Event>
pub fn Ask.post/of, Event.post/of/tag            // as system
```
`Refusal`: same names as system/event.blood:72 plus `TimedOut` and `NoPosition`. `Permission`: NotDetermined, Granted, Limited, Always, Denied, Restricted, Unavailable (maps both nsh enums).

Rules as a pure, Storable model the app keeps (PORTING "models and pure functions"):
```
pub struct Device { open share tag, watches: Vec<(tag, filter, last)>, speech: Option<tag>, presses }
pub fn Device.ask<Msg>(mut d, mut cx: native.Cx<Msg>, a: Ask) -> Option<Event>   // .Some: refused here, nothing sent
pub fn Device.take(mut d, e: Event) -> Option<Event>   // None: stale, filtered, or of a stopped read
```
It does: checks (share, position, lang), share replacement (answer the old one dismissed), distance filter, events of stopped watches or ended sessions dropped, speech displaced. `Position.distance_to`, `SpeechError.name/of`, `common_type`, `combined_text`, `merge(BackgroundResult)` are free pure functions the adapters or tests use. `ask` returning the refusal avoids needing a `Msg` mapping in `on`.

Fakes: `device.Fake { has, permission, share_answers, files, positions, ... }` with `Fake.answer(mut f, post: native.Post) -> Vec<native.Post>`; a test drives `native.Session` as desk_tests.blood:175-198 does and feeds the answers back as `.Post`. Add `say(text)` / `end(error)` / `requests()` for speech and `shares()` for share, as X:share/fake.rs and X:speech/fake.rs have. A `device.Faked: native.Outside` layer only if a layer can hold the mutable fake (unverified).

Adapters and the byte stream: only `device` posts cross to hosts; the core and wire stay untouched.
- Each host decodes `Ask` bytes itself (Java, JS, C/ObjC), as system/host/system_host.h does in C. Document the layout once in `device/wire.blood` and pin it with golden-byte tests that the host checks read too.
- Android: `blood.device.Device.attach(AppView, Activity)` = `setPostListener("device", ..)`, answers with `view.tell`. Results and permission prompts through a headless framework `Fragment` (no AndroidX in build.gradle; minSdk 28), so AppActivity needs no subclass. Own small `ContentProvider` for camera output and shared files. Picking: port Picker.java; scale/turn/code with `ImageDecoder` (see Pictures.java:95-121) following `ImagePick.plan` rules restated in Java.
- iOS: `device.Phone: native.Outside` around `mobile.step_in`, hands "device" posts to `bn_device_ask` (extern), others to the inner `Outside`; ObjC answers with `bn_post("device", 6, ...)`.
- Web: `export function device(options)` returning an `onMessage` that passes through other names; answers with `app.send("device", bytes)`. Files arrive as bytes (no paths); `.share` of files is refused.
- Desktop: an adapter layer (like `system.Desk`, system/desk.blood) is optional. Share and pictures on macOS already exist as `system.Ask`; either forward to it or document that desktops use `system`.
- In-page picker: a native view. There is no plug-in node for foreign views in this plan's scope; leave it out and say so.
- Permissions: ship a table in `device` (`device.declarations(Service) -> {plist, entitlements, android_permissions, queries}`) with the strings of 2.7, so the bundler can merge it into `macos.info`/`entitlements` (app's own keys win, macos.blood:113). For phones, document the manifest and plist lines; a library manifest may carry only `queries` and the provider, never permissions for services the app may not use.

## 4. Tests worth having

From nsh (input -> expected):
- X:share/tests.rs:22 title only, or text "" -> refused; text, url or file alone -> ok.
- :41 javascript:, data:, file:, asset:, relative path, URL with a space, over-long -> refused; https, mailto:, myapp://open/1 -> ok.
- :64 relative path, 101 files, text of 1 MiB + 1 -> refused.
- :76 text and url -> "text\nurl". :94 png+png image/png; png+jpeg image/*; png+pdf */*; image/*+video/mp4 */*.
- :102 second request answers the first dismissed; rejected one does not; each answered once.
- :191 AbortError dismissed; NotAllowedError, InvalidStateError unavailable; DataError failed "share: bad data".
- X:camera/tests.rs:50 (1200, 0.5) ok; side 0, quality 1.5 refused. :78 limit 1, Compatible, quality 0.9. :115 2x1 PNG named "photo" -> image/png, photo.png. :144 cancel and failure pass through.
- X:location/tests.rs:10 filter -1 or inf, timeout 0 -> refused. :30 huge timeout = never. :103 Paris(48.8566,2.3522)-London(51.5074,-0.1278) 340_000..345_000 m; same point 0. :112 codes 1,2,3. :140 no platform: read fails at once, watch gives one error then ends.
- X:photos/tests.rs:228 reading before permission denied, nothing asked of the library. :252 recent(0) empty, recent(5000) asks 1000. :301 choose-more only when limited. :313 changes reach observers once each. :416-465 ids read only while selected, differ per picker.
- X:push/tests.rs:73 [00,0a,ff,10] -> "000aff10". :88 thread from aps.thread-id. :160 NoData < Failed < NewData. :171 completes once. :188 close thread keeps own and other threads'. :205 presses in order to the first listener. :230 17 presses: "0" is lost. :247 token and front ones do not wait. :257, :296 background expires 5 s after arrival. :412 token told only when changed. :559 provider token and failure message.
- X:speech/tests.rs:67 web error names. :99 ["hello"," world"," how ar"] -> "hello world how ar" (CJK and trim too). :112 nothing after end. :143 "", "en US", "en--US", "-en", non-ASCII refused. :243 new session ends old without error. :309 stale start changes nothing. :319 abort/drop ends at once. :416 fake: final then end, or no-speech if nothing heard.

Ours and attacks:
- Codec: every `Ask` and `Event` round-trips; truncated, empty and random bytes give none, never a trap (a count like 0xffffffff must not allocate; see wire.blood reader).
- Huge: 100 files of 512 MiB as bytes in one post: cap per answer or send `too_large`; 1 MiB share text; 10_000 positions queued.
- Numbers: NaN/inf latitude, accuracy, quality, filter from a host.
- Text: right-to-left and combining marks in share title, transcript, thread id; NUL in a tag.
- Removed while open: tag asked again while a sheet is up; StopWatch then a late position; app state restored after the Android activity was destroyed under the camera (answer with a tag nobody waits for must be harmless); window closed with speech running.

## 5. Order of work (each lands alone)
1. `device/`: types, codec, checks, `Device` model, `Fake`, tests of section 4. All runnable with `blood test`. Add workspace line.
2. `device/web` share + position + pick + speech; check in Chromium as web/checks does (run.cjs), with granted geolocation and stubbed `navigator.share`/`SpeechRecognition`. The file input and `share` need user activation: `bn_post` runs in a microtask of the press's step, which should keep it, but press dispatch can be delayed by the queue in native.js:185-215. Verify first.
3. `device/linux`: GeoClue with a stand-in on a private bus, the way system/checks/desktop.py:113-156 fakes services with python3-gi (run.sh shows the two-bus setup). python `dbusmock` is not installed.
4. `device/android`: share, pick, camera, position; Robolectric as mobile/android/checks (EventsTest.java). Then speech.
5. `device/ios`: same set, plus library and push. ObjC cannot be compiled for UIKit here: written and read only, say so in the report.
6. Push: Android provider interface in Java (no FCM SDK), iOS delegate. App delegate is in mobile/ios/uikit_main.m:6: remote-notification callbacks need a hook there (mobile is another owner; request it).
7. Declarations table and bundler merge; docs.
8. macOS share watch, Windows share (`IDataTransferManagerInterop`), Windows position: last.

Not possible or not verifiable on Linux: real sensors, camera, share sheets, push delivery, permission prompts, anything UIKit, Windows WinRT at run time, iOS embedded picker.

## Questions to decide
1. `system.Share`/`system.Pictures` overlap `device`. Keep two (desktop vs phone/web) or make `system` use `device` types? Pictures answer paths in `system`, bytes here (web has no paths).
2. GeoClue is beyond nsh, and nsh-named platforms macOS/Windows for position are not in our feature line: build them or report them unavailable?
3. Web and Android posts bypass `native.Outside`: accept the app-held `Device` model, or ask core for a layer on both?
4. Who owns the iOS app-delegate and Android activity hooks (package.py names "services and surroundings" packages as deps but defines none; their state is unknown)?
5. Speech and library are one line in the feature list but large: in scope for the first landing?
