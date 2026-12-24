# Build plan: motion on web, android, apple (slug motion-on-web-android-apple)

Paths: `web/`, `mobile/`, `desktop/`, `native/`, `packages/`, `base/` are our tree (the `read` copy).
`ns:` is `nsh/src/crates/`. Nothing was compiled or run. "(unverified)" means inferred or not opened.

## 0. Read this first

- The package depends on "core: motion" and the four "looks and own views" packages (`package.py`). In the
  `read` copy core: motion has NOT landed: `native/package.blood` has no `animate` dependency, there are no
  motion ops and no `CAN_MOTION`. Bound values, drivers from scroll/drag, layout/exit/shared motion on the
  wire do not exist yet. Its plan is `briefs/core-motion.md` section 3; after it lands, take names and op
  layout from the real `native/wire.blood` and `desktop/host/bn_wire.h`, not from either brief.
- Four parts need nothing from core: motion and can land first (section 5, steps 1-4): style keyframe effects,
  per-property timings and springs, the hidden tab on the web, full frame rate on iOS.
- The dependency "looks and own views" packages may decode the rare look groups for you. Check before you
  write a decoder. Today only GTK does (`BN_KNOWS_RARE` is defined only in `desktop/host/gtk_host.h:5`).

## 1. What exists and what is done

### 1.1 Shared
- The bytes already carry keyframe effects and timings: `native/wire.blood:243-246` (u8 kind Spin 0, Ping 1,
  Pulse 2, Bounce 3; f32 ms, delay; easing 4 x f32; u32 times, 0 = ever; f32 fps), `:247-259` (timings:
  count, then f32 ms, f32 delay, u32 props, easing, f32 stiffness, damping, mass), flag set for a spring
  `:169`. C decoder: `desktop/host/bn_wire.h:385-396`.
- Types: `packages/style/effects.blood:78-88` (Animation, defaults ms 1000, easing linear, times 0),
  `:124` transitions ("the last one with a group counts"), `:127` animation.
- Capability bits: last is `CAN_STICK = 256` (`native/surroundings.blood:123`).
- `packages/animate` is used by no one yet (core: motion wires it).
- Reference implementation in our tree: GTK. Timings and spring `desktop/host/gtk_look.c:489-525` (spring is
  done when the remaining swing < 0.001, cap 20 s), effects `:669-686`.

### 1.2 Web
- Transitions: `web/js/wire.js:125` reads `{ms,delay,props,easing}` only; `readLook` (`:103-127`) reads no
  rare group (extra bytes are skipped with the op). `web/js/look.js:44` MOVES table, `:81-84` writes CSS
  `transition` when ms > 0 (no spring).
- Views with changed frames glide and reduced motion stops it: tested, `web/checks/run.cjs:1031-1050`.
  This is feature "move" only; come/go is not there: `web/js/view.js:234-239` removes at once.
- Only keyframes: spinner and loading, `web/js/sheet.js:185-200`; reduced motion `:218-220`.
- Frames: `web/js/native.js:245-250` `wantFrame` uses `requestAnimationFrame` only. `:229` sets a timer for
  the core's wait. In a hidden tab rAF stops, so `Ev.FRAME` never comes.
- `web/js/view.js:287-295` `style()` replaces `el.style.cssText` on every frame or look change.
  Anything you write inline is lost; Web Animations objects survive it.
- Smooth scroll honours `env.still`: `view.js:579`.

### 1.3 Android (`mobile/android/java/blood/host/`)
- `Look.java:11` bit constants, `:98-101` reads transition, `:107-140` mixes two looks. No rare groups.
- `NodeView.java:269-279` eased frame, `:281-290` eased look, `:446-449` `canEase` (ms >= 0, attached, laid
  out, width > 0, animators enabled), `:453-464` start, `:470-482` per frame via `postOnAnimation`,
  `uptimeMillis`; `:485-496` `place()`. All on the UI thread, no ValueAnimator or RenderThread.
- `AppView.java:272-274` `animates()` = `ValueAnimator.areAnimatorsEnabled()`, `:305` REDUCED_MOTION,
  `:524-545` frame requests stop while the window is not visible, `:620`/`:678` remove at once.
- Unknown ops are ignored (`AppView.java:666-667`).
- Checks: `mobile/android/checks/run.sh`, Robolectric tests in `checks/java/blood/host/`; `Stage.java:112,137`
  drive time with `shadowOf(Looper.getMainLooper()).idleFor`.

### 1.4 iOS and macOS
- iOS `mobile/ios/uikit.m:268-300` BNClock: `CADisplayLink` in common modes, no `preferredFrameRateRange`;
  steps eases and glides, then `BN_EV_FRAME` and `bn_run()`; `:309-325` move / want_frame / rest.
  `:40` reduce motion, `:337` flag.
- iOS views `mobile/ios/uikit_view.m:135` `box_now`, `:150` `can_ease`, `:154-171` `ease_from`,
  `:173-180` step, `:182-200` set look/box. `:268-274` draws ink only within 1024 pt of what is seen
  (large layers in parts), on the main thread.
- `mobile/ios/example/Info.plist` has no `CADisableMinimumFrameDurationOnPhone` (grep, no hit).
- Ops switch ignores unknown ops: `uikit.m:617`; remove `:570` is immediate.
- macOS: `desktop/host/appkit.m:45` reduce motion, `:238-275` BNClock (`CADisplayLink` from the view on
  macOS 14+, else 60 Hz `NSTimer`); `appkit_view.m:123` `look_now`, `:194` step, `:203` set_look,
  `:214` set_box. Linux type check through `desktop/host/appkit_gnustep.{h,m}`.

### 1.5 Features of the package
| feature | state |
|---|---|
| Web: keyframes, bound values, springs, effects, shared/leaving, hidden tabs | open. Only eased CSS transitions and spinner keyframes |
| Android: loops, bound values, scroll/drag values, layout/shared | open. Only eased frame and look on the UI thread |
| Apple: display link | partly: link runs eases; 120 Hz, scroll/gesture values, off-thread painting, tiles open |
| Native views only near what shows | open for plain scroll views (lists make rows in view only: audit claim, unverified) |
| Measured: no app draw during a motion | open |

The audit line "No node can declare an effect, needs a Look field" is stale: the field and the bytes exist.

## 2. How nsh behaves

### 2.1 Reduced motion (all platforms)
- Web: `.nsh-reduce .nsh-v { transition:none; animation:none }` (`ns:nsh-platform-web/web/nsh.js:424-426`);
  layout animation is not armed (`op_la` `:5687`); page changes become a 200 ms fade (`:9679-9685`).
- iOS: dialog and page shaders skipped, UIKit's own motion stays (`ns:nsh-platform-ios/src/mount.rs:4890-4981`).
- Keep our rule: no transitions, no effects, values land at once (GTK and `checkMotion`).

### 2.2 Keyframe effects
- Web CSS (`nsh.js:414-421`): spin 0->360 deg; ping: 0% scale 1; 75% and 100% scale 2, opacity 0; pulse:
  opacity 1 -> .5 -> 1; bounce: translateY(-25%) with bezier(.8,0,1,1) at 0 and 100%, 0 at 50% with
  bezier(0,0,.2,1). Effects add to the view's own transform (`animation-composition: add`,
  `nsh:nsh-platform-web/src/encode.rs:848-866`) and opacity MULTIPLIES the view's own (`--nsh-ko`).
  CSS string: `name ms easing delay times|infinite`.
- Android: `ValueAnimator` with linear interpolator, the easing applied inside; spin 360*ease; ping
  t=min(1,f/.75), scale 1+e, alpha 1-e; pulse alpha 1-.5*ease(triangle); bounce up = .25 h
  (`ns:nsh-platform-android/java/com/longbridge/nsh/Effects.java:324-382`). Endless ones pause while view,
  ancestor or window is hidden and resume (`docs/dev/animation.md:184`); a frame rate hint skips updates in
  the same period floor(now*hz/1000), the last frame always shows (`Mounter.java`, keyframes part, unverified
  line numbers). GTK has the same curves; copy `gtk_look.c:669-686`.
- Frame rate hint: iOS/macOS lower the rate, Android skips frames, others ignore it
  (`docs/dev/animation.md:192` and after).

### 2.3 Transitions, springs, layout animation
- Spring on the web is a CSS `linear()` with 48 samples rounded to 3 places
  (`ns:nsh-platform-web/src/encode.rs:1426-1440`); duration = settle time. Fitted spring (by damping ratio):
  envelope reaches 1/1000 at the end (ln 1000 = 6.907755), ratio clamped .05..1, critical uses w = 9.233
  (`:1404-1423`). We send stiffness/damping/mass, so sample the GTK `spring_at` until rest < .001.
- iOS per curve (`mount.rs:8175-8258`): options BeginFromCurrentState|AllowUserInteraction; fitted spring =
  `usingSpringWithDamping`, velocity 0; physical spring = `UISpringTimingParameters(mass, stiffness,
  damping)` with `UIViewPropertyAnimator`; bezier = `UICubicTimingParameters`.
- Web layout animation (`nsh.js:5687-5860`): only views that already had a frame move, from the SHOWN frame
  (computed style, `:5754`), `el.animate` with delay, fill "backwards", falls back to ease-out if
  `linear()` is unsupported (`:5761`); created views appear from scale .01 (composite add) or opacity 0
  (`:5817`); deleted ones get pointer-events none, fade or shrink, removed on finish (`:5825`, detach
  `:4402`); re-inserted while leaving: cancel and restore (`:5842`); a leaving ancestor takes its children.
  Not on navigation, not for sticky tracks.
- iOS delete: alpha 0 or scale .01, then removed unless it came back (`mount.rs:8262-8290`).
- Android: same rules; only views that had a non-empty frame and are not new move; a re-insert cancels the
  disappearance; an interrupted move starts from the current position (`Mounter.java`, unverified lines).
- A layout completion waits for all moves of its batch, cancelled ones too
  (`web/nsh.test.mjs:9962-9993`).

### 2.4 Bound values
- nsh sends a value to a view only when it changes (web `["a", view, prop, value]`,
  `ns:nsh-platform-web/src/animation.rs:254-425`); inline css for opacity, background, border color, color,
  transform (`:165-174`). Unbinding clears the inline css. A re-inserted subtree gets its values again.
- A bound value wins over a transition, keyframes and layout animation; alpha clamped 0..1; values arriving
  for a view out of sight are kept and applied when it is seen (`BoundLook.java`, all 89 lines;
  `Mounter.java` outputs, unverified lines). Put(uniform scale) replaces x and y scale.
- Web compositor hand-off (`animation.rs:640-855`): only opacity and transform; sampled every 1/60 s, at
  most 4 s and 64 views; waits one frame for the drivers to hold still; not for views that read scroll,
  pull, pan or pinch; constant or non-finite are skipped; `["w", view, start, ms, keyframes]`, ms 0 cancels;
  any retarget or set takes it back. Player: `el.animate(keyframes, {duration, fill:"none"})`,
  `startTime = start`, cancel the one before, cancel on finish (`nsh.js:4709-4729`;
  test `web/nsh.test.mjs:12540-12562`).
- Sources: scroll value starts at the current offset; pull is vertical and >= 0; pan adds to the value held
  at its start; pinch multiplies (default 1), rotation adds (default 0) (`web animation.rs:456-555`).
  Android: same, values sent only when the bits change, zero scale = zero matrix, colors ARGB, frame pacing
  with slack min(2 ms, period/4) (`ns:nsh-platform-android/src/animation.rs`, not reopened for lines).
- A snapping diffClamp settles 200 ms ease-out when the scroll rests (`docs/dev/animation.md:3-20`): core's
  job, the host only has to report scroll end.

### 2.5 Hidden tab, held frames (web)
- One keeper timer at deadline + 50 ms (`LATE_MS`) runs a frame only if none ran since (`nsh.js:3499-3546`).
  Endless motions and pure frame requests are not waited for. Test: a 300 ms motion with no
  rAF ticks once at 50 and once at 400, never after (`web/nsh.test.mjs:6458-6471`); with rAF, no extra
  ticks (`:6473`).
- A task that held the frame more than 16 ms: use the time the callback runs, never earlier than the
  previous step (`nsh.js:3490`; tests `:6488-6513`).
- Web Animations do not finish while the page does not render, so every end also has a timer of
  duration + 50 ms (`nsh.js:9750-9757`).

### 2.6 Page and shared motion
- Web slide 300 ms, cubic-bezier(.333,1,.667,1), lower page parallax 30%; fade 200 ms; default is none on
  desktop, slide elsewhere (`nsh.js:246-286` consts, `:9679-9760`). Whether pages exist in our library
  as a host notion is for the core; do not invent it here.
- Shared bounds move: mode clip clips children; mode scale scales content by k = shown width / content
  width, centered vertically (`nsh.js:5695-5731`; test with numbers 100x50 -> 200x200, scale .5 at start,
  `web/shared-bounds-browser.test.mjs:301-391`). Android hero flight: Android 10+ and hardware
  accelerated, only on stack pop with animation "shared"; lerp rect and corner radius, cross-fade for shared
  bounds (`HeroFlight.java`). iOS: a copy moves beside UIKit's interactive pop and follows the finger
  (`ns:nsh-platform-ios/src/hero.rs`, first 400 lines read). Both pop flights are "marginal" in the audit.

### 2.7 Apple and frame rate
- iOS: link exists only while something moves; range max = screen's max (fallback 60), preferred =
  clamp(rate or max, 1, max), minimum = min(preferred, 80), maximum = preferred; ticks use
  `targetTimestamp` (`ns:nsh-platform-ios/src/animation.rs:134-166`). ProMotion on iPhone also needs
  `CADisableMinimumFrameDurationOnPhone` = true in Info.plist.
- macOS writes only what changed: a fade or move must not redraw canvas or text; a color change of text does
  (`ns:nsh-platform-macos/src/animation.rs:142`, tests `:168,188`).
- Canvas: draws on Core Animation's threads (`drawsAsynchronously`) once it paints often
  (`canvas.rs:155` FREQUENT = 10 a second, `:197` STABLE = 30). Tiles: 256 px (`ns:nsh-core/src/canvas/tiles.rs:27`),
  budget 64 MiB, max 512 MiB (`:31,35`), settle 150 ms (`:39`), only from 512 ops (`:43`).

### 2.8 Views near what shows
- Make within 1 viewport on each side, drop beyond 3 (`ns:nsh-core/src/core/cull.rs:53,58`); look ahead by
  the last 3 scroll steps, 1 step counts as in sight, at most 8 viewports (`:64-73`); long columns from 64
  children are indexed (`:77`); transformed or sticky views stay made. Unmade texts are estimated, not
  typeset (module doc, `:1-30`). Apps may turn it off (`ns:nsh-platform-ios/src/surface.rs:1677`,
  for long screenshots). Web culls nothing.

## 3. The form in our library

### 3.1 Web
- `wire.js` `readLook`: decode every group from 0x4000 up in the order of `bn_wire.h` (filters, backdrop,
  blend, shape, mask, steps, perspective, animation 0x200000, timings 0x400000, accent), unless the looks
  package already does. Result `look.animation`, `look.timings`.
- `look.js`: a transition list per MOVES group from `timing_of`'s rule (GTK `:489-495`); spring ->
  `linear()` string (48 samples), duration = settle. Cache strings by (stiffness, damping, mass).
- Effects: `el.animate` or CSS classes in `sheet.js`. Use the individual properties `rotate`, `scale`,
  `translate` so they combine with the view's `transform` without composite tricks. Opacity must multiply:
  suggest animating `filter: opacity(x)` with `composite: 'add'` (unverified; check with a look that has its
  own filter and opacity). Keep the Animation object on the view, restart only when kind/ms/times change,
  cancel in `remove`.
- Player for core: motion ops (new cases in `view.js:143` `change`): `Animate` -> `el.animate` with offsets
  and values, `duration`, `delay`, `iterations` (0 -> Infinity), `direction`, `fill: 'both'`;
  `AnimateStop` -> cancel after writing the current value; `Drive` with a scroll source ->
  `requestAnimationFrame`-free path: compute in the scroll event, or `ScrollTimeline` where it exists.
  Keep one map per view, prop -> animation. Unknown prop: ignore.
- Exit/shared ghosts are ordinary views made by the core (core-motion brief 3.4); the web needs nothing
  beyond playing them.
- Hidden tab: in `native.js`, when the core asked a frame and `document.hidden` (or always, as a keeper),
  set a timer to the known end + 50 ms and post `Ev.FRAME`; do not do it for endless motion. The host does
  not know the end today: `bn_step` settles with wait/used/needs_frame (`web/host.blood`, `native.js:201`).
  After core: motion `wake_at = deadline` comes through `wait` (`native.js:229`), which already runs hidden
  (browsers throttle to about 1 s). So verify before adding anything.

### 3.2 Android
- `Look.java`: decode rare groups (same order); `Animation` and `Timing[]` classes beside the easing.
- `NodeView.java`: effect clock beside `easeOn` (`:470`). Prefer one `ValueAnimator` per view with
  `LinearInterpolator`, `setRepeatCount(INFINITE or times-1)`, listener calling `refresh()`/`transform()`;
  it honours the system's animator scale by itself. Pause on detach, not visible, or window hidden.
- Springs: replace `Ease.at` by a `spring` function copied from `gtk_look.c:501-509` per property group.
- Player ops: opacity and transforms through `View` properties (`setAlpha`, `setTranslationX`, ...), no
  `invalidate`; RenderThread only via `ViewPropertyAnimator`/`ObjectAnimator` on those. Bound value store per
  view (nsh's BoundLook), re-applied after `setLook`/`place()`, or easing overwrites it
  (`NodeView.java:496` calls `transform()`).
- Remember `removeCallbacks`/`cancel` in `AppView.remove` (`:678`).

### 3.3 iOS and macOS
- One function per file pair: effect -> `CABasicAnimation`/`CAKeyframeAnimation` on the layer
  (`additive = YES` for transform.rotation and translation; opacity multiplies only if put on a sublayer or
  applied to `opacity*(1-k)` values, decide). `repeatCount = HUGE_VALF` for times 0. Remove on reduce
  motion; re-add after the view moves to a window (Core Animation drops them).
- Full rate: `link.preferredFrameRateRange = CAFrameRateRangeMake(min(p,80), p, p)` in `uikit.m:276`,
  p = `UIScreen.mainScreen.maximumFramesPerSecond` or the effect's fps; add the plist key to
  `mobile/ios/example/Info.plist` and `project.yml`. macOS: same property on `appkit.m:248` link (14+ only).
- Player ops: `Animate` -> `CAKeyframeAnimation` (values, keyTimes), set the model value to the end.
- Text/canvas off main: set `layer.drawsAsynchronously = YES` for canvases that paint >= 10 times a second
  (cheap, one line). Real tiles (`CATiledLayer` or our own) and off-thread TextKit are a separate project;
  see questions.

### 3.4 Core side (only if not in core: motion)
- Near-view culling has no home in web/mobile/appkit files. Cheapest host-only form: web
  `content-visibility:auto` (optional), Android/Apple draw skipping (iOS already skips ink). Real culling
  is a `native/` change with a capability bit; ask before doing it here.

## 4. Tests worth having

nsh tests to port (web unless stated; input -> expected):
- `web/nsh.test.mjs:6458` motion of 300 ms, no rAF -> ticks at 50 and 400 only, nothing after.
- `:6473` rAF running -> one tick per frame, no timer ticks.
- `:6488` frame callback 170 ms late -> step at 170, then 186.7, 203.3 (own times).
- `:6504` next frame stamped 160 after a step at 170 -> steps at 170, never earlier.
- `:6515,6588` dialog shown and page slide end on time without frames, and once.
- `:9962` two batches of moves, one cancelled -> completion fires after both.
- `:12540` handoff op: start 1000, 300 ms -> WAAPI startTime 1000; second op cancels first; ms 0 cancels.
- `web/shared-bounds-browser.test.mjs:301` scale mode at t=0: child scale .5, offset (100, 25).
- `ns:nsh-platform-web/src/animation.rs:1018-1316` (core behaviour; useful if core sends curves): 300 ms
  fade handed once, cancelled once at end; a set, a replacement, a loop, a changed input take it back;
  views read by a drag stay on the main thread.
- `ns:nsh-platform-android/tests/shared-moves.test.tsx` a shared element ends at its own frame; a press
  lands where the core laid it out, after the move and back.
- `ns:nsh-platform-macos/src/animation.rs:168,188` fade does not redraw; text color does.
- `ns:nsh-platform-macos/tests/hidden_animation.rs` hidden loop/spin/stop/finite (bodies not read).
- `ns:nsh-platform-ios/src/sight.rs:150-168` scrolled to 399 the view shows, at 400 it does not.

Ours to write (web `run.cjs` next to `checkMotion`; Android next to `LooksTest.java`):
- No app draw during a motion: with CAN_MOTION count `draw` calls and `bn_step` posts over a 500 ms bound
  animation: zero after the first; DOM/View value changes in between. Loop effect: zero posts.
- Effects: at 0, 1/4, 1/2, 3/4 of the period compare computed rotate/scale/opacity/translate with GTK's
  formulas. times = 3 ends at rest. ms 0 and ms 1 (GTK clamps to 1), times u32 max, fps 1000.
- Spring: damping 0 and stiffness huge end (cap 20 s); overshoot visible; duration finite.
- Interrupt: new look halfway starts from the shown value (no jump).
- Remove while open: remove during effect, ease, exit; no callbacks left (Android: animator cancelled).
- Restyle mid-animation keeps it running (web cssText case).
- Hidden window/tab: effect stops costing, ease still lands at its end, message arrives.
- Reduced motion on while running -> lands at once.
- RTL: translate X of bound values is in screen direction; check what the core sends before mirroring.
- Huge: 1000 spinning views (no 1000 timers), 4096+ pt canvas on Apple draws only near view.

## 5. Order of work (each step lands alone)

1. Web: decode animation + timings, play effects, reduced motion, checks in Chromium.
2. Web: springs as `linear()`; per-group timings. Extend `checkMotion`.
3. Android: the same two, Robolectric with `idleFor` (ValueAnimator follows the looper in Robolectric,
   unverified; otherwise test the value function).
4. Apple: the same, plus frame rate range and plist key; `drawsAsynchronously` for busy canvases.
   Type check only.
5. After core: motion: web player for Animate/AnimateStop, set CAN_MOTION in the web host.
6. Web Drive (scroll, pull, pan, pinch) and hidden-tab check of ends.
7. Android player and Drive; then Apple player and Drive (set CAN_MOTION last, per host, only when every
   prop plays; a host that claims it and skips a prop shows nothing).
8. Near-view culling, if decided.

Not possible or not verifiable on Linux: anything of UIKit/AppKit running (type check only); 120 Hz,
ProMotion, smoothness on a phone; RenderThread behaviour under Robolectric; throttling of hidden tabs in
headless Chromium (force it by stubbing rAF, as nsh's tests do).

## Questions the builder must decide

1. Audit and task say "native views only near what shows", but the touched paths hold only hosts and nsh
   does this in its core. Do it in `native/`, or leave it to another package and say so?
2. Off-main-thread text and canvas with tiles (Apple) is a large separate effort that cannot be run here.
   Suggest: only `drawsAsynchronously`, leave tiles and off-thread layout out and report it.
3. CAN_MOTION is one bit for all props. A host that cannot drive Bg or StickyTop needs per-prop fallback or
   must not set it.
4. Under reduced motion nsh's web stops transitions; GTK and our check too. Whether the core strips timings
   is core-motion's question 2; follow its answer.
5. Effect opacity must multiply the view's own (nsh, GTK); replacing it is wrong on a half transparent view.
6. Pop flights (hero) are marginal and need a host notion of pages we do not have (unverified); skip.
