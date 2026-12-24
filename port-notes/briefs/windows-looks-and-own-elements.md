# windows: looks and own elements - building plan

Paths. nsh: `/tmp/claude-0/s/582132403189/scratchpad/nsh/src`, W = `crates/nsh-platform-windows/src`.
Ours: `/tmp/claude-0/s/582132403189/scratchpad/read`, H = `desktop/host`. Read HEAD is 29d30ff. Nothing was compiled or run.

## 0. Before you start

- Sync first. The core's native element kind is NOT in the read tree (`native/node.blood:6-18` has no such Kind,
  `H/bn_wire.h:18` has seven kinds). The core package's worktree log shows commits "Show views of the platform's own side
  as elements ... size and the focus" not yet landed (its code was not read). Read `native/element.blood` and the new
  `bn_wire.h` after it lands. Section 3.7 is a proposal to adapt to that.
- `H/bn_wire.h` decides the bytes (version 4). `CORE.md` describes an older wire.
- "windows: input and fields" edits the same files (win32.c, win32_field.c, win32_view.c). Build on its result; its plan is
  `briefs/windows-input-and-fields.md`.
- `for-others.md:172` ("styles are only fields, not in the bytes") is out of date: looks, letters, text_more, image fields,
  stick and BN_OP_FONT are on the wire now.

## 1. What exists on our side

The Win32 host reads none of the new data: no `BN_KNOWS_RARE` in any `win32*` (only `H/gtk_host.h:5`), so `bn_look` frees
`rare` (`bn_wire.h:452`); nothing reads `bn_text_more`, `bn_letters`, `bn_stick`, BN_OP_FONT.

Done already (keep, do not rewrite):
- Whole-view `blur` of a look: `H/win32_view.c:807-815` (group), `:902` (`bn_group_end(.., l.blur)`), reach `blur*3` `:613-623`,
  GPU effect with CPU fallback `H/win32_gfx.c:385-410`, `bn_blur` `:585`.
- Flat transforms about an origin: `to_parent` `H/win32_view.c:194-212`.
- Rounded and grouped clipping of a subtree: `H/win32_view.c:846-862` (`bn_round_shape` + `bn_group_begin/end`).
- Picture: tint, density, the five fits, always CENTRED: `draw_image` `H/win32_view.c:513-546`. Load event `:141-144, :163`.
- End ellipsis for max lines / no wrap: own `shorten()` in `H/win32_text.c` (about :538-582).
- All canvas blend modes on the CPU: `mix_color`/`blend` in `H/win32_canvas.c:598-690` (reuse for view blend).
- Text shadow of canvas drawing uses `bn_blur` (`win32_canvas.c:586`).
- Gradients as backgrounds: `H/win32_view.c:830-839`. nsh has no picture backgrounds: its background images are
  `Vec<Gradient>` (`crates/nsh-core/src/style.rs:4775`; `website/docs/styling.md:231`). The audit item "pictures as
  backgrounds" (cites `docs/dev/windows.md:219`, which speaks of gradients) needs no work. Our `Look` has no picture either.

Open, all of it: filters, backdrop, blend, mask, shape, smooth, 3D, keyframes, per-group timings, bg_in_text, accent,
letters (lines, shadows, raise, indent, features, axes, selection, caret, lang, bg box, copies, runs), holes, fonts,
picture place / hard / blur, sticky, elements, canvas PNG.

Also note: `current_look` eases only colors, opacity, transform (`win32_view.c:45-66`); `ease_from` drops gradients and
shadows (`:85-97`). BN_ANIMATE_SHADOW / FILTER / SHAPE / MASK (`bn_wire.h:124-125`) are not eased on Windows.

## 2. How nsh behaves

### 2.1 Order of drawing a view (`W/decor.rs:1-24`)
Bottom to top: backdrop filter; outer shadows (last first); background color; gradients (last first); inset shadows;
content and children; border (over children); outline.
- Filters and blend take the whole subtree offscreen (`decor/layer.rs`). Inside an offscreen (filtered or 3D) view, blend
  is normal and the backdrop unfiltered (`docs/dev/windows.md` text near :712).

### 2.2 Filters (`W/decor/layer.rs`)
- Applied in list order; neighbouring color matrices are merged into one. Color effect clamps its output.
- Our wire: BnFilter = BLUR (radius), COLORS (20 floats: rows R,G,B,A each 4 factors + offset, 0..1), SHADOW
  (x,y,blur,color) (`bn_wire.h:191-193`). D2D's matrix is the transpose: `d[i] = m[out*5 + input]` with `input = i/4`,
  `out = i%4` (`layer.rs:237-240`).
- Blur: Gaussian sigma = radius * length scale of the transform; soft border for `filter`, hard border for backdrop.
- Drop shadow: sigma = blur/2 * scale; shadow of the subtree's alpha in the color, moved by x,y, subtree source-over it.
- How far filters reach (`layer.rs:263-279`): blur adds 3*r; shadow adds max(|x|,|y|) + 1.5*blur; summed over the list.
- Identity filters do nothing (tolerance 1e-6, `layer.rs:253-260`).
- Our wire rule (`bn_wire.h:915-917`): with `rare->n_filters > 0` the look's `blur` does not count.

### 2.3 Backdrop (`W/decor.rs:407-470`, `layer.rs:486-550`)
Copies what the target already holds under the box (open layers must be popped / flattened, then Flush), filters it, draws
it back clipped to the box's rounded radii (our rule: corners or shape). Blur with hard edges.
The system-material backdrop (`W/backdrop.rs`, Windows.UI.Composition, build >= 22000, DWMWA_USE_HOSTBACKDROPBRUSH) is
our `BnMore.blur_behind_window`: skip it (not testable under Wine). `material`: a blurred backdrop comes near it;
`glass`, `mac`, `ripple`, `elevation`: nothing (`bn_wire.h:939-949`). `cursor` in BnMore replaces the look's cursor.

### 2.4 Blend (`layer.rs:435-458`, `decor.rs:309-386`)
Record subtree, apply filters, then blend with a copy of the backdrop over bounds grown by filter reach and text
overflow. PlusDarker = linear burn, PlusLighter = linear dodge. Normal = no offscreen.

### 2.5 Mask, gradient text
- Mask: a layer whose opacity brush is the gradient over the VIEW's box, box as geometric mask, so overflow is cut; an
  empty box draws nothing (`decor.rs:178-199`). nsh takes the topmost of a list; our wire has one (`bn_wire.h:922`).
- bg_in_text: letters filled by one brush, the topmost gradient, else the background color; no box background is drawn
  (`decor.rs:222-277`). Letters are drawn in their own (mostly clear) color (`bn_wire.h:923-924`).

### 2.6 Shape and smooth corners
- Shape (`bn_wire.h:194-199, 920-921`): INSET = each edge (t,r,b,l) moves in by `px + share*size`, four radii; POLYGON
  (nonzero) / POLYGON_EVEN_ODD = points x,y as `px + share*size`. It cuts everything including shadows and outline.
  The core already does hit testing; do not add it to `pick()` (verify with a press test outside the shape).
- Smooth: nsh builds cubic paths via `nsh_core` `shape::rounded_rect` (`decor.rs:1471-1496`); continuous fills need
  geometry, never `FillRoundedRectangle` (`decor.rs:610-615`). Simplest and consistent with our GTK host: copy
  `add_corner`, `H/gtk_look.c:41-90`: smooth = clamp(room-1, 0, 0.6); p = min(1+smooth, max(room,1));
  arc = pi/2*(1-smooth); alpha = (pi/2-arc)/2; beta = pi/4*smooth; c = tan(alpha/2)*cos(beta); d = c*tan(beta).

### 2.7 3D (`W/render.rs:1380-1401, 1914-2030`, `W/decor.rs:74-103`)
- Affine world matrix: normal drawing. Projective: draw the subtree as if untransformed into a bitmap covering bounds
  (overflow, shadows/outline, unclipped text), at window scale but no side over 8192 px, then draw the bitmap with the
  perspective matrix, linear interpolation, with the view's opacity. A nested failure draws nothing.
- Back face: hidden when the inverse's z-z is negative. A mirror (scale -1) is not a back face; a half turn about x or y
  is; a parent's turn carries to children (test `decor.rs:1750-1771`). Only with `back_hidden`.
- Our steps: the LAST step applies first, degrees, origin from `look.transform` (`bn_wire.h:200-203, 928-930`).
  `perspective` on a box = eye distance for the steps of its direct children, looking at the middle of that box.
- GTK steps/perspective reference: `H/gtk_look.c:445-480` (distance at least 1); flattening fallback `H/gtk_view.c:422-451`.

### 2.8 Motion (`bn_wire.h:931-935`; reference `H/gtk_look.c:491, 561-700`)
- timings: per group (`props`); the last one with a group wins; the look's own time comes first. stiffness > 0: spring,
  ignore ms/easing.
- keyframes (ms per turn, delay, times 0 = for ever, easing, fps): SPIN 360*ease(p); PING over the first 3/4: scale 1+k,
  opacity 1-k; PULSE opacity to 1/2 and back (ease on each half); BOUNCE lift -0.25*height, falling with cubic
  (0.8,0,1,1), rising with (0,0,0.2,1). Copy the switch at `gtk_look.c:677-686`. Not with less motion (BN_ENV_LESS_MOTION).
  Keep ticking with `bn_want_tick` only while visible.
- accent: color of a system control, set on the control node itself (`win32_control.c`).

### 2.9 Text letters (rules: `bn_wire.h:951-975`; struct and reader `:486-540`)
- Only CUT_CLIP arrives for cut text (no sign, lines beyond the limit and overflow are clipped). The core does start and
  middle ellipsis, shrink-to-fit, pretty and vertical placement itself: `at` and `pretty` are 0. So "ellipsis place"
  needs no host work beyond CLIP (today `bn_para` would still add its own "..." for CLIP: check).
- Must change MEASURE (bn_measure, `win32.c:1140-1148`): indent, runs, raise, features, axes, lang, bg_pad_x, holes.
- indent: first line of each paragraph. nsh puts a zero-height inline object of indent width (U+FFFC) before every
  non-empty paragraph; paragraphs split at CR, CRLF, LF, U+2029 (`text.rs:1975-2180`). Negative indent: not verified.
  Right-to-left: the indent is on the right (test `text.rs:10323`).
- Features (`text.rs:2640-2660`): IDWriteTypography per range, tag bytes little-endian, value as parameter. Small caps
  only from the font's `smcp`, never synthesized. The core already maps variants to tags
  (`packages/style/letters.blood` font_features, sorted by tag).
- Axes (`text.rs:2664-2688`): IDWriteTextLayout4::SetFontAxisValues replaces weight and style, so also send
  wght = weight and, if italic, ital 1 and slnt -20, unless the caller set them.
- raise: SUB/SUPER by the font's metrics or a fifth of size down / a third up; TOP, BOTTOM against the letters around;
  MIDDLE half an x-height above baseline; POINTS; SHARE of line height (read `bn_wire.h:965-975`; GTK
  `gtk_text.c:260-312`). nsh: a shifted run grows the line, else the line height splits evenly
  (`text.rs:1915-1945`, tests :9147, :9344).
- lines (`text.rs:6020-6110`): DOUBLE two lines at top±thickness; DASHED whole dashes; DOTTED round dots if thickness
  >= 3 px else square; WAVY amplitude = snap(max(1.5t, 2 px)), half wave 2*amplitude, round caps; top of underline =
  baseline + offset if given, else the font's underline position with own width. Gaps where letters cross the line are
  for SOLID only. Color 0 = text color; width 0 = font's.
- shadows: under the letters, last first; blur 0 = the glyphs redrawn offset in the shadow color; else Gaussian with
  sigma = blur/2 over glyphs AND decoration lines (`text.rs` about :6560-6700). Clamp like GTK: offset ±1000, blur
  0..200 (`gtk_text.c:237-238`). Overflow counts into damage (`own_reach`).
- selection: translucent color as written, opaque one at about 30 % (`text.rs:6213-6227`, test :7721); letters keep their
  color. Ours today: COLOR_HIGHLIGHT alpha 0x66 (`win32_text.c` about :914-931).
- bg box: radius and padding around span background (nsh moves it with raise). No host has it; optional.
- copies: what Ctrl+C puts instead of the span. Needed in the paragraph's copy text. No host has it.
- holes: span text is U+FFFC; reserve w by h; the hole's middle is at the middle of the letters of its line; draw nothing
  (core places the child views). See `gtk_text.c:295-310`: up = h/2 + (ascent - descent)/2 of the span's font.
  DirectWrite: IDWriteInlineObject per hole with GetMetrics {width=w, height=h, baseline=up}; break conditions neutral
  (nsh `text.rs:1857-1905`, which uses baseline = height for its own alignment; do not copy that number).

### 2.10 Fields (`W/text_input.rs`)
- caret color: `caretColor` else text color; width >= 1 px, snapped to pixels (about :1825-1850).
- selection color: RichEdit draws its own "acetate" highlight from COLOR_HIGHLIGHT, so for an explicit color with alpha > 0
  send EM_SETEDITSTYLEEX with SES_EX_NOACETATESELECTION and answer TxGetSysColor for highlight with the color blended over
  what is behind the field (translucent as written, opaque at 30 %), highlight text = text color; restore when removed
  (`text_input.rs:1400-1460`). Ours: `ITextHost` colors in `win32_field.c`; `BnField.letters` (`bn_wire.h:590-595`) is
  ignored by `bn_edit_set` and `bn_edit_measure` (about :845, :900).
- Features/axes apply to the placeholder only in nsh (`apply_placeholder_typography`, `text.rs:2693-2706`).

### 2.11 Pictures (`W/image.rs`)
- Place: our wire `x`,`y` = px + share * (box - drawn), share of the room left, negative for larger pictures
  (`bn_wire.h:576-586`). Replace the `/2` at `win32_view.c:529`. None sent = center (check the core sends share 0.5).
  Cases to match: `image.rs:3553-3596`.
- hard: NEAREST only when enlarged; HIGH_QUALITY_CUBIC when the bitmap is more than 2x the drawn pixels; else LINEAR
  (`image.rs` about :2203-2212). GTK uses NEAREST whenever hard (`gtk_view.c:35`).
- 1:1 snap without blur: origin to `ceil(v*scale - 0.5)/scale` (`image.rs:2150-2180`, optional).
- blur: sigma = radius/2 in points (`image.rs:2135-2142`), tint before blur, edge of the box stays sharp (clip to box,
  hard border mode). GTK lacks this too.

### 2.12 Fonts (`W/text/font_set.rs`, `text.rs:255-370`)
- Our core: `cx.add_font(path)` -> BN_OP_FONT with the file path (`native/event.blood:447`, `bn_wire.h:56, 1046`); after
  it `d` of BN_EV_ENV goes up (measure again). Same file twice: ignored (nsh keys by content hash).
- nsh needs IDWriteFactory6 (Windows 10 1803) and lists faces itself because plain AddFontFile renames families (WSS
  model) and takes variable weights only from STAT: family = the file's typographic family name (en-us), set weight /
  stretch / style as properties; also keep DirectWrite's name as alias; newer fonts before older; variable fonts get one
  face per 100..900 inside wght range plus default, wdth=100 if reachable, ital 0 and 1 if the axis spans 0..1. Names are
  matched ignoring case (tests `text.rs:8623, 8661, 8706, 8822`).
- Fields must find the font too: nsh registers it with GDI (AddFontResourceExW, verbatim `\\?\` prefix stripped under
  260 units) because RichEdit uses GDI.
- A font or settings change must not put a field's stored content back (`for-others.md`, "every host"; the Win32 host has
  this fault; the input package repairs it - check).

### 2.13 Own elements (`W/native.rs`)
- Factories registered by name per view; names under `nsh/` refused with a warning; registering again replaces; an
  unknown name is logged once and renders an empty (still decorated) box (`native.rs:526-552`).
- Component (trait `:171-315`): draw(dc, size in points) or window() -> HWND; every prop right after creation, then only
  changes, one per call, any order, equal values dropped, removed = null; commands in order, after prop changes, not
  deduplicated (`website/docs/native-components.md`); animated numbers/colors (0xAARRGGBB); wheel() -> used; hit(x,y)
  default false; pointer() true on down captures (all buttons); cursor; focus(Forward|Backward|Programmatic) -> took,
  default false; blur; emit(name, data); set_size(w,h) used for dimensions the style leaves open; focus_next/previous;
  redraw; all of these from any thread.
- Factory is called with no lock held; a component closed while its callback runs is dropped after it (`:825-859,
  1085-1094`). Delete of a focused one: focus moved out, blur, drop, keyboard back to the parent (`:1208-1245`, test
  `:3007`).
- Child window: force WS_CHILD|WS_CLIPSIBLINGS, remove WS_POPUP, SetParent, hidden until placed (`:1509-1527`). Placement:
  SetWindowPos HWND_TOP with NOACTIVATE|NOZORDER only on change; SW_HIDE when not drawn; SetWindowRgn unless whole and
  square (`:1537-1610`); clip = client rect ∩ clipping ancestors incl. their rounded outlines and own if it clips
  (`:1614-1671`); corner radius clamped to half the shorter side, CreateRoundRectRgn with +1 (`:1719-1756`). A child
  window is above everything drawn (airspace), ignores opacity and transforms.
- Drawn components: clipped to their size (`:1259-1265`). Wheel: dy 48 px = one notch of 120 style units as in test
  `:2155` (-48 -> -1 notch, 12 -> .25).
- Skip: composed visual (`compose.rs`), video, web view.

### 2.14 Canvas as PNG (`W/canvas/offscreen.rs`)
Module doc `:1-27`: images loaded first (failed ones are skipped with a warning), drawn at the window scale into a
transparent bitmap with animated values at 0, premultiplied BGRA made straight (`c*255 + a/2) / a`, a of 0 or 255 left,
`:245-256`), WIC PNG 32bppBGRA (`:258-300`), encoding off the UI thread (fallback on it). Larger than the device's bitmap
limit or out of memory = a "too large / quota" failure, else "failed" (`:316-350`).

## 3. Form in our host

New files (add to `desktop/package.blood:41-53` c_sources; `scripts/win32-check/run.sh:39` globs `win32*.c`):
- `win32_look.c`: rare looks (filters, backdrop, blend, mask, shape, smooth, 3D, keyframes, timings).
- `win32_element.c`: element factories and placement. `win32_fonts.c`: font set. `win32_png.c` or a part of canvas.
win32_view.c is 966 lines and win32_text.c 1098: do not grow them with all of this (GTK split: gtk_look.c / gtk_view.c).

3.1 `win32_host.h`: `#define BN_KNOWS_RARE` before including `bn_wire.h` (as `gtk_host.h:5`). Then every place that copies
a BnLook must handle `rare` ownership: `v->look`, `v->from` (ease_from), BN_OP_LOOK `win32.c:1054`, view free. Read
`bn_look_free`/`bn_rare_free` (`bn_wire.h:268-290`) and GTK's handling first. This is the riskiest mechanical change.
3.2 `paint()` (`win32_view.c:791-905`): widen the group condition from `opacity<1 || blur>0` to "needs group"
(filters, blend, mask, shape, 3D). `bn_group_end(g, opacity, shape, blur)` gains a `const BnRare *` or a sibling
`bn_group_look(g, BnGroupLook{opacity, shape, blur, filters, n, blend, mask})`. `reach()`/`own_reach()` add filter and
shadow reach; a view with backdrop or blend must be repainted whole, together with what is behind it, when anything under
it is damaged (`complete()` `win32_view.c` :754 does this for blur; GTK `gtk_view.c:138`).
3.3 Effects: Wine's D2D1 implements few effects (UNVERIFIED which). The host already falls back to pixels
(`draw_blurred` returns FALSE, `win32_gfx.c:385-410`). Recommended: do color matrix, drop shadow, mask, view blend and
backdrop on BnPixmap (`bn_read_bitmap` / `bn_read_target`, `win32_host.h:237-242`) with `blend()` from win32_canvas.c
(make it non-static; add plus-darker: max(0, s+d-1)). One code path, testable under Wine, slower. Cache the result while
the view is clean if it shows in profiles.
3.4 Text: `bn_para()` (`win32_text.c:264-312`) reads `bn_text_more`, then n * (u32 span, `bn_letters`), then optional
`u16` holes with `bn_hole`. Keep shadows/features/axes BnIn cursors only while the content bytes live: they point into
the buffer (`v->content` is a copy, `win32_view.c:146-153`; bn_measure's bytes are temporary) - copy into the Span.
Extend `Span` with a `BnExtra *`. An out-of-range span index or hole: stop reading (GTK does). `lay()` (about :423-451):
SetTypography, IDWriteTextLayout4 axes, inline objects, SetCharacterSpacing for bg_pad_x, own line drawing in place of
SetUnderline/Strikethrough when `lined`. COM in C: add slots to `win32_com.h` (slots are opaque `void *` now) and add
every one to `scripts/win32-check/slots.cpp`; IDWriteInlineObject is a vtable we implement.
3.5 Fonts: `win32.c` carry_out gets `case BN_OP_FONT` -> `void bn_font_add(const char *path, size_t n)`; factory5/6
QueryInterface, IDWriteFontSetBuilder1::AddFontFile first (no in-memory loader needed, it is a path), collection per
text format when the family name matches, else system. Then bump the generation: drop `bn_font_info` caches
(`win32_text.c` about :112-193), rebuild paragraphs, ask measure again as `gtk.c:625` (fonts_changed) does.
3.6 `win32_facts.c:467`: add `stick` to `can` (buffer is 60 chars) if sticky is built here: `bn_stick` behind BN_OP_FRAME,
reference `gtk.c:574`. It is not in the package's list; ask.
3.7 Elements (proposal; match the landed core). A public header `desktop/host/bn_element_win32.h` for the author's C code:

```c
typedef struct BnElement BnElement;                     /* handle: emit, size, redraw */
typedef struct {
    void *(*make)(BnElement *);                         /* returns the author's data */
    HWND (*window)(void *);                             /* NULL: draws */
    void (*draw)(void *, ID2D1DeviceContext *, float w, float h);
    void (*set)(void *, const char *name, const BnValue *);
    void (*command)(void *, const char *name, const BnValue *);
    BOOL (*focus)(void *, int how); void (*blur)(void *);
    BOOL (*pointer)(void *, const BnElementPointer *); BOOL (*wheel)(void *, const BnElementWheel *);
    void (*end)(void *);                                /* once */
} BnElementClass;
BOOL bn_element_register(const char *name, const BnElementClass *);
void bn_element_emit(BnElement *, const char *event, const BnValue *);  /* any thread: post to UI thread */
```
The value type must be whatever the core sends; do not invent a second encoding. Stays in the core: typed checks,
only-changes, command order, unknown-name stand-in data, tests' stand-in. Goes over the byte stream: create, props,
command, size, focus, events. How an app adds its C file to the link (Ffi of its own package, as
`desktop/package.blood:5-12`) must be decided and documented; `bn_*` symbols only are exported there.
Child windows: reuse the logic of `bn_controls_place` (`win32_control.c:496-525`) and `bn_control_cover/apart`
(`win32_host.h:429-432`): a BUILT-IN control is painted into the picture when something covers it; an author's HWND cannot
be, so either leave airspace as nsh does (recommended, document it) or WM_PRINTCLIENT it. Forward WM_DPICHANGED scale and
destroy the window with the node, also on window close and reload.
3.8 PNG: take the pixmap path of `win32_canvas.c` (Canvas `out`, about :41-60) into an offscreen of the canvas's size;
WIC factory exists (`win32_gfx.c:1100`). Op and answer event are the core's (none on the wire today).

## 4. Tests worth having

Under Wine via `scripts/win32-check` (`replay_pages.c:430` page_looks, `:476` page_text; `run.sh:140` page list;
record new pages from the app in `scripts/win32-check/pages`). Check pixels, at 96 and 144 dpi.

From nsh (input -> expected):
- `decor/layer.rs:554` Invert matrix -> d[0]=-1, d[16..19]=1,1,1; Opacity .25 -> d[15]=.25; Sepia d[4]=.769.
- `decor/layer.rs:572` identity filters -> no offscreen, unchanged pixels.
- `decor/layer.rs:597` scale 2 + rotate 90 -> blur length scale 2.
- `decor/layer.rs:607` Normal -> none; Multiply; PlusLighter -> add.
- `decor/layer.rs:620` blur 4 -> reach 12; shadow (2,6,8) -> 18.
- `decor.rs:1750` perspective 800: rotateY 0/60/300 front, 120/180 back; mirror not back; rotateX 180 back.
- `decor.rs:1836-1887` smooth corners take geometry; square after inset takes rectangle.
- `image.rs:3553` 200x100 in 100x100: cover (-50,0,200,100), contain (0,25,100,50), stretch, none (-50,0,200,100),
  scale-down as contain; 400x400 box none -> (100,150); top/right positions.
- `image.rs:3597` tint paints through alpha only.
- `text.rs:7721` translucent selection as written. `:8548` Segoe UI pnum narrower than default by >5 at 20 pt
  (needs a font with the feature under Wine: use a bundled one). `:8578, :8623` wght axis changes advances to the file's.
- `text.rs:8661` family found by file name, any case. `:9107` inline boxes by align. `:9147, :9344` raised run grows
  line and moves its background.
- `text.rs:10228` indent 30 at width 220: each paragraph's first line +30. `:10301` justified fills box. `:10323` RTL.
- `canvas/offscreen.rs:787, 795` 3x2 image -> PNG magic, IHDR 3x2. `:870` premultiplied -> straight. `:839` too large.
- `native.rs:2155` wheel notches. `:2254` placement reports clip, hide reported once. `:2351-2465` pointer only where
  hit says; default none. `:2484` focus heard. `:3007` delete focused -> focus out, blur, drop, parent gets keys.
  `:1992-2047, 2129` region: top corners only, rounded parent, intersect, none when whole and square.

Attacks: blur / shadow 1e9, negative, NaN; 0x0 and 100000 px boxes (offscreen size cap); 0 and 10000 filters, steps,
polygon points (1, 2); perspective 0 or tiny, rotate 90 (degenerate matrix, no divide by zero in `pick`); span index or
hole index out of range; hole wider than the line, hole in RTL text and in a cut line; indent wider than box; more than
16384 units with letters (`split()`, `win32_text.c:365-378`); BN_OP_FONT with missing, truncated, huge, WOFF file;
element removed inside its own event/focus/draw callback; window closed with element focused; factory that returns NULL
or destroys its own HWND; leak rounds of run.sh with effects and elements.

## 5. Order of work (each lands alone)

1. Picture place, hard, blur (small; `draw_image` only). Page `images`.
2. BN_KNOWS_RARE plus ownership; `shape`, `smooth`, `mask` (geometry and group). Page `looks`.
3. Pixel effects: COLORS, SHADOW, BLUR list; blend; backdrop; material; repaint rules.
4. Letters without new COM: lines, selection, caret, shadows, CUT_CLIP check, copies; field caret/selection.
5. Letters with COM: features, axes, indent, raise, holes, bg box, runs, lang (+ slots.cpp).
6. Fonts (BN_OP_FONT) for texts, then fields (AddFontResourceExW).
7. 3D steps, back faces; keyframes, timings, BN_ANIMATE_* easing; bg_in_text; accent.
8. Elements (after the core lands): registry, drawn first, then child windows, focus, events from threads; example app.
9. Canvas PNG (after the core has the command).

Not possible or not verifiable on Linux: how Wine's D2D effects, perspective DrawBitmap1, color fonts, variable axes,
IDWriteFontSet and RichEdit selection behave is UNVERIFIED and may differ from Windows; probe each first and keep a CPU
or no-op path that the check can tell apart. No real Windows: ClearType, DPI change across monitors, system backdrop
blur, third-party HWND composition and input methods cannot be verified. Say so in the report.

## Not verified in this plan
Code of the unlanded core package; `W/decor/{cache,gradient}.rs`; most nsh test bodies (names and lines only, except
image fit, layer tests, back faces); line numbers marked "about"; negative indent; whether the core sends share 0.5 for
a centred picture; whether `shorten()` adds its sign under CUT_CLIP.
