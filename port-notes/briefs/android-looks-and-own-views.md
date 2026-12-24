# Plan: android: looks and own views (`android-looks-and-own-views`)

Paths: `J/` = `read/mobile/android/java/blood/host/`, `R/` = `read/`, `N/` = nsh `crates/nsh-platform-android/`,
`NJ/` = `N/java/com/longbridge/nsh/`. "unverified" = not opened or not run. Nothing was compiled or run for this plan.

Short answer: the core already sends the rare looks, letters and picture settings (wire 4). The Android host reads
almost none of it. Only the native element (node kind, attributes, events, commands, size) and the PNG request are
missing in the core of this snapshot.

## 0. Before you start

- Package deps: "core: looks, texts, pictures, native elements", "android: input and gestures", "pictures".
- `R/native/node.blood:6` `Kind` has no native element (View, Text, Image, Scroll, Input, Canvas, Control);
  `Content` (`:171-180`) has no variant for it. No PNG command among `R/native/wire.blood:746`. Both are in the goal of
  the core package (`package.py core-looks-texts-pictures-native-element`), which was running early
  (`$S/landed.sh --wait w-core-looks-texts-pictures-native-element`). Do steps 1-7 first; do 8-9 when it is in.
- Look at its final `bn_wire.h` again before 8-9: every name below for native elements is a suggestion, not read.
- Robolectric with native graphics, sdk {28,36} (`R/mobile/android/checks/java/blood/host/LooksTest.java`). Floor API 28,
  compile 36; anything above 28 goes into `J/Newer.java`.
- The host drops unknown ops silently (`J/AppView.java:667`, `:814`), and unread rare groups are skipped because
  each op is length-prefixed. So nothing fails loudly while a group is missing: test pixels.

## 1. What we have, and what is done

| Feature | State on Android |
|---|---|
| Native View factories | open, and core missing (above) |
| Fonts: real bold/italic files | open. `J/Fonts.java:43-45` takes one `fonts/<family>.ttf/.otf` asset and synthesizes weight and italic (`:25`) |
| woff, register at run time | open. Core sends `BN_OP_FONT` (57, `R/native/wire.blood:746`, `R/native/event.blood:447`); `J/Wire.java` has no such command |
| Language of a text | open (`lang` is on the wire, `R/native/wire.blood:366,407`; host ignores it) |
| Features, axes, shadow, holes | open. `J/TextBlock.java:97` reads only the `cut` byte of the text's tail |
| Filters, drop shadow, backdrop, blend of views, clip path, mask, bg-in-text, smooth, 3D, ripple, elevation | open. `J/Look.java:51-106` reads flags up to 8192; rare groups start at 0x4000 |
| Blur of a node | DONE: `J/NodeView.java:698-706,735` (`Newer.Softened` `J/Newer.java:107` on 31+, software `Blur` else) |
| Blend of drawing operations | DONE for drawings only: `J/Newer.java:41`, `J/Drawing.java`; test `LooksTest.java:247` |
| Gradients to a corner, radial sizes, stops in points | DONE in the core: `Look.sized` (`R/packages/style/sides.blood:310-337`, called `R/native/scene.blood:388`). Host gets plain forms. Add no host code |
| Order of 2D transforms, own-size moves | DONE in the core (same function flattens steps into `transform`); only 3D reaches the host as `steps` |
| Images: decode, fit, tint | partly: `J/Pictures.java:44-80` reads fit, tint, density, uri; max side 4096 (`:41`), not the size shown |
| Images: position, hard pixels, blur | open (written by the core after `uri`, `bn_wire.h` `BnImage`; host never reads them) |
| Raw pixels | unverified: `R/packages/images/pixels.blood` makes them; check what a `uri` looks like to a host after "pictures" lands |
| Drawing as PNG | open, needs core |

`Gradient` on the wire: `R/native/wire.blood:139-145` turns `.Corner`/`.Reach` into plain ones.

## 2. How nsh does it (copy these numbers)

### 2.1 Native views (`NJ/NshComponent.java`, `NshComponentContext.java`, `ComponentBox.java`)
- Interface: `view()`; `setProp(name, value)` (String, Number, Boolean, List, Map; `null` = removed; all set props come
  right after creation); `command(name, args)` default nothing; `focus(direction) -> bool` default false
  (FOCUS_FORWARD = `View.FOCUS_FORWARD`, FOCUS_BACKWARD, FOCUS_PROGRAMMATIC = 0); `blur()`; `destroy()` exactly once
  (element removed, app stopped or replaced); `Factory.create(context)`. All on the UI thread.
- Context: `getContext()`, `emit(event, data)` (any thread), `setSize(w, h)` in dp (any thread; used only along
  dimensions the style leaves open), `focusNext()`, `focusPrevious()` (any thread). `NJ/NshView.java:812-833`.
- Container (`ComponentBox.java`): the view is its only child, measured EXACTLY at the box size, laid out at 0,0.
  Decoration, frame and touches belong to the box. A component that never calls `setSize` measures 0 (docs
  `website/docs/native-components.md:283-286`).
- Registration: `registerComponent(name, factory)`; names `nsh/...` refused with a warning (`NJ/NshView.java:737-742`);
  again replaces; one component per element made from then on. No factory: empty box, warned once per name:
  "no native component is registered as `name`: it renders an empty view" (`NJ/Mounter.java:1245-1256`).
- Focus: Tab stop only with explicit `focusable` and enabled (`NJ/Mounter.java:4878-4885`). `focus()` that throws or
  returns false leaves focus on the box. `blur()` when focus leaves the subtree. Detach calls blur unless the view is
  only moving (activity remade).
- `destroy()`: clear the reference first, then call, `removeAllViews` in `finally`. A component deleted on a page that
  still animates leaving is destroyed and replaced by a still picture of itself (`Mounter.java` `freezeDeleted`, ~1470).
- Exceptions thrown by a component are caught per call (`N/src/component.rs`, unverified lines).

### 2.2 Fonts and text (`NJ/TextLayouts.java`; ranges from reading, spot-check before copying)
- `registerFont(family, bytes, minWeight, maxWeight, italic)` 86-113: bytes to `cacheDir/nsh-fonts/<hash>.ttf`,
  `Typeface.createFromFile`, several faces per family, duplicates skipped, caches cleared.
- Family string is a comma list with quotes and backslash escapes (238-282); quoted names are never generic. Generic:
  `system-ui, sans-serif, ui-sans-serif, -apple-system, BlinkMacSystemFont` = DEFAULT; `monospace, ui-monospace`;
  `serif, ui-serif` (314-333).
- Face choice (172-197, 296-311): score = |weight - nearest weight the face covers| + 1000 if italic differs. Exact
  weight and italic: as is, else `Typeface.create(base, w, italic)` (API 28). Variable face: instance with `'wght'`
  (388-399); a `wght` in the style's own axes wins (419-422). API 29+: the rest of the list as
  `CustomFallbackBuilder` fallbacks (340-372). Android 16 paint keeps axes (402-416). LruCache 64 (122-161).
- Features: `setFontFeatureSettings` per run; bit set writes `'smcp', 'onum', 'lnum', 'tnum', 'pnum'` (1713-1722).
  letterSpacing = spacing / fontSize.
- Text shadow: `paint.setShadowLayer(max(0.01, radius*density), dx, dy, color)` (765-777).
- Boxes inside a line: `ReplacementSpan` that draws nothing (1475-1537); BASELINE=0, TEXT_TOP=1, TEXT_BOTTOM=2,
  MIDDLE=3 set the metrics.
- Backgrounds of runs: neighbours with equal color, node, radius, top and bottom are merged (866-885).
- woff/woff2: the core decodes before the text engine sees it (`crates/nsh-core/src/text/woff.rs:1-3`).
- Language: nsh Android sets no text locale for drawing (no `setTextLocale` in the sources; `Mounter.java:85` is the
  app language used only for screen-reader state words). Our wire asks for more (letter forms, breaks, voice):
  use `paint.setTextLocale` per run (`LocaleSpan`), see 3.
- Word ranges for the editor: `BreakIterator.getWordInstance`, none inside a surrogate pair (`NJ/TextLayouts.java:71-84`,
  `N/src/words.rs`). Our editing package has its own word rules: nothing to do in this package.

### 2.3 Continuous corners (`NJ/Decor.java:409-495`), SMOOTHING = 0.6
Per corner, radius r = max(rx, ry); scale su = rx/r, sv = ry/r; budget = max(r, min(share_h/su, share_v/sv));
smoothing = clamp(budget/r - 1, 0, 0.6); p = min((1+smoothing)*r, budget); arc = pi/2*(1-smoothing);
arcLen = sin(arc/2)*r*sqrt2; alpha = (pi/2 - arc)/2; p3p4 = r*tan(alpha/2); beta = pi/4*smoothing;
c = p3p4*cos(beta); d = c*tan(beta); b = max(0,(p-arcLen-c-d)/3); a = 2b.
Path: line to (-p,0); cubic (-p+a,0)(-p+a+b,0)(-p+a+b+c,d); arc as one cubic around (-r,r) from -pi/4-arc/2 to
-pi/4+arc/2 with k = 4/3*tan(arc/4)*r; cubic (0,p-a-b)(0,p-a)(0,p). Local frames per corner and `share()` are at
`Decor.java:430-440` and `:473`: port the function as it is. It must feed fill, border, clip, shadow path and ripple
mask alike (shadow caching uses k = 1.6 for continuous, ~863; unverified).

### 2.4 Filters, drop shadow, blend (`NJ/Effects.java`, `N/src/encode.rs:1481-1513`)
- nsh's order: all color filters composed into one 4x5 matrix, then one blur (sum), then one drop shadow (the widest
  blur; last of equals). Our wire sends a list (`BnFilter`), consecutive color filters already composed by the core
  (`R/native/wire.blood` `Out.filters`), so apply in list order.
- Android `ColorMatrix` offsets are 0..255; ours are 0..1: multiply column 5 by 255.
- API 31+: `RenderEffect.createColorFilterEffect`, `createBlurEffect(r, r, DECAL)` with r = blur*density chained over
  it. Drop shadow = source tinted SRC_IN with the color, blurred with blur/2, offset, then
  `BlendModeEffect(shadow, source, SRC_OVER)`.
- Below 31: only the matrix, by a hardware layer `Paint` colorFilter. Ours can also do blur in software (`NodeView.blurred`).
- Blend of a view: hardware layer with `paint.setBlendMode`, API 29+. Our codes (`R/native/wire.blood:84-90`) are the
  draw codes with `PlusLighter = 8` and `PlusDarker = 26`; `Newer.blend`'s table has 26 entries (0..25), so handle 26
  (nsh uses DARKEN).

### 2.5 Clip, mask, gradient text
- Clip kinds (`N/src/encode.rs:1351-1388`; ours `BnShape`, `desktop/host/bn_wire.h:199`): inset = 4 offsets as
  px + share and 4 radii; polygon nonzero or evenodd (kind 2). Resolve on each size change (`NJ/Decor.java:161-260`).
  Shape clips everything including outline, shadows and children (`Decor.java:286-300`).
- Mask: `saveLayer` over the view's drawing rect (includes scroll offset), clipRect, draw all, then `drawPaint` with a
  DST_IN gradient shader (`Decor.java:1298-1330`). Only the top mask layer counts in nsh; we have one gradient.
  Empty rect: no layer. `drawPaint`, not `drawRect`, so rotated views do not leak.
- bg in text: `saveLayer(null, SRC_IN)` over the glyph layer, fill color then gradients (`Decor.java:1361-1380`).

### 2.6 3D, perspective, backface
- nsh: `setRotationX/Y`, mirroring, camera distance = |density^2 * (-1/term) * sqrt5|, default term 0.00078125,
  set only when it differs by more than 1e-5 relative (`NJ/Mounter.java:2283-2355`).
- Backface: hidden if `cos(rx)*cos(ry) < 0` -> `INVISIBLE` (`Decor.java:1726-1733`).
- Ours differs: `steps` is a list (kinds `bn_wire.h:201-203`, last applies first, degrees) and `perspective` belongs to
  the PARENT box, looking at its middle. Build one 4x4 per child from parent eye distance and its steps. A View has
  only rotationX/Y/Z, scale, translation, pivot and cameraDistance: arbitrary step orders and a parent's eye do not map.
  Practical route: `android.graphics.Camera`/`Matrix` -> `setAnimationMatrix` (API 29; nsh `Skew.java:29,61`) or, at
  28, `canvas.concat` in the parent's `drawChild`. Either way hit testing (`J/NodeView.java:613-690`) needs the inverse
  of the same matrix.

### 2.7 Ripple and elevation (`NJ/Mounter.java:2357-2450`, `Ripple.java`)
- Wire: `BnMore` ripple, borderless, foreground, color (0 = theme `colorControlHighlight`, fallback 0x1f000000),
  radius (0 = fill the box), elevation in points (`bn_wire.h:214-231`).
- Mask = white path of the box's shape, or null if borderless. radius > 0: `setRadius(round(radius*density))`.
  foreground: `setForeground`, else background = LayerDrawable{decor, ripple}. Borderless: nearest ancestor needs a
  background to draw on (`Decor.java:127-160`). Press: `setHotspot(x, y)`, state {pressed, enabled}; release {enabled}.
  Only boxes, text boxes and image boxes. Rebuild the mask when radius or shape change.
- `Ripple.java`: exit is 375 ms after up to 450 ms on Android 12+; SETTLE_MS = 1000 keeps redrawing backdrops; it is
  skipped when drawing into a backdrop picture.
- Our NodeViews draw their own background in `onDraw`; a RippleDrawable drawn there needs `setCallback(this)`,
  `verifyDrawable`, `drawableStateChanged`.
- Elevation: `setElevation(dp*density)` and the box must not clip children that way (`Mounter.java:1811-1814`). The
  system shadow needs an outline provider with our shape and parents with `clipChildren=false`.

### 2.8 Backdrop blur (`NJ/Backdrop.java`, API 31+; nothing below)
- A `RenderNode` holds what is behind the view (ancestors' backgrounds plus siblings drawn before), recorded in
  `OnPreDrawListener`, drawn by the view's background clipped to its shape, under its own bg and children.
- Deviation in px: sigma = 0.57735*px + 0.5; if sigma > 4, record at scale 4/sigma with radius (4-0.5)/0.57735.
  `createBlurEffect(..., CLAMP)`.
- Record into a `Picture` first, directly into the node when content cannot draw in software (WebView, video, views
  with RenderEffect or a layer) or is costly (COSTLY 1 000 000 ns, WALK 20 000, RETRY 30). Re-record only when
  something in the recorded rect (visible rect grown by blur+1) changed. Skip when not shown or off screen (discard
  the display list). Dialog windows draw the window under them too (`:196-300`).
- `BackdropWatch.java` tracks changes (not read). Start simple: re-record when any node in the same Scene batch
  changed or scrolled; optimize after it is right.
- `onlyBackdrop` and the `Decor.drawsWithoutNode` outline rule (`Decor.java:288-295`) matter: a software canvas does not
  apply outline clipping, so clip explicitly while recording.

### 2.9 Glass and material
`NJ/Glass.java` (API 33, AGSL from line 62): REGULAR_SIGMA 10, CLEAR_SIGMA 3 pt, SWELL 16 pt; springs
SWELL_K 960/C 50, PRESS_IN 900/60, PRESS_OUT 120/22, GLOW 300/35; steps of at most 4 ms; blur radius =
max(0, (sigma_px - 0.5)/0.57735). Below 33 nsh draws a plain blurred backdrop (`Decor.java:702-715`).
Our header says otherwise for non-Apple (`bn_wire.h:939-950`): glass "the background says enough"; material "a blurred
backdrop comes near it". See questions.

### 2.10 Pictures (`NJ/ImageBox.java`, `ImageFit.java`, `CoverDecode.java`, `Images.java`)
- Position: default 0.5/0.5 as share; flags bit "from end", bit "share" (`ImageBox.java:68-74`). Ours is `BnOffset{px,
  share}` of the room left, negative room for larger pictures.
- Hard pixels: `setFilterBitmap(false)` (`ImageBox.java:76-83`); ours sets true at `J/Pictures.java:248`.
- Blur of a picture: stack blur on the image thread on a copy, radius at most 254, radius in px (`Blur.java`).
- Natural size (`ImageFit.naturalPoints`): declared size if finite and > 0, else SVG points, else source pixels / file
  density (bad density = 1); downsampling never changes it.
- Decode size (`CoverDecode.java`): requested side = longer side of the view in px; for cover and stretch,
  `ceil(max(w,h) * max(coverW/w, coverH/h))`, never below the view's side, at most 8192 and 64 MiB of ARGB.
  `ImageDecoder.setTargetSize(exact)`, never enlarging; power-of-two sample otherwise. Grown views decode again
  (`Mounter.java:3495-3590,3675`); the old picture stays meanwhile. Zoomable pictures keep the sample size.

### 2.11 Drawing as PNG (`NJ/CanvasRender.java`; `N/src/encode.rs:992-1013`)
Request: id, width, height in px, scale, format (0 = PNG). One worker thread; load the drawing's images first (failed
ones skipped); transparent ARGB_8888 width x height, draw at `scale`; PNG; codes RENDER_FAILED 0, RENDER_TOO_LARGE 1
(OOM or IllegalArgumentException); recycle; answer on the UI thread.

## 3. Form in our code

Everything below is Java unless it says Blood. Hosts do not add looks to the core; send needs as core_changes.

- `J/Look.java`: after the last known flag, read rare groups in bit order exactly as `bn_wire.h:361-` does (0x4000
  filters, 0x8000 backdrop, 0x10000 blend, 0x20000 shape, 0x40000 mask, 0x80000 steps, 0x100000 perspective, 0x200000
  animation, 0x400000 timings, 0x800000 accent, 0x1000000 bg_in_text, 0x2000000 smooth, 0x4000000 back_hidden,
  0x8000000/0x10000000 presses, 0x20000000 more). Keep them in one nullable `Rare` object, as the C decoder does.
  A group you only read still has to be consumed in order. Keep `between()`/animate bits `FILTER=64, SHAPE=128,
  MASK=512` (`bn_wire.h` BN_ANIMATE_*; host has 1..16).
- New `J/Corners.java` (path from corners, continuous flag), used by `LookPainter`, clip, ripple mask, shadows.
- New `J/Effects.java` (filters, blend layer, drop shadow; API parts in `Newer`), `J/Backdrop.java`, `J/Ripple.java`,
  `J/Depth.java` (matrix for steps and its inverse). Each begins
  `// Ported from nsh crates/<path> (Apache-2.0, Copyright 2026 Longbridge), changed.` as `J/TextBlock.java` does.
- `J/NodeView.java`: `setLook` (`:281`), `draw`/`onDraw`/`dispatchDraw` (`:698,775,795`), `transform` (`:533`),
  `at` (`:613-618`, honour clip shape only if the core does not; the header says the core does).
- `J/TextBlock.java`: read tail `cut, at, n x (span, letters), holes` (`bn_wire.h:557-571`); apply spans
  (`MetricAffectingSpan` for features, axes, locale, raise; `LeadingMarginSpan` for indent; `ReplacementSpan` for
  holes, size from the wire, U+FFFC). Measure and draw from the same object so the sizes agree (`bn_wire.h:951-954`).
  Trap: `case` or features on a run must not change the text offsets links and selection use.
- `J/FieldBox.java`: `BnField` ends in letters (`bn_wire.h:590`): caret and selection colors, features.
- `J/Fonts.java`: `register(path)` for command 57; family name and weight range must come from the file (name table,
  `OS/2`, `fvar`): `Typeface` does not give them. Keep a list of faces per family with the scoring above. woff is
  zlib per table (`java.util.zip.Inflater`); woff2 needs brotli plus a glyf transform, which the JDK does not have
  (unverified that Android exposes none) -> ask core for a decoder. After registering, the host must change the value
  it sends as `d` of the ENV event (`J/AppView.java:262,313-316`) by adding a counter into the hash, so texts are
  measured again. A field must not get its stored content back then (`for-others.md:181`).
- `J/Pictures.java`: read `x, y, hard[, blur]`; cache key includes decode size and blur; pass the size in px from
  `NodeView.showImage` (`:374`) and decode again when the box grows.
- Native views, public Java API (neighbour: `AppView` as the thing an embedding app holds; suggestion):
  `blood.host.Component { View view(); void set(String name, Object value); default void command(String, Object);
  default boolean focus(int direction); default void blur(); default void destroy(); }`,
  `Component.Factory { Component create(Component.Context c); }`,
  `Component.Context { android.content.Context context(); void emit(String event, Object data);
  void size(float wDp, float hDp); void focusNext(); void focusPrevious(); }`,
  `AppView.register(String name, Component.Factory)` (refuse the core's reserved prefix, whatever it is).
  In Java (R8): keep the interfaces in `mobile/android/proguard.pro`. Attribute values: map the core's JSON-like type to
  String/Double/Boolean/List/Map with `org.json`.
  `emit` from any thread -> `post` to the UI thread -> a new event to the core; `size` -> the same, and the core lays out
  again (nsh: `componentSize`, `set_component_size`). Both need core ops: list them in core_changes if the landed core
  does not have them. What goes through the bytes: create/remove of the node kind, attributes changed only, commands in
  order, frame and look as for any node. The host keeps the registry and the view.
- PNG: render with `J/Drawing.java` into a Bitmap off the UI thread (check `Drawing`'s use of `Pictures.known` from a
  worker); answer with the event the core defines.

## 4. Tests

Pixel tests go in `LooksTest.java` with `checks/looks.blood` (helper `is(name,x,y,color)`); add tiles there.

nsh's own:
- `N/tests/java/com/longbridge/nsh/CoverDecodeTest.java:14-56`: view 468x300, image 780x5064 -> side 3039, sample 1,
  exact 468x3039; not covering -> 468, sample 8; 2000x1333 at 1080 -> 1080x720; 200x100 at 1080 stays; 100x90000 -> 8192.
- `ImageNaturalFitTest.java:9-92`: 240x150 at density 3 -> 80x50 pt; declared size beats pixels; NaN density -> 1;
  534x294 px view, 60x40 pt, "none" centered -> rect 177,87,180,120; from-end x=200 px, y=20 -> 154,154,180,120;
  cover 100x100 into 400x200 -> 0,-100,400,400.
- `VariableWeightTest.java`: a registered variable font (its bytes are inline) draws at the asked weight.
- `MaskImageTest.java:20-60`: all boxes draw through the mask; empty viewport opens no layer; mask uses drawPaint.
- `BorderCornersTest.java:50-60`: rounded card's corners whole (use with continuous corners).
- `CornerGradientTest.java:8-27`: core's job now; no host test.
- TS: `N/tests/image-fill.test.tsx:55` wide image filling a square is sharp; `image-larger.test.tsx:63` sharp once the
  view grows (edge blur < 8); `image-none.test.tsx:60` own size does not shrink; `image-unsized.test.tsx:5` 120x60
  reported; `skew.test.tsx:14-24` touches follow a skew.
- Scripts `tests/{dialog-backdrop,scroll-stretch-backdrop,web-backdrop}/run.py` need a device (not read).

Attacks: register nothing -> one warning, empty box; factory or `set` throws; `view()` returns a view with a parent;
removed while focused, while `emit` runs on another thread, emit/size after destroy (dropped); destroy exactly once on
remove, on app stop, on reload, on activity recreation (not at all if the view moves). setSize NaN, negative, 1e9;
called inside create. Command for a removed node. Fonts: missing, truncated, huge, not a font, same file twice, woff
with a lying length (cap the inflate). Features string with quotes; axis tag not 4 letters. Text: empty with a shadow;
hole of 0 or 1e7 size; right-to-left with indent, holes and backgrounds; emoji and surrogates next to U+FFFC.
Looks: blur 1e9, 0 size box, 10 000-point polygon, polygon of 1 point, 20 filters, mask on a scrolled box, rotateY 90
(edge on) and 180 with back_hidden, backdrop inside a backdrop, a filter on the view that holds an input, a node
removed while its ripple or backdrop runs, look arriving again without the group (must clear it).
Picture: 1x40000, 0x0, decode failing after a good one, size change while decoding.

## 5. Order of work (each lands alone)

1. Read all rare groups in `Look.java` into `Rare` (no drawing), plus a test that a look with every group still draws
   its bg. Then `presses`, `accent` (on controls), `cursor`.
2. `Corners` with continuous; clip shape; mask; bg-in-text.
3. Filters and blend of views (31/29 paths, software blur fallback, matrix on 28).
4. Pictures: position, hard, blur, decode at shown size, re-decode on growth.
5. Text tail: shadow, lines, features, axes, lang, indent, runs, raise, holes, bg padding; fields.
6. Fonts: command 57, faces and weights, woff; then asset naming for several files per family.
7. Ripple, elevation; then 3D steps, perspective, backface and hit testing; keyframes and timings if no other package
   took them (check `package.py` for motion on Android: unverified).
8. Backdrop blur; material as blurred backdrop.
9. Native views (after core), then drawing as PNG.
10. Glass, only if the answer below is yes.

README of `mobile/android`: state what is not shown below API 29/31/33.

Not verifiable on Linux (say so in the report): anything with `RenderEffect` or hardware layers in the real GPU path
(Robolectric native graphics renders some, not all; try and record which); backdrop blur over WebView/video; ripple
animation timing; elevation shadows' look (system light); glass AGSL; fonts and Han forms of a real device; camera and
map views. Below 31: no drop shadow or backdrop through `RenderEffect`; below 29: no view blend.

## Questions for the builder to settle

1. Glass on Android: nsh draws it (33+) but `bn_wire.h:939-950` says hosts without Apple's need nothing. Recommended:
   leave it out, take material as a blurred backdrop.
2. Font files of one family: by file metadata (needed for command 57 anyway) or a naming rule for assets
   (`<family>-700italic.ttf`)? Metadata for both is one code path.
3. woff2: core decoder or not supported on Android? nsh decodes in the core, which is where it belongs for all hosts.
4. Elevation with Android's own shadow (as nsh, needs unclipped parents and outline) or drawn by `LookPainter` shadows?
   The first matches the platform; Robolectric may not show it.
5. 3D below API 29: draw through the parent's `drawChild` or show flat?
6. Audit says "language of a text for Han forms" but nsh Android sets no text locale; our wire's `lang` asks for it.
   Do it (cheap).
