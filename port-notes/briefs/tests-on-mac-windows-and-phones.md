# Building plan: tests on mac, windows and phones

Paths: `r:` = scratchpad/read/, `n:` = scratchpad/nsh/src/crates/, `nr:` = scratchpad/nsh/src/, `h:` = branch port/h-testing
(not in `r:`; everything said about it comes from `briefs/the-same-tests-in-real-windows.md`, called RW below, and was not
opened). `[unverified]` = not checked by running or by reading the whole thing. Nothing was compiled or run for this plan.

## 0. Read this first

1. The package sits on things that are not in trunk: `testing/` (h:), the tool `packages/cli` (not in `r:`, see
   `briefs/tool-tests-checks-installing.md:14`), windows in the core, sound. Sections 3 and 5 are ordered so that host
   agents and CI can land before most of them.
2. The seam already exists on h: `service Window { now, next, show, want_frame, act, sight, picture }` with
   `layer NoWindow` (RW 1.2, `h:testing/window.blood:41-67`). Each platform is one more implementation of it. Do not
   make a second driver.
3. Phones: `blood test` on a phone is not something I found any evidence of [unverified either way]. Recommended: the test
   runs on the computer, the core runs there, and the phone runs only the existing host plus a small agent, talking over a
   socket. `r:scripts/win32-check/bridge.c:1-3` already does exactly this shape (every `bn_*` call forwarded to a host in
   another process). This needs no Blood code on the device (section 3.3). It is a decision: see question 1.

## 1. What exists on our side, feature by feature

### (a) Agent in the AppKit, Win32, Android and iOS host, real events, pictures -- partly (desktop), none (phones)

| Host | What it has | Where |
|---|---|---|
| C interface | `bn_probe(what, id, a, b, text, len)` returns 1/0; `bn_probe_dump` one line per view | `r:desktop/host/native_host.h:65-75` |
| Blood | `extern service Probe { act, dump }` | `r:desktop/host.blood:41-45` |
| GTK | probe + dump | `r:desktop/host/gtk.c:660-737` |
| AppKit | probe + dump | `r:desktop/host/appkit.m:633-684` |
| Win32 | probe + dump | `r:desktop/host/win32.c:1169-1268` |
| extra probe code | `BN_PROBE_COMPOSE = 100` | `r:desktop/host/bn_wire.h:899` |
| Android, iOS | no probe at all (grep of `r:mobile/`) | - |

The desktop probe acts by calling signals and methods (GTK: `g_signal_emit_by_name(.., "clicked")`, `gtk_widget_activate`,
`r:desktop/host/gtk.c:671-675`), not by posting mouse or key events. No host takes a picture for a test. The only picture
code outside GTK drawing is in the AppKit checks: `cacheDisplayInRect:` at `r:desktop/host/appkit_checks.m:720-721`.
Partial stand-ins that do send platform events: Android Robolectric `dispatchTouchEvent`
(`r:mobile/android/checks/java/blood/host/Stage.java:224,239,253`); iOS has a C fake host that drives the library
(`r:mobile/checks/steps.c:152-166`, run by `r:mobile/checks/run.sh`), which never touches UIKit.

Test ids reach the hosts already: `r:native/node.blood:294`, `r:desktop/host/bn_wire.h:754`, iOS
`accessibilityIdentifier` `r:mobile/ios/uikit_access.m:223`, Windows `IS_ID` `r:desktop/host/win32_access.c:625`.

### (b) `test --target macos|windows|android|ios`, choice of device, background -- none

No `testing/`, no `packages/cli`. Device tooling today: `r:mobile/ios/app.sh` (booted simulator only, no choice).
Planned elsewhere: `briefs/tool-android-packages.md:115` (device choice), `briefs/tool-apple-packages.md:214-217`
(simctl choice). Reuse their parsers; do not write a second chooser.

### (c) Several windows; sounds played -- none

One window per app (`bn_open`, one `WindowOptions`). No audio API in trunk. Both designs exist as briefs:
`core-windows-popups-embedding.md` (section 3.1) and `sound-and-video-linux-and-web.md` (section 3.2).

### (d) CI with macOS and Windows -- mostly done

- `r:.github/workflows/macos.yml:19-29`: `macos-15`, 150 min, `scripts/first-mac.sh "$RUNNER_TEMP/out"`, `MOST: 600`,
  uploads the logs. Runs on pull request, push, dispatch. It has never run on a Mac (`r:README.md:92`).
- `r:.github/workflows/windows.yml:20-32`: job `wine` on ubuntu-24.04 runs `scripts/win32-check/run.sh`.
  `:34-54`: job `native` on `windows-2025`, only `workflow_dispatch`, runs `blood check` and
  `python scripts/test.py --timeout 120`; it stops with "Blood X has no build for Windows" with the pin 0.0.20 (`:50`).
- `r:.github/workflows/linux.yml:31` `check.sh docs types lint tests widgets access system mobile`; `:42` host sanitizers.
- No iOS or Android job anywhere. `r:scripts/check.sh:26` has no android part: `mobile/android/checks/run.sh` is run by
  nobody in CI (`mobile` is `mobile/checks/run.sh`, `:93`).

### (e) What only a real machine can prove, as test files -- prose only

`r:scripts/first-mac.sh:57-93` is a list of 14 things to do by hand. `r:mobile/android/README.md` "What was tried"
(last section) names what Robolectric cannot show. `r:mobile/ios/README.md:6-10` and `r:README.md:91-94` say what never
ran on real systems. None is a test file.

## 2. How nsh behaves

### 2.1 The command (`n:nsh-cli/src/test_host.rs`)

- Targets: macos linux windows gpui tui web ios android; else "nsh test --target takes macos, linux, windows, gpui, tui,
  web, ios or android" (:90-92). Host is built or found once before the first test (:96).
- Flag errors (:52-80): "--browser goes with --target web"; "--fps goes with --target linux, macos, windows, ios or
  android"; "--device goes with --target ios or android"; "--display goes with --target macos or gpui" (:168);
  "--foreground goes with --target macos, windows, gpui or linux" (:171). `--headless` conflicts with `--foreground` and
  `--attach` (`n:nsh-cli/src/main.rs`, ~250-345).
- Background by default on macos, windows, gpui, linux (:152-157): the app never becomes active, input goes to its window.
  `--background` passed unless `--foreground` (:326-328).
- `--headless`: tui nothing; linux/gpui-on-linux a virtual display; macos and windows the host's own `--headless`
  (:125-134). macOS headless swaps NSWindow methods before the first window (`n:nsh-platform-apple/src/headless.rs:~80`).
- `--display N`, default `secondary` when one exists, always with `--keep-window-size` (:314-324), so the window is not
  shrunk to a small screen.
- macOS host also gets `-ApplePersistenceIgnoreState YES` (no restored windows) (:303-304).
- Fresh data dir per app: `$TMPDIR/nsh-test-<pid>-<n>`, removed on drop, also after a failed start (:522-543).
- Connect limit 60 s (:26); errors "the host exited with {status} before it connected", "the host did not connect in {} s".
  On drop, wait 3 s for the host to leave, then kill (:237).
- Test names to copy as cases (same file, bottom): foreground is for hosts that run in the background; a headless host is
  told so; display is for hosts that place windows; device is for mobile only; a data directory goes when it drops; a host
  that quit leaves none.

### 2.2 iOS (`n:nsh-cli/src/test_ios.rs`, `headless.rs`, `run.rs`)

- `--device` naming a paired iPhone/iPad (not a simulator) uses the physical device; with `--headless`: "--headless needs a
  simulator: {name} shows the apps on its screen" (test_ios.rs:64-75).
- Simulator: `--device` by udid or name, else a booted one, else an iPhone with "Pro", else any iPhone; "no iOS simulator
  available: install one with `xcodebuild -downloadPlatform iOS`" (`n:nsh-cli/src/run.rs:2531-2574`). Shown behind.
- Headless: a private simctl device set, clone of the wanted/newest iPhone, `boot`, `bootstatus -b`; 16 slots
  (`n:nsh-cli/src/headless.rs:37,200-285`).
- Host installed once, under a file lock `ios.lock` (test_ios.rs ~:92). Launch limit 180 s (:31), connect 90 s (:34).
  Each app: `simctl launch --terminate-running-process`, terminated on drop.
- Dark mode: `simctl ui <udid> appearance dark|light`, no-op if already so, then wait for the app's next change (2000 ms);
  old value restored on drop (test_ios.rs:117-134).
- Physical: devicectl install, server on the LAN; on connect failure the message asks about Local Network permission
  (:326). Dark mode refused: "setColorScheme needs a simulator: ..." (:263).

### 2.3 Android (`n:nsh-cli/src/test_android.rs`, `android.rs`)

- Device: `--device`, else `ANDROID_SERIAL`, else first ready of `adb devices` (with a warning when several:
  "{n} Android devices are connected, using {s}: choose one with --device <serial> or ANDROID_SERIAL (...)")
  (`android.rs` ~1911-2055). Errors name the connected ones.
- `--headless`: own emulator `-port N -no-window -no-audio -no-boot-anim`, ports from 5600, boot limit 600 s
  (`headless.rs:388,395,~508`). `--device` then names the AVD.
- Before building: wake (KEYCODE_WAKEUP, `wm dismiss-keyguard`, poll 100 ms for 2 s); still locked: "{serial}'s screen is
  locked: unlock it, the app's views draw only on an unlocked screen (...)" (test_android.rs:52-56; android.rs ~2322-2358).
- Lock file `android.lock`; reach the computer by `adb reverse` (emulator: 10.0.2.2); connect 90 s (:32).
- Dark: `cmd uimode night` read ("Night mode: yes", text after the last `:`), set `yes|no`, wait next change 2000 ms,
  restore on drop; drop does `am force-stop` (test_android.rs:108-153).

### 2.4 The agent: shared constants and order (`n:nsh-testing/src/agent.rs`)

DRAG_STEP 10 pt (:53), FRAME 16 ms (:55), quiet 100 ms (:87), settle 2 s (:89), poll 20 ms (:91), clock limit 60 s (:113),
long press 500 ms (:115), 100 scroll-into-view tries (:121). `trait Native` (:1760) is the list of what a host answers:
bounds, covered, text_bounds, viewport, settle, press, long_press, scroll, drag, drag_and_hold, drop_at, hold_keys,
type_text, key, paste, compose, mouse, right_click, hover, wheel, press_keys, back, answer_dialog, menus, screenshot,
resize, set_dark, window_state, press_window_close, quit. A custom drag hold is refused where the host cannot time it
(`refuse_custom_drag`, :76). Every gesture: find on screen, scroll into view, fail if covered, act, wait quiet.

Per platform (copy when the real-event step is built):

- macOS (`n:nsh-platform-macos/src/agent.rs`, `synth.rs`): constants :40-55 (activation 1 s, images 5 s, gesture step
  20 pt, click distance 4 pt). Press = activate, MouseMoved, Down, Up (:529-538); click count follows the system's double
  click time (:94). Long press sleeps the hold. Scroll = trackpad phases 1, 2.., 4, one per screen refresh, step <= 20 pt,
  whole points summing to the distance (:555-579). Drag = move, down, LANDING wait, path per frame, up (:582-611).
  The agent's events are remembered (64, synth.rs:25) and the user's own mouse ignored; locations are repaired under a
  locked screen (:64). Back = Escape, a second one only if the first just ended editing. Picture: own window needs no
  Screen Recording permission; `CGWindowListCreateImageFromArray` through `dlsym`, sheets and child windows included,
  falls back to drawing in process with a warning; hidden window: "the window is not on screen" (synth.rs:524-620).
  Quit = close the window.
- Windows (`n:nsh-platform-windows/src/agent.rs`, `synth.rs`): main-thread answer limit 10 s ("the window did not answer
  in 10 s", "the window is gone"), click 60 ms, scroll step 20 (:32-42). No SendInput: events go to the window's own
  handlers (so it works in background); typing by WM_CHAR, key chords synthesize the chars a US layout gives (synth.rs:127,
  :174). Press activates, moves, then down, in one UI turn (agent.rs:212-240). Picture: waits up to 5 s for loading images,
  UpdateWindow, `PrintWindow` with `0x1|0x2`, popups composed over, offscreen draw as fallback (synth.rs:323-500).
  Resize = client area w x h at DPI/96 without activating (:282). Dark = simulate the system scheme.
- iOS (`n:nsh-platform-ios/src/agent.rs`): tap 60, key 80, keyboard answer 20 s, key lands 600 ms, move step 40 pt, rest
  120 ms, tremble 0.25 pt (:45-66), transition 10 s (:229). Touches are private IOHID events (`synth.rs:84-112`), typing
  by private UIKeyboardImpl: "the keyboard did not attach to the focused input in 20 s". Back = header back button, else
  sheet swipe, else accessibility escape. resize: "a simulator's screen keeps its device's size"; dark refused (:1312-1318).
- Android (`n:nsh-platform-android/src/agent.rs`, `java/com/longbridge/nsh/TestAgent.java`): tap 60, 4 samples a frame,
  move step 20, rest 120, menus 2 s (:26-39). All on the main thread. Touch = `dispatchTouchEvent` with
  SOURCE_TOUCHSCREEN to the right window (TestAgent :124); drag posts at exact times (:243); swipe eases s*s*(3-2s).
  "Animating" = a hash of the view tree (position, translation, alpha, scale, scroll, over-windows) changed (:593).
  Picture = PixelCopy per window plus dim layers, 1 s, else draw the views (:673, :755). Errors: "no input has the focus",
  "an Android keyboard has no key {keys}", "the app is gone". resize and dark refused in the app (:824-830).

### 2.5 Several windows in tests (`n:nsh-testing/src/headless/windows.rs`, `module.rs`)

API: `app.windowIds()`, `app.window(id).state()` (null if not open), `.pressClose()` (module.rs:2721-2745, :3396-3419).
One display 1920x1080. First normal window opens at the test's size if `open` gave one; a panel opens without focus; a
press activates its window; Escape closes a focused window that allows it. pressClose: "the window is not open"; "the
window {name:?} has no close button: it is not `closable`"; reports ClosePress, then closes unless `closeOnPress: false`
(main only hides) (:500-535). A policy close hides, reports the cause, stays until the app removes it; closing a parent
closes children (:250-262, :537). On phones `window("main").state()` throws "no windows of its own"
(`nr:crates/nsh-testing/tests/testing/windows/App.test.tsx`, "off the desktops ..."). Tests to copy: windows.rs:719-923
(ten) and that App.test.tsx (shortcut per window, popup blur, reopen after user close, quit recorded).

### 2.6 Sounds in tests (`n:nsh-testing/src/headless/audio.rs`)

`AudioCall { command, src, volume?, rate?, position? }` (:12; script face `module.rs:1141-1150`, position in seconds).
Commands: load play stop unload open preload resume pause seek set close. `app.audio()` lists them in order;
`app.endAudio()`: every playing player gets Progress(60 s) then Ended, a looping one Progress(0); "no player plays"
(:51, :65-87). Fake decodes WAV only ("not a WAV file (the fake decodes WAV only)", :162). Load by URL fails and is not
listed (:244). Pinned by `nr:examples/gallery/tests/audio.test.tsx` and `sound.test.tsx`.

## 3. Form in our library

### 3.1 Agent = `testing.Window` implementations

- macOS, Windows: in-process, like RW's GTK plan (`testing-gtk`, `pub layer Real: testing.Window needs
  { desktop.Host, desktop.Probe, Widgets }`). Make `testing-desktop` with one Blood layer and three C files exporting the
  same symbols (h: `Widgets` = sight, key, insert, tab, dark, picture over `devtools/host/gtk_probe.c`): new
  `appkit_probe.m`, `win32_probe.c`. Keep symbol names equal so the Blood side does not differ; the workspace's `ffi`
  blocks select files per system (neighbour `r:desktop/package.blood:7-39`).
- Extend `bn_probe` only by new `BN_PROBE_*` codes after 100 (`bn_wire.h:899`), and add to `native_host.h:65-75` a
  picture call in the style of `bn_probe_dump` (returns the length; call twice):
  `size_t bn_probe_picture(uint8_t *out, size_t cap);  // PNG, 0 = no picture (hidden window)`
  Blood: `fn picture(mut out: [u8]) -> std.ffi.CSize = "bn_probe_picture"` beside `dump` in `r:desktop/host.blood:42-45`.
- Real events: a second set of codes, so the signal-level ones stay for checks: e.g. `BN_PROBE_CLICK` (a b = point in the
  window), `BN_PROBE_DOWN/MOVE/UP`, `BN_PROBE_CHARS`, `BN_PROBE_WHEEL`. Timing (60 ms, LANDING, one step a frame) stays in
  Blood (the driver loops `next` between them), C only posts one event. That keeps one set of rules for all hosts and lets
  Wine and GNUstep check it. AppKit: `[window sendEvent:]` for a background window; Win32: call the window procedure.
- Where the view cannot be hit (hidden, covered, zero size) return 0 and have the driver say which.

### 3.2 Target choice

Blood side of the driver stays `open(...)`; which `Window` is provided is one line (RW 0.3 and 3.1: services must be
provided, so "same body, one provide line"). The tool (`packages/cli`, `TestOptions`, `b:options.blood` Test) maps
`--target` to that, by an environment variable read by a helper layer, e.g. `BLOOD_NATIVE_TARGET`,
`BLOOD_NATIVE_DEVICE`, `BLOOD_NATIVE_HEADLESS`, `BLOOD_NATIVE_FOREGROUND` (tool convention: `BLOOD_NATIVE_*`,
`tool-tests-checks-installing.md:137`). Pure parsing and error texts (2.1) live in `packages/cli`, tested without tools
by fake `adb`/`simctl` scripts that record argv (`tool-android-packages.md:181`).

### 3.3 Phones: the remote host (recommended)

The computer side: `testing-remote`, `pub layer Remote: testing.Window` plus a `native.Gauge` that asks the device
(RW ~:215 proposes the same pair for the web; share one protocol). The core, `draw`, `on` stay in the test process.
The device side is a pure server of five requests and a stream of events:

    computer -> device: apply(bytes) | measure(kind, bytes, w, h, room) | act(code, id, a, b, text) | dump | picture | quit
    device -> computer: ready | answer(..) | event(bytes: one bn_wire event, as the host pushes it) | error(text)

Framing as `r:scripts/win32-check/link.h:1-8` (u32 length + bytes), but full duplex, little endian, with a version byte.
What goes over it is exactly the wire bytes the host already takes and gives, so no change to `wire.blood`.

- Android: `Program` is an interface (`r:mobile/android/java/blood/host/Program.java`): `step(screen, event, now)`,
  `save`, `stop`. A Java `RemoteProgram implements Program` plus `RemoteActivity extends AppActivity` overriding
  `start(byte[])` (the pattern of `Stage.java:33-41`). `step` sends the event up, carries out queued requests through
  `screen.apply/measure`, and returns a few ms while connected (no wake-up needed; contract: call `Screen` only inside
  `step`). Socket reads and writes on a worker thread (Android refuses network on the main thread). The only `native`
  methods in the Java host are in `NativeProgram` (:69-73), so the test app needs no `.so`, no NDK, and also runs on x86
  emulators, which our Blood libraries cannot (`r:mobile/android/README.md`, floor paragraph). [unverified: that AppView
  needs nothing else from a library]
- iOS: one portable C file `testing/remote/phone.c` that defines `bn_app_start/step/save/stop`
  (`r:mobile/host/mobile_host.h:16-25`) and forwards to `bn_apply`/`bn_measure` (:49-50); link it with
  `mobile/ios/uikit*.m` by clang, no Blood cross-build. Keep the host's rule: call the host only from inside
  `bn_app_step` (`mobile_host.h:4-5`), socket thread uses `bn_wake` (:55-57). Test `phone.c` on Linux against the fake
  host of `r:mobile/checks/steps.c`.
- Agent on the device: probe codes as in 3.1 with the same meaning. Android: a Java class in a test source set
  (model TestAgent: dispatchTouchEvent, PixelCopy); iOS: `uikit_probe.m` (first by control actions and
  `drawViewHierarchyInRect:`, private IOHID later, question 4).
- What this does not test: the Blood code as compiled for arm64, and effects on the device (files, sockets, post). Say so
  in the output of `--target ios|android` and put it on the real-machine list.

### 3.4 Several windows and sounds in the driver

- Windows (after core windows): `d.window_ids() -> Vec<str>`, `d.window(id) -> Option<native.WindowState>`,
  `d.press_close(id) fails str` with the texts of 2.5, `d.quit() -> bool` (rig already has `quit`, `r:packages/rig/rig.blood`).
  Core names: `View.windows`, `View.window_state` (core-windows brief 3.1). On phones: a clear error, not an empty list.
- Sounds (after the audio package): record `.Post` commands whose `of` is `media.NAME` (rig keeps every command in
  `asked`, `rig.blood` the field `asked`); decode with the package's own `media` wire and expose
  `d.sounds() -> Vec<SoundCall { command, src, volume: Option<f64>, rate, position }>` and `d.end_audio() fails str`
  (answers by `.Post` back into the app). Put it in a module of the `media` package or one depending on it, so that
  `testing` does not depend on `media`.

### 3.5 CI

- macos.yml: after first-mac, a step running the driver's demo tests with `--target macos` and again `--headless`
  (nsh: `nr:.github/workflows/macos.yml:92-100`), then upload pictures with the logs.
- windows.yml `native`: becomes pull_request once the pin is a Windows Blood (0.0.21 per our workflow's message logic);
  add `--target windows`.
- ios job (new, `macos-15`): build `uikit*.m` + `phone.c` for `arm64-apple-ios17.0-simulator` (`r:mobile/ios/app.sh`
  shows the flags), run the remote tests in a headless simulator. nsh only compiles iOS in CI (`nr:.github/workflows/ios.yml:3-10`).
- android job (new, ubuntu with KVM): Robolectric checks now (`mobile/android/checks/run.sh`; needs Blood, NDK as it says),
  emulator + remote host later. Pin actions by commit hash as the three existing files do.

## 4. Tests worth having

From nsh (one line each):

- `n:nsh-cli/src/test_host.rs` bottom: each flag with each wrong target gives its exact text (2.1).
- same: fresh data dir exists, then is gone after drop, also when the host quit by itself.
- `windows.rs:762`: `open` with a size -> first normal window has that size; `:785` panel -> focus stays.
- `windows.rs:857/875/892/923`: popup blur, Escape, close press with `closeOnPress: false`, parent closes child.
- `windows/App.test.tsx`: press in a second window goes to that window; main becomes focused again.
- `window-viewport/App.test.tsx`: `open` size 1440x1200 beats the default 1280x820; `setViewport` after resizes.
- `audio.test.tsx`: load then play -> commands [load, play], volume 0.5 rate 1; equal bytes load once; over 5 s ->
  [open, load, unload]; `endAudio` -> "ended at 60".
- `n:nsh-platform-windows/src/agent.rs` tests: one or two Escapes for back (:1146); a picture waits for images (:1857).
- `n:nsh-platform-macos/src/agent.rs` tests: the picture is of the shown window.
- `n:nsh-platform-macos/src/synth.rs` tests: key codes for function keys and Help/Insert.

Attacks (ours, for protocol and agents):

- Empty: empty dump; picture of an app with no window or hidden window (error, not an empty PNG); `type_text("")`; no
  device; empty `adb devices`.
- Huge: 100k nodes in dump; a picture larger than the buffer (call twice; size changes between calls); an apply frame of
  16 MiB; a length field of 0xFFFFFFFF from the other side (refuse, never allocate).
- Truncated or garbage frames; other side closes mid-answer (must be a test failure with the last step, not a hang);
  every request with a limit (nsh: 10 s answer, 60/90/180 s connect/launch).
- Right-to-left: press at a point in an rtl row; typed Hebrew/Arabic/emoji through real key events; caret after it.
- Removed while open: node removed between find and press (probe returns 0); window closed while a picture is taken;
  app quits during a drag; device unplugged; second test run on the same device (lock file).
- Two apps of one test run must not see each other's data dir; a restored AppKit window must not appear.

## 5. Order of work (each lands alone)

1. Real-machine list as test files, from `first-mac.sh:57-93`, the two mobile READMEs and `README.md:91-94`: one
   directory `real/` with one file per platform, one test per item, name = what to do, body or skip reason = what to see.
   Needs question 3. No dependency.
2. `bn_probe_picture` for GTK, AppKit (`cacheDisplayInRect`, `appkit_checks.m:720` shows it), Win32 (`PrintWindow`),
   with checks under GNUstep and Wine (`check.sh gnustep win32`). No dependency.
3. Point-level probe codes (click, move, down/up, chars, wheel) on the three desktop hosts, checked by the existing host
   checks. No dependency.
4. Remote protocol + `phone.c` + Java `RemoteProgram`, checked on Linux (phone.c with the fake host; Java under
   Robolectric with a loopback socket). Needs only wire v4 in the mobile hosts.
5. `testing-desktop` / `testing-remote` `Window` layers. Needs h-testing and "the same tests in real windows".
6. `--target`, device choice, headless in `packages/cli`. Needs the tool, apple and android packages.
7. CI jobs (3.5), each as soon as there is something to run.
8. Windows and sounds in the driver (3.4). Needs core windows, the desktop windows packages, sound.

Not possible or not provable on Linux: anything AppKit does beyond GNUstep (GNUstep also skips `#ifndef GNUSTEP` code,
`r:scripts/check-gnustep.sh` header), so real pictures, event posting to inactive apps, VoiceOver; all of UIKit (no
compile of `uikit*.m` against the real SDK); Android drawing, keyboard, PixelCopy (Robolectric only); Win32 pictures under
Wine differ from Windows (`PrintWindow` with full content [unverified in Wine]); simctl, devicectl, emulator boot.
Write these as items of step 1, each marked "unverified" until a machine ran it.

Also unverified: whether `blood test` can host a GUI at all (AppKit needs the process's main thread; RW has a spike as its
step 0 -- do it first on macOS; if it cannot, the real-window runner must be a program like `checks/main.blood`); whether
a Blood test can listen on TCP (the `net` package or `std.sys`).
