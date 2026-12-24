# Building plan: the same tests in real windows

Paths: `nsh:` = scratchpad/nsh/src/, `r:` = scratchpad/read/, `h:` = scratchpad/wt/h-testing/ (branch port/h-testing, not in
`read/`; its testing/ has uncommitted edits and predates trunk, so line numbers move at the merge). `[unverified]` = not
checked by running or by reading the whole thing. Nothing was compiled or run for this plan.

## 0. Read this first

1. Most of the Linux half exists on `h:`: `testing.attach`, a `Window` service, `perform`, and a GTK `Window` layer in
   devtools. It is used by the inspector, not by tests.
2. The blocker is in the effect rows, not in GTK. Every short method (`press`, `type_text`, ...) goes through `must`, which
   calls `attempt`, and `attempt` refuses a window (`h:testing/steps.blood:132-135`, `:262`). `open`, `attempt` and
   `wait_until` hard-provide `NoWindow` and `native.Gauge.Estimate` (`h:testing/driver.blood:72`, `steps.blood:134,388`).
   So no test body written for `open` can run in a window, and no test can ask for real text measuring.
3. Services must be provided in a test, defaults are not wired there (every `r:console/driver_tests.blood` test writes
   `provide { std.sys.SystemFs }`, `:63-64`). So "same file, unchanged" is not reachable through Blood effects as far as
   I can tell. The best is "same body, one `provide` line decides where it runs" (section 3.1). Decide before coding.

## 1. What exists

### 1.1 In `read/` (trunk)

| What | Where |
|---|---|
| GTK host service: open, close, apply, measure, next, wait, now | `r:desktop/host.blood` `extern service Host` |
| `Probe { act, dump }` (acts as the user would; dumps platform views) | `r:desktop/host.blood`; `r:desktop/host/gtk.c:662-737` |
| Real measuring layer `desktop.Sizes: native.Gauge needs {Host}` | `r:desktop/host.blood` |
| Core against platform views, side by side | `r:checks/main.blood:12` (`dump`), `:92` (`differences`), `:116` (`settle`) |
| Real keys under openbox + xdotool; sanitizers | `r:checks/window.sh`, `r:checks/host.sh` |
| AT-SPI reader over tasks, checks, gallery | `r:checks/access.py`, run by part `access` of `r:scripts/check.sh` |
| Display started when there is none | `r:scripts/check.sh` `shown()` (`xvfb-run -a -s "-screen 0 1100x800x24"`) |
| Terminal driver with selectors and steps | `r:console/driver.blood` (`open` :40, steps :145-253), `selector.blood` |
| Browser check of the web host's own page | `r:web/checks/check.sh`, `run.cjs` (Playwright, `BROWSER=chromium|firefox|webkit`) |
| Test ids in hosts: DOM, Android, iOS, macOS, Windows | `r:web/js/access.js:90`; `r:mobile/android/java/blood/host/Access.java:286`; `r:mobile/ios/uikit_access.m:223`; `r:desktop/host/appkit_access.m:96`; `r:desktop/host/win32_access.c:625` |
| `test_id` in the core and on the wire | `r:native/node.blood:294`; `r:desktop/host/bn_wire.h:754` |

The audit is stale on: access.py in every run (done), terminal driver with selectors (done in part), test ids (only GTK
is missing).

### 1.2 On `h:` (arrives with "test driver: today's core and answers")

| What | Where |
|---|---|
| `Driver`, `Options`, `open` | `h:testing/driver.blood:15,23,55` |
| `attempt` (memory only) and `perform` (also a window) | `h:testing/steps.blood:132,138` |
| `service Window { now, next, show, want_frame, act, sight, picture }`, `layer NoWindow` | `h:testing/window.blood:41-67` |
| `attach(state, draw, on, title, settle)`, `feed`, `patience` | `h:testing/window.blood:90-124` |
| Live loop: `live_until`, `quieten` (QUIET 100 ms, :73), `wait_quiet`, `picture` | `h:testing/window.blood:138-215` |
| Live window may change only size and dark mode, rest `.Unsupported` | `h:testing/window.blood:183-192` |
| `FastForward` refused live | `h:testing/steps.blood:174` |
| A fake late window for tests (`Desk`, answers 30 ms late) | `h:testing/window_tests.blood` |
| GTK `priv layer RealWindow: testing.Window` | `h:devtools/host.blood:28` |
| Extern `Widgets` (sight, key, insert, tab, dark, picture) over `gtk_probe.c` | `h:devtools/host.blood:6-16`, `devtools/host/gtk_probe.c` |
| A full run loop on the real window (`devtools.run`) | `h:devtools/run.blood:41-75` |

## 2. Features, one by one

### 2.1 Runner against a real GTK window (display started and stopped by itself) -- open

nsh (`nsh test --target linux`):
- Each `open` is its own window with a fresh data folder, platform input; same selectors, waits and queries as headless;
  window opens at the viewport size, default 390x844; background unless `--foreground` (`nsh:website/docs/testing-and-trace.md`
  "On a real platform", about :710-765).
- Settle: quiet 100 ms, at most 2 s (`nsh:crates/nsh-testing/src/agent.rs:87-89`); quiet = no batch, no animation, no window
  waiting to open (:3743-3800). At 2 s the step goes on and logs it, it does not fail.
- Press: at the middle (or a given point), then settle (:3363-3379). Long press: the view's delay, else 500 ms, plus 100 ms
  (:115, :3411-3420).
- Type: focus only if not focused (a press would move the caret), a line break is Return, per line (:3454-3473).
  `clear` = focus, select all, Backspace.
- Scroll into view before acting: up to 100 gestures (:121, :3118); a view under a header fails instead of pressing the header.
- `wait_for` polls; the message on timeout lists what is on screen (:3662-3705).
- Linux host: simulated pointer through the input handlers, click held 60 ms, scroll in 20 pt steps a frame apart, drag =
  down, 100 ms, moves of 10 pt each 16 ms, up (`nsh:crates/nsh-platform-linux/src/agent.rs:30-43`; `agent.rs:53-71`). Keys are
  real XTest on X11, else widget signals. `resize` = set default size, `set_dark` = simulated system scheme, `quit` = close
  (`nsh-platform-linux/src/agent.rs:606-727`).
- `--headless`: own Xvfb, `-displayfd 1 -screen 0 2560x1600x24 -nolisten tcp -noreset -auth <cookie>`, 30 s to start, gets
  SIGTERM when the parent dies, stopped with SIGTERM, 5 s, then kill (`nsh:crates/nsh-cli/src/headless.rs:806-905`). Child env:
  DISPLAY, XAUTHORITY, `GDK_BACKEND=x11`, `GTK_IM_MODULE=gtk-im-context-simple`, WAYLAND_DISPLAY and WAYLAND_SOCKET removed
  (:873-883). Missing: "--headless needs Xvfb: install `xvfb` (Debian, Ubuntu), `xorg-x11-server-Xvfb` (Fedora) or
  `xorg-server-xvfb` (Arch)".

Ours: nothing runs a test against a window. Note that in live mode the driver still synthesizes pointer events and hands
them to the app (`h:testing/platform.blood`, `p.live` branches at :156-190 skip only focus and scroll effects); only focus,
field text, scrolling, platform controls, keys and Tab go to GTK (:225, :240, :269, :390, :493). GTK hit testing is not
exercised. That is weaker than nsh and must be said in the module doc. Real pointer input (XTest) is a later step.

### 2.2 Chromium for the web build -- open

nsh: the CLI drives Chrome/Edge/Chromium over the DevTools protocol; one browser, a new page per app, viewport 390x844,
`deviceScaleFactor 0`, focus emulation on (`nsh:crates/nsh-cli/src/test_web.rs:94-160`); connect 60 s, request 10 s, click
60 ms, frame 16 ms, scroll step 20 (:34-42); browser start and call 30 s (`cdp.rs:34-38`); Linux names google-chrome,
google-chrome-stable, microsoft-edge, microsoft-edge-stable, chromium, chromium-browser, or `--browser PATH` (`cdp.rs:69-76`).
The page holds a model of the scene and answers steps (`nsh:docs/dev/web.md` about :260-268); wheel = touchpad events of 20
px a frame apart; keys = `Input.dispatchKeyEvent`.

Ours: none. A package depending on `web` links only for wasm (`r:web/host.blood` module doc; `mobile/host/no_host.c` is
how mobile solves the same, web has no such stub).

### 2.3 In-memory terminal behind the same steps -- partly done

`console.Driver` exists with the same selector language and most step names. Differences: `open` takes a `rig.App`, not
`draw`/`on` pointers; `drag`/`move_by` in cells (i64), `wheel(on, steps)`; no `Step` enum, no `expect_*`, no
`expect_snapshot` (grep of `r:console/driver.blood`; `state` :68, `count` :88, `shows` :91, `text` :94, `has_focus` :105).
nsh reference: the terminal agent sends real key and mouse events to the view, `resize` is refused ("set the terminal
viewport with open(entry, { width, height })"), dialogs refused, `set_dark` works, screenshot is a JSON of cells
(`nsh:crates/nsh-platform-tui/src/agent.rs:104-320`; format "nsh-tui-cells" version 1).

### 2.4 Differences between driver and real host, side by side -- open

No counterpart found in the nsh sources read [unverified that there is none]. Ours to design. Material: `r:checks/main.blood:92`
`differences(scene, dump())` already compares core layout with GTK views. Known differences that a live run should show
(`scratchpad/reports/host--build_test_driver.json`, `open_issues`):
- GTK gives a view with WANTS_PRESS and WANTS_POINTER pointer up right after down, no moves.
- Nested focusable views without press: GTK focuses the outermost, driver the innermost.
- A focused overlay closes: GTK focuses the first tab stop, driver nothing.
- First Shift+Tab after a press reports focus with visible=false on GTK.
- Selectable text inside a pressable view takes the press on AppKit/Win32 sources, not in the driver.
Because live mode synthesizes pointers (2.1), the first and last do NOT appear in a live run until input is real.

### 2.5 Real text engine in tests when asked for -- open

nsh: headless lays out with `ApproxTextEngine`; `Headless::start_with_text_engine(config, make)` takes a platform engine
(`nsh:crates/nsh-testing/src/headless/mod.rs:620-640`).
Ours: blocked only by the hard-coded `provide` (section 0, point 2). `desktop.Sizes` is the real engine; `bn_measure` calls
`gtk_init_check` and returns zeros without a display (`r:desktop/host/gtk_text.c:590-592`), so it needs Xvfb but no window.
Expect differences: GTK's smallest width wraps word-char, `Estimate` uses the longest word (`for-others.md:88`).

### 2.6 Test ids reach every platform -- only GTK missing

nsh on Linux sets the widget name, visible in GTK Inspector, not to screen readers, and restores "NshView" when removed
(`nsh:crates/nsh-platform-linux/src/access.rs:19,401-406`). Do the same in `bn_view_set_access` (called from
`r:desktop/host/gtk.c:590`): `gtk_widget_set_name(w, test_id)`, and back to the default name when empty. No host code of
ours calls `set_name` today (grep of `desktop/host/gtk*.c`); the CSS name is `bnview` (`gtk_view.c:806`), which a widget
name does not change. Whether GTK 4 can put an accessible id on AT-SPI is [unverified]; do not promise it.

### 2.7 Display, window size, foreground; access.py and Orca in every run -- partly done

nsh: `--display N` (1 = primary, default first non-primary; macOS/gpui only), `--foreground` (not default), `run
--window-size WxH`; `--headless` excludes foreground and attach (`nsh:crates/nsh-cli/src/main.rs:~250-345,480-510`;
`test_host.rs:168-172`). Fresh data folder `nsh-test-<pid>-<n>` per test, removed after (`test_host.rs:~520-552`).
Ours: size = `Options.width/height`; display = `DISPLAY` variable; foreground: `bn_apply` presents the window unless started
hidden (`r:desktop/host/gtk.c` end of `bn_apply`). access.py is in every run. Orca: nothing, and nothing automatic is
possible without reading Orca's speech output [unverified]; leave as a manual line in the docs.
nsh `--attach` (drive a running app, Quit leaves it running, `test_attach.rs`) is devtools' protocol on our side; not part
of this package.

## 3. Form in our library

### 3.1 The central change (testing/)

Recommended (breaks call sites, one line each):

```
// testing/window.blood
pub bundle InMemory = { NoWindow, native.Gauge.Estimate }     // [unverified: bundle of two layers in this form]

// testing/steps.blood: every short method, expect_* that steps, wait_until
pub fn Driver.press<..>(mut d, on: str, ...) needs { std.r#test.Asserts, Window, native.Gauge }
// must() calls perform(), not attempt(); wait_until drops its own provide and uses live_until when live
```

A test then reads

```
test "counts" { provide { testing.InMemory } { counts(open(...)) } }
test "counts in GTK" { provide { desktop.Host, desktop.Probe, testing_gtk.Widgets } { provide { testing_gtk.Real } { counts(testing_gtk.open(...)) } } }
fn counts(mut d: testing.Driver<S, M>) needs { std.r#test.Asserts, testing.Window, native.Gauge } { d.press("Up"); d.expect_text("id:count", "1") }
```

Cost: about 200 step calls in `h:testing/*_tests.blood` sit in ~140 tests, each needing the wrapper, and every component
package that tests with the driver. Do it at the merge of `port/h-testing`, before others write tests, or not at all.
Alternative that breaks nothing: keep the short methods and add a script form, `Driver.run(Vec<Step>)` /
`run_live(Vec<Step>)` with new `Step.Expect*` variants. Then only scripts are portable, not existing test files.

`open` stays effect-free in signature (it may keep its internal provide). Real measuring in memory:
`provide { testing.NoWindow, desktop.Sizes }` -- but `open` settles under `Estimate` (`driver.blood:72`), so either remove
that provide too (then `open` needs `{Window, Gauge}`) or the first frame is measured wrongly. Remove it.

### 3.2 A new package `testing-gtk` (name is the builder's; neighbour: `devtools/package.blood`)

- Move `Widgets`, `read_sight`, `RealWindow` (public) and `gtk_probe.c` out of devtools; devtools depends on it. Do not
  make `testing` depend on `desktop`: then every test links GTK.
- Public:
  - `pub layer Real: testing.Window needs { desktop.Host, desktop.Probe, Widgets }`
  - `pub fn open<S, Msg: Storable>(state, draw, on, options: testing.Options = ...) -> testing.Driver<S, Msg>
    needs { desktop.Host, desktop.Probe, Widgets, testing.Window, native.Gauge, std.r#test.Asserts }`: `Host.open` (returns 0
    without a display, `r:desktop/host/gtk.c:289-294`; fail with a message naming Xvfb), `testing.attach`, then `feed` until
    the first view is shown and `wait_quiet` passes.
  - `pub fn close(d)`: `Host.close()` (`gtk.c:324-344`; a second `bn_open` while one is open returns 0, `gtk.c:290`).
- From `Options` only width, height, title, settle, dark apply. Refuse the rest with `.Unsupported`, as `change_window` does.
- `testing.Options` `settle` default 2000 equals nsh's SETTLE; QUIET 100 equals nsh's.
- Nothing new on the byte stream: `show` uses `desktop.show` -> `native.encode`; sight and picture stay C calls.
- package.blood: copy devtools' `ffi` symbols and GTK `c_flags`; consumers list it in `test_deps` with `allow_ffi: true`
  (as `h:testing/package.blood:60` does for counter and tasks).

### 3.3 Display: `scripts/test-real.sh`

Shell script, not Blood: `scripts/test-real.sh [blood test args]`. If `HEADLESS=1` or no DISPLAY/WAYLAND_DISPLAY: run under
`dbus-run-session -- xvfb-run -a -s "-screen 0 2560x1600x24"` with `GDK_BACKEND=x11 GTK_IM_MODULE=gtk-im-context-simple
GSK_RENDERER=cairo`, WAYLAND_DISPLAY unset. `xvfb-run` stops the server itself. Missing tool: nsh's sentence above. Add a part
`real` to `r:scripts/check.sh` (with `real_needs`, neighbour `access_needs`).

### 3.4 Terminal

Do not put console behind `testing.Window` (live mode would still use testing's hit testing). Instead in
`console/driver.blood`: add `expect_shows/gone/count/text/focused` with testing's names, and `open_app(state, draw, on,
screen)` that wraps the two pointers in a struct implementing `rig.App`. A body that uses only press, key, type_text,
paste, expect_* then differs from a testing body only in its `open` line and driver type.

### 3.5 Browser

Proposed: the app keeps running natively in the test; the browser is only the view host. A `web` test page loads
`r:web/js`, gets the bytes of `native.encode` and applies them (`r:web/js/native.js:137-141` `bn_apply`), and sends the same
event bytes back, read with `native.read_signal` (`r:web/host.blood:71`). Transport: a Node + Playwright helper that connects
to a Unix or TCP socket the test listens on (`std.sys.Unix`, as devtools does). `layer Remote: testing.Window` and a
`Gauge` layer doing a blocking measure request (`bn_measure`, `native.js:141`). `sight` and `act` answered by the page
(`document.activeElement`, scroll offsets, field selection; click on controls, key events). Needs a new package, say
`testing-web`, plus a page script. [unverified: that `Views.apply` and `Input` work outside a wasm instance; native.js takes
`exports.memory.buffer`, so a fake buffer is needed]
This does NOT run an app that needs `web.Page` or lives in a web-only package. For those only black-box driving of the
built page is possible (`web/build.sh`, Playwright, `[data-testid=...]`). Say so; do not build it in this package.

## 4. Tests worth having

From nsh (behavior to copy):
- `nsh:crates/nsh-testing/src/agent.rs:5945` a step's input is handled by a slow app -> the step ends only after it did.
- `agent.rs:6103` screenshot during a finite animation -> waits for the end.
- `agent.rs:4260` a view no gesture brings nearer -> pressed where it is, no failure.
- `agent.rs:4402` view under a scroll view's insets -> scrolled out first; `:4709` view left under a header -> step fails,
  header not pressed.
- `agent.rs:4777` press at a position -> lands there, fails when that point is covered.
- `nsh-platform-linux/src/xtest.rs:404` real keys reach GTK shortcuts, editing and held modifiers.
- `nsh-cli/src/headless.rs:1039` cookie file serves any display (only if you write your own Xvfb start).
- `nsh-cli/src/test_host.rs:628,679` `--foreground`/`--display` refused for targets without them.

Ours:
- counter and tasks bodies of `h:testing/counter_tests.blood`, `tasks_tests.blood` run live: same results.
- `open` without DISPLAY -> one clear failure, no crash. Open, close, open in one process. Two opens without close.
- A step after `Close`/quit -> `.Ended`. `set_locale` live -> `.Unsupported`. `FastForward` live -> `.Unsupported`.
- Empty: empty view; `type_text("")`; `picture` of a zero-size node ("it cannot be seen", `h:testing/window.blood:201-214`).
- Huge: 100 000-character paste; 10 000 rows, press the last (scroll into view); `resize` to 1x1 and 30000 (clamped,
  `gtk.c:300-301`).
- RTL: `type_text` of mixed Arabic/Latin, selection and caret offsets from `sight` are bytes; `Options{rtl}` live ->
  refused.
- Removed while open: focused field removed by the step that types into it; pressed button removes itself; overlay closes
  with focus; node with a test id removed and re-added.
- An app with a timer that never settles: step returns after `settle`, `wait_quiet` says false.
- `gtk_widget_get_name` of a node with `test_id` (add to the probe dump), and after the id is cleared.
- access.py: `act`/`find` by the same ids once a reader-visible id exists; else by name as today.

## 5. Order of work

Each step lands alone.
0. Spike (half a day of risk removal): a test that provides `desktop.Host`, opens, draws, closes, twice, in two `test`
   blocks, under xvfb. Answers: does `blood test` run tests on the main thread or in separate processes (GTK needs one
   thread; `r:desktop/host/native_host.h:3`), does a failed assert leave the window open, is `desktop.Host` allowed in a
   test. If it fails, the fallback is a program (`main`) that runs the scripts, not `blood test`.
1. GTK test ids (2.6). Small, independent, trunk only.
2. After testing is in trunk: the effect-row change (3.1), with `InMemory`, all call sites in one commit.
3. `testing-gtk` out of devtools (3.2), `scripts/test-real.sh`, check part `real`, counter/tasks live.
4. Real measuring in memory (falls out of 2).
5. Side by side: `testing_gtk.compare(d)` -> str, the lines where `Probe.dump` differs from `d.scene()` (lift `differences`
   from `r:checks/main.blood:92` into the package); run it after each step when an option asks.
6. console `expect_*` and `open_app` (3.4). Independent of 1-5.
7. Browser host (3.5). Largest; after requests-and-sockets has settled.
8. Real pointer input on X11 (XTest), so that GTK's hit testing and gestures are exercised. Optional.

Not possible or not verifiable on Linux: NSAccessibility, UIA and Android ids at run time (read the sources only); running
the live driver on macOS or Windows (no `gtk_probe.c` counterpart, `h:devtools/package.blood`); Orca's spoken output;
Wayland real input (XTest is X11 only; nsh falls back to widget signals); foreground/display choice under Xvfb (one screen,
no window manager unless openbox is started as `r:checks/window.sh` does).
