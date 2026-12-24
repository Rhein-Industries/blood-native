# Plan: shaders everywhere and gpu views (`shaders-everywhere-and-gpu-views`)

Paths: `T/` = /tmp/claude-0/s/582132403189/scratchpad/read (our tree, HEAD 29d30ff). `N/` = .../scratchpad/nsh/src.
`W/` = .../scratchpad/wt/w-core-looks-texts-pictures-native-element (element core, NOT in T/). `B/` = .../scratchpad/blood-src.
`core/` = N/crates/nsh-core/src. `LX/` = N/crates/nsh-platform-linux/src. Nothing here was compiled or run.

## 0. Read first: the ground is missing

1. None of the five features is in T/. There is no `shader/` or `gpu/` package (T/workspace.blood), no shader, GL or
   WebGPU code in T/desktop or T/web.
2. The package this one stands on, `shaders: linux and web` (wave 6: WGSL to GLSL, shader fill, GtkGLArea, WebGL 2), is
   not there either and has no brief. It comes first. This brief covers only what comes on top, but states the few facts
   both need.
3. The native element is not in T/. Commit 193304c in W/ (`git merge-base --is-ancestor 193304c HEAD` in T/ fails), with
   uncommitted work on top in W/. Look at the trunk again before writing.
4. `B/pkg/shader` does NOT do what the dependency's feature list says ("WGSL in, GLSL ES 3.00 out through Blood's package
   shader"):
   - It emits MSL only (B/pkg/shader/msl.blood, 1816 lines). No GLSL or HLSL emitter; "glsl" occurs in no file.
   - Its contract is not nsh's: `fn shade(uv, px)`, `struct Params`, host uniforms `frame.` (B/pkg/shader/README.md
     "Writing a shader"). nsh has `shade(uv)`, `struct Uniforms`, `nsh.`, `sample_*`.
   - Its CPU subset has no textures, matrices, arrays or user structs besides `Params` (README "WGSL subset"), so nsh's
     effects and transitions cannot even be written in it. `gpu_source` (shader.blood) accepts a wider body but leaves
     checking to a GPU compiler, and we have none that reads WGSL on GTK or WebGL.
   - `B/pkg/gpu` is a model with a simulator, no drivers (B/pkg/gpu/README.md "Backend drivers ... stay outside").
   So our `shader/` package needs its own front end for nsh's dialect (or extends B's parser) and a GLSL ES 3.00
   emitter; msl.blood is the pattern. See question 1.

## 1. What we have to build on

- Node kinds: T/native/node.blood:5-16 (View, Text, Image, Scroll, Input, Canvas, Control); W/ adds `Native` (node.blood:19).
- Wire: version 4, length-prefixed ops (T/native/wire.blood:8, :11-25); GTK skips ops it does not know
  (T/desktop/host/gtk.c:626). A host without shaders can so show plain children, which is nsh's fallback.
- Element (W/native/element.blood): `native.element(name).number/.text/.flag/.color`, `View.element(key, e, style,
  options) -> u64` (:108), `View.told_by(id, name)` (:117), `Cx.tell(path, name, data)`. A node with no children.
- C side (W/desktop/host/bn_element.h): `BnElementClass {name, make, set, command, placed, focus, end}`, `bn_add_element`,
  `bn_element_tell/size/view/keep`; names starting `bn/` are the library's. Main thread only. No web counterpart seen in
  W/web/js (unverified; `web: looks and own elements` owns it).
- GTK drawing: T/desktop/host/gtk_view.c `snapshot` (:371) is the one place a view paints; child GSK nodes are already
  kept and replayed for backdrops (`Behind`, `append_behind`, about :140-180). Canvas goes through cairo (:336-339).
- Posting from other threads: `bn_post` then `bn_wake` (T/desktop/host/post.c).
- Motion: presence uses transitions on opacity and transform, 180/130 ms (T/base/presence.blood:6-7, :61-66); reduced
  motion turns enter/exit off (:31). Stack pages: T/base/nav_stack.blood:99-190, T/packages/structure/nav_stack.blood:289-390
  (`Passage {ms, fades}`, reduced motion makes slides fades).
- Tests: T/checks (checks/window.sh, checks/host.sh with `GSK_RENDERER=cairo`, host.sh:24), T/web/checks.

Already done of this package's features: nothing.

## 2. How nsh behaves

### 2.1 Elements and props (core/element/host.rs, N/website/elements/shader.md:329-356)
- Five tags: `Shader` (fill under children), `ShaderEffect` (children through shader), `ShaderTransition` (:517),
  `ScreenEffect` (:525), `ScreenTransition` (:532); screen ones take no space and have no children
  (core/core/nodes.rs about :100-120: absolute, 0x0 unless styled).
- Props: `source`/program, `uniforms`, `paused`; fill only `frameRate`, `renderScale` (:693; above 0, at most 1);
  effects/transitions `maxSampleOffset` (:685, points, default 0, negative -> 0); effects `progress` (:663, number or
  animated, default 0); transitions `value` (:706), `duration` 300 ms (:710-715), `fallback` "fade" (:719) or "none";
  pages and dialogs `transitionShader` (:1295, :1622), duration 350.
- Without a program: effect shows children as they are; transition with `fallback fade` runs the crossfade
  `mix(sample_from(uv), sample_to(uv), nsh.progress)` (core/shader.rs:451-462), with `none` switches at once.
  A shader prop on any other node only warns (core/core/props.rs:1122-1145).
- The LAST screen effect mounted with a source draws; removing it or a non-owner leaves the right one
  (website shader.md:282-284; LX/shader.rs:207-258; tests :1334-1376).

### 2.2 The dialect (core/shader.rs)
- Limits: source 64 KiB (:76), uniforms 4096 bytes (:79). App writes `fn shade(uv: vec2f) -> vec4f`, straight alpha.
- Added: `struct Nsh {size: vec2f, time: f32, scale: f32, progress: f32, @size(12) overflow: f32}` = 32 bytes (:89-103);
  bindings 0 nsh, 1 uniforms, 2 sampler, 3 content, 4 backdrop, 5 from, 6 to. `sample_*` take box uv, return straight
  color, transparent outside; pictures are premultiplied and cover box plus overflow:
  `p = (uv*size + overflow) / max(size + 2*overflow, 1e-6)` (:104-140).
- Entry points (:148-171): one triangle of 3 vertices, grown by overflow/size; fragment clamps 0..1, premultiplies.
- Refused: own entry points, globals other than `var<private>`, missing or wrong `shade`, unknown uniform types
  (check :864-930 has the exact messages). Errors carry 1-based line:column, 0 = none, shown "l:c: msg" (:464-506).
- `animated` = reads `nsh.time`; pictures needed = only textures reachable from `shade` (compile :681-735).
- Uniform packing (:1403-1480): i32 truncates to zero, u32 clamps >= 0; vec2 two numbers, vec3 three or a color, vec4
  four or a color, `array<vec4f,N>` at most N, rest zero; size rounded to 16. Unknown name or wrong shape: warning, that
  one left out, the rest applied (:1255-1297).
- GLSL ES 3.00, WebGL flavour, no coordinate-space flip, bounds restricted (glsl_es :1051-1111). Pitfalls
  (N/docs/dev/shaders.md:544-580): y direction on web, integer hashes, premultiplied alpha.

### 2.3 Effects
- Redraw trigger (core/core/props.rs:585-708): a change in the subtree, or a parent a view left. A batch of only layout
  animation does not repicture. Linux repictures only if the children's GSK node tree differs, then hashes pixels and
  uploads only if changed (LX/shader.rs:629-696, same_nodes :738-780): 10 frames -> one child render (test :1437).
- While no frame yet: children drawn as they are. No GPU: children as is (test :1524).
- Picture grows the box by `2*overflow`; pixels = that times scale (times renderScale), longer side capped 4096
  (N/crates/nsh-engine/src/shader.rs:1839-1862; web nsh.js:7568 on: `min(dpr*min(4,zoom)*renderScale,
  4096/max(w+2m,h+2m,1))`, at least 1 px).
- Linux aligns the drawn quad to whole device pixels (LX/shader.rs:545-569; test :1416: scale 1.5, origin (10.3,4.1),
  frame 20x20, overflow 2 -> viewport 36x36).
- Presses go to the children as without the effect (compat case tests/compat/cases/core/core-shader-effects.tsx).
- Sharing one screen: inner effects picture first, fills (under their content) before, screen effects last and picture all
  (nsh.js:7189-7203). An effect's backdrop is what is under it, not its own output (nsh.js:6465 paintHost comment).

### 2.4 Backdrop (`sample_backdrop`)
- = everything painted before the view, under its box plus overflow. Repictured only if something drawing earlier changed
  (core/core/props.rs:720-860; core tests misc.rs:2785-2796). Hosted widgets above are left out (LX test :1472);
  paint order rules at LX test :1540 and LX/shader.rs:819-909.
- Linux takes it after paint and redraws the surface up to the view, skipping equal hashes (LX/shader.rs:912-1045), so it
  is one frame late. Web repaints DOM into a 2D canvas: no gradients or shadows, cross-origin images omitted
  (docs/dev/shaders.md:472-542).

### 2.5 Transitions
Order of events (core/core/props.rs:1122-1270):
1. First `value` seen: nothing runs. 0 and -0 are equal, all NaN equal (core/shader.rs:315-357).
2. A change with a program and duration > 0: "start" goes FIRST in the batch, so the host pictures the OLD children
   (`from`) before the new ones are applied.
3. A change back to the value the run left, while it still runs: `reverse = true`, elapsed time mirrored
   (`start = now - (duration - elapsed)`); the picture `from` stays, `to` is held. Toggling gives reverse
   [false, true, false] (N/crates/nsh-engine/tests/engine/shader.rs:345).
4. Any other change during a run: a new run; `from` = the current frame, else a picture of the children
   (LX/shader.rs:314-407). No device: nothing starts.
5. Until the first frame the host shows `from`. Progress 0..1 linear, clamped; backwards is 1-p (engine shader.rs:1376).
6. At the end `from` is dropped and plain children show. A run is timed out 50 ms late if no frames come (LATE_MS,
   nsh.js:266, :6440). Collapsing to no area drops frames and run (LX test :1647, engine :1436-1456). Out of sight the
   host stops drawing but time keeps counting.

Pages, dialogs, window (docs/dev/shaders.md:442-470; nsh.js:6381-6455): `from` = lower side, `to` = upper; coming runs
0->1, going 1->0. It replaces the own animation, even "none". Reduced motion keeps the own animation (slide turns into a
200 ms fade). A new change completes the previous one first (its onShow/onDismiss fires). No GPU, a source that does not
compile, or no frame by the end: the page or dialog uses its own animation (website shader.md:315-320). Zero
size -> no shader. Only page and dialog nodes take it, else warning; ms default 350, negative -> 0
(core/core/props.rs:544-575). Web test: run of 5000 ms, turned back midway
(N/crates/nsh-platform-web/tests/shader-transition/App.test.tsx).

### 2.6 GPU view (N/crates/nsh-gpu/src/lib.rs, docs/dev/gpu-views.md)
- `gpu_view()` (core/element/host.rs:751); without renderer draws nothing, unknown renderer name draws nothing
  (core tests tree_1.rs:445, :521). Children go on top, corners clip. Props by name, any JSON value, removal = none
  (host.rs:2183-2200). Animated binding replaces a plain value of that name until unbound, with no app work per frame.
- Renderer (lib.rs:78-123): `prepare(context)` once the device is open; `set_prop(name, value?)` before the next frame;
  animated number defaults to set_prop, animated color to the string `#rrggbbaa`; `animating()` default false (then a
  frame only on prop, size, scale change or wake; else every display frame); `render(frame)`.
- Frame: 8-bit unorm, premultiplied sRGB, cleared first; size in pixels, size in points = pixels/scale; scale; time since
  the renderer was made; `emit(name, data)` reaches `on<Name>`; `on_gpu_done` (:347) dropped if the frame aborts.
  A new renderer for every mount (:424-440); registry by name (:455-463).
- Waker (:133-159): any thread; no-op once replaced or removed; if out of sight the frame waits (engine gpu test :1785).
- Failure: a panic in any method drops that renderer only, keeps its last frame, other views go on; a new renderer draws
  again; zero size clears the frame (engine gpu.rs:816-840; test :1905 covers Make, Prepare, SetProp, AnimatedNumber,
  AnimatedColor, Animating, Render, Drop, GpuDone).
- Device: one per surface, high performance, closed after 30 s with no user (engine gpu.rs:71). Web: asked once async,
  views wait; unavailable -> warn once "GPU views draw nothing on this page: ...", surface only when size > 0.
- Linux (LX/gpu.rs): frames read back into a premultiplied RGBA texture drawn clipped to the rounded box (:302-381);
  hidden when unmapped or scrolled away (:179-202); ticks only while wanted (:244-298). Test :418-470: 40x30 view shows
  red. Web (web/gpu-view-browser.test.mjs:118, :148): 200x100 box, red centre, unrounded corner white, green after a
  press; a renderer that starts animating gets frames; canvas is first child, size = device pixels times zoom (max 4),
  at least 1 px (nsh.js:6204-6262). Chromium flags `--headless --enable-unsafe-webgpu --enable-features=Vulkan`.
- The docs table says web has no animated props yet; the code has them (nsh-platform-web/src/gpu.rs:91-105). Follow code.

### 2.7 Shared events and refusal
`onReady` once per source, fill/effect only (core/core/props.rs:1069-1089). Driver refusing the pipeline: `onError`
"Shader pipeline refused" once per source revision, only if attached and listened, held while detached and sent on
return (:1039-1117). `shadersAvailable()` false with no GPU (NO_GPU in nsh). Compiled programs cached, cleared at 64
(:535-538). Lost web context: programs rebuilt on restore (nsh.js:7430 on).

### 2.8 Other platforms (from docs/dev/shaders.md:222-441; sources not read line by line)
macOS/iOS Metal, pictures by `renderInContext`, iOS dialogs lie outside screen effects. Windows HLSL, offscreen plus
read back (nsh-platform-windows/src/shader.rs:87-230: D3D11 fence). Android GLES 3, API 29+, Android 9 shows children as
they are. None can be run on this machine.

## 3. Form in our library

### 3.1 `shader/` (new, pure Blood; shared with the dependency)
Parse, check, reflect, pack, emit GLSL ES 3.00; no FFI. Cite nsh, port its tests.
```
pub struct Program { pub vs: str, pub fs: str, pub slots: Vec<Slot>, pub size: u32, pub pictures: u8, pub animated: bool }
pub struct Error { pub line: u32, pub column: u32, pub message: str }
pub fn compile(source: str) -> Program fails { Error }
pub fn crossfade() -> str
```
The app holds sources as constants and the core compiles once per source (cache bounded at 64, as nsh). A
`blood test` in the app can call `compile` on each: that is the "check before it runs".

### 3.2 Effects, backdrop, transitions: core, not element
An element has no children, so these cannot be elements. They are a property of an ordinary box, like the backdrop look
(core track; report as core_changes):
```
pub fn shader_effect<Msg>(mut v: View<Msg>, key: str, o: shader.EffectOptions, move s: Style, body: (mut View<Msg>) -> ())
pub fn shader_transition<Msg>(mut v, key, value: u64, o: shader.TransitionOptions, move s, body)
pub fn screen_effect<Msg>(mut v, key, o)            // draws over the root, no space
pub fn screen_transition<Msg>(mut v, key, value: u64, o)
pub struct TransitionOptions { pub source: str = "", pub uniforms: Vec<Uniform> = [], pub ms: f64 = 300.0,
                               pub fallback: Fallback = .Fade, pub overflow: f64 = 0.0 }
```
Neighbour: `View.canvas(key, style, drawing, rev)` (T/native/view.blood:737) for a payload plus revision, and
`View.element` (W/) for options struct and `told_by` events (`ready`, `error` with line). `value: u64`; callers hash
their own key (number or text).
Core keeps: which value was shown, the run (start, length, reverse; same arithmetic as 2.5), the reduced-motion rule,
the latest screen effect, one-time ready/error. Core does NOT need to know whether pictures changed: hosts compare.
Bytes to hosts (suggested): `OP_PROGRAM(id, vs, fs, slots)` sent once per program; `OP_SHADER(node, program, role,
uniform words, overflow, progress)`, with program 0 = none; `OP_SHADER_RUN(node, ms, reverse)` placed before the child
ops of that update (order 2.5 step 2). Back: event ready / refused(program). Animated progress and uniforms go the way
the motion package binds values; T/ has no bound values in node.blood or wire.blood yet (only keyframes, wire.blood:245).
Pages and dialogs: add `transition_shader: shader.Nav` (source, uniforms, ms = 350) to the stack's page options and
T/base/dialog.blood `DialogOptions`; when set and motion not reduced, the base component leaves out its own
transition/transform and marks the node; the core runs it. Departing pages must stay mounted for `ms`, as
presence.blood `stay` already does for exits.

### 3.3 GPU view: an element, no core change once the element core lands
`gpu/` (new): Blood wrapper over `native.element("bn/gpu")`, hosts in `desktop/host/gtk_gpu.c` and `web/js/gpu.js`.
```
pub struct GpuOptions { pub renderer: str, pub props: native.Data = native.data(), pub label: str = "" }
pub fn gpu_view<Msg>(mut v: View<Msg>, key: str, o: GpuOptions, move s: Style) -> Option<GpuEvent { name, data }>
```
Caveat: `View.told_by` asks by one name, so "any event" needs either one `emit` name carrying the real name as a field,
or the caller asks per name. Props = element attrs (Number, Text, Color, List; no nested objects beyond what Value has).
Renderer table in C, next to bn_element.h (`desktop/host/bn_gpu.h`), for Linux:
```
typedef struct { const char *name; void *(*make)(BnGpu *);  /* new state per mount */
  void (*prepare)(void *); void (*set)(void *, const char *, BnValue); int (*animating)(void *);
  void (*render)(void *, const BnGpuFrame *); void (*gone)(void *); } BnGpuRenderer;
void bn_add_gpu_renderer(const BnGpuRenderer *);  void bn_gpu_wake(uint64_t ticket); /* any thread, stale = no-op */
void bn_gpu_emit(BnGpu *, BnTell);  void bn_gpu_done(BnGpu *, void (*)(void *), void *);
```
"Device and surface" = the current GL ES context plus the bound framebuffer and its pixel size and scale. GtkGLArea is
the surface (it composites into GTK itself; readback is allowed but not needed). Children on top: GtkGLArea is a normal
widget; the wrapper is a `v.open` box holding the element absolutely filled and then the app's children. Corners: the
element host already clips to the node's corners (bn_element.h comment). Web: same table in JS
(`blood.addGpuRenderer(name, {make, prepare, set, animating, render, gone})`), device/context = WebGPU if the renderer
asks, else WebGL 2.
"Failing renderer stops alone": C cannot catch a crash. Possible: `render` returns non-zero or GL reports an error ->
call `gone`, keep last image, warn once; web wraps each call in try/catch. Say so in the report.

## 4. Tests worth having

Core/Blood (headless):
- nsh-engine/tests/engine/shader.rs:254: effect with overflow 8 -> role, progress slot, picture op again when text changes.
- :303: first value nothing; change -> start before child ops; crossfade without source; 250 ms kept.
- :345: a, b, a mid-run -> reverse [false,true,false]. After the run ended: all forward.
- :376: page and dialog transition 400 ms. :433 renderScale only on fills; :469 frameRate only fills, 0 -> off.
- :60 uniforms packed; :92 refusal only for current source; :167 refusal of a detached view sent once on return.
- core/shader.rs:1516-1738: offsets {start 0, end 16, speed 28, stops 32, count 96, size 112}; errors carry line 2;
  storage, own entry point, mat2x2 refused; two bad uniforms -> two warnings, others set.
- tests/components.rs:8490: ready once. :8683 availability.
Linux host (checks/, Xvfb, software GL):
- LX/shader.rs:1334, :1347, :1365 screen effect removed/replaced; :1416 device pixels; :1437 one child picture;
  :1472 backdrop without widgets above; :1524 no GL -> children; :1647, :1676 collapse and expand.
- LX/gpu.rs:418: red renderer, 40x30, pixel red. nsh-gpu engine :1812 slow renderer does not block UI (only if threaded).
Web: gpu-view-browser.test.mjs:118, :148 as above; shader-transition run and turn-around.
Attacks: source empty, 64 KiB, 64 KiB+1; uniforms 4097 bytes; NaN/inf progress, duration, overflow (1e9), size 0x0 and
100000; value changed every frame; removed, reparented or collapsed mid-run; effect in effect (16 deep); two screen
effects, remove the older; right-to-left page going back (from/to must not mirror the shader); window closed during a run;
renderer: name "", unknown, removed during its own `render`, wake after removal from another thread, emit from `gone`,
prop flood, scrolled out while animating (no frames), back in (one frame), scale 1.25.

## 5. Order of work (each lands alone)

0. Needs: element core in trunk; motion packages (bound values); `shaders: linux and web` (compile, fill, ready/error,
   GL plumbing). If that is not landed, this builder either does it or stops at step 1.
1. `gpu/` on GTK (GtkGLArea, C table) plus one example renderer and a check. Depends only on the element core.
2. `gpu/` on web (needs web element hosting).
3. `ShaderEffect` (content picture), GTK then web. GTK: render the children's GSK node to a texture
   (`gsk_renderer_render_texture` on the widget's native renderer), upload, draw (LX/shader.rs:629-696 is the recipe).
   With `GSK_RENDERER=cairo`, as checks/ force, this still yields a texture (unverified).
4. `ScreenEffect`, then backdrop (after-paint capture).
5. `ShaderTransition` and `ScreenTransition`; then pages and dialogs.
6. Guide page: platform table, what falls back to what.

Not possible or not verifiable here: Metal, Direct3D, Android GLES (no toolchains or devices): leave those hosts
ignoring the ops, which gives nsh's fallback for effects (children as is) but NOT a fade for transitions unless the
core or host adds one with plain opacity (nsh's fade is itself a shader; "fade where shaders are missing" is a package
requirement, so do it in the core with opacity, as the base components do). Real GPU speed. WebGPU in headless Chromium
(try the flags above; unverified). Software GL under Xvfb for GtkGLArea (llvmpipe; unverified). Terminal host: no
shaders, children plain.

## 6. Questions for the builder to settle

1. Dialect: nsh's (`Uniforms`, `nsh.`, `sample_*`) or B/pkg/shader's (`Params`, `frame.`)? A port should keep nsh's;
   that means our own parser or a change to B's package, plus a GLSL emitter. Full WGSL (nsh uses naga) is out of reach:
   which subset (at least structs, arrays of vec4f, mat, texture sampling through `sample_*` only)?
2. Who writes the app's renderer: C/JS (above), or Blood calling GL through `extern service` with `@c_fn` callbacks
   (B/docs/guide/ffi.md:19-24)? Blood cannot store closures, so a Blood renderer means state kept behind a pointer.
3. "Device and surface" for Linux is GL, not wgpu: renderers are not portable to web WebGPU. Accept two languages?
4. "A fade where shaders are missing": for element transitions nsh shows the new children at once without a GPU
   (docs/dev/shaders.md:395-397); only pages and dialogs fall back to their own animation. Decide as in section 5.
5. nsh reads frames back on Linux; GtkGLArea needs no readback. Package allows readback; prefer GtkGLArea.
