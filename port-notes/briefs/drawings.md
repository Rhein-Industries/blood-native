# Building plan: drawings

Paths: ours relative to the read copy of the tree; "nsh:" relative to nsh's `src`. `[unverified]` = read about or inferred, not proven. Nothing was compiled or run for this plan. Line numbers were taken from the read copy and may have moved by a few lines.

## 1. What we have, and the six features

The drawing type, `packages/draw/draw.blood` (92 lines; deps layout, style only):
- `PathOp` :6 (Move, Line, Quad, Cubic, Arc, ArcTo, Ellipse, Rect, RoundRect, Close), `FillRule` :19, `AlignX` :22 (Start, Center, End), `BaseY` :23 (Alphabetic, Top, Middle, Bottom), `Paint` :30 (Color, Linear, Radial, Conic with `style.Stop`), `Matrix` :37, `Op` :39 (every canvas operation except setTransform/resetTransform).
- `Mark { label, role: str = "img", frame, selected }` :74, `Drawing { ops, marks }` :76.
- Methods :78-92: new, push, fill_color, stroke_color, begin, move_to, line_to, close, fill, stroke, fill_rect, text. Everything else goes through `push`.

Around it:
- Wire: `native/wire.blood:484` `Out.drawing` (ops numbered in the order of `draw.Op`, path ops 40-49). Marks are not sent.
- Node: `native/node.blood:179` `Canvas { drawing, rev }`; `Content.same` :184-195 compares `rev` only. `native/view.blood:737` `View.canvas`.
- Hosts replay: `desktop/host/gtk_canvas.c:374` `bn_canvas_paint(cr, in, pango, ink)`, called from `gtk_view.c:339`; `web/js/canvas.js`, Android `Drawing.java`, `win32_canvas.c`, `appkit_canvas.m`, `console/canvas.blood:236`.
- SVG path data: `packages/images/path.blood:8` `path(d) -> Vec<draw.PathOp>` (whole grammar, arcs to cubics at :189), `ellipse` :235, `polyline` :249, `path_data` :258, `path_bounds` :281. Users: `images/svg.blood:553-600`, no other package found by grep.
- Marks are filled by plot (`packages/plot/paint.blood:603-613`, called :705) and termview (`packages/termview/paint.blood:188-195`). Kept through `native/effects.blood:59-61`. Dropped by `native/zoom.blood:123` `enlarged` (used at `wire.blood:703`). NOTHING reads them: no node, no host, no rig function.

| feature | state |
|---|---|
| 1 methods for every operation | partial: 12 methods |
| 2 SVG path data in the drawing package | code exists, but in `images` |
| 3 point in path / on stroke | missing (only CSS clip polygons; `plot/hover.blood` picks by its own geometry) |
| 4 numbers moved without resending | missing; no engine yet (core:motion) |
| 5 named parts | types and producers only; nothing reaches readers or tests |
| 6 off screen to PNG, chart export | missing |

The audit entry that says Android's `Marks` uses drawing marks is wrong: that class in `mobile/android/.../AppView.java` saves scroll places.

## 2. and 3. Per feature: what nsh does, and our form

### 2.1 Methods

nsh's painter (`nsh:crates/nsh-core/src/element/host.rs`, from about :2339): save, restore, translate, scale, rotate, transform, set_transform :2514, reset_transform, begin_path, move_to, line_to, quadratic_curve_to, bezier_curve_to, arc (+ arc_counterclockwise), arc_to, ellipse, rect, round_rect (+ per corner), close_path, fill (+ rule, + given path, + SVG string), stroke (+ path, + SVG), clip (+ rule, + path), fill_rect, stroke_rect, clear_rect, fill_color, stroke_color, fill_style, stroke_style, line_width :2844, line_cap, line_join, miter_limit :2861, line_dash :2866, line_dash_offset, global_alpha :2878, composite, shadow :2889, font, text_align, text_baseline, fill_text, stroke_text (+ max width), draw_image :2983, draw_image_part.

Rules nsh applies to bad values:
- line width <= 0 or non-finite: ignored (`nsh:crates/nsh-platform-linux/src/canvas.rs:1639-1645`). Ours clamps to 0..1e4 (`gtk_canvas.c:434`).
- alpha outside 0..1: ignored (:1651-1655). Ours clamps (`gtk_canvas.c:447`).
- miter limit: at least 1 (`host.rs:2861-2862`). Ours clamps 1..100 (`gtk_canvas.c:437`).
- dash with any negative or non-finite entry: whole call ignored; odd count: list repeated (`nsh:crates/nsh-core/src/js/canvas.rs:389-411`). Ours turns negatives into 0 (`gtk_canvas.c:438`).
- gradient stop: offset clamped 0..1, inserted after stops with an equal offset (`canvas.rs:251-256`).
- initial state: fill and stroke BLACK, width 1, butt, miter, limit 10, no dash, alpha 1, source-over, no shadow, align start, baseline alphabetic (`platform-linux/src/canvas.rs:1455-1480`); font 10px sans-serif. Ours starts fill/stroke with the view's text color (`gtk_canvas.c:374` `ink`) and font size 16 when <= 0 (:285-322). Keep ours; document it.
- setTransform is relative to the VIEW's transform, not the device; a non-invertible result draws nothing until setTransform or restore (`platform-linux/src/canvas.rs:1584-1592`).
- arc sweep: clockwise, `end - start >= TAU` gives a full turn, else `(end-start) mod TAU` (positive); counterclockwise mirrored, negative (`canvas.rs:1304-1315`).
- roundRect radii: all scaled by one factor when two on a side overlap; negative width/height is the box drawn the other way (`canvas.rs:1317-1340`). From script 1..4 radii follow CSS order.
- text: empty skipped; align center -w/2, end -w (no right-to-left flip on Linux); baseline top = ascent, hanging = 0.8 ascent, middle = (ascent-descent)/2, ideographic/bottom = -descent; max_width squeezes, <= 0 draws nothing (`platform-linux/src/canvas.rs:2081-2110`).
- images: an empty URI is dropped; `@2x`-style file names set a density; three forms (at a point in natural size, into a box, part into a box). `website/modules/nsh-canvas.md:236`.

Ours to build, all in `packages/draw` (names follow the existing ones, snake_case as nsh):
- `save, restore, translate, scale, rotate, transform`; `rect, round_rect(r, style.Corners), quad_to, cubic_to, arc(x, y, r, start, end, ccw = false), arc_to, ellipse`; `fill_with_rule(rule)` (or `fill(rule = .NonZero)`, checking existing callers), `clip(rule)`, `stroke_rect, clear_rect`; `fill_paint(Paint), stroke_paint(Paint)`; `line_width, cap, join, miter_limit, dash(segments, offset = 0.0), alpha, blend, shadow(color, blur, x, y), font(style.TextStyle), align(x, y), stroke_text`, text with `max_width`, `image(uri, dst)`, `image_part(uri, src, dst)`.
- Gradient builders: `draw.linear/radial/conic(...)` returning a `Paint`, stops clamped and stably sorted.
- Apply nsh's ignore rules when recording (push nothing). Raw `push` stays unchecked, so hosts keep their clamps.
- `image` with natural size cannot be computed in the core: the host convention is src w/h <= 0 = whole picture, dst w/h <= 0 = nothing drawn (`gtk_canvas.c:344-362`). Leave the natural-size form out unless the builder wants a host change (question).
- `set_transform(m)` / `reset_transform()`: no wire op exists. Recommended: draw keeps the current matrix (and its save stack) and records `Transform(inverse(current) * m)`; no wire or host change. Limit: after a singular scale (`scale(0,1)`) nothing can be inverted, so the call records nothing there; document that. The computed matrix must be found by scanning `d.ops` (users may `push` directly), as nsh's `replay` does (`canvas/hit.rs:440`). Do not add a host op that sets an absolute matrix: `enlarged` prefixes a Scale for zoom (`native/zoom.blood:123`) and it would be lost.

### 2.2 SVG path data

nsh `canvas.rs:1361` `svg_path`, :1368 `parse_svg_path`, :1554 `arc_to_cubics`; stops at the first error and keeps what came before. Ours in `images/path.blood` does the same and its tests are ported (`images/path_tests.blood`).
Form: move `path` with `push_arc` and its number helpers (incl. `in_range`, `images/fit.blood:182`) into `packages/draw/svg_path.blood` as `pub fn path(d: str) -> Vec<PathOp>`; keep `images.path` as a one-line forward so `svg.blood` and its users do not change. `path_data` uses images' rounded-rect shape, so it stays. Add `Drawing.path(ops)` (append to the current path), `fill_svg(d, rule)`, `stroke_svg(d)`, `clip_svg(d, rule)`: each = begin, path, paint. nsh's fill/stroke of a given path leaves the current path alone; ours replaces it, because save/restore do not keep the path. Say so in the doc comment, or re-emit the previous current path (question).

### 2.3 Hit testing (port `nsh:crates/nsh-core/src/canvas/hit.rs`, 687 lines)

Constants and behavior, all from hit.rs:
- flatness `TOLERANCE` 0.25 (:19), matrix order [a b c d e f] (:21-30); inverse is none when det is 0 or non-finite; stroke scale = sqrt(|det|).
- Outline: `move_to` replaces a lone point; `line_to` with no subpath is a move; a curve with no subpath starts at its first control point; `close` marks the subpath closed and opens a new one at its start.
- arc flattening: r = max(rx, ry) * scale; step = 2 acos(1 - 0.25/r) if r > 0.25 else PI/2; segments clamped 1..1024. Bezier segments = ceil(sqrt(control polygon length / (4 * 0.25))), clamped 1..512.
- arc with negative radius ignored; ellipse with rx < 0 or ry < 0 ignored.
- round_rect: fit radii, normalize negative sizes, and after close move to the ORIGINAL (x, y).
- arc_to: computed in user space through the inverse; r < 0 ignored; no current point: move to p1; degenerate (equal points, r = 0, |cross| < 1e-6): line to p1; d = r / tan(t/2), h = r / sin(t/2), short way round.
- contains (:323): subpaths under 2 points skipped; all treated closed; a point within 1e-3 of an edge is inside under either rule; crossing test `(a.y <= p.y) != (b.y <= p.y)` and x > p.x; nonzero: winding != 0; even-odd: odd count.
- stroke (:354): half <= 0 is false; inner joins round; open ends by cap: butt (t outside 0..1 excluded), square (extends by half), round (distance <= half). Width = line_width * scale / 2; miter, join and dashes ignored.
- replay (:440): tracks save/restore of (matrix, line width, cap), not the path; begin clears the path; only finite width > 0 is taken; initial width 1, butt. FillRect/StrokeRect do not touch the path.
- public (:507, :522): point_in_path(ops, given path?, rule, point); a GIVEN path is mapped by the final matrix, the current path was mapped as it was added. The point is in canvas (view) coordinates, not transformed.

Form: `packages/draw/hit.blood`: `Drawing.contains(d, at: layout.Point, rule: FillRule = .NonZero) -> bool`, `Drawing.on_stroke(d, at) -> bool`, `Drawing.path_contains(d, path: [PathOp], at, rule)`, `Drawing.stroke_contains(d, path, at)`. Pure core, nothing on the wire. Check that our `PathOp` variants match nsh's list, then port arm for arm (ours f64). "Used for picking in charts": `plot/hover.blood` already picks rows, pies (~:115), sankeys and treemaps (~:118-119) by geometry and works. Only switch a case over where it fixes something (curved sankey ribbons, `Ribbon.path` sankey.blood:104; ring sectors `sector_path` ring.blood:147). Not switching is defensible; say which you did.

### 2.4 Numbers moved by a value (preparation only)

nsh: `canvas.rs:33` `Num { Const, Slot(u16) }` in path coordinates, style numbers, gradients; a recording holds `slots`; at most 65536, further values read 0 / transparent with one warning (:899, :942-945). A redraw with other slot values sends no drawing again (`docs/dev/canvas.md:26-30`). Hit testing reads a slot as the value given (0 when none) (`hit.rs` `Num` closure, :440). Users see "Animating without redrawing", `website/modules/nsh-canvas.md:74`.
Ours: nothing to play them: core:motion and "motion on linux, windows, terminal" (which lists animated numbers in drawings) own that. Do NOT invent a value engine. Smallest useful slot: a side table beside the ops, e.g. `pub struct Bound { pub op: u64, pub field: u8, pub value: u64 }` in `Drawing.bound`, plus a pure `draw.with_values(d, values: [f64]) -> Drawing` that hosts without motion, tests and PNG export can use. No wire change now; a later op can carry the table (hosts skip unknown ops by length, `desktop/host/bn_wire.h` `bn_next_op`). Recommended alternative: skip this step and leave it to the motion package, since a table nobody plays can only rot. Decide before writing code.

### 2.5 Named parts

nsh: `CanvasNode { bounds, role, label, test_id: Option, selected }` (`canvas.rs:1058-1100`; doc comment above it): each is a child of the canvas at `bounds` with its own role, name and test id; a press on it is a press at its CENTER, delivered to whatever view is under that point and takes presses (`docs/dev/canvas.md:260` area). Nodes travel with the drawing and are replaced wholesale. Only the GPUI backend and the headless driver show them. Test driver: `nsh:crates/nsh-testing/src/screen.rs:1115-1150` makes child views (text = label, frame = bounds). A role "label" is read by its text; no actions.

Ours today: `Mark` has no test_id; role is a `str` ("img", "group", "text"); nothing consumes it. Plot writes one mark for the plot's label (whole frame) and one per row when the chart is interactive and `rows <= described` (default 100, `plot/plot.blood:30`) or the row is hovered; label = the details line, selected = hovered (`paint.blood:603-613`).

Form (core change, own commit with a test):
- Add `test_id: str = ""` to `Mark`.
- The scene turns a canvas's marks into child NODES of the canvas node: absolute box at `frame`, `native.Access { role, label, test_id (node.blood:294), selected }`, wants = NO_POINTER so a press falls through (= nsh's "goes to what is under it"), keys "mark0".. Role map: "img" to Image, "group" to Group, "cell" to Cell, "text" to StaticText, unknown to Group (`native/node.blood:196-214`; draw cannot depend on native, so the str stays). Then `rig.labelled`, `by_test_id`, `access`, `frame` (`packages/rig/rig.blood:217-234`) and every host's existing accessibility work with no wire or host change.
- TRAP: layout does not show children of a leaf (`packages/layout/solve.blood:229` `!items[p].leaf`) and every Canvas node is a leaf (`native/scene.blood:254` `is_leaf`). A canvas with marks must be non-leaf (make `is_leaf` look at children, or content), keeping its size from its style (the gauge gives a canvas 0 anyway; stamp skips it, scene.blood:260). Then check each host draws children over a canvas view [unverified for all; web appends a `<canvas>` into a part at `web/js/view.js:640-644`]. Fallback: `View.canvas` opens a plain `.View` under the same key and puts the canvas inside; the key stays so `child_id(id, "chart", 0)` in `base/chart.blood` still measures right.
- Frames are canvas coordinates: they must not be mirrored right-to-left. Mark the wrapper or parts left-to-right and test it.
- Zoom and text scale: check that part boxes scale as the drawing does (`enlarged` scales the drawing through a Scale op; node boxes are scaled by core zoom) [unverified].
- A drawing whose marks changed but `rev` did not: the parts diff as nodes and will update while the picture does not. Document that `rev` covers both.
- Readers: our chart node is role `.Image` (`base/chart.blood:143`); assistive technology may treat an image's children as decoration [unverified on AT-SPI]. Consider `.Group` or `.Figure` when it has parts.
- Cost: up to 100 nodes per chart; many charts in a list means many nodes. Only interactive charts add rows today; keep it so.
- `charts` package: its picture comes from `Laid.draw` (`charts/chart.blood:210-222`), so parts arrive by themselves; check the chart's tests that count nodes.

### 2.6 Off screen to PNG, and chart export

nsh (`canvas/render.rs`, `core/canvas_render.rs`, `platform-linux/src/canvas/offscreen.rs`):
- `Painter::render(size, {scale: None = screen's, format: PNG only})`; mime "" or "image/png" (any case) is PNG, anything else unsupported.
- scale default = max(screen pixel ratio, 1) (canvas_render.rs:115).
- size in pixels = ceil(points * scale) per side; non-finite or <= 0 width/height/scale: RangeError; limits 16384 per side and 64*1024*1024 pixels (render.rs:22-31): ERR_NSH_QUOTA_EXCEEDED; at most 16 pending (same code, "too many offscreen canvas renders at once"); 30 s deadline, then ETIMEDOUT and the late answer is dropped. Order of checks: platform support (ERR_FEATURE_UNAVAILABLE_ON_PLATFORM at once), size, pending, image permissions (refused sources dropped).
- Linux: all images are loaded first (deduplicated, failures skipped with a warning); painted on a transparent ARGB32 surface at device scale; animated slots read 0; PNG encoded off the main thread. Cairo's own size/memory errors count as too large (offscreen.rs:166-175). Cairo caps a side at 32767.
- Answer: the bytes.

Ours: nothing. Suggested form:
- `Command.SavePng { id, drawing, size: layout.Size, scale: f64, path: str }` with `Cx.save_png(path_in_scene, ...)` answered to that node as `.Saved(bool)` (name it with care against existing inputs). Neighbour: `Command.Paste(id)` answered by `BN_EV_PASTE` (`native/event.blood:406`, `desktop/host/gtk.c:530,557`). The command code goes after 57 (`native/wire.blood:738-747`); the drawing is written with `Out.drawing`; add the op to `bn_wire.h` after `BN_OP_FONT` (:56). Old hosts skip it.
- A file path, not bytes: that is how we hand over pasted data (`native/goods.blood`, `temporary`). Bytes are possible via an input if the builder prefers nsh's form (question).
- GTK: cairo image surface, `cairo_scale`, `bn_canvas_paint(cr, &in, bn_pango(), ink)`, `cairo_surface_write_to_png`. `bn_texture` is synchronous (`gtk_text.c:835`), so pictures are ready (will change with the pictures package, which must keep canvas images working). `checks/host.c:868` already paints drawings into an image surface.
- Ink: a drawing that sets no color uses the view's text color on screen; off screen there is none: use black (nsh) or pass it (question). Chart colors come from the theme, so a dark-theme export is light text on transparency: chart export should first fill the theme's paper color.
- Core: a pure `draw.pixel_size(size, scale) -> Option<(u32, u32)>` with the limits above; answer false at once when it fails. A host that never answers leaves the app waiting: the core has no "can render" fact (none found in `native/surroundings.blood:260`). Either every GTK-like host answers and others answer false, or add a timeout (question).
- Chart export: `charts.State.drawing()` (`chart.blood:235`) is the current picture. Offer e.g. `base.save_chart_png(cx, path, state, size, scale)` that prefixes a paper-colored FillRect, or document the three lines in the gallery. An export at another size than shown needs a new layout with the host's text sizes; keep it to the shown size.

nsh's own charts use neither canvas nodes nor offscreen rendering (grep of `nsh-base/src/plot`), so "charts use them / can be exported" is this package's own goal.

## 4. Tests worth having

nsh's tests, port as they are (file:line, input, expected):
- hit.rs:551 nested squares 0..100 and 25..75: (50,50) in under nonzero, out under even-odd; (10,10) in under even-odd; (150,50) out; edge (100,50) in.
- hit.rs:567 circle c(50,50) r20: (50,69) in, (64.5,64.5) out; round_rect 0,0,100,50 r20: (2,2) out, (20,2) in; quad (0,0)-(50,100)-(100,0) closed: (50,40) in, (50,60) out.
- hit.rs:597 translate 100, scale 2, rect 0..10, save, set identity, restore: (115,15) in, (5,5) out; given path (119,19) in; slot value 50: (55,5) in.
- hit.rs:632 round_rect(0,0,100,100,r20) then line_to(0,200), width 2: (0,150) on the stroke, (5,150) not; same with negative size: (100,150) on, (95,150) not.
- hit.rs:655 line 0..100: width 10 (50,4) yes, (50,6) no; width 1 (50,4) no; butt (-3,0) no, round yes; square (-4,4) yes, round no; scale 4: (200,1.5) yes; arc_to (0,0)-(100,0)-(100,100) r50: (50,0) and (50+50cos45, 50-50sin45) yes, (99,1) no.
- canvas.rs:1869 "M10 20 l5-5 H30 v10 z m1 1 2 2" gives 7 ops; ".5.5", "1e1-2" parse; smooth "M0 0 C0 10 10 10 10 0 S20 -10 20 0" second controls [10,-10] [20,-10] end [20,0]. Mostly in `images/path_tests.blood` already; move with the code.
- canvas.rs:1893 "M0 0 A10 10 0 0120 0": 3 ops, ends (20,0), middle (10,-10). :1905 "M0 0 L10 10 L oops": 2 ops.
- canvas.rs:1911 sweeps: 0 to PI cw = PI; PI to 0 cw = PI; 0 to -PI/2 cw = 1.5PI; 0 to 3TAU = TAU; 0 to PI/2 ccw = -1.5PI; TAU to 0 ccw = -TAU. Fit radii: size (10,100), [8,8,0,0] gives [5,5,0,0].
- render.rs:157 100x50.5 at 2 gives 200x101; 0.3 at 1 gives 1x1; width 0 and NaN scale: range error; 8193x10 at 2 and 10000x10000 at 1: over quota; 8192x8192 ok.
- offscreen.rs:251 a red band paints y down at its scale; :287 3x2 PNG header and size.
- core/tests/components.rs:6953-7081: render answers; ids unique; too large; deadline; unavailable platform; images checked.
- testing/headless/mod.rs:5451 cells "12" at 0..100 and "Total" at 100..200 by 40: found by label and id; selected true for b1, false for a1; press on the node reaches the view under it at its center (x 150). :5434 the same with the canvas moved by 300: page x 450, local 150.

Ours to add:
- every new method records exactly its op; bad values record nothing (NaN width, alpha 2, negative dash, odd dash doubled, empty uri).
- attacks: hit test on empty drawing, NaN/1e300 coordinates, 100k-segment path, radius 1e9 (segment caps), unbalanced restore; SVG path of 1 MB and garbage; marks: 0, 10000, zero-size frame, negative size, frame outside the canvas, empty label, right-to-left app (parts not mirrored), parts removed while a reader's focus is on one, canvas removed while open, marks changed with same rev; PNG: empty drawing, 0 size, huge scale, unwritable path, node removed before the answer, 17 requests at once.
- keep: `packages/plot/edge_tests.blood:233` (marks count = rows).
- `checks/host.c`: fuzz the new command like op 27.

## 5. Order of work (each lands alone)

1. Methods, gradient builders, value rules, `set_transform` in `packages/draw`, with tests. Update `examples/gallery/canvas.blood` (uses `push` for width/join).
2. Move the SVG path parser into `draw`; `images` forwards; `fill_svg` etc.
3. `hit.blood` with the five ported tests. Optionally picking for sankey/ring.
4. Named parts: `Mark.test_id`, scene makes nodes, leaf rule, hosts checked, rig tests, plot/charts/gallery. The only step touching `native/`; own commit.
5. PNG: `pixel_size`, command, GTK, answer, rig test (stand-in answer), chart export with paper fill, a host check that reads the PNG.
6. Value slots, only if decided (else hand to motion).

Related open note (`for-others.md`: charts lack label backgrounds, app elements at data points, easing, stepping by reader): that belongs to components: data and controls, not here. Named parts do not give stepping.

Not possible or not verifiable on this Linux machine: running win32, Android, iOS, real macOS (GNUstep only for appkit) and a browser's assistive tree; a real screen reader session on the parts (at most inspect the AT-SPI tree); PNG export on any host but GTK; touch.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **Methods per operation, setTransform and reset are missing** (useful, missing). No SetTransform or reset operation, and most operations have no method.
  nsh: crates/nsh-core/src/canvas.rs:636. Ours: packages/draw/draw.blood:73.

- **No isPointInPath or isPointInStroke** (useful, missing). An app cannot ask whether a point is inside a path or on its line.
  nsh: crates/nsh-core/src/canvas/hit.rs:1. Ours: packages/draw/draw.blood.

- **Marks of a drawing reach no screen reader on most hosts** (useful, missing). Out.drawing sends the operations only, not Drawing.marks, so a chart is one element.
  nsh: crates/nsh-core/src/canvas.rs:1063. Ours: native/wire.blood:484.

- **No rendering of a drawing to PNG, and no animated numbers inside a drawing** (useful, missing). A chart cannot be exported; motion means sending the whole drawing again.
  nsh: crates/nsh-core/src/canvas/render.rs:1. Ours: packages/draw/draw.blood.
