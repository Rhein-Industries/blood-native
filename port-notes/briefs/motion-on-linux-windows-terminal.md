# Building plan: motion on linux, windows, terminal

Paths. OURS = `/tmp/claude-0/s/582132403189/scratchpad/read` (snapshot of 24 December; the live tree may be newer, so re-grep before editing). NSH = `/tmp/claude-0/s/582132403189/scratchpad/nsh/src`. NSHC = NSH/crates/nsh-core/src.
Nothing here was compiled or run. "Unverified" means not checked by opening the code.

## 0. Read first: what must have landed

- This package builds on `core: motion` (`S/briefs/core-motion.md`, S = scratchpad), `linux: looks and own widgets` and `windows: looks and own elements`.
- In the snapshot, core motion has NOT landed: `OURS/native/package.blood` does not depend on `packages/animate`, the op list in `OURS/desktop/host/bn_wire.h:21-56` has no animate ops, and `native/surroundings.blood:124` ends at `CAN_STICK = 256`. Before starting, read `S/land.log`, `S/early/` and the end of the op enum for what actually landed.
- Core's brief PROPOSES (not landed, names may differ): `Animate {id, prop, delay, duration, iterations (0 = for ever), direction, fps, n x (offset f32, value f32 or rgba)}`, `AnimateStop {id, prop}`, `Drive {id, prop, source = Scroll|Pull|Pan|Pinch id, breakpoints, clamp flags}`, capability `CAN_MOTION` (512). Without the capability core evaluates every frame and sends Look/Frame ops, so hosts keep working.
- Consequence: steps 1-6 of section 5 need no core:motion. Only step 7 (the player) does.
- Wire and `packages/style`, `native/` changes belong to track core: record them as `core_changes` in your report.

## 1. What we have (the audit is older than the code)

Core and wire
- `packages/style/style.blood:66` `Spring {stiffness, damping, mass = 1.0}`; `:68-77` `Transition`; `:79-88` bits COLORS 1, OPACITY 2, TRANSFORM 4, FRAME 8, SHADOW 16, FILTER 64, CLIP 128, MASK 512, ALL 0x2ff. Bit 32 is free. There is NO bit for corner radius and border width.
- Same bits on the C side: `desktop/host/bn_wire.h:124`. `BN_ANIMATE_SHAPE` (128) there means the CLIP shape, not corners.
- `bn_wire.h:206` `BnTiming {ms, delay, props, easing[4], stiffness, damping, mass}`; `:207` keyframes SPIN, PING, PULSE, BOUNCE; `:228-245` `BnRare` (keyframes, ms, delay, easing, fps, times, timings); `:452` hosts without `BN_KNOWS_RARE` drop all of BnRare.
- `native/moments.blood:201-208` `moves()` decides whether `on_transition_end` waits: colors (bg, borders, outline, gradients), opacity, transform, shadows, frame. No text color, filter, clip, mask, radius.
- `packages/animate/live.blood:243` `Live.recolor` (text color transition) exists; no caller reaches a host.

GTK (`desktop/host/gtk_view.c`, `gtk_look.c`): nearly complete
- Defines `BN_KNOWS_RARE` (`gtk_host.h:5`).
- Eases bg, border and outline colors, shadows (`gtk_view.c:48-62`, a missing one grows from zero alpha), opacity, blur, filters, backdrop, transform incl. 3D steps, clip shape, mask (`gtk_look.c:631-665` `bn_mix_rare`), frame.
- Springs and per-group timings: `gtk_look.c:488-538` (`timing_of`, `spring_at`, `bn_progress`, `bn_eases`). Spring rests when the swing left is < 0.001 or after 20000 ms; k clamped 0.01..1e5, m 0.001..1e4, c 0.01..1e5.
- Keyframes played on the frame clock with no app draw, fps cap, restart only if something about them changed: `gtk_view.c:644-688` (`stop_play`, `play_on`, `plays_alike`, `start_play`), `bn_play` at `gtk_look.c:669`.
- Interrupted change starts from what is on screen (`gtk_view.c:627-642`); a new or unmapped view does not ease (`:619-625`); `gtk-enable-animations` off means no easing, no keyframes, and `BN_ENV_LESS_MOTION` (`gtk.c:171-175`).
- Indeterminate progress pulses by tick callback (`gtk_content.c:383-392`, step 0.02).
- Missing: text color, corner radius, border/outline width, gradient stops (`from.gradients` is dropped; `ease_from`), canvas cache (`gtk_view.c:332-342` replays the whole drawing into cairo on every snapshot), a deadline while unmapped (tick callbacks only).
- No transition check in `checks/host.c` (unverified beyond a grep for transition/ease names).

Win32 (`desktop/host/win32_view.c`, `win32.c`): the gap
- Does not define `BN_KNOWS_RARE` (no `rare` anywhere in `win32*.c`). So no springs, no per-group timings, no filters, clip shape, mask or keyframes reach it.
- Eases only bg, border and outline colors, opacity, the 2D transform (`win32_view.c:43-64`) and the frame (`:66-72`), with one bezier (`:101-120`). `can_ease` needs `v->look.ms > 0` (`:82`). Shadows and gradients are dropped from the start look (`:85-97`), so shadows jump.
- Spinner and indeterminate progress turn (`win32_control.c:429-438`).
- Ends on time while minimized or hidden: ticks every 100 ms (`win32.c:231-239`). Done; nothing to do for "animations end while hidden".
- `bn_host.still` follows SPI_GETCLIENTAREAANIMATION (`win32.c:424`, `:445` reduced-motion flag).
- Canvas already keeps its picture as a bitmap, redrawn only on new content, size, scale, ink or device age (`win32_canvas.c:1071-1093`, `win32_view.c:174` frees it on content).
- Transition check exists: `scripts/win32-check/replay_window.c:370-437` (`eased`, `transitions`): color step by step over 600 ms, interrupted transform, frame, reduced motion. The audit is wrong that there is none.

Terminal (`console/`)
- `console/stage.blood:227-228`: `reduced_motion: true`, "A terminal shows steps, not motion, so animations end at once."
- Spinner and indeterminate progress step every `STEP_MS = 120` ms (`console/marks.blood:37`, `stage.blood:1915-1941`, `paint.blood:38-41,388,395`); drag-past-edge every 50 ms (`stage.blood:1642`). Opacity is honored (`paint.blood:83,93`). Frames at `FRAME_MS = 16` when the app asks (`run.blood:6,235`).
- No transitions, keyframes or transforms for motion (grep of stage/paint).

## 2. nsh behavior for what is open

### 2.1 Transitions: groups, defaults, order
- `transition()` = colors, opacity, shadow, transform, filter; 150 ms ease-in-out (`NSHC/element/style.rs:3345-3355`); `transition_all()` = everything.
- Curves: EaseIn (.42,0,1,1), EaseOut (0,0,.58,1), EaseInOut (.42,0,.58,1) (`NSHC/transition.rs:745-760`).
- A change does NOT animate when: reduced motion, duration+delay <= 0, no groups, nothing in the groups differs, or the old style is the default one (first look) (`transition.rs:530-566`, `differs` `:1203-1228`).
- Interrupted: the new one starts from the values on screen.
- Deadline = latest end of anything finite, plus 1 ms; endless keyframes give none (`transition.rs:185-207`).
- Stalled first frame (desktop): if the first display frame comes more than max(0.05 s, 2 frames) after the first step, count from about one 60 Hz frame before now. Only the first frame, and deadline steps do not count (`NSHC/animation/driver.rs:26-38`; tests `transition.rs:2671,2693,2717`). Ours does not do this; GTK stamps `since` when the look arrives (`gtk_view.c:640`). Decide whether to copy it.
- Colors mix premultiplied; alpha 0 result is transparent (`transition.rs:1058-1080`). Ours `bn_mix_color` (`bn_wire.h:797`): compare before copying tests (unverified).

### 2.2 Shadows
- Lists are padded with a transparent copy of the other side's shadow; an inset/outer mismatch at any position = no interpolation, new value at once (`transition.rs:1130-1167`, test `:2298`).
- Ours GTK mixes without the inset check (`gtk_view.c:48-62`). Win32 has none at all.

### 2.3 Filter, clip, mask
- Only `none` or a lone `blur()` eases; any other filter list at once (`transition.rs:1173-1183`, tests `:1446,1465`). Ours GTK also eases color filters (a superset; keep).
- Clip: only between shapes of the same interpolable kind; to or from none at once. Mask: same layer count >= 1, gradient by gradient; to or from none at once (`:1191-1201`, tests `:1811,1875,1918`).

### 2.4 Corner radius and border width (nsh group "shape")
- Covers border_radius, each corner, the four border widths, outline width; values never below 0; a corner set on one side only mixes with the other side's common radius (`transition.rs:1300-1325`). Color of a border is in COLORS, width in SHAPE.

### 2.5 Text color
- Runs only if the text is drawn in ONE color before and after and the transition covers COLORS; several colors = at once (`transition.rs:681-705`).
- The new color is drawn over the new runs: content may change at the same time, nothing is re-measured (`:681-690`).
- A new one starts from the color on screen; same target = keep running; another or no transition = stop (`:606-640`). Decoration lines take the color too. Tests `:2497,2541,2575`.
- Under reduced motion: none.

### 2.6 Keyframes (`transition.rs:988-1031`)
- Done after `iterations x duration`, or duration <= 0. Delay first.
- Spin: rotate 360 x ease(frac). Ping: up to 75% scale 1+q, opacity 1-q with q = ease(frac/0.75), then held. Pulse: opacity 1 - 0.5q, q rising to 50% and back. Bounce: shift -25% of height, down with bezier (0.8,0,1,1), up with (0,0,0.2,1); own easing ignored.
- Off under reduced motion; restart only when the animation changes (`:530-566`). Test `:2316`; forever has no deadline `:2449`.
- Presence/appear use a minimum scale of 0.01 (unverified line).

### 2.7 Canvas keeps its picture
- Linux (`NSH/crates/nsh-platform-linux/src/canvas.rs`): module doc `:1-48`; only a new drawing, size or scale replays everything; a changed animated slot redraws only the covered areas and keeps the pixels of the ops before the first animated one. Constants `:255-335`: tile 256 px, damage tile 64 pt, at most 64 damage tiles, layouts 256, shadow size 4096. `set()` `:355`, `set_args()` `:434-518`, `draw()` `:530-620` (empty ops clears the cache; w or h <= 0 draws nothing; out of sight keeps the old picture and redraws when revealed), `rasterize()` `:656-800`. A pan moves the raster, 512 px margin, `draw_panned` `:850+`.
- Windows: `NSH/crates/nsh-platform-windows/src/canvas.rs:1-50` (command list replayed on drawing, slot, image or device change; static head cached).
- Our wire has no animated canvas slots, so only "do not replay when nothing about the drawing changed" applies now. Damage areas matter only once core sends slot values.

### 2.8 End on time while hidden
- Linux: `NSH/crates/nsh-platform-linux/src/surface.rs:1-18,71-74`: the frame clock stops for an unshown window, so a one-shot timer at deadline + 0.05 s runs a frame only if none ran (about `:1500-1560`). Nothing is scheduled for draw-only things (spinner), so a hidden window with an endless animation does no work.
- Windows: `surface.rs:2262-2313` same scheme, not while a batch is applied (`:2340`); frame rate cap via the ticker (`window.rs:3625-3740`).
- A deadline step is not a frame: a longer glide next to a short fade still ends by the clock (`transition.rs:2717`).

### 2.9 Motion when views come, go, move
- `NSH/crates/nsh-platform-linux/src/transition.rs`: appear only for a really new view (frame still default), not under reduced motion, not during navigation (`:113-128`); a removed view stays, takes no presses, until done (`:137-157`), children leave with it (`tick` `:263-345`); a dying view that is inserted again is revived; no layout animation for Stack, Screen, Modal, HeaderItem, InputAccessory or children of a Stack (`:61-71`); first frame from a zero rect never animates, old frame shows until the first tick (`:173-199`).
- Windows is the same, plus: cap the frame rate to the highest hint, one repick of hover after geometry settles, stop ticking while out of the tree (`nsh-platform-windows/src/transition.rs`).
- In our design this is core's (ghost nodes, wants PASSIVE | NO_POINTER | DISABLED, per core's brief). The host only has to honor those bits and animate. Do not rebuild it in C.

### 2.10 Bound values: drag, scroll, spring
- Scroll offset feeds values (`nsh-core/src/animation/animator.rs:415-430`), pull distance >= 0 (`:434`), rest settles snapping diffClamps (`:445`), grabbing stops the value where it is and pan adds the translation to it (`:455-470`); hosts call these from `nsh-platform-linux/src/scroll.rs:95-115,168` and `input.rs:3087,3096`.
- Animatable props: `animation/ops.rs:10-37` (opacity, bg, border color, text color, transform entry n, canvas arg n, sticky top/left, component slot n).
- Numbers (from core's brief, unverified by me): driver rest 0.001, decay 0.0005/ms, diffClamp snap 200 ms, default timing 300 ms ease-in-out, spring default {170, 26, 1}.

### 2.11 Terminal
- `NSH/website/docs/animation.md:1083-1095`: values advance and composite on host frames and deliver completion callbacks; opacity, colors, 2D transforms project to cells; glyphs stay upright; canvas paths are braille. The terminal reports reduced motion: motions, navigation, modal, layout and style transitions settle at once; explicit drivers and `Animated` composites play as written.
- `NSH/crates/nsh-platform-tui/src/surface.rs:103-217`: `animation_frame = animating() ? now + FRAME_INTERVAL : none`; finished ones are reported.
- `render.rs`: opacity below `INVISIBLE_OPACITY` (multiplied through ancestors) draws nothing, above it is ignored (`:85-86,461-480`); scale only for childless boxes, rounded to cells (`:491-500`); translation moves by whole cells and the press target with it (`:1949-1980`); animated colors apply (`:1194,2232-2261`).

## 3. The form in our library

Public API: nothing new for steps 1-4 and 6. Step 5 needs one constant from core: `pub const TRANSITION_SHAPE: u32 = 32` in `packages/style/style.blood` (add to `TRANSITION_ALL`, giving 0x2ff), `BN_ANIMATE_CORNERS = 32` in `bn_wire.h:124`, and the case in `native/moments.blood:201`. No wire layout change (props is already a u32). Do not reuse the name SHAPE in C; it means clip there.

Share the C, do not write it twice
- Move the toolkit-free parts of `gtk_look.c:488-700` (`timing_of`, `spring_at`, `bn_progress`, `bn_eases`, `mix_filters`, `mix_steps`, `mix_masks`, `bn_mix_rare`, `bn_copy_rare`, `bn_play`) into a new header `desktop/host/bn_motion.h` included by both hosts. They use GLib `CLAMP`, `MIN`, `MAX`, `g_memdup`-like helpers: replace them. `bn_wire.h` already holds `bn_ease`, `bn_mix_color` this way (`:783,797`). Neighbour for the pattern: `post.c` is the shared part of all hosts (`native_host.h`).
- Win32 then: `#define BN_KNOWS_RARE` in `win32_host.h` before `bn_wire.h`.

Win32 ownership trap (fix first)
- `current_look` returns a shallow copy (`win32_view.c:43-64`) and `ease_from` stores it in `v->from` (`:85-97`). Today `rare` is always NULL. With `BN_KNOWS_RARE` that is a double free: copy it as GTK does (`gtk_view.c:629-638`: `from.rare = bn_copy_rare(...)`, keep a `mixed_rare` for the eased one). Same for gradients and shadows.
- `bn_view_frame` reads `look.animate` and one `progress` (`:66-72`). Replace by `bn_progress(look, group, now - since, &moves)` per group as `gtk_view.c:590-615` does.
- Keyframes: per view `played` start; multiply the result into opacity and add rotate/scale/shift at draw; request ticks with `bn_want_tick()` only while shown and `!bn_host.still`; honor `fps` (skip if `ms - played_ms < 1000/fps - 1`, `gtk_view.c:659-662`).
- Filters and masks in Direct2D are the `windows: looks` package's drawing. Ease them only if it drew them; otherwise leave the value to apply at once.

Text color (both hosts)
- Core sends text color inside `BN_OP_CONTENT` (`BnTextStyle.color`, `gtk_text.c:61-66`), and the transition sits in the LOOK of the node. In the host: at content time, if old and new text each have one color, the node's look eases COLORS, and they differ, keep (from, to, since) and draw an override color over the layout without re-shaping (GTK: a copied attr list on the drawn layout only; `gtk_text.c:515-535`, `gtk_view.c:312-323`). Color 0 means system ink (`bn_wire.h:461`): resolve it before mixing.
- This works only if the TEXT node's look carries the transition. `base/button.blood:41` creates the label with `style.new().truncate()` and the transition is on the button box (`:52`). So core (or base) must hand it down; see question Q2.

GTK gradient stops: in `ease_from` copy `gradients` and their stops (like shadows), mix in `current_look` only when both lists have equal length, kind and stop count, else new at once. Core has `mix_gradients` in `packages/animate/mix.blood`; follow its rule.

GTK canvas picture: keep a `GskRenderNode` (or texture) per view, key = content pointer/generation, width, height, scale factor, ink; drop it on `BN_OP_CONTENT` and dispose. Neighbour: `win32_canvas.c:1071-1093`. Keep the size clamp of `gtk_view.c:334-336`.

GTK deadline while unmapped: only needed if a host-side end is observable. Today core times `on_transition_end` itself (`native/moments.blood:212-228`), so nothing waits on the GTK host. After the player lands, the same holds as long as core keeps `wake_at = deadline`. Then the only job is: on map, resume at clock time (GTK `since` is a frame time, so this already holds). Write a check; add a `g_timeout` only if the player reports ends to core.

Terminal: nothing for transitions or keyframes while the terminal reports reduced motion (nsh does the same). What is left is projecting values that drivers change: opacity, bg, border and text color already arrive as looks. Translation: round to cells in `console/paint.blood` and move the hit rectangle with it; scale only for childless boxes; rotation ignored. Do this only if core sends bound values as Look ops; then no player is needed here (console does not announce CAN_MOTION).

Player (after core:motion): a shared `bn_motion.h` track table per view: {prop, start time, delay, duration, iterations, direction, fps, samples}; linear interpolation between samples; the end value is already in the look, so drop the track at the end; `AnimateStop` leaves the value where it is on screen or takes the look's (ask core). `Drive`: recompute from the adjustment (GTK) or scroll offset (Win32) inside the scroll handler, no app turn; clamp flags as given. Reduced motion is core's decision (it should send none).

## 4. Tests

Pinned by nsh (file:line in NSHC/transition.rs unless said; input, expected)
- `:1446` blur 0->8 reversed midway; starts from the shown radius.
- `:1465` blur change with reduced motion or equal values; nothing runs.
- `:1526` bezier samples; `:1555` spring; `:1667` spring that never settles; at the end value at once.
- `:1758` progress during delay; 0 until delay is over.
- `:1995` style transition on a spring; follows the spring, not ms.
- `:2102` color mix with transparent end; premultiplied, no dark midpoint.
- `:2266` groups; only the listed groups change over time.
- `:2298` 2 shadows to 1; pads with transparent; inset mismatch at once.
- `:2316` keyframes values; `:2449` endless gives no deadline.
- `:2360` frame rate hint; highest wins, unhinted runs full.
- `:2430` removed view goes at its deadline.
- `:2497` red->blue text, 150 ms linear; midway purple, end stops; `:2541` without colors group; jumps.
- `:2671,2693` 100/200/500 ms stall on first frame; counts from one 60 Hz frame.
- `:2717` deadline step among longer ones; ends each on time.
- TUI `NSH/crates/nsh-platform-tui/tests/tui/animation.rs` (unverified line numbers): fade with delay 40 + 80 ms ends once and goes idle; translateX 16 moves text and press target 2 cells; stop mid 10000 ms reports cancel and idles; animated 0.5 parent opacity keeps child fg color.

Win32 (add to `replay_window.c`, extend `eased()` to write timings, shadows, keyframes)
- spring {170,26,1}: samples differ from a 600 ms bezier and may pass the end value.
- two timings (opacity 100 ms, colors 600 ms): at 300 ms opacity done, color midway.
- shadow none -> blur 10: pixel under the shadow goes through at least 3 levels.
- spin, ping, pulse for 1 iteration: ends at the plain look; endless: keeps ticking only while shown.
- fps 4: the picture changes at most about 4 times a second.
- still on: nothing moves, keyframes stand.

GTK (new section in `checks/host.c`; `shoot()` + `dot_at()` as in `pictures()` `:708-740`; force `gtk-enable-animations` on)
- same list as Win32; text color midway; canvas not replayed when only the frame position changes (count replays or time it); canvas replayed after content, size and scale change.
- window unmapped during a 200 ms transition, mapped after 400 ms: end value at first frame.

Attacks (both hosts, under asan where it exists: `checks/host.sh`)
- remove the node mid-transition, mid-keyframes, and its parent; then reuse the id.
- new look every frame for 1000 frames (interrupts, no leak: rare copies).
- ms 0, -1, NaN, 1e30; delay NaN; stiffness/mass/damping 0 and 1e30; times 4e9; fps 0.0001 and 1e9; easing NaN.
- lists of 0 vs 200 shadows, filters, stops; gradient count mismatch; masks of different kinds.
- transition on a view of size 0, unmapped, turned away (back_hidden), in a scroll view out of sight (no ticks).
- text color on a right-to-left, empty, 100 000-char and linked text; content and color change in the same batch.
- animations setting switched off while easing.
- truncated timing in the op buffer (`cut_short`, `checks/host.c:214`).

Terminal (`console/*_tests.blood`)
- env.reduced_motion stays true (`focus_tests.blood:377`); spinner steps at 120 ms (`fields_tests.blood:33` neighbour); translation by cells moves the press target; opacity under threshold draws nothing.

## 5. Order of work (each step lands alone)

1. `bn_motion.h`: move the pure C out of `gtk_look.c`; GTK behavior unchanged; `checks/host.sh` still green. Fix the shadow inset rule here.
2. Win32 rare: `BN_KNOWS_RARE`, deep copies, springs and per-group timings, shadows. Tests in replay_window.c. Run the leak and attack parts of `scripts/win32-check/run.sh`.
3. Win32 keyframes with fps cap; then filter/clip/mask easing for whatever the windows looks package draws.
4. GTK canvas picture cache (and nothing on Windows: done). Transition checks in `checks/host.c` can land with this or with step 1.
5. Corner radius, border and outline width: core adds bit 32 and `moves()`; both hosts mix the numbers. Then gradient stops on both.
6. Text color on both hosts, after Q2 is settled; add text color to `moves()` (core).
7. After core:motion lands: player for Animate/AnimateStop/Drive, set CAN_MOTION on GTK and Win32; terminal projections. Until then CAN_MOTION stays unset and everything works through Look ops.

Not possible or not verifiable on Linux
- Smoothness, refresh rates, frame pacing: xvfb and Wine say nothing.
- Real Windows: DwmFlush failing in locked or remote sessions, DirectComposition layers over web views, ClearType under motion, the client-area animation setting, occlusion. nsh's Windows motion bitmap cache (`render/motion_cache.rs`) is an optimization only; skip.
- `compose.rs` is about web views and composed native components, not motion.
- Run results under Wine prove logic, not a real GPU.

## Questions for whoever decides

- Q1. Reduced motion: `website/docs/animation.md:1095` says transitions and keyframes play as written, `:1087-1089` says style transitions settle on the terminal, and desktop code skips them (`NSHC/transition.rs:530-566`). Ours follows the code; keep unless decided otherwise.
- Q2. Text color: who puts the container's color transition on the text node, core (inherit like text style) or base per component? How nsh reaches a button's label I did not check.
- Q3. Shadow inset mismatch: nsh applies at once, ours mixes. Plan says follow nsh.
- Q4. Should hosts copy the stalled-first-frame rule, or is it core's only (player)?
- Q5. Does the player report ends to core, or does core keep timing them? Decides the GTK deadline timer.
- Q6. Terminal docs say explicit drivers play as written although reduced motion is reported; `nsh-platform-tui/src/app.rs:282` sets `reduce_motion: false` in one place (context unverified). Does core:motion play drivers on our console?
