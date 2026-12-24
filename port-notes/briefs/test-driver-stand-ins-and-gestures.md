# Building plan: test driver: stand-ins and gestures

Slug test-driver-stand-ins-and-gestures, wave 3, machine D, touches `testing/`. Nothing here was compiled or run.
Unverified items are marked so or listed at the end. Paths: ours are relative to scratchpad/read, `nsh:` to nsh/src, `h:` to scratchpad/wt/h-testing (commit 8c198b9, the
unmerged driver), `T/` is nsh: crates/nsh-testing/src.

**read/ has no `testing/` package** (workspace.blood has no member of that name). It comes with the wave-1 package
"test driver: today's core and answers", which merges port/h-testing. Every `h:` line number and name below is from before
that merge and before core-input landed (4f0c1dd). Look again after wave 1; do not copy from here.

## 1. What exists, feature by feature

| Feature | Core and rig (read/) | Driver (h:) | Open |
|---|---|---|---|
| 1 Requests by route, listed, real network refused | `net.Scripted`, `Script.asked` | nothing | delays, glob, driver tie |
| 2 Storage given and read; fakes | `appdata.Storage.of/entries` | nothing | driver wording, fakes, host stand-in |
| 3 Env in tests | all facts except app-independent zoom | only Env and Locale steps | driver steps |
| 4 Fingers | core and `rig` hands | one pointer, no fling | driver fingers, rotate, pull, back |
| 5 Drops; address and history | drops carry goods and place | files and text, no place | links/HTML, history |
| 6 Native elements | not on trunk | nothing | waits for core-looks package |

- `net/`: `net.Scripted(given)` (net/scripted.blood:60) with builders `answers`, `answers_with`, `streams`, `breaks`,
  `chats` (:20-48), `Script.asked()` and `give()`. A call that fits nothing fails with "The script has no answer for
  METHOD url" and is still recorded (stage_begin). Real network needs `provide { net.Live }`, so a test without it has none.
- `work.answers<Job,Msg>(asked, work)` (work/desk.blood:564) runs the jobs an app asked for and returns the posts.
  `Desk.new`, `Desk.step` (one job, on the caller's thread, :547), `Desk.next(now)` (:433), `Desk.patience(now)` (:446),
  `Desk.look(scene)` (:452), `Desk.close` are public. Usage with Scripted: net/scripted_tests.blood:181-205.
- Posts: `native.Post {of, bytes}`, `View.post(of)`, `Cx.post` (native/post.blood); `service Outside` there is what a real
  host implements. A non-letter `Signal.Post` reaches views as `Input.Post` at ROOT (native/app.blood:83-87).
- System services: `Ask` (system/ask.blood:29), `Ask.of(post)` (:246), `Event.post()` (system/event.blood:133),
  `service Provider { answer(Ask) -> Reply }` (system/provider.blood:19). Provider only sits inside `system.Desk`, so a
  driver answers by decoding posts, not by providing a Provider.
- Facts: `enum Fact` (native/surroundings.blood:260) has TextScale, Background, Woke, Network, Clock, Languages,
  TimeZone, Hours, FirstWeekday, Units, Temperature, ShortDate, Reserved and more. `rig.tell(facts)`
  (packages/rig/rig.blood:114), `set_time` (:118). Tests: packages/rig/surroundings_tests.blood:75-300 (text scale :128,
  zoom :156, reserved :285). So the audit's "core has no such fields" is out of date for every item of feature 3.
- Fingers in rig (packages/rig/hands.blood): `Grip {id=1, kind=.Touch, button, clicks, mods, pressure .5, tilt}` (:13),
  `down` (:115), `move_to(to,id,ms)` (:143), `up` (:204), `lose` (:222), `tap` (:249), `hold(at, ms=600)` (:269),
  `swipe(from,to,ms=200)` (:276), `drag` (:283), `pinch(at,from,to,ms)` (:293, two fingers side by side, no turning),
  `turn_wheel` (:326), `drag_over` (:343), `drop` (:356), `paste` (:368). SLACK 10 (:41), WHEEL_STEP 48 (:43), FRAME 16.
  Tests: packages/rig/gestures_tests.blood:95-350 (press/scroll :95, long press :133, drag :177, sheet and list :266,
  pinch and turn :295, ctrl-wheel :312).
- Core gesture types: `PanOptions` (native/touch.blood:30: after 10, across 10, strip 20, edge, fingers 1, first), `Pan`,
  `Pinch {scale, step, turn, speed, turn_speed}`; speed window 100 ms, REST 10 (touch.blood:101-103).
- Swipe back: `base.nav_stack` has its own edge strip, width 20 (base/nav_stack.blood:95, :266-300), `.Pointer` driven;
  system back is `Signal.Back` (`rig.go_back` sends Commit, rig.blood:136). Tests base/nav_stack_tests.blood:139, :174, :309.
- Pull to refresh: `scrolling.Pull` (packages/scrolling/pull.blood) takes either a pointer drag (only a mouse-like
  `p.button == 0` at the top, base/scroll_area.blood:163) or negative offsets (`Pull.over`, :170). REFRESH_PULL 64, room 56
  (packages/scrolling/behavior.blood:63,65). Test base/scroll_area_tests.blood:154.
- Drops: `Input.Offer {what: Goods, at}` and `Input.Drop {what, at, all: Goods}` (native/event.blood:152,155); Goods has
  files, links, text, html, kinds. rig's `drop` rebuilds Goods for the Offer without `html` (hands.blood:357): an app that
  takes drops by the html kind may behave differently; check, it is a one-line fix in rig.
- h: driver: `open` (testing/driver.blood:55-75) queues Locale and Env; steps `enum Step` testing/steps.blood:9-75,
  dispatch :145-197; convenience methods :303-412 (`set_env` :408, `set_locale` :410). No `.Told`, no `.Post`, so posts an
  app makes go nowhere. testing/platform.blood keeps one `held` pointer.

## 2. How nsh behaves

### Requests (T/headless/stub.rs)
- Route key "METHOD URL"; the method part is all letters, uppercased; a bare URL means GET (:260-282). URL exact, or `*`
  anywhere, anchored at both ends (:78-100). Query is part of the URL. First match wins.
  Ours differs: empty method = any, only a trailing `*` (net/scripted.blood:111-114). `todos/*` does not match `/todo`.
- Response {status, headers, body, error, delay, parts [(wait after previous, bytes)], open} (:17-37). Defaults: 200, no
  headers, empty body, no delay, open false. In JS a non-string body is JSON with content-type application/json
  (website/docs/testing-and-trace.md:293-378).
- Unmatched: "{METHOD} {URL}: no response is listed for it" (:372-381). Every request is recorded first, matched or not (:305-311);
  `requests()` in order (:293); streamed bodies are not kept.
- Zero delay answers at once, else at clock time + delay (:388-414). `error` gives only a failure. An empty body gives no
  data piece; status text "", url = request URL, not redirected (:418-451).
- Parts: each after the one before; empty parts skipped; `open` never ends (:455-495). Cancel or drop: nothing more is
  reported (:532-543).
- A step does not wait for a delayed answer; `waitFor` does (doc above). A route may be a function of
  method, url, headers, body text; the step waits at most 2 s for its promise.
- Real network is off unless "live" is asked; off, sockets and WebSockets are refused (ERR_NSH_TEST_NETWORK, close 1006).
  Live: 60 s timeout per request (T/headless/live.rs:42-56).

### Storage and fakes
- `MemoryStorage::new(entries)`, `entries() -> sorted map`, writes are Set/Remove/Clear (T/storage.rs:20-71).
- Native module fakes: `call_fake(name, method, args)` returns the fake's answer after the app is quiet; unknown name:
  `no module of the app gives the fake "x": is the module turned on?` (T/headless/mod.rs:1464-1487). JS module stand-ins: a
  value or a function; a key naming no export is skipped with a warning (testing-and-trace.md, host and modules part).
- Host program around the app (T/page_host.rs; T/module.rs:2585-2604): `host.send(name, data)` delivers events, queued
  until the app runs, in order; `host.calls()` and `host.posts()` list what the app sent; a call with no handler fails;
  a handler that throws answers with an error; handlers' timers run on the app's clock; each app has its own host.

### Environment (T/module.rs, T/driver.rs:415-465)
- Options and defaults: locale en-US, timeZone "UTC", hourCycle h12|h23|h11|h24, firstDayOfWeek 1..7, measurementSystem
  metric|us|uk, temperatureUnit; uiScale 1 (0.5..3); reservedRegions at open (testing-and-trace.md:175-196).
- Every setter is a step, and changes only what it names: network (starts "unknown", which counts as online; moves no
  request, :3563-3575), locale settings (:3581; bad input is rejected and changes nothing: "... is not a time zone",
  "8 is not a day of the week"), reserved regions replace (:3593).
- `setLifecycle(active|inactive|background)` (:3551). `wake()` adds 1 to a counter and leaves lifecycle alone (:3558).
- `setKeyboardHeight(h)`: h >= 0 and finite; 0 puts it away (:3608). Core "keyboard" is not in this package's feature list.

### Fingers (T/headless/pointer.rs, touches.rs, touch.rs, drag.rs; nsh-core/src/input.rs)
- Constants: DRAG_STEP 10 pt per frame (pointer.rs:27), frame 16.667 ms; LANDING 100 ms; REST 100 ms (:34); PAN_SLOP 6,
  PRESS_SLOP 10, PRESS_RETENTION 8, press delay in a scroll view 130 ms, long press 500, velocity window 100
  (input.rs:22-51); pull 64, spinner room 56 (nsh-core/src/mount.rs:268,271).
- `drag(on, by | onto selector)`: down at the middle, rest 100 ms (or `hold`), steps = max(1, ceil(max(|dx|,|dy|)/10)), one
  per frame, lift while still moving (so it flings). Phone: finger; desktop and web: mouse, which does not scroll a scroll
  view (pointer.rs:81-106). A new drag lifts an earlier held finger. A finger lying in `touch` refuses it: "a drag comes
  after the `touch` fingers lift: lift or cancel them first". The responder hears the first move before a native drag takes
  it; a press is cancelled when a pan or scroll begins or past 10 pt.
- `drag_and_hold` keeps the finger down; `drop` lifts after resting so that speed is 0; error "`drop()` comes after
  `dragAndHold`: no finger is down". A held finger that rests gets its long press when due. `hold` must be finite, >= 0:
  "a drag hold is milliseconds, zero or more, not {ms}".
- Scroll view at the top: hands a downward drag to a surrounding pan (a sheet) unless it pulls to refresh; past the edge it
  rubber-bands only if it listens for refresh, else clamps; release: drag end, refresh if pulled >= 64, settle to 0, scroll end.
- `touch([{id, actions}])`: the n-th action of each finger happens in tick n; in a tick: starts, moves, ends, cancels, one
  event per phase listing all fingers. Down{target, position? = middle}, Move{position from the down view's corner as laid out
  then}, Up, Cancel, Pause{duration}; a tick lasts max(frame, pause). Fingers stay down between steps. Errors: "... listed
  twice", "... is already down (tick n)", "... is not down (tick n)", "`sel` is not on screen", "`touch` comes after
  `drop()`: a `dragAndHold` finger is down". nsh's `touch` reaches only responder listeners, not native pan or scroll. Ours
  should reach everything, as rig does: the simpler and stronger form.
- Hovering on a phone is an error: "a phone has no mouse to hover with: open the app as a desktop or the web".
- Platforms: touch = iOS/Android; mouse = desktop/web. Ours: `Options.touch`.

### Drops (T/headless/menus.rs:357-435)
- Files only on a desktop, else "files are dropped on a desktop: open the app as one (`platform`)"; to the nearest view in
  the chain that hears it, else "no view at `sel` listens to `onFileDrop`". Dropped URLs are split into file URIs and web
  links. Text drop: (selector, text, html?) at the middle of the match; "`sel` has no frame to drop on", "no view at `sel`
  takes text drops".

### Browser (T/headless/browser.rs)
- Only for an app started at an http(s) page address (`start_at_page`, :259; os becomes Web); else "the app did not start at
  a page's address ...: it has no browser history". One entry per stack screen above the bottom and per modal, plus pushes of
  the app's address; `HistoryEntry {url, depth}`; a push drops entries after the current one.
- `back/forward/go(n)` (:144-160) fail at the ends ("no entry N back: going back from the app's first entry leaves the page").
  Back to a lower depth pops pages and closes dialogs; same depth tells the app "back"/"forward"; forward to a depth the app
  lost arrives as a link open.
- `type_address(url)` (:167-200): resolved against current; same address: nothing; only a new #fragment: new entry, reason
  "address"; other path: "... loads the page again (only a #fragment keeps it): start the app at it"; other origin: "... is of
  another site: typing it leaves the page".

### Native components (T/module.rs:3190-3215, :3332; T/headless/mod.rs:1175-1200; T/screen.rs:1500-1535)
- props: {name, props as last set}; null if no match; error if the view is not native or several match ("`sel` matches 2 views").
- commands: ordered {name,args} since mount; reading does not clear; per view; [] if none. Remount starts empty.
- send event: error if not found, or "no `onNativeEvent` of `sel` listens".

## 3. Form in our library

Rule: the driver sends only what a host sends (signals, posts) and reads the scene and commands. No new core types needed
except as said. A constraint to know first: `testing.open` takes `on: fn(mut S, move Msg, mut native.Cx<Msg>)` without
effects (h: driver.blood:46-49), as does `rig.App` (packages/rig/rig.blood:5-8). An app whose `on` needs `web.Page`
(examples/web/main.blood:230) cannot be driven by either. See "Decisions".

a) Posts and jobs (new testing/work.blood; builds on wave 1's recording of posts, names unknown):

    pub fn Driver.posts(d, of: str = "") -> Vec<native.Post>        // all sent, oldest first
    pub fn Driver.tell_app(mut d, move post: native.Post)           // the host's side: Signal.Post, then settle
    pub fn Driver.jobs<Job, Msg>(mut d, work: (move Job, mut work.Task<Msg>) -> Msg) needs { std.tasks.Tasks, ... }

`jobs` takes the function per call (closures cannot be stored), inside the test's own `provide { net.Scripted([...]) }`.
It passes posts of `work.NAME` to a `work.Desk` kept in Platform (`heed` with the test clock, so work's limits run on it),
calls `step` while there is something, `next(now)` for results, `look(scene)` after drawing, and `close` at the end.
If a `Desk` in a struct needs `Msg: Storable` or `Portable` bounds on the driver, keep it in a separate value the test holds.
Requests are then listed by `net.Script.asked()` in the test; a `d.requests()` wrapper is not needed.

b) Delays (net/scripted.blood; outside `touches`, tell the net owner): add `pub after: f64 = 0.0` and `pub every: f64 = 0.0`
to `Given`, builder `Given.later(ms)`, `Given.open` if wanted (today an end is always added, stage_begin). The clock: see
hard part 1. Also make `*` work anywhere in `url` (nsh), keep empty method = any.
Note net/fetch.blood times its own limits with `std.perf.now_ns()` (:171), real time: a scripted 90 s delay will not trip
the 60 s "first answer" limit. Script the outcome with `net.breaks(url, ...)` instead.

c) Storage: an app holds `appdata.Storage` in its state or gets it from the running-app package; a test can already write
`open(State { store: Storage.of([...]) }, ...)` and read `d.state().store.entries()`. Add only a doc test now. When the
running-app package (wave 2, not in read/) gives a storage service, add `Options.storage: Vec<(str,str)>` and
`d.stored() -> Vec<(str,str)>` over its in-memory layer.

d) System and host stand-ins (testing/fakes.blood): for "a program around the app", `d.posts("host.name")` plus
`d.tell_app(native.Post { of, bytes })` is the whole of it. For system services, wave 1 answers asks; add only helpers that
wrap `system.Ask.of` / `system.Event.post` if `testing` may depend on `system` (it pulls in desktop); otherwise a guide and
an example in a test package of `system`. Unknown posts stay listed and unanswered.

e) Env steps (testing/steps.blood): one general step, `Step.Tell(Vec<native.Fact>)` and `Driver.tell(facts)`, pushed like
`.Env` in `perform`; `signal` becomes `.Told`. Then thin helpers, each telling one fact:
`set_text_scale(x)`, `set_network(native.Network)`, `set_time_zone(str)`, `set_hours`, `set_first_weekday`, `set_units`,
`set_background(bool)`, `wake()`, `set_reserved(Vec<native.Reserved>)`, `set_languages`; `Options.facts: Vec<Fact>` for the
start. "Inactive" is `Env.active=false` (h: already lets go of the held pointer, steps.blood:179-183); do the same for
background. Zoom: `Env.zoom` set by a test is divided out again (native/surroundings.blood:431) and only the app's
`Cx.zoom` sets it (`take_own`, :467-475). For nsh's uiScale either add a fact `.Zoom` in core (not ours) or leave it out
and say so. Wheel, window size and events after zoom must be checked in the app's points (rig: surroundings_tests:156).
Check what `Options.locale` and `.Languages` do together (`tell_locale`, native/surroundings.blood:454).

f) Fingers (testing/pointer.blood, platform.blood): make `held` one per finger id (rig's `Hand`), and take routing from
hands.blood (scroll capture, SLACK, `Command.Finger`, hand_over) so that driver and rig cannot disagree; do not write a
third routing if `testing` can depend on `rig`'s logic (question). Steps:

    Touch(Vec<Finger>)   // Finger { id: u32, actions: Vec<Act> }, Act = Down{on, at}|Move(point)|Up|Cancel|Pause(f64)
    Fling { on, dx, dy }               // finger: rest 100, 10 pt a frame, lift moving
    PullToRefresh(str)                 // at the top, pull past 64 and let go
    SwipeBack { velocity? }            // from x = 0..20 of the window's left edge (right in rtl)
    Pinch { on, from, to }, Rotate { on, degrees, radius = 50 }

`Rotate`: two fingers on a circle, a step per frame (rig has no helper). Speeds come from the timestamps, so always advance
the clock per step. Momentum: the core does not scroll after a lift by itself (rig doc comment in hands.blood: use
`Rig.send` with `.Scrolling`); a fling in the driver must either stop where the finger stopped and say so, or apply a decay
like the platform. Recommend: no momentum, documented. Pull past the edge: touch hosts report it as negative offsets or
`.Scrolling {past}`; PullToRefresh should send the offsets the scroll area reads (`Pull.over`, past 64) on touch, and a
pointer drag otherwise. Verify which `base.scroll_area` sees under `touch`.

g) Drops: `DropGoods { on, goods: native.Goods, at: Option<Point> }` with helpers `drop_link(on,url)`, `drop_html(on, html,
text)`; keep DropFiles and DropText as short forms. `drag_over(goods)` sends `.Offer` and reads `Command.TakeDrop`; a drop
that is not taken does nothing (as rig :356-366). Position defaults to the middle.

h) Address and history: not buildable now (section 5).

i) Native elements (after core-looks lands; on its branch: `View.element` native/element.blood:108, `told_by` :117,
`Cx.tell` :126, rig stand-in packages/rig/elements.blood `ElementKind` :13, `StandIn`, `knows/element/element_tells`).
Mirror it: `d.knows(kind)`, `d.element(selector) -> StandIn`, `d.element_tells(selector, name, data)`; errors as nsh's.
Read that file again after merge; it may change.

## 4. Tests worth having

From nsh (input -> expected):
- T/headless/stub.rs:600 listed routes answer, others fail; 4 requests recorded.
- stub.rs:666 handler, glob `todos/*`, error, delay; `/todo` does not match.
- stub.rs:757 delay 10, parts 100 'b', 50 'c': nothing at 0; head+'a' at 10; nothing at 109; 'b' at 110; 'c'+end at 160;
  one jump of 1000 gives all in order.
- stub.rs:788 open answer stays until cancelled; cancel before parts: no part. :827 task dropped by its own answer: no hang.
- T/storage.rs:55 start with todos, set theme, remove todos -> [("theme","dark")].
Files below are under nsh: crates/nsh-testing/tests/testing/ .
- stream/App.test.tsx:12 parts every 1000 ms: one line at 999, two at 1000, three and ended at 2000. :39 open: still reading
  after 5000; Stop: aborted.
- touch/App.test.tsx:5 two fingers: "start 7/1,7; move 1@60,50 7@300,50; ... end 1/7", then "end 7/; release". :20 third
  finger joins, cancel of all -> one cancel. :33 one lifts, one cancels in a tick. :42 not down, listed twice, already down.
- drag/App.test.tsx:3 hold 600: long press once, no end while held; drop: one end, no tap; second drop rejects. :20 default
  drag: no long press. :32 hold -1/NaN/Inf rejected, 0 fine. :45 resting held finger long-presses after a further 650.
- drag/Scroll.test.tsx:3 hold 80 in a scroll view: long press once. drag/Speed.test.tsx:16,22 40 pt in 4 frames: release
  speed 500..650 pt/s. drag/Pointer.test.tsx:4 phone scrolls by finger, desktop mouse does not. drag/Clock.test.tsx:17 a long
  press due between the hold and the first move comes before Up.
- drag-and-drop/App.test.tsx:17 held near a list's bottom edge autoscrolls, then drop. :28 Escape while held: nothing dropped.
- environment/App.test.tsx:90 partial change keeps the rest; :139 wake twice -> 2; :149 network unknown (online) -> none
  (offline) -> cellular expensive constrained; :164 bad time zone leaves the old one; :58 reserved regions replaced.
- host/Host.test.tsx:32 events sent before start arrive in order [1,2]; :37 each app its own host; :49 an unanswered call times
  out on the app's clock.
- queries/NativeComponent.test.tsx:3 props null when missing; :18 commands [] then ordered, reading twice same, per view;
  :35 remount []; :50 non-native and ambiguous selectors rejected.
- history/App.test.tsx:3 forward off the web fails.

Attacks:
- Script: two parallel requests with delays 300 and 100 arrive 100 first; cancel during the delay -> nothing; a job that
  asks again from its answer; `give` while waiting; empty body; 10 MB body; delay 0, -1, NaN, huge; never-ending open one
  then `quit`/drop of the driver (no hang, no leak); app quits with posts pending (hears nothing).
- Fingers: target removed while down, second finger down on a removed node; `Up` of an unknown id; 65 fingers (core keeps at
  most 64, touch.blood:24); NaN/infinite coordinates refused by `check_step`; zero-size view; point outside window.
- Drops: empty Goods; 1 MB text; right-to-left text and html; node removed between Offer and Drop; app refuses (no Drop).
- Env: rtl with SwipeBack (edge at the right, nav_stack_tests.blood:174); fact repeated; text scale 0, -1, 100 (clamped .1..10).

## 5. Order of work, each step lands alone

1. `Step.Tell` and fact helpers, with tests (no dependency beyond wave 1). Feature 3 except zoom.
2. Fingers: several ids, `Touch`, `Fling`, `Pinch`, `Rotate`, `SwipeBack`, `PullToRefresh`. Check first what wave 1 left of
   the one-pointer model.
3. Drops with goods (links, html, place). Fix rig's missing `html` in the offer at hands.blood:357 if confirmed.
4. Posts listed and `tell_app`; `Driver.jobs` with `net.Scripted` at zero delay; guide with storage and fakes examples.
5. Delays in net/scripted and the driver gate.
6. Native elements, only when core-looks is in trunk.
7. Address and history: leave open; note in PORTING or for-others.md who does it.

Not possible or not verifiable here:
- Browser history: the port has no address API at all (no pushState/popstate in web/; only models in
  packages/appdata/route.blood and link_inbox.blood). It is "web: services and surroundings" (wave 2, machine D, not in
  read/). Do not fake an API for it. If it lands first, read its core form and then use nsh's rules of section 2.
- Real hosts' momentum, edge pull and gesture recognition cannot be checked by the driver; "the same tests in real windows"
  (wave 4) does that. Nothing on Linux checks iOS or Android behaviour.
- Live network in tests stays what Blood gives (`provide { net.Live }`); no driver switch.

## Hard part 1: delays with inline jobs

`Desk.step` runs a job to its end on the caller's thread and `net.fetch` loops on `Net.next(id, ms)` until it has an end
(net/fetch.blood:267). Test time cannot move while the job runs. Options, not tried:
- (A) Script adds up the delays of a call without waiting; the driver does not call `Desk.next` until now+total. Easy and
  deterministic, right for one request at a time; wrong for progress pieces (all arrive together) and for parallel requests
  (one mail queue). One Desk per started job fixes the parallel case, but cancel and replace-by-name then have to reach all
  desks (not checked how).
- (B) Jobs on their own threads (`Desk.serve`), `Net.next` blocks on a script clock that the driver advances, and the driver
  waits until every job is blocked or done. Faithful (parts at their times, cancel during delay), needs a way to know that a
  thread is idle. Task.wait really waits only there (work/task.blood:51-53).
- (C) A core or work change: `tell` and results stamped with a virtual time the script sets. Ask the work owner.
Pick by what the tests of section 4 need; nsh's parts test (stub.rs:757) passes only with B or C.

## Decisions for the builder

1. Which way to delays (hard part 1), and whether `net/scripted.blood` may be changed from this package.
2. Apps with effects on `on` (web apps): out of the driver, or find a way to provide `web.Page` in tests.
3. Zoom from outside (nsh uiScale): ask core for a fact, or leave out.
4. Whether `testing` depends on `rig` for finger routing and on `system` for ask helpers, or has its own.
5. Momentum after a lift: none (recommended), or a modelled decay.

## Not verified

- What wave 1 and core-input leave in `testing/` (post recording, pointer model). The h: facts are pre-merge.
- Whether a Blood layer can provide an `extern service` such as `web.Page`, or a `work.Desk` can sit in a driver field.
- Which pointer events `base.scroll_area` needs for a pull under `touch` (read, not tried).
- The nsh tests are summarized from their names and assertions; open one before copying expected strings.
