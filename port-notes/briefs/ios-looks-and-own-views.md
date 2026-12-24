# Building plan: ios: looks and own views (slug ios-looks-and-own-views)

Paths: ours are relative to the read copy (scratchpad/read); "nsh:" paths are relative to nsh/src/crates/.
Nothing here was compiled or run. Items marked UNVERIFIED were not opened or are assumptions about UIKit.

## 0. State and ground rules

- Read copy HEAD 29d30ff. The wire has the new looks and letters (db65850). The native element node
  (7e5bc87, branch worktree wt/w-core-looks-texts-pictures-native-element) is NOT in it: a land attempt
  conflicted. Read it with `git show 7e5bc87:desktop/host/element.c` (also bn_element.h, native/element.blood,
  packages/rig/elements.blood) from the read folder.
- The iOS host has never met real UIKit; it is type-checked against own declarations and run against an
  imitation (mobile/ios/README.md:6-9). Every new UIKit/CoreImage/CoreText symbol needs a declaration there.
- appkit_text.m, appkit_look.m, appkit_canvas.m are compiled into iOS (mobile/ios/uikit_text.m:3,
  uikit_look.m:3, uikit_canvas.m:3). Changes there also change the macOS host, and the package
  "macos: looks and own views" (same machine) wants the same text and filter work. Agree on who writes the
  shared parts first.
- Text measuring on iOS is appkit_text.m:596 (bn_measure), so letters/holes change sizes there too.

## 1. What exists, feature by feature

| Feature | State on iOS |
|---|---|
| Family fallback lists | DONE: desktop/host/appkit_text.m:65-86 parses the CSS list, :107-114 cascade list |
| App fonts (BN_OP_FONT) | MISSING: apply() drops it in `default:` (mobile/ios/uikit.m:617); wire op at desktop/host/bn_wire.h:56 |
| Features, axes | MISSING: appkit_text.m reads only bn_text and spans (:212-238), no BnLetters |
| UIView factories | MISSING: needs the core branch; hosts know kinds up to CONTROL (uikit.m:477) |
| BnRare looks (filters, backdrop, material, glass, blend, smooth, mask, shape) | MISSING: iOS does not define BN_KNOWS_RARE (desktop/host/gtk_host.h:5 does), so bn_look frees `rare` (bn_wire.h:451-454) |
| Gradient text (bg_in_text), views in a line | MISSING |
| Fading edges by mask | MISSING in host; base/scroll_area.blood:180 draws a gradient of the background color |
| Selection across texts | DONE by the core: base/selectable.blood:47, handles :309 and :325-370, menu with Copy/Select all :494-575. Not the system's handles |
| Selection in one native text | PARTLY: word picking (mobile/ios/uikit_touch.m:156-166, 328-332), UIKit edit menu with Copy/Select All (:642-651). No handles to extend |
| Image fit, tint | DONE: mobile/ios/uikit_view.m draw_image :458-494 |
| Blur of an image box (`look.blur`) | DONE: uikit_view.m soften :361-366, blurred :368-375, used :438-445 |
| Image `blur` (BnImage.blur), place (x, y), hard pixels | MISSING: fields at bn_wire.h:572-586; draw_image centers (:473) and always uses High interpolation (:477) |
| Image load event | DONE: uikit.m:528, :540 |
| Canvas as a file | MISSING: no op or request found in native/ or bn_wire.h (grep for png/to_image) |

## 2. How nsh behaves

### 2.1 Own views (nsh: nsh-platform-ios/src/component.rs, swift/NativeShell.swift)
- Trait at component.rs:37: the view fills the container; set_prop(name, None) means removed; all props are set
  right after make; commands arrive in order; animated number/color default to set_prop;
  focus(direction) -> bool defaults to false; blur.
- Context: emit(name, data) raises on<Name>; set_size only counts where the style leaves a size open;
  focus_next/previous act on the main queue's next turn (through keyboard::tab_from); callable from any thread.
- Registry: names under `nsh/` are reserved (warn, ignore); a later registration replaces an earlier one; an
  unknown name logs once "no native component is registered as `{name}`: it renders an empty view".
- Host view: frame = container bounds with flexible width and height.
- Swift: protocol NshComponent (NativeShell.swift:508): view, setProp(name, Any?), command(name, args) default
  ignore, setAnimatedNumber/Color. register(component:make:) :759-805. emit uses JSONSerialization and prints on
  data that is not JSON; setSize :537-565. C surface: include/nsh.h:141, 217-265.

### 2.2 Fonts and text (nsh-platform-ios/src/text.rs)
- register_font :2083-2109: CTFontManagerRegisterFontsForURL, process scope; bytes written to
  <tmp>/nsh-fonts/<hash>.font; font cache cleared; error 105 (already registered) counts as success. Swift
  registerFont(Data) (NativeShell.swift:329) takes TTF/OTF/WOFF/WOFF2, before or after the app loads.
- Lists (about :112-167): first available family is the font, the rest are cascade; none available logs
  "font family `{list}` is not available; using the system font". Features are applied to fallbacks too.
- Features (:170-198): kCTFontOpenTypeFeatureTag/Value; font_feature_settings wins over font_variant.
- Weight steps (:279-293): <150 UltraLight, <250 Thin, <350 Light, <450 Regular, <550 Medium, <650 Semibold,
  <750 Bold, <850 Heavy, else Black (same as our weight_of).
- Axes (nsh-platform-apple/src/core_text.rs:153-198): only axes the face has; value clamped to its min/max; axis
  id is the tag as a big-endian i32; static faces unaffected.
- Attachments (views in a line): placeholder gets a CTRunDelegate with width/ascent/descent and a clear color
  (:1050-1090); metrics :776-838 follow verticalAlign, and with a fixed line height at least the strut is kept on
  both sides (strut_up rounded).

### 2.3 Clipped background (text_view.rs:686, 1075-1097; nsh-platform-apple/src/background_clip.rs)
- Order: text backgrounds, clipped background, highlight, glyphs (text_view.rs ~:975-1075).
- Size is the view bounds; glyphs are laid out in the content box.
- Clip = union of glyph paths (font.path_for_glyph, hidden runs skipped, :28-94); fill = background color, then
  gradients bottom first (the list reversed) (:125-148).
- Linear: gradient line through the center at the angle, length |w sin a| + |h cos a|, default 180deg; radial
  ellipse by scaling; conic starts at from - 90deg (:152-222).

### 2.4 Backdrop, material, glass (nsh-platform-ios/src/visual.rs)
- Layer z: shadow -2048, backdrop -1024.5, gradient -1023.75, inset -1023.5, outline 2048, veil 2049.
- Materials: SystemUltraThin / Thin / (Regular) / Thick / Chrome, Light or Dark. Dark when the background alpha
  is above 0 and 0.2126r + 0.7152g + 0.0722b < 0.5.
- Blur strength: a paused UIViewPropertyAnimator (1s, linear) that sets the effect,
  fractionComplete = clamp(radius/30, 0.05, 1), pausesOnCompletion; stopAnimation before release.
- Masked views use a "PlainBlur": keep only the "Backdrop" sublayer filter gaussianBlur, set inputRadius, hide
  the other sublayers (private filter names; App Store risk).
- Backdrop radius is the sum of the blur radii.
- Glass: class "UIGlassEffect" looked up at run time; effectWithStyle 0 regular, 1 clear; setInteractive:.
  Before iOS 26 it falls back to the blur; glass with no blur draws nothing. Tint nil only when not asked (a
  transparent tint is a tint). A tint change reassigns the effect and keeps the view (test :1353).
- Glass corners via setCornerConfiguration: capsule if uniform radius >= 9000; uniform r>0
  capsuleConfigurationWithMaximumRadius; 0 configurationWithUniformRadius; else
  configurationWithTopLeftRadius:topRightRadius:bottomLeftRadius:bottomRightRadius: (fixedRadius).
- Interactive glass hosts the children in contentView and keeps them in the window when the effect view is
  rebuilt (so the keyboard does not drop). Otherwise the effect view takes no touches.
- Unequal corners on an effect view: a maskView (new per size/radii), never layer.mask (UIKit drops the backdrop).

### 2.5 Filters, shadows, masks, blend, corners
- Filters as nsh draws them on iOS: opacity() factors multiply; brightness b<1 is a black veil of opacity 1-b,
  b>1 not drawn; drop shadow: only one, the widest blur (last of equals), as the layer's own shadow following
  content.
- Box shadows: opaque color + opacity = alpha, radius = blur/2, spread by shadowPath, everything but the box
  masked, reach = max(|x|,|y|) + |spread| + 2*blur + 4 (our appkit_look.m:270-283 already does this). Inset
  shadows are not drawn on text.
- Outline centered at offset + width/2, dashed [3w,3w], dotted [0,2w] round caps (ours is drawn already).
- set_masks: gradient mask (topmost only) plus clip shape (gradient as the mask of the shape). Scroll views
  anchor the mask at zero.
- blur.rs: stack blur plus 4x5 color matrix; radius rounded and clamped 0..254. Image tint keeps SVG alpha
  (image.rs:1949).
- Blend (interaction.rs:424-455): layer.compositingFilter = multiplyBlendMode, screenBlendMode, overlayBlendMode,
  darkenBlendMode, lightenBlendMode, colorDodgeBlendMode, colorBurnBlendMode, hardLightBlendMode,
  softLightBlendMode, differenceBlendMode, exclusionBlendMode, hueBlendMode, saturationBlendMode, colorBlendMode,
  luminosityBlendMode, plusD (PlusDarker), plusL (PlusLighter), normal nil. BN_BLEND also lists Porter-Duff modes
  (the BN_BLEND enum, bn_wire.h:110 on) that have no box mapping in nsh: leave them normal.
- Continuous corners (decor.rs:670-701, 1412-1422): cornerCurve = continuous; because CA's curve differs a
  little from the shared outline, with a border stroke the background is a fill layer from the same outline.
  Radius held to half the short side; unequal radii use a mask path.

### 2.6 Fading edges (native_view.rs; nsh-core/src/scroll.rs)
- Per end: strength = clamp(beyond/length, 0, 1) (scroll.rs:501-506), opacity of the content end = 1 - strength;
  length held to half the viewport; before = clamp(offset,0,max), after = clamp(max-offset,0,max) (:520-554).
- Stops (native_view.rs:290-302): [(start_opacity,0), (1, clamp(len/viewport,0,0.5)), (1, 1-along(end)),
  (end_opacity,1)]; none if viewport <= 0 or neither end fades.
- Viewport, total and offset include adjusted content insets (:187-285). The mask is removed when nothing
  fades; it follows bounds.origin animations. Content goes into a holder below UIKit's indicators and pinned
  bars, which stay opaque (:332-409); zoomable views mask the zoom view; mirrored horizontal swaps start/end.
  Triggers: setBounds, contentSize, adjustedContentInsetDidChange (:100-140).

### 2.7 Selection (selectable_view.rs, text_selection.rs)
- Single selectable text: UITextInput (not editable) + UITextInteraction(.nonEditable): system long press,
  loupe, handles, highlight in tint = opaque selection color (selection.rs:1424-1430: alpha 0 unchanged, else
  ff); menu with Copy, Select All, Look Up, Translate, Share; medium haptic when a gesture starts selection
  (:429-450); new text clears the selection; empty inputView (no keyboard); tap outside (not in text, a control
  or a press target) ends it (:215-270).
- Areas across texts: nsh draws ITS OWN handles (not system ones): HIGHLIGHT_ALPHA 0.2, KNOB 11, STEM 2,
  SLOP 22, CLICK 0.5s / 5pt (selectable_view.rs:71-85). Long press selects a word (medium haptic), drag extends
  (selection haptic), menu at end; tap on selection toggles the menu, elsewhere clears; mouse 1-3 clicks cycle,
  shift extends; a dragged handle swaps when crossing; handles only for touch selections, hidden when clipped by
  a scroll view; menu is UIEditMenuInteraction with the suggested actions, target = selection rect.
  onSelectionChange {text,start,dragging,bounds,ends} only on change; unselectable text copies as its list
  marker.

### 2.8 Pictures and canvas
- Place/fit (decor.rs:271-322): ResizeMode.fit(natural, bounds, position); pixelated = nearest magnification,
  also on the tint mask; else linear.
- Fade-in only on first load (nsh-platform-ios/src/mount.rs:4532-4538): CATransition (decor.rs:185-230).
  Our apps can fade with WANTS_LOAD; no host work required.
- object_fit none/scale_down use source points on 3x (image.rs:2310).
- RenderCanvas (canvas/offscreen.rs:60 on): load images at natural size, paint a bitmap off the main thread,
  encode with ImageIO, answer a CanvasImage event on the root with the request id; width/height in px and a
  scale; a failed image is left out with a warning.

## 3. The form in our library

### 3.1 Fonts of the app (small)
- uikit.m: `case BN_OP_FONT:` read bn_str, register with CTFontManagerRegisterFontsForURL (process scope,
  error 105 = fine), and if ok call bn_fonts_changed (uikit.m:386; it forgets fonts :388 and re-reads texts).
  As desktop/host/gtk.c:625 does, only signal a change when registering worked.
- bn_fonts_changed calls read_again(NO) (uikit.m:371-376), so fields keep the old font. If fields must update
  use bn_dress_again (uikit_field.m:393-397, which keeps what was typed: check for-others.md:181).
- A host (Swift/ObjC) app registering its own font has no way to tell the library: add an exported
  `int bn_add_font(const char *path)` in the iOS host, mirroring desktop/host/gtk_text.c:31.
- Nothing changes in the core: Cx.add_font(path) (native/event.blood:447) already sends the op. The path must be
  readable in the app bundle; how an app gets that path on iOS is the app-package tool's business (UNVERIFIED).

### 3.2 Pictures
- uikit_view.m draw_image: replace the centering at :473 by x.px + x.share*(box.w - w) (and y), as
  desktop/host/gtk_view.c:34-35 does; `hard` -> kCGInterpolationNone; BnImage.blur -> blurred() on the image
  before drawing with sigma = blur*density (edge of the box stays sharp, bn_wire.h:572-574). Cache the soft
  image keyed by uri+radius; today `softened` handles only look.blur (:361-366), combine both.

### 3.3 BnRare looks
- Add `#define BN_KNOWS_RARE` in mobile/ios/uikit_host.h before the bn_wire.h include (:5).
- TRAP: uikit_view.m copies BnLook by value. ease_from stores `v->from = at` (:159-176) and only clears
  gradients and shadows, so `from.rare` aliases v->look.rare and bn_look_free(&old) (:187) frees it: set
  from.rare = NULL (or deep copy) in ease_from. Also check look_now :102-132 and set_clip users.
- appkit_look.m is where drawing lives: -show: (BNLook) is where smooth corners and blend fit; keep iOS-only
  classes (UIVisualEffectView, UIGlassEffect) in uikit_view.m.
- Views: smooth -> cornerCurve on fill/mask/wrap layers plus fill from the same outline; blend ->
  v.layer.compositingFilter; filters: opacity -> multiply view alpha (with look.opacity), brightness<1 ->
  veil sublayer z 2049, drop shadow -> v.layer shadow*, other color filters are not possible on live layers
  (leave out; bn_wire.h:913-916 allows that); blur filter stays image-only.
- mask -> a CAGradientLayer as layer.mask on the outermost view; shape -> CAShapeLayer mask on the wrap. A layer
  has one mask and bn_clip uses it for unequal corners: compose (mask of mask) or use different views.
- backdrop/material -> a UIVisualEffectView sublayer behind children; glass -> UIGlassEffect by NSClassFromString
  (declare it; the SDK floor is iOS 17, see mobile/ios/app.sh:18); rebuild only when the effect kind changes;
  maskView for unequal corners; touches off unless interactive.
- Steps/perspective (3D) are not in the package's feature list; CATransform3D could carry them. UNVERIFIED
  whether anyone expects it here.

### 3.4 Letters (features, axes, gradient text and friends)
- Read bn_text_more and BnLetters after the spans in appkit_text.m initWithText (:212-238) and for BnField
  (bn_wire.h:590). Order on the wire: native/wire.blood text_extras (native/wire.blood:413): cut u8, at
  f32, count of special spans (u32 index + letters), then holes only if present.
  Follow bn_text_more/bn_hole (bn_wire.h:557-571); copy the order from desktop/host/gtk_text.c:270-310.
- Features: UIFontDescriptor with UIFontDescriptorFeatureSettingsAttribute using
  kCTFontOpenTypeFeatureTag/Value; apply to the cascade entries too. Axes: kCTFontVariationAttribute keyed by
  tag as big-endian int, clamped to CTFontCopyVariationAxes; key the font cache (appkit_text.m:96-99) with them.
- Other letter fields the GTK host draws (shadows, raise, lines, indent, selection/caret colors, cut clip,
  runs) are in the same block; see bn_wire.h:952-960 (notes on what measuring must honor).
- bg_in_text: hide the background layers, make a text mask from the BNText glyph paths (or draw the gradient
  clipped by the text with kCGTextClip inside draw_ink); `clear` letters are not drawn.

### 3.5 Views in a line
- Core: View.mixed (native/mixed.blood:21 says only GTK leaves room) writes U+FFFC spans with Span.room
  (native/node.blood:29). Holes arrive after the letters as (span u32, w f32, h f32).
- Host: replace each hole char with a run of that size: NSTextAttachment with bounds (w,h) centered on the line
  (no image) or a kern/CTRunDelegate. TextKit attachment behavior on the imitation is UNVERIFIED. The host must
  only leave room; views are placed by the core (native/mixed.blood:48-60) using caret_at, which uses the Gauge, so
  appkit_text bn_measure must give the same sizes as drawing. Holes in cut-off lines: nothing to do.

### 3.6 Own views
- Wait for the core branch. Then compile desktop/host/element.c into iOS by a new mobile/ios/uikit_element.m that
  `#include`s it (as uikit_post.m:3 includes post.c); add it to the file table (mobile/ios/README.md:111-112);
  app.sh picks up *.m by itself (app.sh:19).
- Host duties (bn_element.h): kind 7 (BN_KIND_NATIVE, content = name; extend the kind check uikit.m:477),
  ops BN_OP_ATTRS, BN_OP_TELL, BN_OP_FOCUS_INTO; events TOLD, OWN_SIZE, LEAVES are pushed by
  bn_element_host(push); call bn_element_make/attrs/command/focus/place/end at create/content/focus/layout/remove.
  view goes inside node padding, clipped to corners, over the background; its presses are its own (no
  BN_EV_PRESS) but count as outside for overlays (BN_EV_DISMISS); BN_EV_FOCUS when focus enters or leaves all of
  it; BN_OP_FOCUS without FOCUS_INTO = BN_FOCUS_HERE; placed() gets {x,y,w,h,seen_x,seen_y,seen_w,seen_h,scale}.
- No measure case is needed: size comes back as BN_EV_OWN_SIZE (element.c bn_element_size) and the core keeps
  it (native/element.blood, `View.element`).
- ObjC registers with bn_add_element(const BnElementClass*) before the first update; make() returns a UIView the
  host owns one ref of (NULL = empty box). Swift: add mobile/ios/BNElement.h as a module header plus a thin Swift
  file: `protocol BNComponent { var view: UIView; func set(_ name: String, _ value: Any?); func command(_ name:
  String, _ args: [String: Any]) }` and `BNElements.register("acme/map") { ctx in ... }` with ctx.tell/size/leave.
  app.sh compiles no Swift today (app.sh:19); add swiftc only if a sample needs it. UNVERIFIED: no Swift tool here.
- On forget(v) (uikit.m forget) call bn_element_end before releasing; guard events after end (element.c does).
- Easing of color/number props (nsh animated setters) has no counterpart on the wire.

### 3.7 Fading edges
- The wire has no fade: either (a) core: base/scroll_area asks for a mask on its scrolled node (style Effects
  .mask; BnRare.mask exists, bn_wire.h:913-930), or (b) a new per-node fade op. With (a) the host must keep the mask
  still while the scroll view's bounds origin moves and keep indicators and pinned bars out of it (nsh puts
  content in a holder). The gradient shade at base/scroll_area.blood:180 should then go on hosts with mask;
  hosts without it (all but GTK now) would lose the fade, so this needs a way to say "can mask". Core change:
  ask the core package.

### 3.8 Canvas as a file
- No request exists. Needs a core call (request id, scene or node, px size, scale, format) and an event with
  bytes or a path, then iOS: UIGraphicsImageRenderer + bn_canvas_paint off the main thread. Do not invent it in
  the host.

## 4. Tests worth having

nsh tests (input -> expected):
- visual.rs:1353 tint change on glass -> same effect view kept.
- visual.rs:1361 other effect -> view rebuilt.
- visual.rs:1384 interactive glass -> children in contentView only where UIGlassEffect exists.
- visual.rs:1403 corner radii -> key capsule / uniform / independent.
- visual.rs:1445 corner configuration across shapes and resizes.
- visual.rs:1580 blur without glass -> layer kept, maskView for corners (body not read).
- native_view.rs:1923 100x100 view, 400 content, fade 20 -> top: only bottom alpha < 64, bar and indicator 255;
  scrolled 150: both < 64; removed: content back, 255.
- native_view.rs:2028 10/40 fade, viewport 200, total 400, offset 5 -> [(0.5,0),(1,0.05),(1,0.8),(0,1)];
  total 150 -> none.
- text.rs:2275 variable face 40pt "HHHHHHHH": opsz 14 vs 32 differ by >1; wght 900 wider; wght 900 at 400 == bold;
  opsz 1000, GRAD 150 == opsz 32; unknown axis ignored.
- text.rs:2312 Pacifico "1111": sups 1 wider, sups 0 == normal. :2339 full-width changes size and resets.
  :2363 kerning off with letter spacing. :2893 system face in list keeps weight. :2980 cjk locales differ.
- blur.rs:185 a point spreads, flat 100 stays 100.
- selectable_view.rs:1855/1863 highlight tints opaque color, keeps translucent.
- text_selection.rs:889 selection listens for a tap around it.
- image.rs:1949 tint through alpha; image.rs:2310 none/scale_down in source points at 3x.

Ours: extend mobile/checks/steps.c (C driving the library; its bn_measure stand-in is at :122) and the
imitation so these calls are declared: rare looks reach the layers, ease with rare look (ASan the trap in 3.3),
BN_OP_FONT twice and with a missing path, image place/hard/blur, element make/attrs/command/end order.

Attacks: empty axis/feature lists and empty font path; 10000-char family list; blur radius 1e9 and NaN; mask with
0 stops; glass on a 0x0 box; shape with 0 or 1 points; hole larger than the line, hole first/last, hole in a
right-to-left text, hole in a text cut by `lines`; element removed while focused, while telling, or removed and
re-added with another name in one update; unknown element name (one warning); element inside a hidden or scrolled
box (seen_w 0); font added while a field has typed text; fading area smaller than twice the fade, RTL horizontal.

## 5. Order of work (each lands alone)

1. BN_OP_FONT + bn_add_font; picture place, hard, blur. (3.1, 3.2; no dependencies.)
2. BN_KNOWS_RARE with the alias fix, then smooth corners, blend, opacity/brightness/drop shadow, mask, shape.
3. Backdrop, material, glass (effect view; iOS 26 glass by class lookup).
4. Letters: features and axes, shadows and other letter fields, caret/selection colors, bg_in_text; shared
   appkit_text.m, coordinate with macOS.
5. Holes (same text files; after 4).
6. Own views, after the core branch lands: uikit_element.m, kind, ops, focus, place; then the Swift face.
7. Fading edges and canvas as a file, after the core gives the means; selection/menu decision (below).

Not possible or not verifiable on Linux: everything visual on real UIKit (materials, glass, compositingFilter,
continuous curve, TextKit attachments, CTFontManager, variable fonts, Swift); color filters over live layers
(nsh does not do them either except opacity, brightness darkening and one drop shadow); Linux can check only
parsing, ownership (ASan), the calls made on the imitation, and the library side.

## Open decisions

- "Selection across texts with the system's handles": nsh itself draws its own handles for areas and uses system
  handles only for a single text. The core already draws area handles (base/selectable.blood:309-370); making the
  system's appear would need a UITextInput over the whole area and would collide with those. Suggest: keep
  core-drawn handles, use UIEditMenuInteraction for the area menu only if the core can tell the host, and give
  single native texts UITextInteraction as a later step.
- Fading edges: mask on the wire by BnRare.mask (with a "can mask" signal) or a new op.
- Canvas as a file: the core package lists "a drawing or view as PNG on request" but no op is visible.
- Backdrop on hosts without color filters: draw only the blur of `backdrop`, ignore the color matrices?
