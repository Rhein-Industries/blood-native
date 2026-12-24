# Building plan: shaders: linux and web

Package (package.py, wave 6): "A view drawn by a WGSL function, as an optional package on the native element."
Paths. `S` = /tmp/claude-0/s/582132403189/scratchpad. `T` = S/read (our tree). `N` = S/nsh/src/crates.
`E` = S/wt/w-core-looks-texts-pictures-native-element (native element, HEAD 193304c, NOT landed, has uncommitted
host edits, so E line numbers may move). `B` = S/blood-src/pkg/shader.
Out of scope (package "shaders everywhere and gpu views"): ShaderEffect, ShaderTransition, ScreenEffect, pictures,
progress, maxSampleOffset, Metal/HLSL, GPU view. Do not build them, but do not block them.
Nothing was compiled or run for this plan. "(unverified)" marks what I did not open or could not check.

## 0. Read this first: four things that are not as the package line says

1. Blood's `shader` package cannot be used "as is". It emits WGSL and MSL only (B/msl.blood:74), no GLSL anywhere.
   Its contract is different: `shade(uv, px)` (B/wgsl.blood:574ff), only `struct Params` and `frame`, no arrays or
   other structs. Its `Prog` arenas are `priv` (B/wgsl.blood:301ff), so a GLSL emitter cannot live outside it.
2. nsh on Linux does not use GtkGLArea. It renders with wgpu into a texture and appends that in snapshot
   (N/nsh-platform-linux/src/shader.rs:599-617). GtkGLArea is our choice, not a port.
3. `onError` in nsh has no line or column. Line and column belong to compiling (`ShaderError`, N/nsh-core/src/shader.rs:468);
   `on_error` is only "the device refused the pipeline", message `Shader pipeline refused`
   (N/nsh-core/src/core/props.rs:1039-1063).
4. Blood already has a package called `shader`; ours needs another name. Below: `shaders`.

## 1. What we have now

No feature of the package is in the trunk. `grep -ri shader T` finds only a language list in packages/markup and
Android Java. There is no packages/shader, no `shader/`, and `T/native/element.blood` does not exist.

| Needed | Where | State |
|---|---|---|
| Native element: `element(name)`, `.with/.number/.text/.color`, `View.element`, `View.told_by`, `Cx.tell` | E/native/element.blood:84-128 | branch only; land.log 20:58 "conflict with the trunk" |
| `Kind.Native` (wire 7), content = name; only changed attrs are sent | E/native/node.blood:19,179; wire.blood:42; element.blood:136-145 | branch only |
| GTK host side: class table, `make/set/command/focus/placed/end` | E/desktop/host/bn_element.h, element.c | branch and uncommitted |
| Rig stand-in: `ElementKind`, `StandIn`, `Rig.knows/element/element_tells` | E/packages/rig/elements.blood:13-75 | branch only |
| Web element registry | none; T/web/js/view.js has no Native case | planned by "web: looks and own elements" (S/briefs/web-looks-and-own-elements.md, `run(.., {elements})`) |
| Motion package | T/packages/animate (nothing depends on it) | exists |
| Core bindings `v.bind(key, .Attr(name), ..)` | S/briefs/core-motion.md:225-226 | planned, not landed |
| Availability fact in `Env` | T/native/surroundings.blood: capability bits end at `CAN_STICK = 256` (:124) | none |
| GL build inputs on this machine | /usr/include/epoxy/gl.h, GLES3/gl3.h, libepoxy.so, mesa dri, GTK 4.14.5 | present |

## 2. How nsh behaves

### 2.1 Source contract and compile (N/nsh-core/src/shader.rs)
- App writes `fn shade(uv: vec2f) -> vec4f`. uv 0..1 over the box, y down. Returns straight (not premultiplied) sRGB.
- Limits: source <= 64*1024 bytes (:76), `Uniforms` <= 4096 bytes (:79).
- Built-ins (:89-101): `nsh: Nsh { size: vec2f, time: f32, scale: f32, progress: f32, @size(12) overflow: f32 }`,
  32 bytes, binding 0. `uniforms: Uniforms` at binding 1, only if the source declares the struct (:145).
  For this package `progress` = 0, `overflow` = 0. Words: w, h, time, scale, progress, overflow, 0, 0 (:181ff).
- Wrapper (:148-178): one triangle; `corner = (f32((i<<1)&2), f32(i&2))`, `pos = (corner.x*2-1, 1-corner.y*2)`,
  `uv = corner` (plus overflow growth). Fragment: `c = clamp(shade(uv), 0, 1); return (c.rgb*c.a, c.a)`.
- The app's source goes FIRST so that error lines are its own (:681-706).
- Check order and messages (compile :681, check :864):
  1. `a shader's source is at most 65536 bytes; this one has N`
  2. `a shader declares no entry points (`name`): NSH calls `fn shade(uv: vec2f) -> vec4f``
  3. any module variable but `var<private>`: `` `x`: a shader's globals are `var<private>`; its inputs are `nsh` and `uniforms` ``
  4. no shade: `a shader defines `fn shade(uv: vec2f) -> vec4f`, the color of each point of its box`
  5. bad signature: `` `shade` takes the point's `uv: vec2f` and returns its color, a `vec4f` ``; also "`Uniforms` is a struct"
  6. `` `Uniforms` takes N bytes; at most 4096 ``; bad member: `` uniform `name`: uniforms are `f32`, `i32`, `u32`, `vec2f`,
     `vec3f`, `vec4f` or `array<vec4f, N>` `` (reflect :934ff). Block size rounds up to 16.
  Whether `struct Uniforms` exists ignores `//` and nested `/* */` comments (:791ff).
- Error: `{message, line, column}`; line and column 1-based, 0 = none, column counts BYTES; shown `line:column: message`.
- "Animated" = some function reads `nsh.time`. Only then does it redraw by itself.
- Equality of shaders is equality of source; compiled once; views share it. Core cache is cleared at 64 entries
  (docs/dev/shaders.md, not checked in code).
- GLSL: ES 3.00, no coordinate flip, bounds checks "restrict" (indices are clamped, never trapping).

### 2.2 Uniforms (N/nsh-core/src/shader.rs:512-560, :1200-1380; website/elements/shader.md:93-131)
| WGSL | Accepted | Packing |
|---|---|---|
| f32 | number, animated | bits |
| i32 | number, animated | toward zero |
| u32 | number, animated | max(0), toward zero |
| vec2f | 2 numbers/animated | |
| vec3f | 3 numbers, color (rgb), animated color | color channel c/255, sRGB, no linearising |
| vec4f | 4 numbers, color (with alpha), animated color | |
| array<vec4f,N> | list of up to N colors or 4-number lists | element i at word 4*i; missing = 0; more than N refused |

- Members not given are zero. A vector list of the wrong length is refused, not padded.
- Warnings (the other uniforms still apply): `` uniform `x`: the shader declares no `struct Uniforms` `` ;
  `` uniform `x`: `struct Uniforms` has no such member `` ; `` uniform `x` is a `T`: it takes E `` where E is
  "a number or an animated value" / "2 numbers" / "3 numbers or a color" / "4 numbers or a color" /
  "a list of colors or of 4 numbers" / "at most as many items as the array has".
- A dead animated value reads as 0 (element/host.rs:619-655).
- Animated values are written by the platform each frame without the app running; a new declaration with the same
  program and slots keeps the current animated words (engine `set_layer`, N/nsh-engine/src/shader.rs:1122).

### 2.3 Time, frames, size
- Props: `source`, `uniforms`, `paused` (element/host.rs:657), `renderScale` (:693), `frameRate` (:700). Fill only for the last two.
- Time: seconds since the shader appeared. `paused` stops the clock (the value is kept, then continues); uniform and
  size changes still draw a paused shader. Clock: N/nsh-engine/src/shader.rs:1027-1062. It is wall time while running,
  so time goes on while the view is out of sight (read from the formula, not tested).
- Redraw only when something shown changed: fixed uniforms draw once; a time reader draws every display frame
  while visible; at most one draw per display frame.
- `frameRate`: positive finite only, else display rate (style.rs:3619-3621). Limits only time-driven frames; uniform,
  size and source changes draw at once. Algorithm (engine :1044-1062, web nsh.js:7204ff), copy exactly:
  `due = time + 1e-9 >= next`; on submit `step = 1/hz; if changed || time >= next+step: next = time; next += step`.
  No catch-up burst. 144 Hz display at 60 alternates 2 and 3 ticks.
- `renderScale`: default 1; clamped to (tiny, 1]; NaN -> 1. `nsh.size` stays in points, `nsh.scale` is rendered pixels
  per point. The small frame is stretched (linear) over the box; children stay full resolution.
- Pixels (engine :1839-1862): box 0 in either side -> nothing drawn. `s = max(0,displayScale)*renderScale`; if
  `max(w,h)*s > 4096` (shader_frame.rs:7) then `s *= 4096/side`; each side `round(n*s)`, and at least 1 if renderScale < 1.
  Uploaded `scale` = pixel width / box width.
- Web: `ratio = dpr * min(4, zoom) * renderScale` (nsh.js:7568ff).

### 2.4 Box, children, corners, events
- The shader fills the box like a background: over backgroundColor, under the children, inside borderRadius.
  The view's size comes from its style or its children (website/elements/shader.md:216-231).
- `onReady`: once per source, when its first frame was drawn. Never for a refused source, an empty box or no support.
  Uniform changes do not repeat it; a new source does. Not repeated for a listener added later.
- `onError`: once per source, only for a device refusal; uniform changes do not repeat; a late refusal of a replaced
  source is dropped (a -> b -> a counts anew); off-tree views hear it when they return (props.rs:1048-1052).
  Not for compile errors, not for "no shader support". It does not change `shadersAvailable()`.
- Compile error: log warning `the shader of node 12: 2:1: ...`; the view shows background and children.
- `shadersAvailable()`: true at start and headless; false for good after the first mount on a machine without GPU/WebGL 2;
  false in a terminal and in builds without the feature (platform.rs:629-635). Apps use it to draw a fallback.

### 2.5 Platform details worth keeping
- Web (nsh-platform-web/web/nsh.js): ONE shared WebGL2 context on an OffscreenCanvas
  `{premultipliedAlpha:true, antialias:false, preserveDrawingBuffer:false}` (:7342), copied into each view's 2D canvas.
  Shared canvas grows to the largest view, shrinks after 1000 ms (:7386). Programs cached by source key; compile/link
  log goes to console.warn; a lost context is not a refusal (:7472). Viewport and scissor
  `(0, canvas.height-ph, pw, ph)`, blend off, clear, `drawArrays(TRIANGLES,0,3)` (:7568ff). Offscreen views
  (IntersectionObserver) are not drawn. Uniform blocks bound at 0 (built-ins) and 1. No WebGL 2: warn once,
  `shadersAvailable` false. Canvas CSS: `pointer-events:none; border-radius:inherit` (:548-556).
  Engine steps animations first, then shaders draw once (:3434-3500).
- Linux: a tick callback per view only while a frame is wanted; out of sight stops ticking until revealed
  (shader.rs:410, :448, :515); scale is the fractional surface scale (:440); no GPU -> background and children.

## 3. Our form

### 3.1 Layout of the package
- `shaders/` (package `shaders`, portable, no FFI): compile, types, the view function. Add to T/workspace.blood members.
- `shaders/gtk/` (package `shaders_gtk`, FFI): C element with GtkGLArea and one Blood function that adds it. Separate
  so that a web build never imports the C symbol (pattern: `web` and `web/html` in workspace.blood).
- `shaders/web/shader.js`: the element factory. An ES module the app passes to `run()`.
Element name on both: `shaders/view` (`bn/` names are refused to apps in the web registry plan).

### 3.2 Public Blood surface (suggested)
```
pub struct Error { pub message: str, pub line: u64, pub column: u64 }
pub struct Shader { priv source: str, priv vertex: str, priv fragment: str, priv layout: str, pub animated: bool }
pub fn compile(source: str) -> Shader fails { Error }           // app keeps the result in State

pub enum Uniform { Number(f64), Vec(Vec<f64>), Color(style.Color), List(Vec<Uniform>) }
pub struct Options { pub paused: bool = false, pub frame_rate: f64 = 0.0, pub render_scale: f64 = 1.0, pub label: str = "" }

pub fn view<Msg>(mut v: native.View<Msg>, key: str, shader: Shader, move s: style.Style,
    move uniforms: Vec<(str, Uniform)> = [], move options: Options = Options {},
    body: (mut native.View<Msg>) -> ()) -> u64                  // id of the element node
pub fn ready<Msg>(mut v, id, shader) -> bool                    // v.told_by(id, "ready")
pub fn refused<Msg>(mut v, id, shader) -> bool                  // v.told_by(id, "error")
```
Neighbours: `View.element` / `View.told_by` (E/native/element.blood:108-122); `View.view(key, s, body)`
(E/native/view.blood:670). Whether a defaulted parameter may stand before a closure: unverified; if not, give
`view` (no children) and `open` (with `body`). `@derive(Eq)` only; there is no derive for Clone.

### 3.3 How `view` declares it
`View.open` cannot make a `.Native` node (kind is View or Scroll, E/native/view.blood:642-644) and `View.element`
takes no `wants`. So:
1. `v.view(key, s)`: the app's box with its background, radius and children.
2. First child: `v.add("surface", .Native, style.new().fill() with the same radius, .Native(e), native.NO_POINTER)`
   (`View.add` view.blood:487; `Style.fill` = absolute + inset 0, T/packages/style/layout_builders.blood:352).
3. `body(mut v)`.
`NO_POINTER` is essential: a press on an element view is the view's own and sends no press (bn_element.h:94), so
without it a shader card could not be clicked. GTK honours it with `can_target FALSE` (E/desktop/host/gtk_view.c:703).
To verify: that the web host turns NO_POINTER into `pointer-events:none` for a Native node; that hosts paint the
absolute first child under in-flow siblings; that `v.add` with `.Native` may be called from outside `native`.
An absolute fill covers the padding box: with a border, the shader is inside it. The surface does not take focus.

### 3.4 What goes through the byte stream (element attributes; no new ops, no wire change)
| attr | value | meaning |
|---|---|---|
| `key` | text | hash of source; host caches programs by it and echoes it in events |
| `vs`, `fs` | text | GLSL ES 3.00 |
| `layout` | text | `name:kind:word[:count];...` plus block size |
| `u.<name>` | Number / List / Color | one per uniform; unset (None) = zero |
| `animated`, `paused` | flag | |
| `rate`, `scale` | number | frame rate (0 = display), render scale |

One attribute per uniform so that motion can bind one (`.Attr("u.speed")`). Hosts place numbers at the word offsets
(about 30 lines in C and in JS). Sets arrive in no order (bn_element.h:36-37): store them and apply at the next draw.
Events back: `ready` and `error`, each with `key`; the Blood side drops events whose key is not the current one.
"Once per key" is kept in the host.
In the core/app: compile, type checking, uniform warnings (print once per shader and name, not every draw), text of
attributes. In the host: clock, frame limit, pixel size, visibility, GL.
Compare cost: `vs`/`fs` are compared every update; no translation may happen in `draw`.

### 3.5 The translator (largest piece)
Write our own WGSL -> GLSL ES 3.00 in `shaders/`, keeping nsh's contract. Start from a copy of B (MIT licence;
keep the notice): wgsl.blood (615 lines: `lex` :68, `Error` :11, `index_module` :490) and wgsl/parser.blood (616:
`parse_type` :97), then add `struct Uniforms`, user structs, `array<vec4f,N>` and indexing, `var<private>`, the
`nsh`/`uniforms` globals, and columns (tokens carry byte offsets, so column = offset - line start + 1).
B/msl.blood (1816 lines) is the model for the emitter. Say in the README which WGSL is in the subset; everything
else must be a compile error with a place, never bad GLSL.
GLSL traps to handle: names reserved in GLSL (`input`, `output`, `filter`, `sample`, `texture`, anything with `__` or
`gl_`) need renaming; `%` on floats; `select` argument order; `mix/step` overloads with scalar+vector; integer
division by zero; implicit conversions absent; `bitcast` -> `uintBitsToFloat`/`floatBitsToUint`/`uint(int)`;
functions used before declared need prototypes; uniform block `std140` offsets must equal ours (vec3 aligns 16,
a following f32 packs at +12).
Emit fixed block names (`Nsh_block`, `Uniforms_block`) so hosts need no reflection.

### 3.6 Motion, pause, availability
- With core bindings landed: the package accepts bindings (suggested `Uniform.Bound(channel)`) and calls `v.bind` on
  its surface node's key with `.Attr("u.name")`; the app cannot reach that key itself. Without bindings an app passes
  `v.value(..)` as a Number and pays one tree per frame (correct, not the feature). Binding API names are from the
  motion brief and may differ.
- Vector and color bindings: depends on whether a bound Attr can carry a list or color (unverified).
- "Whether shaders draw": `shaders.available(env)` = false in a terminal and on systems with no host here; hosts that
  fail to get GL tell `unavailable`, after which the package must remember it for the whole app. Either the app keeps
  a `shaders.Support` value in State and hands it in, or core gets a capability bit (next free; the motion plan wants
  512 for CAN_MOTION). See questions. Without a host for the name the box stays empty with one warning
  (E/desktop/host/element.c `say_missing`), so background and children show by themselves.

### 3.7 GTK host (`shaders/gtk`)
- `BnElementClass{name, make, set, placed, end}`; `make` returns a GtkGLArea; add with `bn_add_element` before `run`
  (bn_element.h:1-19). Events through `bn_element_tell` with `BnTell` (E/desktop/host/bn_wire.h ~:704-761).
- `gtk_gl_area_set_allowed_apis(GDK_GL_API_GLES)` (GTK >= 4.12; here 4.14.5) so `#version 300 es` compiles
  (unverified on llvmpipe). If only desktop GL is given, treat as unavailable or emit `#version 330`; decide once.
- `gtk_gl_area_set_auto_render(FALSE)`; queue_render when dirty; `gtk_widget_add_tick_callback` only while a frame
  is wanted; stop when `placed` reports seen size 0, restart when it does not. Programs cache by `key` per GL context
  (each area has its own context; share-group behaviour unverified).
- render_scale < 1 and the 4096 cap: draw into an own FBO at the computed size and `glBlitFramebuffer` linear.
- Output premultiplied; GtkGLArea compositing with alpha (unverified, check a half-transparent shader on a colored box).
- GTK scale is integer in `placed` (gtk_get_scale_factor); fractional scale is not matched.
- unrealize: drop GL objects; realize again: rebuild. `gtk_gl_area_get_error` -> `unavailable`.
- Build: package.blood `ffi` like T/system/package.blood (symbols, linux c_sources, c_flags with gtk include paths,
  libs incl. `epoxy`). How this package finds desktop/host/bn_element.h (include_dirs outside the package): unverified.

### 3.8 Web element (`shaders/web/shader.js`)
Factory in the registry's shape `{element, set, placed, end}` (S/briefs/web-looks-and-own-elements.md). `element` is a
canvas; one module-level WebGL2 context as in 2.5; IntersectionObserver for visibility; one rAF loop for all views;
`webglcontextlost/restored`; `ctx.tell`. The element must get the node's corner radius (registry plan cuts to corners;
unverified). `web/build.sh` copies only web/js/*.js, so say in the README how the app serves shader.js.

### 3.9 Check before running (feature f)
nsh's `nsh check` reads literal and const strings in JSX (N/nsh-cli/src/check.rs:301-323, `invalid WGSL shader: ..`,
severity warning, code `nsh-invalid-shader`). Ours: `compile` is pure, so the check is a test
`test "shaders compile" { shaders.compile(SOURCE)? }`; show this in the README. No source scanner.

## 4. Tests

nsh tests to port (N/):
- nsh-core/src/shader.rs:1517 struct {start vec4f, end vec3f, speed f32, stops array<vec4f,4>, count i32} -> offsets 0,16,28,32,96, size 112, animated.
- :1541 reads only `nsh.size` -> not animated; commented-out `struct Uniforms` -> no uniforms.
- :1553 built-ins block is 32 bytes. :1577 an app's own `@binding(7) var nsh_extra` texture is refused by name; reading `nsh_content` compiles (pictures are not ours yet).
- :1625 an error on line 2 reports line 2.
- :1641 storage var `data` refused at line 1; entry point refused; 65537 spaces -> "at most"; `mat2x2f` member -> "uniform `m`".
- :1668 color 0xff000080 -> [1,0,0,128/255]; speed 0.5 at word 7; stops words 8..15; count at word 24 = 1; unknown name and color-for-f32 -> 2 warnings; animated vec3 -> slot word 4 rgb.
- :1713 vertex starts `#version 300 es`. :1730 a shader reading no built-ins still names their block.
- nsh-engine/tests/engine/shader.rs:60 struct {level f32, tint vec4f, center vec2f, glow f32} -> 12 words, offsets 0, 4..7, 8..9, 10; same revision after uniform change.
- :92, :167 refusal only for the current source, once, also after detach. :228 non-compiling draws nothing.
- :433 render_scale follows a signal. :469 frame_rate 30 -> 0 means none, same program.
- nsh-platform-web/web/nsh.test.mjs:4598 box 100x50, dpr 2, 1.5 s kept -> built-ins [100,50,1.5,2,0,0,0,0].
- :4703 values set before mount are applied. :4761 refusal reported once; lost context not reported. :4874 context loss/restore.
- :5472 one buffer per built-ins. :5534 canvases 100x50 and 300x200 grow once, shrink after 1 s.
- :5567 144 Hz ticks with frameRate 60 -> 60 draws/s; after a long gap 1 draw; uniform and resize draw at once; pause stops.

Ours to add (rig): attributes of the surface node; unchanged uniforms send nothing; removed uniform sends None;
`ready` with a stale key ignored; a press on a shader box with `on press` still arrives; children receive presses.
Attacks: empty source; source of 64 KiB exactly and +1; 4 KiB+ uniforms; `array<vec4f,0>` and huge N; nesting beyond
the parser's depth limit; recursion (must be refused, GLSL forbids it); index out of range (clamped); NaN/inf/1e300
uniform into i32/u32 (clamp in Blood and in C: the C cast is undefined, Blood may trap); box 0x0, 1x1, 100000 wide;
100 views sharing one program; source swapped every frame; view removed during its first frame and during `ready`;
identifiers colliding with GLSL reserved words; a comment containing `*/` nests; non-ASCII before an error (column in bytes);
right-to-left layout does NOT mirror uv (unverified in nsh: no mirroring code seen in the files read).

## 5. Order of work (each step lands alone)
1. `shaders.compile`: front end, checks, messages, uniform layout and packing types. Pure Blood tests. Needs nothing.
2. GLSL ES emitter with golden-output tests. Validate output in step 5's browser (no glslangValidator on this machine).
3. `view`/`open`, attributes, events, rig tests. Needs native element in trunk.
4. GTK element + example app. Needs the native element's GTK hosting.
5. Web element + browser check. Needs the web element registry. Chromium is at /opt/pw-browsers; WebGL2 headless
   there probably needs SwiftShader flags (unverified).
6. Motion bindings and availability, after core bindings land.
7. README: contract, subset, fallback pattern, test pattern.

Not possible or not provable here: real GPU behaviour, driver refusals (only by forcing a bad program), frame pacing on
a real display, fractional scaling, hybrid-GPU/Wayland behaviour of GtkGLArea, Safari and Firefox. Software GL (llvmpipe
under Xvfb, SwiftShader in Chromium) can check pixels of simple shaders (solid, uv gradient, alpha on a colored box).
Windows, Apple, Android, terminal: no host from this package; the box is empty there.
