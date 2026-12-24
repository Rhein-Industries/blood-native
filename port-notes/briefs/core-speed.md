# Building plan: core: speed

Goal: large pages stay fast without the author thinking about it.

Path roots: `N/` = `nsh/src/crates/nsh-core/src/`, `T/` = our tree (`scratchpad/read/`), `B/` = `scratchpad/blood-src/`.
Nothing here was compiled or run. Where it says "unverified" or "suggestion", check before relying on it.

## 0. Read this first

- Four of the six "sources" in the package are not about these features. `N/core/layout_scope.rs` is scoped layout
  *animations*. `N/core/renders.rs` renders JS render props. `N/core/cull.rs` makes native views only near a scroll
  viewport (our `base/list` windowing is the analogue; not in the gap list). `N/core/phases.rs` times commit phases
  (belongs to "speed tools"). What matters is in `N/core/layout_tree.rs` (relayout boundaries), `layout_cache.rs`,
  `element/reactive.rs` (memo) and the depth/node limits.
- The numbers say where the time is. `CORE.md`: about 10,000 nodes, a whole press 28 ms (flat) / 33 ms (grouped),
  drawing 3 to 4 ms, diff 2.5 ms, on a loaded machine. `for-others.md:56`: 100,000 nodes 0.4 to 0.5 s, mostly layout.
  So a cache that only skips `draw` wins little. Skipping **layout** is the large win. Order your work by that.
- Dependencies: "speed tools" is not in the read copy (no `devtools/`); it owns work counts and `--trace`. "core:
  windows, popups, embedding" (several windows, one scene each) has no line in `land.log` here. Run `$S/sync.sh` and
  look before you start; keep new per-scene state inside `Scene`/`Memory` so that several windows work.

## 1. What exists, and what is done

No feature of the package is done. Partial reuse that exists:

| What | Where |
|---|---|
| Text/control sizes remembered across updates, key = content stamp + room | `T/native/scene.blood:24-89`, `layer Measured` at `83` |
| Content stamp reused when content is the same | `scene.blood:266-278` |
| Text fit results remembered | `native/fit_text.blood:173-187` (`s.fits`) |
| Diff fast path when tree shape is unchanged; content compared by stamp | `native/diff.blood:148-155`, `194-197`, `130-131` |
| Canvas compared by `rev` only | `native/node.blood:178-191`, `view.blood:736-738` |
| An event that nobody took skips the second draw and the layout | `scene.blood:1122-1124` (`idle`) |
| Host is not told of scrolls nobody follows | `scene.blood:1070` |
| Layout cache inside one solve: up to 32 answers per item | `T/packages/layout/cache.blood:7`, `99-115` |
| `Solver` is reusable without allocating | `packages/layout/bench_tests.blood:100-115`, `solve.blood:110-112`, `129` |

Per feature:

1. **Rev'd subtrees**: missing. `draw` declares everything each time.
2. **Derived values**: only plain functions in `draw` (`T/examples/tasks/main.blood:42,68`; `docs/state.md:108`: "compute in
   `on` and store"). `keep`/`keep_own` store per-node values (`native/view.blood:250`, `native/parts.blood:286-297`).
3. **Draw count**: not measured in counts. `checks/speed.blood` times it.
4. **Second thread**: no. `draw`, `on`, layout, measuring run in the UI loop (`T/desktop/run.blood` `turn`, `go_on`).
   Slow jobs go to `work` threads.
5. **Limits**: hosts only. `MOST_DEEP = 1000` in `desktop/host/gtk.c:22-23,369`, `appkit.m:421,458`, `win32.c:19,846`;
   `500` in `mobile/ios/uikit.m:449,477`. A host silently drops the node (and so what is in it). I found no limit by
   grep in `native/`, `web/`, `mobile/android`. Core layout recurses per level (`solve.blood` `run` -> `flex`/`grid`/
   `block` -> `run`), before any host sees the tree. Positions are clamped to 1e9 (`scene.blood:242-250`).
6. **Program size**: not measured.

Existing measuring tool: `T/checks/speed.blood`. Pages of 1250 and 12500 rows x about 9 nodes (about 11k and 112k
nodes), flat and grouped, `Gauge.Estimate` (core only, no platform). Prints first render, render after a change, whole
press, draw, diff, encode, unused key, row shift, **allocation count**. Run: `checks speed` (`checks/main.blood:639`).
Record a baseline before the first change. Allocation counts are stable on a loaded machine; times are not.

## 2. How nsh behaves

### Only what changed is computed
- nsh runs components once; signals re-run only the bindings that read them (`website/docs/architecture.md:92-103`).
  We do not port that (`T/docs/architecture.md` "Why it is not built like nsh": closures cannot be stored).
- **Relayout boundaries** (`N/core/layout_tree.rs:17-29`): a change inside a node whose size its content cannot change
  dirties nothing above it; its subtree is laid out again with the input its parent gave last time; only when what the
  parent reads differs is the parent laid out again.
  - `is_boundary` (`layout_tree.rs:1094-1108`): never in a terminal (sizes follow content), needs a previous layout,
    no baseline alignment, has a parent, and `has_definite_box` (`1113-` ; `MAX_DEFINITE_DEPTH = 64`, `1723`): size on
    both axes known without reading descendants: fixed points, percent of a definite ancestor, `flex-1`/definite basis
    with non-content minimum, or stretched cross size in a single-line definite flex container. `display:none` and
    aspect ratio disqualify.
  - `boundary_output_stands` (`layout_tree.rs:1870-`): size, baselines, margins must match; on axes with visible
    overflow the scrollable overflow must be unchanged or stay inside the border box both times.
- **Leaves that measure as before** (`layout_tree.rs:30-38`, `measures_as_before` at `1208`): a changed text that
  answers the same for every question layout asked of it dirties nothing. A price that keeps its width costs only text.
- Per-node layout cache: final layout + up to 9 measure answers, "used" entries get a second chance
  (`N/core/layout_cache.rs:34`, `160-200`). Ours has the same policy with 32.
- Color-only changes do not measure text again (`website/docs/architecture.md`, "Text: laid out once"). Ours: the
  stamp hashes all content, check whether a color change re-measures (unverified).

### Derived values
- `computed(f)`: cached; `f` runs again only when what it read changed; readers are told only when the result
  differs (`N/element/reactive.rs:1033-1071`). Equality is `PartialEq`.
- Behaviour pinned by `N/element/reactive/tests.rs`: diamond runs a memo once per write (`125-145`); a batch runs
  effects once (`147-163`); equal write notifies nobody, a memo that stays equal stops the change (`165-180`);
  untracked reads make no edge (`325-`). A memo dies with its owner.
- Dependency tracking does not carry over to us. Ours is "key in, value out".

### Threads
- nsh: JS, core, layout and text preparation run on an engine thread; the main thread only applies a batch per commit
  and draws (`docs/dev/architecture.md:6-24`, `website/docs/architecture.md:72-80`). The main thread never waits for it,
  except macOS up to 16 ms at a new window size. Events that need an immediate answer are mounted beforehand as props.

### Limits
- `MAX_TREE_DEPTH = 1024` in every app (`N/core/mod.rs:1884-1891`): an insert that would go deeper is refused with
  `ApplyError::TooDeep`; the refused view stays out, the rest still commits, the error is fatal (the app is stopped,
  `mod.rs:2012`). Reason given: walks recurse once per level on the native stack.
- Node quota: unlimited for an app on its own (`N/core/config.rs:43`), 200,000 for embedded apps
  (`docs/dev/sandbox.md:6-10`); refused with `TooManyNodes` (`N/core/apply.rs:297`).

### Leaving parts out
- Optional parts are cargo features; `nsh package` keeps only those the app's bundle reaches and prints why
  (`website/docs/project-structure.md:258-272`): editor, rich-editor, plot, term, highlight, math, emoji-picker, ...
  Blood has package dependencies, no feature flags in what I read (unverified).

## 3. Form in our library

No wire change and no host change is needed for any step. All stays in `native/`, `packages/`, `checks/`, `docs/`.

### 3.1 Count before cutting
Add counters that tests can hold to numbers (small, and agree the names with speed tools' builder):

```blood
/// What the last update cost, in counts that do not depend on the machine.
@derive(Copy, Eq) pub struct Work { pub draws: u64 = 0, pub layouts: u64 = 0, pub measured: u64 = 0, pub reused: u64 = 0 }
pub fn Scene.work(s: Scene) -> Work
```
`draws` = passes over `draw` (bump in `Memory.begin`, `memory.blood:163`; `m.draws` already counts and
is never reset, so keep the start value per update). `layouts` = calls of the solver per update; the solver also has
`computed`/`recalled` (`solve.blood` `plant`). `measured` = `Gauge.size` calls (`layer Measured`, `scene.blood:83`).

Draw passes per event today (from the code; confirm with the counter):

| Case | Passes | Where |
|---|---|---|
| Event nobody takes, no chord, nothing shown | 1 (event pass) | `scene.blood:1104`, `1123` |
| Key, press, text taken or sent | 2 (event + declare) | `scene.blood:1104`, `1260` |
| Hover, Active, Focus, Dismiss... (`is_told`, `event.blood:207-209`) | 2, even if nothing changes | `idle` excludes `told` |
| Each event passed between nodes | +1, up to `PASSES_ON` rounds | `native/hit.blood:176-207` |
| Messages sent while drawing | +1 per round, `ROUNDS = 8` | `scene.blood:1238-1262` |
| Size/place asked changed, new text to measure | +1 or 2, `PASSES = 3`, then next frame, `UNSETTLED = 20` | `scene.blood:620-652`, `511-515` |
| Chords let go, queued actions, turned-back key, Escape | +1 each | `keys.blood:607-650`, `scene.blood:1081` |
| Frame, Env, Told, Idle tick | 1 (plus the above) | `app.blood` `handle` -> `tick` |

The event pass cannot be removed (handlers are found by running `draw`). What can be cut: its cost (3.3), and layout
in the second pass (3.2).

### 3.2 Do not lay out what was not changed (largest win, no API)
In `Scene.show`/`Scene.place` (`scene.blood:613`, `280-423`):

a. **Keep the solver.** `place` calls `layout.solve` per layer and pass, which builds a new `Solver` each time
   (`scene.blood:355`, `364`; `solve.blood:115-119`). Keep `priv solver: layout.Solver` in `Scene`, use
   `Solver.solve` and read `placed`. Also keep the eight per-pass scratch vectors (`places`, `layer_of`, `local`,
   `veiled`, `raw`, `sharp`, `inner`, `padded`). Watch the alloc count fall. Smallest, lands alone.
b. **Skip the solve when its inputs did not change.** Layout is a function of: per node `id`, `parent`, `up`, `kind`,
   `box`, `stamp` (content), `look.hidden`/`display`, `wants & (MODAL|NO_POINTER|PASSIVE)`, anchors, plus `env`
   (size, scale, zoom, fonts, rtl, insets, cell) and `Gauge.fit`'s output. If all match the old tree (`pairs.from[i] == i`
   for all), copy `frame`, `border`, `pad`, `extent` from `s.nodes` and keep `mem.places` frames. This covers hover,
   press, focus, color-only changes and most animation frames with no author action.
   Traps:
   - `place` clears `mem.extents`, `spots`, `starts_now` and replaces `places`, `modal`, `shapes`
     (from `scene.blood:331`). Keep or rebuild them; `keep_start` (`scene.blood:418`, `s.mem.keep_start`) runs for scroll nodes.
   - `places` also holds `out`, `hidden`, `finds`, `slop`, `z`, `rank`, `shaped` which may change without layout
     changing: rebuild the `Place` list always (it is cheap), only skip the solver and snapping.
   - `look.sized(..)` (`scene.blood:388`) must still run for new looks that depend on size; `fit_text` loop
     (`scene.blood:421`) must still run (it is cached).
   - Overlays: `t.limit` writes max sizes into the box handed to the solver (`scene.blood:354`, `464`), and ties
     depend on scroll offsets. First version: skip only when there is one layer (no anchors), or compare and skip per
     layer.
   - `layout.Style` has no `Eq` (`Option<Box<Grid>>`, `packages/layout/style.blood`): add `@derive(Eq)` to `Grid`,
     `Style` there, or write `Style.same`. A field forgotten in a hand-written compare is a silent stale layout.
     A text whose measured size is equal although content differs is nsh's "measures as before": optional second
     test (same `Sizes` answers for the same room), only if cheap.
   - `stamp == 0` means "content has no stamp" (`scene.blood:271` `stamp_of`); `mirror` zeroes it
     (`scene.blood:956-959`) until `stamp_contents` (`257`) runs again. Make sure `Image` loading
     (size changes) invalidates: it arrives as `.Loaded`, check where the size comes from (unverified).
c. **Boundaries** (nsh's form), only if b leaves changes-in-one-row too slow: lay out a subtree on its own, as overlays
   already are (`layers`/`part` in `place`), when its root has definite width and height by nsh's rules above, and
   reuse the outer layout while the root's style is the same. Keep the unsnapped frames per boundary, because snapping
   depends on the position in the window (from `scene.blood:378`). Land with a test as nsh's
   `boundary_relayout_matches_full_relayout_across_containers`: bit-equal frames against a full layout.

### 3.3 Subtrees with a revision
Follow Blood's `pkg/ui`: `View.col_rev(key, rev, box, body)` (`B/pkg/ui/view.blood:976-1003`): "rev must cover every
input that affects the box, the style and the descendants"; an entry is not kept when the body did something that
cannot be replayed (`memo_poisoned`, `memo_uncached`, `reads_viewport` in the same file).

```blood
/// A box whose content is declared again only when `rev` changes. `rev` must stand for all that `body` reads.
pub fn View.cached<Msg>(mut v: View<Msg>, key: str, rev: u64, move s: style.Style, body: (mut View<Msg>) -> ())
```
Keep in `Memory` (like `locals`): `priv memos: Map<u64, Memo>`, `Memo { rev, context: u64, nodes: Vec<Node> }`.
**Snapshot what `body` declared** (clone of `nodes[start..]` at `close`, `up` relative to the box), not the laid-out
nodes of `Scene.nodes`: those were changed by `join_texts`, `mirror`, `fit_text`, layout, and copying them brings real
bugs (`join_texts` on an already joined tree reads nothing, from `scene.blood:567`). Outside code that changes the nodes
afterwards (`amend`, `describe`, `tab_only`, `wrap`) runs again on every pass anyway.

On a hit: push clones with `up` rebased, insert every id into `v.index` (or `settle` drops their `locals`,
`memory.blood:327` `fn Memory.settle`), push the box itself as usual.

Run the body (no hit) when any of:
- `rev` or `context` differs. Context = inherited text style, palette, `inks`, `texts` scale, `shut`, rtl of the
  parent, depth of overlay `z`, `handed` non-empty (cheapest: never cache under `hand_down`), env without `now`,
  locale, zoom, `env.last_input`.
- the box or any id in it is in `v.path` (event on its way), or `v.plan` runs an action or shortcut here;
- any id in it has an entry in `mem.states` now (hover, press, focus, drag over).
Do not store (or drop) when the body changed any of: `sent`, `gone`, `mem.told`, `mem.asked`, `mem.questions`,
`mem.texts.asked`, `mem.watched` (`every`/`after`/`when`, `moments.blood:75-85`), `wake_at`, `wants_frame`,
`mem.keys` bindings, `captures`, `typed_into`, `touches.*`, `backs`, `hears`, `wanted`, `quit_mode`, `keyed`, `acted`;
or declared an overlay, a pinned box (`parent == 0`), or wrapped something outside the box. `Memory.begin` clears
several of these per pass (`memory.blood:163` `fn Memory.begin`), so a skipped body would lose them: that is why.
List every field of `View` and `Memory` once and decide; a missed one is a silent bug. Count reuse in `Work.reused`
and test that a row with `v.text`, `v.checkbox`, `v.pressable` and one with `base.button` are in fact reused (which
`base` components register something is unverified).

A new `View` field must also be moved in `View.part` (`native/parts.blood:25-`), which rebuilds the view field by
field. `body` must not capture mutable things the app expects to change. `v.env().now` read inside cannot be detected:
say so in the doc comment.

Measure a hit against declaring: `Node` is large and cloning copies strings and boxed looks. If clone is not clearly
cheaper than declaring for plain rows, the feature only pays for bodies that do real app work; say that in the doc.

### 3.4 Derived values
Suggestion, stored as `keep_own` does (`parts.blood:271-300`):
```blood
/// A value that is worked out again only when `rev` changes: a sorted or filtered list of row numbers.
pub fn View.derived<T: bind.Pack, Msg>(mut v: View<Msg>, name: str, rev: u64, compute: () -> T) -> T
```
Stored at `v.beside(v.here(), name)`, so it goes with its container and `settle` handles it. Needs `Local.Own` to
carry the `rev` (a new variant `Local.Derived { rev, own: Own }` is clearer). Returned by unpacking: cost grows with
the size of the value, far below a sort; measure with 100,000 indices. `keep_own`'s doc says it is not for documents
(`parts.blood:283`): say "indices and totals, not the data". In a cached subtree the call is inside the skipped
body; a hit must keep its entry (ids of `beside` follow their node, `memory.blood` `settle`).
`draw` gets the state by borrow, so an app cannot cache in its own state from `draw`; for `on`, a small
`pub struct Derived<T> { pub rev: u64, pub value: T }` is enough or nothing at all (docs: update in `on`).

### 3.5 Limits
- `pub const MOST_DEEP` and `MOST_NODES` in `native/node.blood`. Suggestions: depth 499 levels below the window, so
  that every host takes all the core passes (iOS 500, others 1000; how the host counts the window node should be
  checked); nodes 1,000,000 (nsh: none for own apps).
- Do it in one place: after `v.place_wraps(0)` in `Scene.hear` (`scene.blood:533`) and in `View.finish`. Nodes are in
  pre-order there (`wrap` breaks it until then, `parts.blood` `place_wraps`), so dropping "deeper than MOST_DEEP" and
  "after the first MOST_NODES" keeps every parent of a kept node. Compact the list, remap `up`, rebuild `index`.
  Depth is counted by the `parent` chain (overlays, `parent == 0`, start again, as in hosts).
  Do not instead skip the push in `View.add`: `pin` and `open_overlay` use `nodes.len() - 1` (`view.blood:539,559,894`).
- Say that it happened: `pub fn Scene.refused(s) -> u64` (nodes left out by the last update); `native` has no stderr.
  Behaviour differs from nsh: we keep the app running and leave the part out. Write it in the doc comment.
- What this cannot catch: an app's own recursive function in `draw` overflows before the core sees anything. Offer
  `pub fn View.depth_left<Msg>(v) -> u64` for recursive components, and check `packages/textview`/`prose` (markup has
  `MAX_DEPTH = 32`, `packages/markup/markdown.blood:91`; HTML reading `MAX_READ`).
- Also bound `Sizes.fit` growth (`scene.blood:36-45`: slots >= 8 x leaves; 1M leaves means 8M slots).
- Test on a `--dev` build that a tree of exactly `MOST_DEEP` survives layout in `flex`, `grid`, `block`, and on a
  second thread's smaller stack if work ever draws there. If it does not, lower the constant (stack size unverified).

### 3.6 Second thread: decision to write down
Recommendation: no, unless the measured numbers after 3.2 say otherwise. Reasons to record in `docs/architecture.md`
(it already says "one thread" at the end of "One update"), with before/after numbers at 10k and 100k nodes:
- GTK measures controls with real widgets (`desktop/host/gtk.c:589-` `bn_measure` -> `bn_measure_control`), which
  belong to the main thread; off-thread layout would need round trips or a second text path per host.
- State, `draw` and `on` would have to cross threads (`Portable`), changing `desktop.run`'s bounds, and all six hosts'
  loops would change.
- What stays slow is named honestly: at 100k nodes an update is far over 16.6 ms; the answer is windowed lists
  (`base/list`, `packages/lists`), `work` for slow jobs, and `cached`.
Also measure what the platform side costs for 10k nodes (create and apply in GTK): `checks speed` uses `Estimate` and
says nothing about it. A real-window timing needs Xvfb and is noisy on this machine.

### 3.7 Program size
- `native` depends on `kept` only for `Local.Model(kept.Model)` (`memory.blood:16`; no other use of `kept.` in
  non-test native code). `kept` depends on 18 packages (`packages/kept/package.blood:5-23`); `prose` pulls `markup`,
  which pulls Blood's `regex`, `syntax`, `math.tex` (`packages/markup/package.blood:8-10`). `native` also needs
  `keymap` and `menus` types for real.
- Measure first: build `examples/counter` and `examples/tasks` without `--dev`; `ls -l`, `strip`, then
  `nm -C --size-sort | tail -100` and `strings | grep` for emoji names, TeX commands, language keywords. Unused
  generic and private code may already be dropped; drop glue of `kept.Model` keeps only drops (unverified).
- Only if real code or tables stay in a counter: cut the edge `native -> kept`. Options: `Local.Model` moves to `base`
  behind a type-erased store (needs `Pack` on every model: large), or heavy data (emoji table, grammars) is referenced
  only from the component's own call path so the linker can drop it (look at what references it). Do not split the
  packages on guesses. "Unused models": list `packages/*` that nothing depends on; every name in `kept` is used by
  `base` (unverified for each).
- Report: the sizes before and after, and what stays.

## 4. Tests worth having

Pinning behaviour from nsh (rewrite for our core):

| nsh | Input | Expected |
|---|---|---|
| `N/core/tests/mod.rs:1590-1610` | views nested to the limit; one deeper, built top-down and bottom-up | limit lays out and shows; deeper one is refused, rest still commits |
| `N/core/tests/mod.rs:1611-1660` | a subtree nearly at the limit moved to the bottom of itself | refused beyond the limit (ours: cut, no crash) |
| `N/core/tests/misc.rs:3146` | changes inside definite boxes in many containers | bit-equal to a fresh full layout; little recomputed |
| `N/core/tests/tree_2.rs:783` | fixed-size box whose content now overflows more | parent scroll extent updated |
| `N/core/tests/text_2.rs:360` | a text that measures as before | no layout |
| `N/core/tests/misc.rs:1378` | baseline-aligned box whose baseline changes | laid out again; same baseline: skipped |
| `N/core/cull.rs:1703` | unrelated changes, then a direct child change | cache survives the first, goes on the second |
| `N/element/reactive/tests.rs:165` | derived value with the same key | computed once |
| `B/pkg/ui/view_ergonomics_tests.blood:446` | rev same, then bumped on one of two | only the bumped one rebuilds; sibling ids stable |

Ours (rig, `Gauge.Estimate`; use `Work` counts, never times):
- Differential: a random page and random events (there is machinery in `native/storm_tests.blood`); cached vs uncached
  and skip-layout vs forced full layout give equal nodes (frames, extents, access) and equal ops.
- Hover, press, focus on 1000 rows: `layouts == 0`. A title that grows wider: laid out again.
- Press, key, on_shortcut, hover inside a cached row works; after the pointer leaves, the hover look is gone.
- Cached subtree with: a popup opened from inside then closed; a row **removed while its popup is open**; a focused
  field whose app turns the edit down; `v.every` inside (keeps ticking); right-to-left switched while cached; theme,
  text scale, zoom, window resize; two siblings with the same key; inside `v.part`.
- Empty: `cached` with no body nodes; `derived` of an empty list; page of only the window. Huge: 100k nodes with
  `rev`; depth 10,000 and 2,000,000 nodes refused without crash; a deep overlay chain; `wrap` near the limit.
- Alloc test: a second update of an unchanged page allocates little (pattern `bench_tests.blood:100-115`).

## 5. Order of work (each lands alone)

1. Baseline: run `checks speed`, write the numbers down. Add `Work` counters and a test for the draw counts in 3.1.
2. Keep the `Solver` and scratch vectors (3.2a). Numbers.
3. Limits (3.5). Independent, small.
4. Skip the solve when inputs are unchanged, one layer only (3.2b). Differential test. Then overlays. Numbers.
5. `View.derived` (3.4).
6. `View.cached` (3.3), after measuring clone against declare. Gallery or `docs/components.md` paragraph.
7. Boundaries (3.2c) only if the numbers of 4 and 6 still need them. Optionally `diff` skipping reused ranges
   (`push_changes`, at most the 2.5 ms of diff).
8. Program size (3.7): measure, then decide.
9. `checks speed` after all, decision on the second thread, `docs/architecture.md` (line "An update costs time in
   proportion to the declared nodes" must be updated) and `T/docs/state.md:226` (`computed` -> `derived`).

Not verifiable on a Linux machine: host apply/measure cost on macOS, Windows, iOS, Android, web and the real stack
depth there; frame pacing and drops on a real display; numbers comparable with nsh's (its figures are from Apple
Silicon, `docs/dev/performance.md:5`). GTK under Xvfb gives relative numbers only.
