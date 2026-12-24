# Building plan: speed tools

Paths: `nsh:` = scratchpad/nsh/src/, `r:` = scratchpad/read/ (trunk, HEAD 29d30ff), `port:` = branch `port/h-testing`
(`git -C read show port/h-testing:<file>`). `[unverified]` = not checked. Nothing was compiled or run for this plan.

## 0. Read this first

1. No counter, timer or monitor exists in the core. The pieces that exist: `--trace` in the terminal host, a timing
   program (`checks speed`), a terminal benchmark, and Blood's own profiler and bench runner.
2. Dependencies are not in the trunk. `agent interface and inspector` (slug `agent-interface`, wave 1) owns `testing/` and a
   new `devtools/`, merges `port/h-testing`, and lists an overlay inspector with FPS among its work. `the same tests in real
   windows` (wave 4) has its own plan in `briefs/`. Neither `testing/` nor `devtools/` is in `r:`. Check what landed first.
3. Your `touches` (`devtools/`, `docs/performance/`) is too narrow. Counters need `r:native/`, the readings need the
   hosts (`r:desktop/`, `r:console/`), test numbers need `r:packages/rig/` and `testing/`.
4. Almost all of nsh's monitor is pure arithmetic with tests. Port that first; it needs nobody.

## 1. What exists, feature by feature

| Feature | State | Where |
|---|---|---|
| 1 Monitor | Open | No fps or env-var code in `r:native`, `r:desktop`, `r:console` |
| 2 `--trace` | Partly, terminal only | `r:console/switches.blood:23` (option), `:43` (help), `:66-68` (parse); `r:console/run.blood:248-251` prints `picture N at T ms: X ms for the app and its layout, Y ms to paint, Z nodes` |
| 3 View changes, work counts | Open | Ops exist as `pub enum Op` (`r:native/diff.blood:6`), `pub fn diff` (`:140`). Nothing renders them as text. `port:testing/trace.blood:58` renders events only; `rig` keeps commands (`r:packages/rig/rig.blood:21`), not ops |
| 4 Measure and compare | Partly | `r:checks/speed.blood:44` (`time_page`: first render, press, draw, diff, encode, allocations; `checks speed`, `r:checks/main.blood:639`), `r:examples/terminal_bench/main.blood`, `r:packages/structure/bench_tests.blood` (`blood bench`). Nothing measures a real app's start, frames, memory; nothing compares two runs |
| 5 Profiles | Blood side exists | `scratchpad/blood-src/docs/guide/perf.md` (`blood profile` table, `bench`, `@budget`). Nothing in `r:docs` |
| 6 Guide, numbers | Open | No `r:docs/performance/`; no performance page among `r:docs/*.md`, `r:docs/dev/*.md` |

Useful hooks already there:
- One funnel per update: `Session.handle` (`r:native/app.blood:30`), `Session.catch_up` (`:157`), `patience` (`:187`),
  `needs_frame` (`:200`).
- Draw is called in one place: `Scene.hear` (`r:native/scene.blood:526`, call at `:530`). Every pass goes through it
  (`declare` `:547`, `redeclare` `:605`).
- `Scene.show` (`:613`): loop of `texts.measure` (`:624`), `pair`, `stamp_contents`, `s.place` (layout, `:280`,
  `layout.solve` at `:355` and again at `:364`), `answer`; up to `PASSES = 3` (`:511`); then `changes(...)` = diff (`:656`).
- Measuring: `Measured.leaf` (`:83-103`) calls the platform only on a cache miss (`sizes.get(key) ?? {...}` at `:93`).
  `gauged` (`r:native/zoom.blood:152`) is also called from `r:native/memory.blood:458`, `r:native/fit_text.blood:59`,
  `r:native/places.blood:132` and `:211`. `Sizes.get/put` mutate through `std.cell.Cell`, so counters can live there.
- Encode and apply: `show` (`r:desktop/host.blood:72-75`): `native.encode(...)` then `Host.apply(...)`.
- Linux loop: `round` (`r:desktop/run.blood:156`; `a.handle` at `:164`, more at `:168-169`, posts `:183`, `catch_up`
  `:187`), `carry_out` (`:195`).
- GTK host: `bn_now` (`r:desktop/host/gtk.c:36`), frame counter (`:113`), `bn_want_frame` with a tick callback (`:148-151`),
  `bn_apply` (`:630`). It connects no `GdkFrameClock` phase signals.
- Blood std: `std.perf.now_ns()` (an intrinsic, no effect; `blood-src/std/perf.blood:24`), `heap_allocs` (`:10`),
  `heap_bytes`, `buffer_copies`, `rss_bytes` (Linux, `:522`), `peak_rss_bytes` (`:747`). `now_ns` under wasm: [unverified].
  Process CPU time in std is private (`std/sys/telemetry.blood:544`), so it needs an extern or host C.

## 2. How nsh behaves

### 2.1 Turning the monitor on

- `NSH_FPS` (`nsh:crates/nsh-engine/src/perf.rs:38`): on when set and not `""`, `"0"`, `"false"` (`:43-46`). Value
  `collapsed` or `hidden` selects a panel mode, anything else the whole panel (`:51-57`).
- Option `--fps` (`nsh:crates/nsh-cli/src/main.rs:255`), with `test --target`: logs readings once a second, visible with `-v`.
- From the app: `set_fps_enabled(bool)`, `fps_enabled()`, `perf_stats() -> Option<PerfStats>` (None while off and until
  the first second) (`nsh:crates/nsh-core/src/element/ambient.rs:2576-2595`). Stats are pushed once a second
  (`nsh:crates/nsh-engine/src/lib.rs:131`, `:4220`). Platforms without a monitor ignore the call; `fps_enabled` follows
  what the platform did. Headless installs a monitor that draws no frames, so `fps` reads 0
  (`nsh:crates/nsh-testing/src/headless/mod.rs:1617-1624`).
- Packaged apps get it from the env var (`nsh:website/docs/performance.md:246-249`).
- Enabling twice does nothing; disabling removes panel and timers (`nsh:crates/nsh-platform-linux/src/surface.rs:556-594`).

### 2.2 The model (`perf.rs`)

Constants: frame samples kept 120 (`:121`); commit window 5 s (`:129`), at most 1024 commits (`:133`); GC window 10 s
(`:137`, not for us); rate window 1 s (`:140`); warmup 4 frames and 4 commits not counted (`:145`); CPU window 1 s
(`:698`), minimum span 250 ms (`:702`). Log targets `nsh::fps` (`:63`), separate from `--trace`'s `nsh::perf`.

`Stat { mean, p50, p95, max }` (`:231-258`): sort; percentile index `clamp(ceil(n*q), 1, n) - 1`; all zero when empty.

Frames:
- `record_work(cost, dirty)` adds to a pending sum (`:456`).
- `vsync(at, interval)` (`:465-491`): refresh rate = 1/interval, smoothed (`r + (rate-r)*0.1` if within 10% of r, else
  replaced); a gap under 100 ms is a tick sample; pending cost is taken; a frame is counted only if dirty and after warmup.
- Snapshot (`:581-640`): `fps` = (n-1)/span over frames of the last 1 s, 0 with fewer than 2. Span ends at the last frame,
  but at now once more than 2 refresh periods passed since it. Budget = 1/refresh (60 Hz assumed). `dropped` = share of
  kept frames with cost > budget. `max_fps` = 1/mean cost capped at refresh, 0 without frames.
- CPU = percent of one core over the window (`:731-756`): drop old readings while the second one is at least 1 s old; no
  value under 250 ms span. Memory on Linux = resident (statm pages).

### 2.3 Linux host (`nsh:crates/nsh-platform-linux/src/fps.rs`)

Frame clock: `before-paint` marks the start and zeroes phases; `update`, `layout`, `paint` each record time since the last
mark; phases are kept only if the paint phase ran; `after-paint` records work `now - start` with `rendered` and calls
`vsync` with the clock's refresh interval (`:617-678`). Applying a batch ("drain") outside a frame is added as work of
the next frame; inside a frame it is already counted. All drains go to the drain statistic (test `:867`).

Log line: a timer of 1 s (`:34`, `:681-693`) logs even when idle. Format (`:711-742`), times `mean/p50/p95/max` ms with
two decimals:
`fps 120/120 frame a/b/c/d gap .. over 0% update .. layout .. paint .. snapshot .. canvas .. drain .. commits 20 js .. core .. items 42 engine 3% cpu 24% rss 92.4 MB heap 85.0 MB objects 640000 nodes 6100 ids 8192 gc 2/94.1 auto 0/0.0`
`fps` = measured/refresh; `over` = dropped percent; `cpu -` and `rss -` when unknown; MB = 1e6 bytes. The line's own phase
statistics use `p50 = s[n/2]`, `p95 = s[min(n*95/100, n-1)]` and clear the samples (`:745-758`), unlike `Stat::of`.
Our line drops js, engine, objects, ids, gc; its phases are draw, layout, measure, diff, encode, apply.

On-screen panel (not named in your feature list; see questions): DrawingArea top right, margins 54 top, 10 end, not
focusable, pointer cursor, hidden from a11y; redraw 500 ms only while mapped; click toggles the collapsed pill (`:194-249`).
Size 288x96, padding 10, pill 128x24 (`:251-255`); chart of 120 frames, rise 14 px at budget (`:279-280`); text color
(0.93,0.94,0.95), muted (0.56,0.58,0.62) (`:283-284`); background rgba(0.07,0.075,0.085,0.92), radius 10 (`:363-460`);
"fps" figure bold 22 at baseline 32, "— Hz" when unknown; rows at y = 52 + 16*row, label 9, value monospace 9.5; row 1
frame, p95, js, core, row 2 cpu, mem, heap, nodes; missing "—"; bytes "85 MB" or "1.2 GB" from 1e9; counts "950",
"6.1k", "4.1M" (`:289-330`). Frame height: `14*ms/budget` within budget, else
`min(14 + (h-14)*(ms-budget)/(2*budget), h-4)` (`:454-462`).

First frame: target `nsh::startup`, `first_frame <ms>` once per process; ms = /proc/uptime minus field 22 of
/proc/self/stat in 1/100 s, Linux only (`perf.rs:85-116`); logged on the first after-paint that painted (`fps.rs:592`).

### 2.4 Other platforms (for their hosts, later)

- Terminal (`nsh:crates/nsh-platform-tui/src/perf.rs`): 120 samples, refresh 1 s (`:22-23`); one corner line
  `{rate} {mean}ms p95 {} apply {} draw {} flush {} {}B/f {}Cells/f` (`:130`), rate `idle` without a frame in the last
  second, p95 index `ceil(n*95/100)-1` (`:114`), one last idle update then no timer (`:140`). `--fps` or env (`app.rs:303`).
  Prefix Ctrl+H then P toggles outside text fields; off means nothing is collected (test
  `nsh:crates/nsh-platform-tui/tests/tui/performance.rs`).
- macOS: panel 262 wide, margin 10, padding 8, graph 36, pill padding 10x4 (`nsh:crates/nsh-platform-macos/src/fps.rs:79-85`),
  log each second (`:407`). Rows and colors: module doc there, not copied here [unverified].
- Android: no panel, log line with `tick`, `drain`, `scroll`, `mem` (`nsh:crates/nsh-platform-android/src/fps.rs:1-20`).

### 2.5 `--trace` and work counts

Lines per commit (`nsh:crates/nsh-engine/src/lib.rs:6345-6365`), only when ops or items exist:
`perf commit: N ops, Xµs (list js Yµs), M mount items, K nodes`
`perf phases: apply Aµs, components .., flush .., layout .., cull .., lists .., text .., commands .., mount ..` (`:7252`)
`perf work: layouts 39 computed / 7 cached, texts 10 measured / 18 cached, class styles 0 resolved / 0 cached, 0 list cells bound` (`:7263`)
Also `event Press on view 20` (`:6860`), `event js: Xµs` (`:6975`), `perf first frame: eval Xµs, total Yµs` (`:4151`),
a turn line (`:4867`). A running app prints the same with `run --trace` (`performance.md:221-229`).

Batches in a test (`nsh:crates/nsh-testing/src/trace.rs`): `── {step}: {n} items`, each item indented 3 spaces; texts as
`Text { id, text: "…", content: WxH @ x,y }`, frames as `Frame { id, x, y, w, h }`, others in debug form; a closed output
is ignored. Printed under the step that produced it (`headless/mod.rs:3819-3823`). `--trace` runs test files one at a time
and conflicts with the JSON reporter.

Work counts: `WorkCounts { ops, commits, mount_items, layouts, text_measures, layout_cache_hits, text_cache_hits,
style_cache_hits, style_cache_misses, list_binds, text_prepares, text_layout_shared }`
(`nsh:crates/nsh-core/src/core/mod.rs:1899-1935`), totals since start, difference taken saturating. Test API
`work_counts()` (`headless/mod.rs:1489`), `App.workCounts()` in TS, headless only. Counts depend only on app and steps.

### 2.6 Measuring and comparing

- `nsh:scripts/bench-compare.py`: `run BASE HEAD [--rounds 5] [--json F]` alternates the two binaries and keeps the fastest
  per metric (`:53`); `table F [--threshold 10.0]` prints Markdown, regression when change > threshold AND difference > 2 ns
  (`:80`), improvement when change < -threshold, exit 1 on regression.
- `nsh:examples/gallery/tools/bench.py`: `startup` (`:235`), `run` (`:255`), `size` (`:301`). JSON schema `nsh-bench/1` plus
  CSV; unknown values are null, never estimated; every raw sample kept; failures (`timeout`, `exited`) counted apart.
  Memory = sum of `smaps_rollup` Rss/Pss, USS = private clean + dirty, MiB, over the process tree (`:78-90`). CPU =
  utime+stime over wall, 100 = one core (`:62-75`). p95 index `round(0.95*(n-1))` (`:183`). Records git revision, dirty,
  load, host; kills the whole tree and reports leaked processes (`:132`). `window_ms` needs Hyprland (`:93`); first frame
  comes from the app's `first_frame` log line (`:115`).
- Published numbers: `nsh:website/docs/performance-report.md`: baselines `:14-26`, memory against native `:28`, engine
  benchmarks `:67`, Linux `:184-400` (memory `:242`, app size `:372`), "Measuring an app" `:940`.
- Guide: `nsh:website/docs/performance.md`: rules `:15`, Measuring `:192-259`, checklist `:265`. Its tip: compare the
  minimum of several release runs on one machine.

## 3. Form in our library

Follow PORTING.md: pure models and functions; hosts do the I/O.

### 3.1 `packages/perf` (new, pure; `packages/*` is a workspace member by itself, `r:workspace.blood:5`)

```
pub struct Stat { mean_ns, p50_ns, p95_ns, max_ns: u64 }        fn of(samples: Vec<u64>) -> Stat
pub struct Monitor { ... }    fn record_work(mut m, cost_ns, dirty)   fn vsync(mut m, at_ns, interval_ns)
                              fn record_update(mut m, at_ns, t: Times)   fn record_cpu(mut m, used_ns, at_ns)
                              fn snapshot(m, now_ns) -> Snapshot
pub fn line(s: Snapshot) -> str      pub fn enabled_by(value: Option<str>) -> bool
pub fn terminal_line(...) -> str     pub fn rise(ms, budget, height) -> f64
```
Times are passed in, never read inside, so every nsh test ports unchanged.

### 3.2 `native/`: counts and times

- `pub struct Work { updates, draws, passes, ops, layouts, text_measures, text_cache_hits, list_binds?: u64 }` with
  `since`, on `Scene` as `pub work`. Counts are always on (plain adds). Count draws in `hear`, passes and ops in `show`,
  measure hits and misses in `Measured.leaf` and the other `gauged` callers.
- What we can count for "layouts": `packages/layout` `solve` would have to report nodes solved against cache hits
  [unverified whether it caches]. If it does not, count `solve` calls and nodes passed in, and say so.
- `pub struct Times { draw_ns, layout_ns, measure_ns, diff_ns: u64 }` filled only when `scene.timing` is set. Measure is
  inside layout; subtract it so the parts add up. Text measured in `Texts.measure` is outside `place`.
- Return them with the update (new fields on `Update`, `r:native/scene.blood:212`), so a host adds encode and apply.
- Readable changes: `pub fn describe(ops: Vec<Op>, old: Vec<Node>, new: Vec<Node>) -> Vec<str>` in `native` (neighbour:
  `diff` in `r:native/diff.blood:140`). `Remove` names only an id, so names of removed views come from `old`. Say paths
  like the trace's events (`path_of` in `port:testing`), one line per op, value changes short and cut at about 60 chars.
- From the app, in the way of `Cx.title` (`r:native/event.blood:400`): `Cx.monitor(on: bool)` as a `Command`
  (`:237`), and `View.perf() -> Option<PerfStats { fps, refresh_rate, dropped, memory }>` read like `View.env`. The host
  tells the stats once a second as a signal. A core-handled command gets code 0 in `command_code`
  (`r:native/wire.blood:739-749`); if hosts must act on it, it needs a wire code and every host must learn it. Prefer
  handling the panel and timer in the Blood loop, so the wire does not change.

### 3.3 Hosts

- `r:desktop/run.blood` holds the `Monitor` next to the session. Read the switch without growing effect rows: `run_in`
  needs only `{ Host, native.Outside }` (`:81-84`), so let the C host report `getenv` and `getrusage` through one new
  extern (`bn_monitor_*`) instead of adding `std.sys.Env` to every app's `main`. `std.os.args()` for `--fps`/`--trace`:
  `run` parses no switches today; [unverified] how an app receives them.
- Frame phases: a new `r:desktop/host/gtk_perf.c` (add to `c_sources`, `r:desktop/package.blood`), connecting the frame
  clock of `bn_stage` as in 2.3 and keeping the samples; Blood drains them each second. `gtk.c` itself belongs to the
  Linux host packages; ask for any change there in for-others.md.
- Log with `std.log` under a target of our own (`bn::fps`, `bn::perf`); the once-a-second wake must go through the loop's
  wait time (`round` returns `.Wait(..)`, `run.blood:191`), also while the app is idle.
- Terminal: extend `--trace` with the split times; add `--fps` next to it (`r:console/switches.blood:66`) with one corner
  line, and feed `r:console/log.blood`.
- Web, mobile, macOS, Windows: the core's counts and times work there; their frame hooks are their owners' work. Write
  them into for-others.md.

### 3.4 Tests and tools

- `rig`: `pub` accumulators filled in `Rig.follow` (`r:packages/rig/rig.blood:81`): `r.work() -> native.Work` from the
  scene, and optionally `r.ops: Vec<str>` from `describe`.
- `testing` (after it lands): `Driver.work()`; `note` each op line in `take_update` (`port:testing/driver.blood:133`) behind
  an option, so `Driver.trace` (`port:testing/expect.blood:77`) shows changes; `--trace`-like timings per step.
  Its snapshot and trace tests will see the new lines, so keep them off by default.
- Measure tool: a Blood program (or Python like `r:scripts/test.py`) with `startup`, `run`, `compare`; same JSON fields
  as `bench.py`; `compare` = bench-compare's rule. Start time: the app logs `first_frame` after the first `bn_apply`
  has been painted.

## 4. Tests worth having

From nsh (port into `packages/perf`):

| Source | Input | Expected |
|---|---|---|
| `perf.rs:892` stat_of_samples | 1..=20 ms; empty | mean 10.5, p50 10, p95 19, max 20; all zero |
| `perf.rs:902` | 4 warmup + 10 refreshes with 2 ms work at 120 Hz, idle refreshes between | frames 10, mean 2 ms, refresh 120, max_fps 120, dropped 0 |
| `perf.rs:926` | steady rate, sampled late in a refresh; then 0.5 s of silence | whole rate; under 90 after stop |
| `perf.rs:948` | half of frames over budget | dropped 0.5 |
| `perf.rs:960` | warmup then 3 commits | only those 3 counted |
| `perf.rs:981`, `:1027`, `:1064` | phases over window; window by time; 1024+ commits | sums; old ones leave; capped |
| `perf.rs:1149` | CPU readings | rate over at least 250 ms, 1 s window |
| `fps.rs:867` | 8 x 2 ms applies between frames, 8 x 3 ms inside | frame max 2 ms; 16 apply samples |
| `fps.rs:896` | budget 16.7, height 96 | rise(budget) <= 14; 2x budget above y 52; 10x stays inside |
| `fps.rs:940` | cpu 57, rss 1.234e9, heap 85e6, 6100 nodes | `57%`, `1.2 GB`, `85 MB`, `6.1k`; default all "—" |
| `fps.rs:910` | collapsed draw 128x24 | round ends, both figures drawn (only with a panel) |
| `fps.rs:777` | enable, disable | panel and timers gone |
| `tui/performance.rs:5` | off, on, off | no metrics or timer; line has `idle p95 apply draw flush B/f Cells/f`; gone |
| `engine/platform.rs:440` | app reads stats; monitor on, frames, off | none, then fps > 0 and memory, then none |
| `testing/main.rs:688` + `work-counts/App.test.tsx` | recolor press; press that changes a same-size text | layouts 0, measures 0; layouts 0, measures 1 (ours: whatever the counters can truly say) |
| `bench_test.py:21-81` | 200 ticks in 2 s; failing runs; [1,2,3,4,100] | 100%; failures counted apart, values null; median 3, p95 100 |

`perf.rs:1078-1148` (GC, memory sampling) mostly does not apply: we have no collector.

Attacks:
- Monitor: clock going back; interval 0; refresh unknown; one frame only; hours idle then one frame; two vsyncs at the same
  instant; percentile of 1 sample.
- `describe`: first render of 10,000 nodes (cut the output, say how many more); empty diff prints nothing; a text of 1 MB,
  with newlines, control characters or right-to-left marks (escape and cut at a character boundary); a removed subtree;
  a view renamed; a zoom resend.
- Toggle the monitor from inside `on`, twice in one update, during `.Close`, and while the window is hidden or closed.
- Work counts: the same steps twice give the same numbers; a key nobody wants costs zero layouts and ops; counters do not
  change with timing on or off; `Env` change (fonts, scale) re-measures and is counted.
- Timing off must not allocate: compare `std.perf.heap_allocs()` over an update before and after your change.

## 5. Order of work (each step lands alone)

1. `packages/perf`: Stat, Monitor, line, format helpers, ported tests. Depends on nothing.
2. `native` work counts, then `rig` access, then budget tests ("a press costs at most N layouts"). Tell `core: speed`
   (wave 6, depends on you) the names.
3. `describe` for ops, with tests in `native`.
4. Times in core; `--trace` in the terminal prints draw, layout, measure, diff, apply; same on GTK through `bn::perf`.
5. GTK monitor: switch and env var, frame clock C file, log line each second, `first_frame`; then `Cx.monitor` and stats.
6. Terminal line and `--fps`.
7. Hook into `testing` (only after it lands): work counts, op lines, step timings.
8. Measure and compare tool.
9. `docs/performance/`: guide (our rules differ: draw runs on every update, so say what keeps it cheap; no signals),
   profiling, numbers. Try `blood profile` on a GTK app and write what really works.

Profiles: the guide lists `blood profile ENTRY --lines`, `--callers`, `--alloc`, `--heap-live`, save and compare, and
`blood bench` (`blood-src/docs/guide/perf.md`). Whether a profile of a GTK app resolves C frames, needs `perf` rights in
this container, or works under Xvfb is [unverified]; try it early, since it can block feature 5.

Not possible or not verifiable here: GPU figures; refresh rates and frame numbers of real hardware (Xvfb and software
rendering give numbers that say nothing about a desktop: label them); macOS, Windows, iOS and Android monitors; memory
comparison on the machine nsh's report used. "Numbers against nsh's" need nsh built and run on the same machine; otherwise
publish ours and cite nsh's with their machine, clearly not comparable.

## 6. Decide before coding

1. Env var and switch names (`BN_FPS`, `--fps`, log targets). The repository's own variables use `BN_` [unverified as a rule].
2. Panel or not: the features name a log line and a terminal line, nsh's Linux also has a panel, and `agent interface`
   lists an FPS overlay. Suggestion: leave the on-screen part to that inspector and give it `perf.Snapshot`.
3. Where the tools live: `devtools/` is created by another package and, per the plan for real windows, depends on
   `desktop`; the pure model must not live there. If you add a top-level folder, list it in `r:workspace.blood`.
4. Timing fields on `Update`, or a `Scene` field read by the host. The second touches fewer callers.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **No frame-time monitor in the terminal (--fps, Ctrl+H P)** (marginal, missing). nsh can show frame timings in the terminal; ours offers only --trace into the log.
  nsh: crates/nsh-tui-host/src/lib.rs:64-66. Ours: console/switches.blood:20-30.
