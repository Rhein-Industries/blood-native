# macos: looks and own views

Paths: H = `desktop/host` (in `scratchpad/read`, HEAD 29d30ff), M = `nsh/.../crates/nsh-platform-macos/src`,
A = `crates/nsh-platform-apple/src`. "(unverified)" = not checked. Nothing was compiled or run.
`mobile/ios` includes `appkit_{canvas,look,text}.m` (uikit_canvas.m:3, uikit_look.m:3, uikit_text.m:3):
every change in them must still compile for UIKit, and `uikit_host.h:5` includes `bn_wire.h` itself.

## 1. What exists on our side

The core already sends the looks. The audit and `for-others.md` line "these styles are only fields and are not in
the bytes" is stale for effects and letters: `native/wire.blood:108-125` (LOOK_FILTERS..LOOK_MORE), `:212`
(`rare_groups`), `:372` (`letters_in`), `:437` (image with at, hard, blur), `:746` (`.Font` is op 57).
The host contract is written in `H/bn_wire.h:913-949` (BnRare), `:951-977` (text and letters), `:1036-1047`
(what came later: "GTK has all of it but BnMore, the blur of a picture, lang, bg_*, copies").
`H/gtk_look.c` and `H/gtk_text.c` are the reference implementations. AppKit draws none of the rare part.

The single switch: `H/bn_wire.h:452` frees `l.rare` unless the host defines `BN_KNOWS_RARE` before including.
Only `H/gtk_host.h:5` does. For AppKit, define it in `H/appkit_host.h` ABOVE line 5 (`#include "native_host.h"`,
which includes bn_wire.h at :12). The look then OWNS the pointer: audit every copy and free of a `BnLook`
(`H/appkit_view.m` look_now :123, set_look around :200-210, `bn_look_free` calls). Do not define it for iOS.

Present in AppKit:
- Shadows, gradients, border, outline, radius, clip, opacity, affine 2D transform: `H/appkit_look.m`,
  `H/appkit_view.m:245` (set_transform), `:273` (set_clip).
- `blur` of the look as CIGaussianBlur, radius capped at 200, only under `#ifndef GNUSTEP`: `H/appkit_view.m:405-411`.
- Easing handles COLORS, OPACITY, TRANSFORM, SHADOW, FRAME only (`H/appkit_view.m:123-160`); not FILTER 64,
  SHAPE 128, MASK 512 (`H/bn_wire.h:125`).
- Fonts: system/CSS family list and cache; `bn_fonts_changed` (`H/appkit.m:334`) clears it and re-lays texts.
  `BN_OP_FONT` is NOT handled (`H/appkit.m:590` falls to `bn_app_command`, `H/appkit_app.m:541`, which returns NO).
- Text: `H/appkit_text.m:212` `initWithText:` reads `bn_text` and spans only: no `bn_text_more`, so no letters,
  holes or BN_CUT_CLIP. Selection is drawn with the system color (`:446`). End ellipsis `:285-322`.
- Field letters: `H/appkit_field.m:478` reads `bn_field` (which carries `letters`, `H/bn_wire.h:590-598`) but uses
  the text color for the caret (`:271`, `:397`, `:463`).
- Pictures: file path or `data:`, read on the main thread (`H/appkit_view.m:466-476`), fit and tint and density in
  `draw_image` `:485`; position `x`,`y`, `hard`, `blur` of `BnImage` (`H/bn_wire.h:576`) are ignored (always centered).

Features of the package already done:
- Load events for `BN_WANTS_LOAD` (the audit's "host does not send the event" is stale): `H/appkit_view.m:475`;
  checks `H/appkit_input_checks.m:149-160`.
- Fit, tint, density (drawn by `draw_image`; only load events have a dedicated check, `appkit_checks.m:733`
  `pictures` is about box colors, not images).
- Cut at start and in the middle: the CORE does it; the host sees a text containing the ellipsis
  (`H/bn_wire.h:954-958`). Also shrink-to-fit, pretty wrap and vertical `at` (they arrive as 0 in scenes). Only
  BN_CUT_CLIP is left for the host.
- Own C and Objective-C code can send to the app from any thread: `bn_post(of, bytes)` (`H/post.c:17`,
  `H/native_host.h:63`), read by `View.post` (`native/post.blood:12-24`), test `H/appkit_rough_checks.m:354-367`.
  App to host code: `service Outside` (`native/post.blood:17-33`); `desktop.Alone.send` drops it
  (`desktop/host.blood:88-94`); an app layers its own `Outside` over extern fns, as `system` does
  (`system/package.blood:47-60` shows how a package lists `.m` files). So "called and answering" exists; what is
  left is an example and a check.

Not in the tree at all (core's job): a native element (`native/node.blood:6-18` Kind has no such case,
`:171-180` Content neither), pictures from bytes/pixels (`:58-73` Image is a uri only), load events with
size/progress/reason, size requests, a PNG of a canvas or view, fonts from bytes.

## 2 + 3. Features: how nsh does it, and the form here

### A. Filters and shadow filter
nsh: applies to views only blur, brightness and ONE drop shadow (no general color matrix; images bake blur and
matrix into pixels, M/blur.rs). Order in M/visual.rs:812-918 (`Visual::apply`): foreground blur, shadows, insets,
gradients, outline, brightness, `layerUsesCoreImageFilters = brightness||blur`, backdrop, masks LAST.
- Blur: CIGaussianBlur named `nshForegroundBlur`, `inputRadius` = radius in points; changed by KVC
  `filters.nshForegroundBlur.inputRadius`; images excluded (M/visual.rs:1267-1310).
- Core Animation filters run in LINEAR light. Bracket color work with `CILinearToSRGBToneCurve`,
  `CIColorMatrix`, `CISRGBToneCurveToLinear` (M/visual.rs:1383-1424): 50% grey at brightness 2 drew 176, not 255.
- Brightness below 1 on a fully opaque background (alpha 255) is a black layer of opacity 1-b instead
  (M/visual.rs:1347-1380); above 1, or below 1 otherwise, the matrix (M/visual.rs:648).
- Drop shadow: the one with the widest blur, the last of equals (M/visual.rs:685-702); `shadowColor` = color with
  alpha ff, `shadowOpacity` = alpha/255, offset (x,y), `shadowRadius` = blur/2, no shadowPath (M/decor.rs:907-920).
  AppKit zeroes `shadowOpacity` on appearance change: apply again (M/decor.rs:924; tests/native/image_drop_shadow.rs).

Ours: wire sends a list, each `BnFilter{kind, v[20], color}` (`H/bn_wire.h:189-196`): BLUR v[0]; COLORS 4x5 matrix,
rows R,G,B,A with an offset each, channels 0..1; SHADOW x, y, blur, color. `filters` replace `look.blur` when
present. So do MORE than nsh, as GTK does: chain in list order, COLORS as CIColorMatrix (vectors = the four rows,
bias = the offsets) between the two tone curves, BLUR capped like the existing 200, SHADOW as the layer shadow.
One `bn_filters(const BnFilter*, int) -> NSArray<CIFilter*>` in `appkit_look.m` under `#ifndef GNUSTEP`; reuse it
for backdrop. A CIColorMatrix per element needs `apple_declarations.h` only for what is new.

### B. Backdrop blur, materials, glass
nsh precedence (M/visual.rs:447-468): a macOS material wins; then glass (style not None and class exists); then
blur radius > 0: `Plain` if the view is masked, else `Material` (AppKit chooses the radius).
- AppKit's `backgroundFilters` do nothing; nsh uses `NSVisualEffectView` inserted `NSWindowBelow` all subviews,
  identifier `nsh.backdrop`, `hitTest:` nil (M/visual.rs:1554-1638). The box's own fill goes into a layer ABOVE it.
- `PlainBlur` (M/visual.rs:195-257, :364-409): strips the effect view's private layers, keeps `gaussianBlur` on
  the `Backdrop` layer and sets `filters.gaussianBlur.inputRadius`. Private API; flag it to the reviewer.
- Materials (M/visual.rs:470-490) map 1:1 to our BN_MAC_* (`H/bn_wire.h:214-216`): Titlebar, Selection, Menu,
  Popover, Sidebar, HeaderView, Sheet, WindowBackground, HudWindow, FullScreenUI, ToolTip, ContentBackground,
  UnderWindowBackground, UnderPageBackground. `mac_behind_window` -> blendingMode (:492); `mac_active` ->
  state (:500): BN_MAC_ALWAYS Active, WITH_WINDOW FollowsWindowActiveState, NEVER Inactive.
- BN_MATERIAL_ULTRA_THIN..CHROME (the system materials of iOS) have no nsh mapping on macOS in these files;
  choose one (question 3).
- Glass: class looked up at run time `NSClassFromString(@"NSGlassEffectView")` (M/visual.rs:516, never linked);
  `style` NSInteger regular 0, clear 1 (:582-593); `tintColor` (:596-612); interactive needs
  `effectIsInteractive`, macOS 27 (:522); content is hosted INSIDE the glass view when it clips, or interactive and
  supported (:538-562); corner radius is the shared one, top and bottom swapped as the glass host is not flipped;
  during a layout animation glass is sized once (:1640-1650). Without glass the background "says enough".
- The effect view is reused while the kind stays the same, and only changed properties are written
  (M/visual.rs:1426-1550). A text in such a box must draw ABOVE the effect (tests/native/backdrop_text.rs:1-12).
Ours: new `H/appkit_look.m` method taking `BnRare.backdrop` and `.more`; view order: backdrop view, fill layers,
content. `BNView.wrap`/`inner` hierarchy in `appkit_view.m` must keep hit testing unchanged.

### C. Blend, mask, clip shape, smooth corners
- Blend: `layer.compositingFilter` = string on the view's OWN layer (M/visual.rs:74-109):
  multiplyBlendMode, screenBlendMode, overlayBlendMode, darkenBlendMode, lightenBlendMode, colorDodgeBlendMode,
  colorBurnBlendMode, hardLightBlendMode, softLightBlendMode, differenceBlendMode, exclusionBlendMode,
  hueBlendMode, saturationBlendMode, colorBlendMode, luminosityBlendMode, plusD, plusL. Our enum is
  `H/bn_wire.h:113-119` (BN_BLEND_*, includes PLUS_DARKER last): write a table by index; LIGHTER = plusL.
- Mask: nsh uses only the topmost gradient (M/visual.rs:921-1000); clip shape masks the layer, the gradient masks
  the shape, and both chain with the corner mask (tests/native/mask_corners.rs). Ours has one `mask` gradient:
  draw with `bn_unroll`/`shape_gradient` of appkit_look.m into a CAGradientLayer used as `layer.mask`. A mask
  layer must be resized with the box. Transparent stops take the neighbor's hue (M/visual.rs:1906-1946).
- Shape: `BnShape{kind, inset[4] px+share, radius[4], n points}` (`H/bn_wire.h:202-203`); build a CGPath
  (inset rounded rect, or polygon; EVEN_ODD -> `fillRule` evenOdd) as `CAShapeLayer` mask. nsh: M/visual.rs:705-750.
  Hit testing is done by the core; do not add any. A shadow of a shaped box is cut too (all the box draws).
- Smooth corners: nsh sets `cornerCurve` = kCACornerCurveContinuous (M/decor.rs:1631-1642). Where corners differ
  we use shape masks, so for those port the path of `H/gtk_look.c:41-90` into `bn_outline` (smooth =
  clamp(room-1, 0, 0.6), p = min(1+smooth, max(room,1)), arc = 90deg*(1-smooth), alpha = (90deg-arc)/2,
  beta = 45deg*smooth, c = tan(alpha/2)cos(beta), d = c tan(beta)). The path works on GNUstep and is testable.

### D. 3D: steps, perspective, back side
- Wire: `steps` replace `transform` except its origin; "the last step applies first", degrees and points
  (`H/bn_wire.h:204-207`). `perspective` belongs to the PARENT and looks at its middle (`H/gtk_look.c:470-476`):
  on AppKit set `layer.sublayerTransform` with m34 = -1/max(p,1) around the middle of the box.
- nsh: origin = percent of w/h, matrix = translate(-o) * ops * translate(o) (M/view.rs:430-475); CATransform3D
  m34 = m[11] (:477).
- Order as GTK: translate origin, apply steps in array order with CATransform3DTranslate/Scale/Rotate
  (CA's helpers also pre-multiply, so array order is right; verify with a point), translate back
  (`H/gtk_look.c:450-468`). Skew: set m21 = tan(x), m12 = tan(y). Mind the anchor point (0,0 here,
  `H/appkit_view.m:245-272`).
- `back_hidden`: hide while turned away: element m33 (nsh's m[10]) < 0, from the box's own steps only
  (M/decor.rs:1264-1269; `H/gtk_look.c:477-486`). Presses through: core.
- GNUstep's CATransform3D is affine only (`H/appkit_gnustep.h:149-150`): keep the matrix math in a plain C
  function with no CA types so checks can call it.

### E. Keyframes, timings, accent, presses, cursor
- `timings`: last one whose `props` hits the group, else the look's own (`H/gtk_look.c:488-495`); spring when
  stiffness > 0 (`:500-505`).
- `keyframes` SPIN turn; PING scale to 2 while fading to 0 in the first 3/4; PULSE to half opacity and back;
  BOUNCE up 25% of height and back; `ms`, `delay`, `easing`, `times` (0 = forever); not with
  BN_ENV_LESS_MOTION (`H/bn_wire.h:932-935`). CAKeyframeAnimation on the layer, or the host's existing frame timer.
  Re-adding on every look update restarts the motion: only when keyframes/ms/delay/times change. Removed views
  must lose their animation.
- `accent`: on the node's NSControl itself (`bezelColor`/`contentTintColor`, per control kind; unverified which
  look works for NSSlider/NSSwitch/NSProgressIndicator).
- `presses` 1/2: AppKit views get their own events: 1 = `hitTest:` passes through the box but not its children,
  2 = nothing inside. Check `H/appkit_input.m`.
- `BnMore.cursor` replaces the look's cursor when not AUTO; `ripple`, `elevation`, `blur_behind_window`: nothing.

### F. Text: letters and gradient text
Where: `H/appkit_text.m` `initWithText:` :212, drawing :431, `bn_measure` :596 (must use the SAME object, so reading
`bn_text_more` there fixes measure and draw together). Read after the spans: `bn_text_more` (cut, at, n), n times
(u32 span, `bn_letters`), then u16 holes (`H/bn_wire.h:542-570`; reader `:470-500`). Model: `H/gtk_text.c:270-320`.
What can widen or heighten (so measure it): indent, runs, raise, features, axes, lang, bg_pad_x.

| field | AppKit form |
|---|---|
| lined: color, form, width, offset | own drawing after glyphs (NSUnderlineStyle has no offset or width). nsh default: thickness size/16, center max(ceil(t/2),1) below baseline (nsh-core style.rs:500-505); solid lines skip descenders (A/core_text.rs:373-416, `ink_gaps` :649); double = lines at y±t; dotted dash {0,2t} round caps; dashed whole dashes over the whole line; wavy amplitude 1.5t, period max(4t,4) (A/core_text.rs:845-905) |
| shadows | one `NSShadow` per run is not enough for several: draw passes, last first (`bn_wire.h:962`). nsh: offset (x, -y) in a y-up context, blur = radius (M/text.rs:3019-3030) |
| raise | NSBaselineOffset. SUB -(floor(s/5)+1), SUPER floor(s/3)+1, POINTS by, SHARE by*line height (1.2*s if none), TOP/BOTTOM align ascent/descent with the surrounding letters, MIDDLE s/4-(asc-desc)/2 (`H/gtk_text.c:150-172`) |
| indent | paragraph firstLineHeadIndent (first span only), clamp ±10000 |
| features | CTFontDescriptor `kCTFontFeatureSettingsAttribute` with OpenType tag/value (M/text.rs:205-233). Equal-width digits = `tnum` 1 (bits in `packages/style/letters.blood`, core turns them into features; unverified) |
| axes | CTFont variation per axis, value clamped to its min..max, unknown ignored (A/core_text.rs `with_axes` :150-200) |
| italic without a face | shear tan(14deg), advances unchanged (A/core_text.rs:95-112); ours uses NSObliqueness 0.21, keep |
| selection | BACK rects of the given color under the letters, letters keep color. nsh: none = 0x007AFF; opaque color drawn at 30%, translucent as written (M/text.rs:2262-2285, nsh-core selection.rs:1406). Ours today uses `NSColor.selectedTextBackgroundColor`: keep that for none (question 4) |
| caret (fields) | `insertionPointColor`; none = text color. Selection in fields: `selectedTextAttributes` background, 30% rule (M/text_input.rs:4160-4185). Set on the shared field editor at each focus |
| clear | clear color |
| runs | baseWritingDirection and natural alignment |
| lang | NSLanguage attribute (nsh sets language only for CJK ranges, M/text.rs:800-960) |
| bg_radius, bg_pad_x, bg_pad_y | own rounded box per line, font-high; pad_x is room in the line (kern at both ends of span); no host does it yet |
| antialiased | CGContextSetShouldSmoothFonts(false) around glyphs only (M/text.rs:4550-4568; test :5445) |
| copies | a copy of a selection touching the span gets `copies` instead (ellipsis, hidden words): copy code must honor it |
| BN_CUT_CLIP | no ellipsis, lines limited (`t.lines`, 1 if no wrap) |
- Holes (views inside a line): U+FFFC text gets an `NSTextAttachment` with bounds (0, m - h/2, w, h), m = middle of
  the letters = (ascent - descent)/2 above the baseline (`H/gtk_text.c:303-315`), w,h clamped 0..1e5; draws
  nothing (attachment cell with no image; unverified on GNUstep). The core places the child view over it. A fixed
  line height must not move the baseline (M/text.rs:607-690 explains nsh's strut rule).
- Gradient text (`bg_in_text`): nsh clips the background and gradients to glyph OUTLINES
  (A/background_clip.rs: color first, gradients bottom first, linear length |w sin|+|h cos| default 180deg,
  conic from up; hidden runs excluded; color emoji show nothing). Ours: look layers must NOT draw bg/gradients
  for such a text; draw in the ink: glyphs into a transparency layer, then `kCGBlendModeSourceIn` fill with the
  background (same trick as tint in `draw_image`), letters' own color painted after. Color emoji differ.

### G. Fonts from the app
nsh M/text.rs:1923-1975: data written to `<tmp>/nsh-fonts/<16 hex hash>.font` (tmp then rename),
`CTFontManagerRegisterFontsForURL(url, kCTFontManagerScopeProcess)`, error 105 (already registered) is success,
font cache cleared, a counter bumped so layouts are redone (M/text.rs:119).
Ours: `case BN_OP_FONT:` (path only) in `H/appkit.m` apply before `default`; register; on success
`bn_fonts_changed()` (which already sends ENV so `d` goes up, `bn_wire.h:1046-1047`). Warn and ignore a bad file, as
`H/gtk_text.c:31-37`. Family must be found by its family name; verify the resolved `familyName`
(M/text.rs:280-301). Add the declaration to `scripts/apple_declarations.h`. GNUstep: CTFontManager is absent
(unverified): guard with `#ifndef GNUSTEP`, or on GNUstep use fontconfig in the check only.
Do not re-set field contents from the stored copy in `bn_fonts_changed` (`for-others.md`, "every host" line; the
loop at `H/appkit.m:337` re-sets only views with `text`, keep it so).

### H. Pictures and canvas file
- Place: `x`/`y` are `BnOffset`: left = px + share*(box_w - w) (share of the free room, negative when larger)
  (`H/bn_wire.h:573-576`); today always centered (`H/appkit_view.m` `at` computation in draw_image).
- `hard`: `kCGInterpolationNone` (nsh nearest filter, M/decor.rs:330-405). `blur`: blur the picture only, box
  edge sharp: clip to box and blur pixels (nsh stack blur, radius rounded and clamped 0..254 px, M/blur.rs);
  CIGaussianBlur on a CGImage (clamp edges first) cached by (uri, radius).
- Decode off the main thread: ImageIO on a queue, then on main: check node still exists and uri is the same, set,
  send BN_EV_LOADED. Checks must `run()` until events. Coordinate with the "pictures" package, which may own this.
- Events with size, progress, reason; size request; bytes/pixels: core first. nsh shapes: Load carries size in
  whole points, Error message, LoadEnd after either, failures keep the placeholder (M/image.rs:2172-2235,
  size request M/image.rs:1655-1715: header first, decode only if the header cannot say).
  Pixels: A/rgba.rs (straight RGBA, sRGB, opaque skips alpha without copy, else premultiplied copy).
- Canvas as file: nsh M/canvas/offscreen.rs: request (id, drawing, width x height px, scale, format); images load
  first (each uri once, a failed one draws nothing); painted off main with y down; answered with bytes or a
  failure ("TooLarge" for impossible sizes). No command for it in our core: nothing to do until the core has one.
  Then `H/appkit_canvas.m` `bn_canvas_paint` into a CGBitmapContext + ImageIO.

### I. Own views (NSView factories)
nsh contract (M/native.rs:119-235, website/docs/native-components.md):
- Registry per app, name -> factory; names starting `nsh/` refused; unknown name: empty box, warned once
  (M/native.rs:254-281).
- Factory gets a context; component: `view`, `set_prop(name, value|nil)`, `command(name, args)`, optional
  `focus(direction) -> bool` (Forward/Backward/Programmatic), `blur()`. Context: `emit(name, json)`,
  `set_size(w,h)` points (used only on open dimensions), `focus_next()`, `focus_previous()`; callable from any
  thread.
- Order: container view made (styled like any view), then factory, its view fills the container and follows it;
  every prop once right after; later one call per changed prop, unordered, equal values dropped; commands after
  earlier prop changes (M/native.rs:869-904; docs "How props arrive").
- A component is a leaf, not a Tab stop unless the element is `focusable`. Focus: when the container becomes
  first responder ask `focus(dir)`; first responder leaving view+descendants -> `blur()`, and the node's blur
  event if focus had been handed in (M/native.rs:1321-1405; tests/native/component_focus.rs). `focus_next` runs
  on the next main-queue turn (M/native.rs:212-228).
- Deleted: a focused one hears `blur` first, then dropped (M/native.rs:409-426). Its callbacks may re-enter the
  host: take it out of the table during the call (M/native.rs:1425-1438).
Form here (the wire op and node kind come from core; adapt names to what lands):
new `H/appkit_native.m` + public `H/bn_component.h`:
```
@protocol BNComponent <NSObject>
- (NSView *)view;
- (void)set:(NSString *)name value:(nullable id)value;
@optional
- (void)command:(NSString *)name args:(nullable id)args;
- (BOOL)focus:(BNFocus)direction;
- (void)blur;
@end
@protocol BNContext <NSObject>   // thread safe
- (void)emit:(NSString *)name data:(nullable id)data;
- (void)setSize:(NSSize)size;  - (void)focusNext;  - (void)focusPrevious;
@end
void bn_register_component(const char *name, id<BNComponent> (^make)(id<BNContext>));
```
Add the file to `desktop/package.blood:76-92` (c_sources; `check-gnustep.sh` globs `appkit*.m`). The app's own `.m`
files come through its package's `Link` (model `system/package.blood`). Registration must happen before the first
batch. `set_size` reaches the core as the measure of that node (`H/appkit_text.m:596` `bn_measure` gets a kind for
it, or the core sends events). Stays in the core: layout, which props changed, stand-in for tests, warnings.
All of this is testable on GNUstep with a fake component in a check.

## 4. Tests worth having

nsh (M = macos crate):
- M/visual.rs:2179 brightness 2 (or <1 on a transparent bg): filters are [toSRGB, CIColorMatrix(scale), toLinear].
- M/visual.rs:2307 brightness 0.5, opaque bg, 80x40, radius 6: a veil layer opacity 0.5, no filters; 1.0 removes it.
- M/visual.rs:2382 transparent bg -> matrix, no veil; opaque -> veil, no matrix; switching removes the other.
- M/visual.rs:2423 alpha 254 background: not opaque.
- M/visual.rs:2140 blur set, changed, removed: one filter, new inputRadius, then none.
- M/visual.rs:2550 no style -> no backdrop; blur 12 -> Material, masked -> Plain; material beats glass beats blur.
- M/visual.rs:2093 blurred inset shadow: alpha at the edge about 110..128.
- M/text.rs:4739 selection 0x2563eb33 -> as is; 0x2563ebff -> alpha 0x4d; none -> 0x007aff4d.
- M/text.rs:4800 baseline shift: none keeps height 24 lines; large shift grows the line.
- M/text.rs:4951 'fwid' 1 wider, 'fwid' 0 and normal equal. :5050 indent moves each paragraph's first line.
- M/text.rs:5637 underline breaks at descenders; :5779 dashed starts and ends with whole dashes; :5995 clipped
  background only inside glyphs, hidden run shows nothing; :6120 attachment placed by its own baseline.
- M/blur.rs:185 9x9 point, radius 2 spreads; flat 100 radius 3 stays 100.
- M/decor.rs:1764 clipping keeps the mask hiding children and the shape mask.
- M/canvas/offscreen.rs tests: red top half at scale 2, 3x2 PNG header, huge sizes "too large".
- tests/native: mask_corners, backdrop_text, component_focus, image_drop_shadow (appearance change).

Attacks for our checks (`appkit_look_checks.m`, `appkit_input_checks.m`, `appkit_rough_checks.m` style):
empty filter list; 1000 filters; NaN/huge matrix, radius, steps, perspective 0 and negative; polygon with 0/1/2
points; mask on a 0x0 box; broken/truncated rare buffer (no leak, no free twice: run the leak checks while looks
with rare are replaced, eased and removed); hole for a span out of range, hole of 1e9; letters for span >= spans;
right-to-left text with holes and indent; unknown feature tag; BN_OP_FONT with missing file, a text file, the
same font twice; huge image with blur; node removed while its image decodes or its component emits from a thread;
component that removes itself in `command`; command to a node that is gone; keyframes then removed.

## 5. Order of work (each lands alone)

1. Pictures: position, hard pixels, blur, checks for fit/tint/density. GNUstep-checkable. No dependency.
2. `BN_OP_FONT`. Small. Mac only to verify.
3. Letters and `bn_text_more` in `appkit_text.m` (draw+measure), clip cut, selection/caret colors, field letters,
   holes, gradient text. GNUstep-checkable mostly (fonts/features weakly). iOS shares the file: keep compiling.
4. Define `BN_KNOWS_RARE` with ownership checks; then CG-testable rare: shape, smooth corners, mask, presses,
   back_hidden, timings, keyframes (timer), accent, cursor.
5. 3D steps and perspective (C matrix function + checks).
6. Mac-only: filters, backdrop, materials, glass, blend. Verify with `scripts/check-gnustep.sh --types`
   (new API goes into `scripts/apple_declarations.h`) and `scripts/first-mac.sh`; no runtime proof here.
7. Own views, after the core's node kind has landed. Plus the example of own code calling and answering.
8. Canvas/picture bytes, events with size/reason: only after core and "pictures".

Not verifiable on Linux: anything CI, `compositingFilter`, NSVisualEffectView, glass, continuous `cornerCurve`,
real 3D (`sublayerTransform`), CTFontManager, font features and variable axes as CoreText shapes them, VoiceOver.
GNUstep's layer has `mask` and `masksToBounds` (`H/appkit_gnustep.m:694-705`), `filters` is only a property
(`H/appkit_gnustep.h:171`; no effect found), transforms are affine. `pixel()` in `appkit_checks.m:711` reads
colors; on a Mac it redraws without the window server's effects (blur is not seen there).

## Open points
1. PORTING.md says the core package was started early; `scratchpad/early/` held no report. Re-read its final
   form (native element ops, picture bytes) before step 7/8.
2. "pictures" may hand bytes to hosts in a form of its own (its brief: host gets a path): do not invent one here.
3. BN_MATERIAL_* on macOS: no nsh mapping found. Suggest: ultra thin/thin -> HUDWindow or a PlainBlur, regular ->
   Popover/Menu, thick/chrome -> Titlebar/Sidebar. Decide and write it down.
4. Selection color without one: nsh uses 0x007AFF at 30%; our host uses the system color. Keep the system color?
5. nsh ignores general color matrices on views; we draw them as GTK does (a deviation upwards).
6. `gtk.c` and the wire comment say GTK has no BnMore/lang/bg_*: AppKit would be the first; no reference to copy.
