# Build plan: core: motion (slug core-motion)

Paths: `packages/`, `native/`, `base/`, `desktop/` are our tree (the `read` copy). `nsh:` is relative to
`nsh/src/crates/nsh-core/src/`; `nsh/src:` is relative to `nsh/src`. Nothing was compiled or run.
"(unverified)" marks what was inferred, not read.

## 0. Read this first

- The model is largely written already, in `packages/animate`, and NOTHING depends on it (only its own
  `package.blood` names it). This package is mostly wiring: core state, node fields, ops on the wire,
  exits, layout motion, frame message. Do not rewrite drivers, presets, keyframes or timelines.
- `native` does not depend on `animate` (`native/package.blood`: layout, style, draw, kept, keymap,
  placement, appdata). `animate` depends on layout and style only, so adding it to `native` makes no cycle.
- Hosts that PLAY what you send are other packages ("motion on linux, windows, terminal", "motion on web,
  android, apple"; both depend on this one). You need not write a player. You do need the core to move
  things meanwhile (section 3.2) and `desktop/host/bn_wire.h` to decode.
- Package dependency "core: looks, texts, pictures, native elements": `land.log:86` (20:58) says its branch
  conflicted with the trunk and shows no later landing. `native/node.blood:6` Kind has no native-element kind.
  Rebase on it if it has landed by now; only "native attributes" binding needs it.

## 1. What exists (file:line) and what is done

### 1.1 packages/animate (pure model, tests beside each file; 0 users)

| Thing | Where |
|---|---|
| `Animator`: add, map, diff_clamp(snap), math, set, offsets, start, stop, play, stop_timeline, reset, forget, take_ended, settle, animating, finishing, frame_rate, deadline, tick, tick_frame | `animator.blood:18` (struct), 134-158, 239, 254, 289, 295, 358, 375, 387 |
| `Driver` Timing/Spring/Decay(bounds, bounce); `Running`; MAX_SAMPLES; first-frame stall 50 ms | `driver.blood` 1-60 |
| `Timeline` Run/Sequence/Parallel(stop_together)/Delay/Loop(reset); `stagger`; `reduced` | `timeline.blood` 7-70 |
| Keyframes, direction, `KeyframeTiming`, `keyframe_ends` | `keyframes.blood` |
| `Range` numbers/colors, Extrapolate | `range.blood` |
| `Motion` (tracks, timing, spring), `Channel` x9, `play_motion`, `motion_opacity`, `motion_transform` | `motion.blood:1-130` |
| All 38 presets with nsh's numbers, `parse_preset` | `preset.blood` |
| `Spring` {170, 26, 1}, settle, fitted | `spring.blood:12` |
| `Pace`, `LayoutTransition`, `LayoutAnimation`, presets layout_ease/linear/spring | `pace.blood` |
| Spin/Ping/Pulse/Bounce | `effect.blood` |
| `Live`: appear, disappear, revive, leave_with_ancestor, move_frame, follow_content, restyle, recolor | `live.blood:13-312` |
| `Stage`: keyed boxes that move, come, go | `stage.blood` |

`Animator.deadline` returns `.None` for only-endless motion and adds 1 ms past the end; `tick_frame` handles
the held first frame. So feature (8) "ends on time while hidden, counts from first shown frame" is done in
the model. `animator.frame_rate()` is the hint; nothing carries it to a host.

### 1.2 native core

- `View.animate` asks for a frame, `View.wake(at)` for a time: `native/view.blood:266,270-274`.
- `memory.blood:109,111` wants_frame / wake_at; `app.blood:65` `.Frame` runs `scene.tick`; `app.blood:190`
  patience; `app.blood:201` needs_frame.
- `on_transition_end`: `native/moments.blood:191`; end time computed in the core
  (`note_transitions` `:212-220`: 0 ms under reduced motion).
- Style transitions, spring transitions and the four effects go over the wire: `wire.blood:115-116`
  (LOOK_ANIMATION, LOOK_TIMINGS), `:169,221-222,248`. `WIRE_VERSION = 4` (`:8`), each op has its length.
- GTK plays them: `desktop/host/gtk_look.c:490-535` (timing, spring), `:669` (effects),
  `gtk_view.c:600-686` (tick callbacks; `gtk-enable-animations` is its reduced motion at 622, 684; fps cap in
  `play_on`). Win32/AppKit ease some properties (`win32_view.c:51-70`, `appkit_view.m:128`); web writes CSS
  `transition` (`web/js/look.js:81-84`). (Other hosts' effect playing unverified.)
- Overlay way out: `base/presence.blood` (all `priv`; 180/130 ms, slide 280/200, zoom 0.95).
  Spinner by chaining linear transform transitions: `base/loading.blood` (unverified lines).
- Capability bits exist, last `CAN_STICK = 256` (`native/surroundings.blood:108-124`): use for CAN_MOTION.
- `Cx` collects commands, timers, calls (`native/event.blood:359-376`): add animation requests here.
- `Env.reduced_motion`: `surroundings.blood:133`.

### 1.3 Feature status

| # | Feature | Status |
|---|---|---|
| 1 | bindings on wire | open (no node field, no op) |
| 2 | values app holds | model done (1.1); not reachable from an app; stop/read/finished missing |
| 3 | motions on any view | presets/tracks done; no `View` call, no views staying, no staggered rows |
| 4 | endless effects; spring and per-property transitions | effects done end to end on GTK; spring + per-property timings done (wire+GTK); SHAPE (corners, border width) bit missing; text color, gradient, blur/filters/clip in other hosts: host packages |
| 5 | layout animation next change / subtree | model done (`pace`, `Live`, `Stage`); no call, no wire |
| 6 | shared elements, follow | only `Live.follow_content`/`SharedResize`; structure has `Indicator` (tabs) | 
| 7 | scroll/pull/pan/pinch in host | open |
| 8 | deadlines, pause, first frame, frame rate, reduced, frame message | model done; core: no frame message to `on`, no hint on wire |
| 9 | one Spring type | open: THREE types (`animate/spring.blood:12`, `structure/spring.blood:16`, `style/style.blood:66`) |

`for-others.md:172` says springs "are not in the bytes for the hosts": stale for transition springs
(`wire.blood:169`, `gtk_look.c:510-525`); still true for sticky.

## 2. How nsh behaves

### 2.1 Values, drivers, composites (model already ported; check only these)

- Timing default 300 ms easeInOut, delay 0 (`nsh:element/animated.rs` `impl Default for Timing` ~680).
  Spring 170/26/1, velocity none = keep current (~650-662). `Easing::EASE` (0.25,0.1,0.25,1)
  (`nsh:animation/ops.rs:115`).
- Driver constants: rest 0.001 (`nsh:animation/driver.rs:7-8`), decay 0.0005/ms (`:10`), check 0.1 s (`:15`),
  first-frame stall max(0.05 s, 2 frames), then counts from one 1/60 frame earlier (`:20,24`), 3600 samples (`:507`).
- Invalid numbers: stiffness/mass <= 0 or non-finite damping/target end at once; negative damping 0;
  NaN duration 0; non-finite velocity 0 (`driver.rs:315` sanitized).
- `set` stops the animation (reports finished false), zeroes velocity (`nsh:animation/graph.rs:1912`).
- A new animation stops the previous one (ends false); start with no values ends true at once
  (`element/animated.rs:1390`). `reset` puts values back to where they started (`:1430`).
- Parallel stops together by default; stagger delays item i by ms*i (`animated.rs:1319`); from Center
  `floor(|i-(n-1)/2|)` (test `animation/motion.rs:1060`). Loop resets before each iteration by default.
- Interpolation default is CLAMP (`element/animated.rs:604-607`). Ours defaults to `.Extend`
  (`packages/animate/range.blood` `Range.left/right`). Decide (question 1).
- diffClamp with snap: on scroll end settles to the nearer bound in 200 ms; to max only once input
  reached max; scrolling again ends the settle where it is (`graph.rs:2162`, tests 4193-4252).
- Frame rate: the highest of the running hints; any without a hint means full rate (`animation/ops.rs` highest_frame_rate ~284).
  macOS/iOS lower the screen rate; Android/Windows skip frames; others ignore it (website animation.md).

### 2.2 Motions on a view

- `nsh:animation/motion.rs`: presets `:743-882`, curves `:724-729` (same numbers in our preset.blood).
  `composite(nodes, reduced)` `:596`: reduced = zero-duration timing to the end; spring motion springs each
  channel to its end with velocity none, delay = Sequence[Delay, all]. Start values `:649`; stagger `:416`.
- Channels apply opacity, translate, rotate x/y/z, scale (`element/builder.rs:1075` `motion`).
- `entering` sets the start values, then plays. `stop` leaves it; `reset` returns to identity
  (`animated.rs:1487,1532,1539`).
- Exits in nsh are NOT declarative: app plays the exit, waits, removes, with a layout animation to close
  the gap (nsh/src:website/docs/animation.md:255-275). Our package asks "views stay until exit over":
  that is our design (section 3.4).
- Staggered rows: delay `min(index,10)*60` ms with fadeInUp (same page, ~line 215).
- Reduced motion: motions land at end, report finished true; exit ends hidden, entrance at rest; opt out
  `ignoreReduceMotion` (website animation.md:1095).
- Component tests of related lifetimes: a reveal spring that never settles falls back to 1000 ms, capped at
  10 s, settle 0 removes at once (`nsh-base/src/collapsible.rs:104-112`).

### 2.3 Transitions and effects

- nsh property bits: COLORS 1, OPACITY 2, TRANSFORM 4, SHADOW 8, SHAPE 16, CLIP_PATH 32, MASK 64,
  FILTER 128, ALL 0xff; default duration 0, easing ease. Ours: `style.blood:79-88`, other values, no SHAPE.
- No transition on the first style; only when duration+delay > 0 and the properties differ; keyframe
  animation restarts only when it changes (`nsh:transition.rs` restyle_supported ~530).
- Text color transitions only when the text has one uniform color and COLORS is set (`transition.rs:681`).
- Curves: EaseIn .42,0,1,1; EaseOut 0,0,.58,1; EaseInOut .42,0,.58,1 (`:746`). Fitted spring: ratio
  clamped 0.05..1, w = 9.233 (`:823`).
- Effects: ping rests the last 25 %, pulse .5 at 50 %, bounce -25 % with beziers (.8,0,1,1)/(0,0,.2,1)
  whatever the easing. Matches `gtk_look.c:669-690`.
- Desktop nsh SKIPS restyle transitions under reduced motion (restyle_supported) while the website says
  transitions play as written (animation.md:1097). Question 2.

### 2.4 Layout animation

- `animate_layout(animation)` applies to the NEXT update, whole window (`element/ambient.rs:737`):
  moved/resized glide, new fade or scale in, removed fade out.
- Presets (`nsh:props.rs:1056-1080`): easeInEaseOut 300 (opacity); linear 500; spring: create/delete linear
  700, update fitted spring ratio 0.4, 700. Default springDamping 0.7.
- Subtree form `ElementRef::animate_layout(transition)` (`element/element_ref.rs:567`): update only; only
  frames moved by that node's change (its subtree, ancestors' children, content of resized); no insert or
  remove animation; the window-wide one wins when both.
- Curves: Linear, EaseIn, EaseOut, EaseInEaseOut, Spring, FittedSpring, Keyboard, Bezier (x clamped 0..1).
- A first frame held by layout moves the start, even past the whole duration (tests `transition.rs:2671,2693`);
  a deadline step is not a frame (`:2717`). Interrupted move starts from what is on screen.
- Reduced motion: placed at once, and NO animation item at all (nsh/src:nsh-base/tests/base/tabs.rs:731).
- A window resize places at once, no animation (`tabs.rs:689`).

### 2.5 Follow (`nsh:core/follow.rs`, 285 lines; builder.rs:3146,3159)

- A follower spans the target on its parent's main axis minus its own margins, keeps its cross axis.
  Placed after layout, same commit (`place_followers :141`, `place_follower :153`).
- Only a change of target (old != none, new != none, different) animates, with `follow_transition`
  (default none = jump). First placement, relayout, resize, shown again: at once. Hidden target forgets.
- Target in a scroll view: only its visible part. Target not shown: style places the follower. A scroll
  view's own offset is followed a frame late unless both are in the same content.
- Tabs uses spring(response 280).damping_ratio(0.85). Costs nothing with no follower.

### 2.6 Shared elements (`nsh:core/shared.rs`; builder.rs:3174-3240)

- Pair = same key, same scope (nearest `shared_scope` above, own wins), same layout root, in the same
  commit that releases one view and makes/keys another. The source must have shown (not scrolled out or
  recycled). No pair, reduced motion: forgotten, placed at once.
- Default 300 ms EaseInEaseOut (`:250`). The new view starts at the old window frame (in parent
  coordinates) and moves to its own; corners morph from the old radius (`:1121`). Nested pairs start
  relative to the moving outer one (`start_in_moving`). Views along the path are lifted to z = i32::MAX-1
  until settled (`lift_shared :1297`, `settle_shared :1350`); scroll views still clip.
- `shared_resize`: Layout (default: lay out both ends, move each inner view; text keeps end size),
  Clip, Scale (fill width, even).
- `shared_bounds`: frames move, content crossfades. New view under the old only when both fill their
  bounds opaque, no transform/filter/effect, and nothing clips between; else both fade
  (`covers_its_bounds :1597`, `crossfade :1401`; 30 tests in `core/tests/shared_crossfade.rs`).
- Scope change alone mounts and moves nothing (`core/tests/shared_scope.rs:122`).
- Between pages: hero pairs on push/pop (`pair_heroes :1152`; our `structure/transitions.blood:23-31`
  already names `PageAnimation.Shared`, the elements are the missing part; 200 ms FADE_MS `:8`).

### 2.7 Values driven by the host

- Scroll offset (`scroll_value`), pull (`pull_value`, 0 at rest, grows; room kept while refreshing):
  `element/scrollable.rs:190-215`. Sink: `animation/animator.rs:418` scrolled, `:430` pulled (max 0),
  `:443` scroll_ended (triggers diffClamp settle).
- Pan: grab stops the value's animation, value = start + translation (`:451,460`). Pinch: scale starts at
  1 (multiplies start), rotation 0 (adds degrees) (`:489,502`). Release: spring takes over drag velocity
  (test `nsh/src:crates/nsh-engine/tests/engine/rust_animation.rs:307`).
- Sticky distance is bound as StickyTop/Left (`ops.rs:10` AnimationProp); zoomable scroll views do not pin.
- Hidden consumers need no frames (`animator.rs:358`); reveal marks bound views dirty (`:385`).
- Rule: pointer-driven movement never transitions toward the pointer; a pointer move starts no animation
  (nsh/src:docs/dev/animation.md; `nsh-base/tests/base/plot.rs:324`).

## 3. The form in our library

### 3.1 One Spring (do first)

`style.Spring {stiffness, damping, mass}` is already public and on `Transition.spring`. Both `animate` and
`structure` may depend on `style` (structure deps: controls, layout today). Move `animate.Spring`'s methods
(`spring(response_ms)`, `with_ratio`, `settles`, `progress`, `settle_ms`, `swing`) to `style`, give the type
the same defaults (170, 26, 1), and leave aliases/re-exports. Watch: `structure.Spring.swing(from, velocity,
ms)` and `animate` `swing(x0, v0, seconds)` differ in units; `hold_back` is only in structure; `style.Spring`
derives Eq+Show, animate's only Copy. Users: `base/collapsible.blood:11,97-98`; `structure/{accordion:35,
carousel:24,42, reveal:11,20, tabs:158,167}`; `examples/gallery/accordion.blood:29`.

### 3.2 Values the app holds

`draw` reads state immutably and apps store no closures, so the core owns the animator (in `Memory`), keyed
by node id or name:

    cx.animate(key: str, driver: animate.Driver, ended: Option<Msg> = .None)
    cx.play(key, timeline: animate.Timeline, ended)    // sequence/parallel/stagger/loop
    cx.set_value(key, x)   cx.stop_value(key)          // neighbor: Cx.after / Cx.stop, moments.blood:20-31
    v.value(key, from: f64 = 0.0) -> f64               // read, declares it; unused values drop like locals
    v.value_map(key, input, range)  v.diff_clamp(...)  v.math(...)

`ended` delivered like a timer message with a `finished: bool` (make it `(bool) -> Msg`, as `on_close` takes
a function, `life.blood:90`). Releasing (node gone, not re-declared) ends loops unfinished. Since
`Ended` comes from `take_ended`, a stop/replace must deliver too, once per composite.
Frame message (feature 8): `v.on_frame(msg_fn: (f64) -> Msg)` in `moments.blood`, declared like `v.every`;
sets wants_frame; sends `env.now`. It runs also under reduced motion (it is not motion), and not while the
window is hidden.

### 3.3 Bindings and curves to the host

Node field, not style (it has a lifetime):

    pub struct Binding { pub prop: Prop, pub source: str }   // Prop: Opacity, X, Y, Scale, ScaleX, ScaleY,
    v.bind(key, .Opacity, "fade")                            // Rotate, Bg, BorderColor, Color, Radius,
                                                             // Width, Height, StickyTop, StickyLeft, Attr(name)

Wire: new op code (ops use 1-13, commands 20-57, so 14-19 are free; `wire.blood:677-682,739-746`):
`Animate {id, prop, delay, duration, iterations(0=forever), direction, fps, n, n x (offset f32, value f32 or
rgba)}` and `AnimateStop {id, prop}`. Host interpolates linearly between stops. Sample with
`animate` (`sample_driver`, MAX_SAMPLES); thin the stops (springs at 60 Hz for 1 s = 60 stops is fine).
Two kinds cannot be time curves: scroll/pull/pan/pinch-driven and diffClamp. Send them as
`Drive {id, prop, source(Scroll id|Pull id|Pan id|Pinch id), ranges as breakpoints, clamp flags, clamp lo/hi}`.
Math nodes beyond one range stay in the core (host sends scroll facts, core updates next frame).

Host without a player: add `CAN_MOTION` (512). Without it the core evaluates each frame and writes the
result into `n.look` / `n.frame` before the diff (plain Look/Frame ops, `wants_frame = true`). With it the
core sends the ops once, keeps `wake_at = deadline` to report ends, and writes the end value into the look.
Every host works on the day this lands; "smooth without draws" comes with the host packages. Tests run
both ways by setting the bit in `rig.start(state, env)`.
`bn_wire.h`: add the decoder and list the ops; old hosts skip unknown ops by length.

### 3.4 Motions on any view

    v.enter(key, animate.Preset or Motion, delay: f64 = 0.0)     // plays when the node first appears
    v.exit(key, motion)                                          // node stays until over
    v.play(key, motion, trigger)     // attention: replays when `trigger` (hash) changes; neighbor on_change
    v.loop(key, motion)              // runs while declared, like v.every
    v.stagger(step_ms, from, max)    // container: add delay to enter of its new children

Like `on_appear`/`on_gone` (`moments.blood:135,151`), these name an already declared key, as
`on_transition_end` does (`v.latest(key)`, `:192`). Entering: first frame must already hold the start values
(otherwise one frame at rest flashes); apply start values in the same pass. Do not replay when a node is
only moved or renewed (`scene.blood` pairs old/new at ~629; `s.mem.renew` marks the really new ones).

Exit: after pairing, for each unpaired old node with an exit, copy its subtree (frozen frames) back into the
new list at its old parent and sibling place, wants = PASSIVE | NO_POINTER | DISABLED
(`node.blood:361-382`), access hidden, not part of layout; remove it at the deadline. Rules from
`animate/live.blood`: `leaving()`, `revive()` (declared again while leaving: take it back, continue from the
current value), `leave_with_ancestor()` (parent without exit takes the whole subtree at once; parent with
exit keeps children). Lost focus and hover move as `base/presence.blood` does. Modal and popup components
keep their own `stay`; do not switch them in this package.

### 3.5 Layout animation, follow, shared

- `cx.animate_layout(animate.LayoutAnimation)` (window, next update) and `cx.animate_layout_of(id, pace)`
  (update only, frames moved by that node). Core: run old/new frames through `Live.move_frame`; send as
  `Animate` on frame (needs Width/Height/X/Y stops) or, without CAN_MOTION, per-frame Frame ops.
  Style: `Transition` with TRANSITION_FRAME keeps working and loses to a layout animation for that node.
- `v.follow(key, target: Option<u64>, transition: Option<animate.Pace>)`: core only, after layout,
  writes `n.frame`; `base/tabs.blood:333-334` with `structure.Indicator` is the neighbor and can later use it.
- `v.shared(key, name, bounds: bool = false, resize: animate.SharedResize = .Layout, pace)` and
  `v.shared_scope(key, scope)`: node fields; pairing in `Scene` between old and new nodes of one render.
  Crossfade copy = an exit ghost (3.4), so build 3.4 first.

### 3.6 Transitions

Add `TRANSITION_SHAPE` (next free bit 0x20 or 0x100; keep existing values, extend ALL and `moves`
in `moments.blood:201-210`, which knows only colors, opacity, transform, shadow, frame: also filter, clip,
mask, shape, so `on_transition_end` fires for them).

## 4. Tests worth having

nsh tests (path under nsh: unless stated; inputs -> expected):
- `animation/motion.rs:957` offsets [auto,auto,0.8,auto] -> 0,0.4,0.8,1; out of order held.
- `motion.rs:976` kf 0,@.25=10,0 over 400 linear, ticks 0,50,100,250,400,450 -> 0,5,10,5,0,0.
- `motion.rs:990` alternate x3 and reverse+delay 100 (delay holds first frame [10,10,5,0]); endless never ends.
- `motion.rs:1026,1043` reversed segment reverses curve; CSS steps.
- `motion.rs:1118` FadeInUp spring 620/36 -> targets opacity 1, Y 0; delay holds; reduced lands at once.
- `motion.rs:1169` spring motion reversed mid-way keeps value and velocity; old ends false.
- `motion.rs:1218` reduced FadeInUp: zero-duration to end; start values opacity 0, Y 24.
- `animation/graph.rs:3272,3334` interrupt keeps velocity; retargeted every frame keeps moving.
- `graph.rs:3632,3736,3780` deadlines without frames; sequence without gaps (100+50+100 half at 200 ms);
  parallel stops together when a gesture sets one.
- `graph.rs:3943,4093` loop of 3 resets; diffClamp 0..50 and mod.
- `graph.rs:4193,4222,4234` snap settles 40/50 -> 50 in 200 ms; 40 px scrolled page shows bar; scroll ends it.
- `animator.rs:801,1198,1229` scroll rest settles followers; hidden endless needs no frames; hidden finite
  keeps deadline and finishes.
- `transition.rs:2430,2449` leaving view removed at deadline; forever keyframes give none.
- `core/tests/shared_scope.rs:81,110,122` own scope beats ancestor's; unscoped does not pair scoped.
- `core/tests/shared_layout.rs:118,440` shared text keeps size, moves by aligned edge; reduced at once.
- `core/tests/animation.rs:282` reduced motion places shared element in zoomed scroll view at once.
- nsh/src:nsh-base/tests/base/tabs.rs:661 selecting moves ONLY the indicator, under spring 280/0.85.
- nsh/src:nsh-base/tests/base/collapsible.rs:301 a reveal animates only the frames it moves; `:652-750` bad springs.

Attacks for `native/motion_tests.blood` (use `rig.wait(ms)`, frames every 16 ms, `packages/rig/rig.blood:150-168`):
- Empty: stagger/sequence of nothing ends at once with true; range with 0 or 1 points; keyframes `[]`.
- Huge: 10,000 rows with `enter` (no frame after the last ends; capped delay); delay 1e12; stiffness 1e-30
  damping 0 (no endless wake); NaN/inf values never reach the wire.
- Removed while open: node removed mid-enter, mid-bind, mid-shared move; key re-declared while leaving;
  parent removed while child exits; window hidden during exit, then advance past deadline.
- Same key twice (second ignored, like `Stage.place`); exit on a row of a reordered list (move != exit).
- RTL: fadeInLeft, SlideOut and follow margins: nsh does not mirror motions (unverified); follow must use
  the mirrored frames.
- Both `draw` passes: enter must not start twice; `v.value` in the picture pass only.
- Reduced motion: no animate op at all on the wire; ended(true) still delivered; loop = still.
- Zoom != 1: points in ops are scaled like frames (`wire.blood` `o.points`).
- Count: during a bound animation with CAN_MOTION, zero `draw` calls and zero ops after the first.

## 5. Order of work (each step lands alone)

1. One Spring (3.1); SHAPE bit and `moves` groups. No behavior change.
2. `native` depends on `animate`; `v.on_frame`; values in core, `cx.animate/play/stop`, `v.value`,
   ended messages, deadline into `patience` (`app.blood:190`), stall via `tick_frame` on `.Frame`, `tick` on `.Idle`.
3. `v.bind` with per-frame evaluation (no wire change).
4. `v.enter`, `v.loop`, `v.play`, stagger (uses step 3).
5. Exit ghosts (`v.exit`).
6. Layout animation (window, then subtree), then `v.follow`.
7. Shared elements and bounds, scopes, resize; page pairs for `PageAnimation.Shared`.
8. Scroll, pull, pan, pinch sources (core-evaluated first; pull/pan/pinch facts already exist as `.Pan`,
   `.Pinch`, `.Scrolling`, `native/event.blood:214`); diff_clamp settle on scroll end.
9. CAN_MOTION: ops 14+, curve sampling, `bn_wire.h` decoder, frame rate hint; `wire_tests` golden bytes.
If time runs short, 1-6 cover the essential gaps; write steps 7 and 9 into `for-others.md`.

### Not verifiable here

- Smoothness, 120 Hz, frame-rate hints, pause out of sight, scroll-linked feel on real touch devices
  (host packages). macOS/iOS/Windows players cannot run on Linux.
- First-frame stall only with a fake clock. Shared-element stacking under real compositors (crossfade
  opacity rules) only as op order in tests; GTK under Xvfb shows stills, not timing.

## Questions the builder must decide

1. Range default: nsh clamps, ours extends. Suggest: change to `.Clamp` (no users yet; fix range tests).
2. Reduced motion and style transitions: nsh docs "play as written", nsh desktop skips them, our
   `on_transition_end` assumes instant, GTK skips only when the desktop setting is off. Suggest: the core
   strips timings under reduced motion, so every host agrees.
3. "Core sends curves, host only interpolates" versus no host able to yet: CAN_MOTION fallback (3.3).
4. Exits are declarative here and imperative in nsh; keep both (`cx.play` + ended msg covers nsh's way).
5. Which crate owns Spring (3.1 suggests `style`).

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **on_transition_end is never sent for filter, clip-path or mask transitions** (useful, defect). A node with .transition(Transition { ms: 200, props: TRANSITION_FILTER }) (or TRANSITION_CLIP / TRANSITION_MASK, or the default TRANSITION_ALL) whose blur or clip changes: the host animates it (GTK animates the filter), but `moves` compares only colors, opacity, transform, shadows and frame, so no end is scheduled and the message of v.on_transition_end never comes, not even with reduced motion. An app that removes a panel on that message keeps it for ever.
  nsh: crates/nsh-core/src/effects.rs:1653-1658 (CLIP_PATH, MASK, FILTER are transition groups). Ours: native/moments.blood:201-208 (moves) and :217.
