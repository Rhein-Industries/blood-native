# web: looks and own elements (building plan)

Paths: `web/...`, `native/...`, `base/...`, `packages/...`, `desktop/...` are ours (scratchpad/read). `WT:` is the core
builder's worktree scratchpad/wt/w-core-looks-texts-pictures-native-element (partly uncommitted, NOT landed). `nsh:` is
relative to scratchpad/nsh/src, with `nsh.js` = `crates/nsh-platform-web/web/nsh.js`, `encode.rs` =
`crates/nsh-platform-web/src/encode.rs`. Nothing was compiled or run. "(unverified)" marks what was not checked.

## 0. First: what must land before

- Core package "core: looks, texts, pictures, native elements". The LOOKS, LETTERS and PICTURE FIELDS part is in our
  tree (version 4 of the wire) and can be built now. Elements, `href`/`html` on the wire, fonts from bytes, kept pictures,
  picture states and snapshots exist only in WT (land.log 20:58: "conflict with the trunk"). Re-read the landed
  `desktop/host/bn_wire.h` before using any number below: they already moved once (Tell 58 -> 59, FocusInto 59 -> 60).
- "pictures": `packages/images/view.blood` is in the tree (`fade_ms` :15, `layers` :257) but I found no widget that puts
  it on the wire. Fade belongs there (stack two images, change `opacity`), not in the host.
- "web: input and fields" edits `web/js/input.js` and `view.js` too. Land after it or rebase onto it.

## 1. What we have

| Piece | Where | State |
|---|---|---|
| Apply ops; commands are 20..39 | web/js/view.js:104 `apply`, :143 `change` | op 14 and commands 57, 59-64 unknown and skipped |
| Elements and tags by role | view.js:21 `TAGS`, :183 `create`, :199 `tagFor`, :208 `retag` | semantic tags by ROLE done; no `<a>`, no `html` |
| Look as CSS | web/js/look.js:53 `lookCss`; `readLook` wire.js:103 | basic groups only; flags from 0x4000 up are never read |
| Look on a view | view.js:281 `setLook`, :287 `style` (knows w, h) | |
| Box blur, 2D transform | look.js (`filter:blur`, translate/rotate/skew/scale + origin) | done |
| Transitions | look.js:44 `MOVES` | bits 1,2,4,8,16; not 64, 128, 512; no springs, no `timings` |
| Text | web/js/text.js:18 `fontCss`, :29 `textCss`, :53 `fillText`; `readText` wire.js:129 | no letters, no extras, no cut |
| Links inside texts | text.js `fillText` (`<a href>`, `_blank` for http); input.js:298 | done |
| Pictures | view.js:369 `setImage` (`<img>`, or CSS mask when tinted), :402 `sizeImage`; web/js/images.js | fit, tint, density done; `at`, `hard_pixels`, `blur` not read (`readImage` wire.js:135) |
| Picture loaded/failed event | view.js:393 `tellLoaded` -> `Ev.LOADED`; images.js `whenDone` | DONE |
| Late fonts re-measure | web/js/native.js:310 `loadingdone` -> :394 `fontCame`; measure.js:69 `awaitFont` | only fonts of the PAGE; nothing holds the first frame; command 57 `Font` ignored |
| Canvas replay | web/js/canvas.js:36 `replay(cx, reader, at, image)`; view.js:661 `draw` | reusable for snapshots |
| Run options | native.js:487 `run(source, root, options)`, :112 `get imports` | no element registry |
| Static HTML of the same looks | web/html/html.blood:260 `look_css`, :77 `tag_of` | writes the same declarations as look.js |
| Chromium checks | web/checks/{main.blood,run.cjs,check.sh}; `checkPictures` in run.cjs, late `@font-face` at :1295 | the place for new checks |

Constraints: CSP is `style-src 'self'; img-src 'self' blob: data:; font-src` defaulting to self (web/build.sh:19). No
`<style>` elements, no `style=` strings from HTML; CSSOM (`el.style.cssText`, adopted sheets via `addSheet`,
web/js/sheet.js:231) and Web Animations are fine. The host skips ops and fields it does not know.

## 2. Looks (buildable now against the landed core)

### 2.1 Wire

`readLook` must go on past 8192. Order and layout: `Out.look` native/wire.blood:151, `Out.rare` :232, `Out.more`
native/effects.blood:145. Flags: 0x4000 FILTERS, 0x8000 BACKDROP, 0x10000 BLEND, 0x20000 SHAPE, 0x40000 MASK, 0x80000
STEPS, 0x100000 PERSPECTIVE, 0x200000 ANIMATION, 0x400000 TIMINGS, 0x800000 ACCENT; flags with no data: 0x1000000
BG_IN_TEXT, 0x2000000 SMOOTH, 0x4000000 BACK_HIDDEN, 0x8000000/0x10000000 presses (ignore); 0x20000000 MORE (last).
Groups come in bit order. A host's meaning of each: desktop/host/bn_wire.h:913-949.

- filters/backdrop: u16 n, each u8: 0 blur f32 | 1 colormatrix 20 f32 | 2 drop shadow x, y, blur f32, color.
- blend u8: 11 multiply, 12 screen, 13 overlay, 14 darken, 15 lighten, 16 color-dodge, 17 color-burn, 18 hard-light,
  19 soft-light, 20 difference, 21 exclusion, 22 hue, 23 saturation, 24 color, 25 luminosity, 26 plus-darker,
  8 plus-lighter (wire.blood:84).
- shape (wire.blood:291): u8 0 inset: 4 offsets (top right bottom left, each px f32 + fraction f32) + 4 radii f32;
  1 or 2 polygon (2 = even-odd): u16 n, offsets x, y.
- mask: a gradient as in `gradients` (kind, a, x, y, repeating, stops).
- steps: u16 n, each u8 kind + f32: 0 moveX, 1 moveY, 2 scale, 3 scaleX, 4 scaleY, 5 rotate, 6 rotateX, 7 rotateY,
  8 skewX, 9 skewY, 10 perspective (wire.blood:307). Moves carry px only (the fraction is not written).
- perspective f32. animation: u8 (0 spin, 1 ping, 2 pulse, 3 bounce), ms, delay, easing 4 f32, u32 times (0 = for
  ever), f32 fps. timings: u16 n, each ms, delay, u32 props, easing 4 f32, stiffness, damping, mass. accent color.
- MORE: u32 flags, then: 1 cursor u8; 2 glass u8 + color; 4 material u8; 8 mac 3 bytes; 16 ripple u8, color, f32;
  32 elevation f32; 64 blur behind window (no data). Cursor codes past the plain ones are in `cursor_code`
  wire.blood:47: append their CSS names to `CURSORS` (look.js:4) by that table.

### 2.2 CSS, group by group

Append in `lookCss`. nsh's writer is `view_css`, encode.rs:681-890.

- `filters` REPLACES `filter:blur` (the blur is in both). nsh joins with spaces (encode.rs:638-669; test :2893).
- We get matrices, not nsh's named filters. Use an SVG `<filter color-interpolation-filters="sRGB">` with
  `<feColorMatrix values="...20">` (our layout is the SVG layout: rows r,g,b,a with offset last, channels 0..1;
  packages/style/filter.blood), in one hidden `<svg>` in the root, cached by the matrix, referenced as
  `filter:url(#bn<app>-m<k>)` next to `blur(Npx)` and `drop-shadow(x y blur color)`, in order.
- `backdrop-filter` plus `-webkit-backdrop-filter` (nsh :743-746). `url()` in backdrop-filter is Chromium only
  (unverified), and the common glass is blur + saturate. So recognise a saturate matrix (m0 = 0.213 + 0.787 s, check all
  20 from that s) and a brightness one (k on the diagonal) and write them by name; SVG for the rest.
- `mix-blend-mode` (nsh :767-770). plus-darker does nothing in Chromium.
- shape -> `clip-path`. nsh `clip_path` encode.rs:893-929: `inset(T R B L round r r r r)`, `polygon(nonzero|evenodd,
  x y,...)`, each length `Npx`, `F%` or `calc(Xpx + Y%)`. nsh's test :2809 wants `inset(0px 8px 100% 50% round 12px 0px
  4px 2px)`. The browser then also cuts hits, as the core does.
- mask -> `mask-image` + `-webkit-mask-image` with our `gradient()` (nsh :747-752).
- bg_in_text -> `background-clip:text;-webkit-background-clip:text` (nsh :736-739; test :2630: nothing without it). The
  background sits on the node's element and the letters are its descendants; Chromium clips to descendants' text
  (check it, also for a scroll holder). Letter colors arrive mostly clear.
- backface_hidden -> `backface-visibility:hidden` (nsh :764-766).
- steps -> `transform:` list in the order given (CSS applies the last first, as bn_wire.h wants), instead of the 2D
  `transform`; keep `transform-origin` (default 50% 50%). `perspective(Npx)` inside the list for kind 10. The 2D group's
  numbers must not be written as well.
- perspective -> `perspective:Npx` on the element that holds the children: `v.holder`, not `v.el`, for scroll views
  (`setLook` has to split the CSS). Default origin is the middle, as wanted. nsh writes no `preserve-3d` (unverified).
- accent -> `accent-color` on the CONTROL element itself (view.js:480 `setControl`; sheet.js:153,182,183 use
  `--bn-accent`, so setting that variable on `v.el` is enough).
- material -> if there is no backdrop: `backdrop-filter:blur(..)`; pick radii (nothing in the sources read gives them).
  glass, mac, ripple, elevation, blur_behind_window: nothing.
- smooth (continuous corners): nsh.js:1168-1173: only if `CSS.supports('corner-shape','squircle')`;
  `CONTINUOUS_REACH = 1.528`, `CONTINUOUS_SUPERELLIPSE = 1.7`. `placeCorners` nsh.js:4683-4700: only if
  `max(radii) * 1.528 <= min(w, h) / 2`, then `border-radius: r*1.528 ...; corner-shape:superellipse(1.7)`; otherwise
  circular (so pills stay pills). Do it in `style(v)` (view.js:287) and again on resize. Chromium drops backdrop filters
  inside a clipping box with corner-shape: such a box with a backdrop descendant stays circular (nsh.js:536-538).

### 2.3 Motion

- Keyframes, nsh.js:415-422 (use Web Animations, `el.animate(..., {composite:'add'})`, which needs no sheet, no
  `@property`, survives `cssText` rewrites): spin rotate 0 -> 360deg; ping offset 0: scale(1), own opacity; 0.75 and 1:
  scale(2), opacity 0; pulse opacity o -> o/2 -> o (we know o = look.opacity, so write absolute opacities, not added
  ones); bounce 0 and 1: translateY(-25%) with easing cubic-bezier(0.8,0,1,1), 0.5: translateY(0) with
  cubic-bezier(0,0,0.2,1). Our `delay`, `times` (0 = Infinity) map to the options; `easing` is per iteration (for bounce
  nsh puts it in the keyframes); `fps > 0` -> `steps(round(ms*fps/1000))`. Keep the Animation on the view keyed by the
  parameters and do not restart it on unrelated updates; cancel when gone. Under `prefers-reduced-motion` none runs
  (bn_wire.h:913-949; nsh.js after :422 does the same).
- Transitions: add to `MOVES` 64 -> `filter`, `backdrop-filter`; 128 -> `clip-path`; 512 -> mask (gradients do not
  ease in CSS; skip). `timings`: for each CSS property take the LAST entry whose `props` has its bit; the look's own
  `transition` comes before all of them. One `transition:` declaration with a time per property.
- Springs (stiffness > 0): ours are physical (nsh's are damping ratios fitted into a duration, encode.rs:1403-1442).
  Integrate m x'' = -k(x-1) - c x' until settled, sample about 48 points into `linear(0,...)`, duration = settle time.
  `linear()` needs Chrome 113 and the oldest we claim is 111 (web/README.md): fall back to the bezier.

### 2.4 Text shadow, gradient text, the rest of letters

- Gradient text is bg_in_text above. Text shadow is `letters.shadows`, not the look.
- Wire: `text_extras` after the spans (wire.blood:413), only if `r.left > 0`: u8 cut (3 = clip is the only one that
  matters here), f32 at, u16 n of (u32 span index + letters), then optionally u16 holes of (u32 index, w, h). A field has
  one `letters` behind its text, if any (wire.blood `.Field` in `Out.content` :427). Letters layout: `Out.letters`
  wire.blood:377, bits LINE 1, SHADOWS 2, RAISE 4, INDENT 8, FEATURES 16, AXES 32, SELECTION 64, CARET 128, then CLEAR
  256, PRETTY 512, ANTIALIASED 1024, LTR 2048, RTL 4096, LANG 0x2000, BOX 0x4000, COPIES 0x8000.
- Meaning: bn_wire.h:951-977. CSS: `text-decoration-color/-style/-thickness`, `text-underline-offset`;
  `text-shadow: x y blur color, ...` (nsh :1055-1062; CSS paints the first on top, which matches "the last one first");
  `font-feature-settings`, `font-variation-settings` (nsh :1040-1053; test :2650); `vertical-align`
  (raise 1 sub, 2 super, 3 top, 4 bottom, 5 middle, 6 Npx, 7 share of size; bn_wire.h says how); `text-indent`;
  `direction` on the copy; `lang` attribute; `-webkit-font-smoothing:antialiased`; bg box: `border-radius`,
  `padding-inline` + `box-decoration-break:clone`, `padding-block`; clear -> `color:transparent`; caret ->
  `caret-color` (view.js:449); selection -> a `--bn-selection` variable plus one `::selection` rule in SHEET; copies ->
  keep `el.bnCopies` and use it in `input.js` `copied(e)`; holes -> an inline-block of w x h in place of the span's
  text; cut clip -> `text-overflow:clip; overflow:hidden`.
- Traps: `plain(t)` (text.js:48) must be false for a span with letters; the "same spans" shortcut in `fillText` only
  rewrites `cssText`, so attributes (lang, bnCopies) must be rewritten there too. `measure.js` uses the same
  `fillText`, so measuring follows by itself (its cache key is the content bytes), except `field()` (measure.js).

### 2.5 Picture fields

After `uri`, only if `r.left > 0`: at.x (px, fraction), at.y, flag hard, f32 blur (wire.blood `.Image` in :427).
`object-position: calc(F*100% + Xpx) ...` (our "share of the room left" is CSS's percent; node.blood:58-77);
`mask-position` likewise when tinted. hard -> `image-rendering:pixelated`; blur -> `filter:blur()` on the img, with the
wrapper `overflow:clip`. nsh `imageClass` nsh.js:392-410. Reset all three when they go away (`cssText` vs single
properties: `setImage` writes `objectFit` alone).

## 3. Link and semantic elements (needs core)

Wire (WT): in the access op after testId and after the `text` block: if f & 0x200000 `href` text; if f & 0x400000
`html` text (tag name: p nav header footer main article section aside ul ol li strong em blockquote figure figcaption
time address; WT:native/node.blood:248-272). `readAccess` (wire.js:148) stops before the `text` block today, which was
harmless only because it was last. Skip it now: text, u64, u64, u64, 4 f32, u32 n, n x 32 bytes.

nsh behaviour:
- Tag: `element` prop wins; role header -> h1..h6 (default 2); role link with href -> `a`; else div (nsh.js:162-176).
  `retag` only views and texts, keeping attributes and children (nsh.js:5388-5411).
- href set or removed on change; relative ones resolved against the site base (nsh.js:5340-5343, :10239-10245).
- Plain primary click: `preventDefault`, the app gets the press (nsh.js:13572-13576). With meta/ctrl/shift/alt
  (`heldModifier` :112-114) or the middle button the browser has it and the app hears nothing (:15509, :13431).
- Context menu on `a[href]` is the browser's, unless the view listens for one or is inside a ContextMenu trigger
  (:13700-13708).
- Reset the look of semantic tags: display, font, color, decoration, margin, list marker (nsh.js:439-445);
  `draggable=false` on anchors (:5388-5411).

Ours, and the traps:
- Decide the tag in `setAccess` (view.js:549) with `retag`: `href && role is link` -> `a`, else `html`, else role tag.
  `create` (:183) only knows the role. A view with layer or a CONTROL/INPUT kind is never retagged.
- input.js:298 takes ANY `closest('a')` for a text link: it sends `Ev.LINK` with `link.bnLink`. A node anchor has no
  `bnLink`: test `link.bnLink !== undefined` for the text path; for a node anchor without modifiers `preventDefault()`
  and go on to the normal `PRESS`; with modifiers return.
- input.js:379 `contextMenu` returns for every `a[href]`; let `Wants.CONTEXT` on that very view win, as nsh.
- `<a href>` is in the Tab order without `tabindex`: `setTarget` (view.js:533-546) removes the attribute for views the
  core does not stop at; set -1 on anchors instead.
- Space does not press a link; input.js:590 already leaves Enter to the browser for `a[href]`, which clicks.
- Sheet: `a.bn{color:inherit;text-decoration:none;-webkit-user-drag:none}`.
- `base.link` sends `href` only when `opens == .System` and enabled (base/link.blood:94). With `.App` there is no
  address, so no real link (see questions). For a box or card: `base.link_box`, or any pressable with role link + href.
- html.blood `tag_of` should follow: `a href` and `html`, with its own `is_safe` (:324). Also use `safeUrl` in the host.

## 4. Elements of other libraries (needs core)

Core side (WT:native/element.blood): `element("acme/map").number("lat", ..)`, `v.element(key, e, style, options) -> id`,
`v.told_by(id, name) -> Option<Data>`, `cx.tell(path, name, data)`; test stand-in WT:packages/rig/elements.blood.
Wire: `Kind.NATIVE = 7`, content = text name; op 14 ATTRS: u64 node, u16 n, (text name, value) - only what changed,
removed ones as NONE; commands 59 Tell (u64, text name, u32 n, fields) and 60 FocusInto (u64, u8 back), the latter
right after command 20 for the same node. Value: u8 0 none, 1 flag u8, 2 f64, 3 text, 4 color u32, 5 bytes u32+raw,
6 list u32 n, 7 fields u32 n of (text, value). Events: 43 TOLD (text), 44 OWN_SIZE (a, b), 45 LEAVES (a != 0 back).
TOLD text: parts joined by `\x1f`: the event's name, then name, value, name, value. A value is `y`, `n`, `#`number,
`t`text, `c`decimal u32, `-` none, or `[` values without names `]`, or `{` name/value pairs `}` (brackets are parts of
their own). `\x1f` and NUL inside content become spaces (WT:native/element.blood:179-220 `read_data`;
WT:desktop/host/bn_wire.h:704-761 `BnTell`; an example in WT:native/element_tests.blood:141-144).

nsh's contract (website/docs/native-components.md:456-506, :279-320; nsh.js:13175-13275):
- `registerComponent(name, factory)`: name a non-empty string not starting `nsh/` (ours: `bn/`), factory a function,
  else throw; same name replaces; registered before the app runs.
- `factory(ctx)` returns `{element, setProp(name, value), command?(name, args), destroy?()}`; `ctx.emit(name, data)` and
  `ctx.setSize(w, h)` in CSS px; both do nothing once the component is dropped or replaced.
- factory throws or gives no element: empty box, `console.error`. Unknown name: empty box, ONE warning per name.
  Look up with `Object.hasOwn`/a `Map` (a test uses "toString").
- All props once after creation, then changes one at a time, no order; removed -> `undefined`. A throwing `setProp`,
  `command` or `destroy` is caught and logged, the rest goes on. Commands in order, after the props, not deduplicated.
- `destroy()` then remove the element, on node removal and when the app closes (nsh.js:3294).
- The element fills the box: `position:absolute;left:0;top:0;width:100%;height:100%;border:0` (nsh.js:550). Ours goes
  inside the padding, cut to the corners, over the background (WT:desktop/host/bn_element.h, end).
- Events inside the component are its own: no press, no app-side `preventDefault` (test nsh.test.mjs:11539), editing
  keys stay (:11559), browser context menu. But a press there still counts as outside an open overlay (DISMISS).
- Size: a style dimension wins; an open one takes what `setSize` said; never said = 0. The core does this from OWN_SIZE.
- Tab: not a stop unless `focusable`. FocusInto back=0 first part, 1 last part; Tab past its end sends LEAVES.
  FOCUS is told when focus comes to anything inside and when it leaves all.

Our form (new `web/js/elements.js`, in the way of web/js/images.js; README section next to "Your own JavaScript"):

```js
run('app.wasm', el, { elements: { 'acme/map': (ctx) => ({ element, set(name, value), command(name, args),
  focus(how) /* 0 here, 1 forward, 2 back; false: nothing */, placed(rect), end() }) } })
// ctx: tell(name, data), size(w, h), leave(back)
```

Names follow `BnElementClass` (bn_element.h) so one library reads the same on both sides; accept `setProp`/`destroy`
too if porting nsh components should be free. Values: flag -> boolean, number, text, color -> `#rrggbbaa`, bytes ->
`Uint8Array` COPY (the buffer dies after the call), list -> array, fields -> object with `Object.create(null)`.
`ctx.tell` encodes JS values back (boolean y/n, number, string, array, plain object, null `-`); `tell` during
factory/set must be heard: `post()` queues, so calling it from inside `apply` is safe (native.js `post`/`pump`;
reentrancy unverified, check `busy`). Custom elements (web components) need no special path: a factory returns
`document.createElement('x-map')`.

Where input must learn "inside an element" (one helper, as nsh's `inComponent` nsh.js:13272: the target is in the
component's element, not on the node's own box):
- input.js `pointerDown` (:192 on), `mouseDown` (:260), `click` (:296): return early, after DISMISS handling
  (`pressOutside` stays). Otherwise a card around a map is pressed by every click in it.
- keydown: the focus inside is the component's: no app keys, except what nsh lets through (Escape unverified).
- `wheel` (:394): do not scroll or preventDefault for what starts inside (a map zooms with it) (unverified in nsh).
- `contextMenu` (:379), text selection, `dragover`/paste: leave alone inside.
- `focusChanged` (:485) ignores `e.target !== v.target`; for elements tell focus on entering any descendant, and false
  only when `relatedTarget` is outside `v.el`.
- Guard Tab: intercept Tab at the last/first focusable descendant, `preventDefault`, send LEAVES.
- `shutOut` sets `inert` behind modals: works for elements unchanged. `view.move` (view.js:251) moves DOM: an iframe
  inside reloads and custom elements reconnect (browser rule); `retag` must never touch NATIVE.
- `tagFor` gives `div`; `views.of` (:85) already passes shadow roots. Own size is cleared by the core on renew.

## 5. Fonts, kept pictures, picture states, snapshot (needs core)

Commands (WT), written BEFORE the ops of the same update: 61 KeepPicture (text name, u8 0 encoded | 1 pixels w, h u32;
u32 len, bytes), 62 DropPicture (name), 63 KeepFont (family, u16 weight 0 = file's, u8 italic 0 file/1 no/2 yes, u8 0
path text | 1 u32 len + bytes), 64 Snapshot (u64 id, f32 scale, 0 = screen's). Events: 46 PICTURE (a 1 shown b x c px;
a 2 failed, text why; else b of c bytes), 47 FONT (a != 0 ok; text family `\x1f` why; id 0), 48 SNAPSHOT (a != 0 ok;
text = `data:image/png;base64,...`, else why).

Fonts:
- `new FontFace(family, bytesOrUrl, {weight, style})`, `document.fonts.add`, `load()`, then send FONT for EVERY face,
  also failures, then `fontCame()` (re-measures and raises `d` of ENV). Remove them in `close()`.
- weight 0/italic unset: the core sends them as given and the browser does not read them from the file, so two faces of
  a family would both claim 400 normal. Needs a fix (question 3). nsh passes `min max` as a weight range for variable
  fonts (nsh.js:2177-2184).
- First frame (nsh.js:3029-3062, :516): while faces registered during startup load, hide with `visibility:hidden` on the
  STAGE (ours; the notice stays), at most 3000 ms; wait also for ones added meanwhile; then clear measure caches,
  re-measure, show. Do the autofocus after showing (a hidden element takes no focus) (unverified order in nsh).
  Also await `document.fonts.ready` then for the page's own `@font-face` (`awaitFont` starts them during measuring).
- Command 57 `Font(path)` (`cx.add_font`): same, but with no family name: see question 4.

Kept pictures: a `Map` name -> source. Encoded: `Blob` -> `URL.createObjectURL`, revoke on replace/drop. Pixels: raw,
not premultiplied, missing = clear: `ImageData` + `putImageData` on a canvas (sync; a frame a time is allowed, so no
PNG round trip; for image nodes show a `<canvas>` or `convertToBlob` with a stale guard). `uri` is `kept:name#rev`:
strip `#rev`, look up the name, a new rev reloads; it works for `setImage`, tint mask and canvas `drawImage`
(`Images.get`).

Picture states: for views with `Wants.LOAD`, PICTURE before LOADED; size = `naturalWidth/Height`. `<img>` gives no byte
progress: `Loading` only if you fetch yourself (needs CORS for other origins); say shown/failed only. Failed text as
nsh: `failed to load <src>` (nsh.js:6089-6097); never the broken-image icon (hide the `<img>`). Order in nsh:
onLoad, then onLoadEnd; a stale source's result is ignored (:6071-6087).

Snapshot: nsh makes a PNG of a DRAWING only (`renderCanvas` nsh.js:9015-9050, `offscreenCanvas` :9057-9096): fetch the
drawn images (retry with CORS, skip failures with a warning), probe the far pixel (`fillRect`, `getImageData` alpha
255) because too large canvases draw nothing silently, `convertToBlob({type})`, error "this browser cannot make a W x H
pixel canvas (N pixels): it is over the browser's canvas size limit". Its limits: 16384 px a side, 64 million px
(website/modules/nsh-canvas.md:280-298). Ours names a NODE with all in it; a browser cannot rasterise DOM. Do: canvas
node (replay at `scale`, the node's background, fresh canvas, same `ink`/`font` as `draw` view.js:661), plus image and
canvas and plain box descendants at their frames; anything else (text, controls, elements): answer a 0 with the
reason. Answer exactly once, also for an unknown node, a 0 x 0 one, or a tainted canvas (`SecurityError`).

## 6. Tests

From nsh (file:line, input -> expected):
- nsh.test.mjs:11404-11453: registered component, props + command + removal -> class on element, `["muted", undefined]`,
  command emits and sizes; destroy then remove; no emit after.
- nsh.test.mjs:11455-11476: unregistered names incl. "toString" -> empty view, one log per name.
- nsh.test.mjs:11521-11537: register twice -> replaced; reserved prefix and null factory throw.
- nsh.test.mjs:11539-11557 and :11559 on: press and editing keys in a component's input -> no preventDefault.
- encode.rs:3010-3040: a component's props and commands reach the page.
- encode.rs:2630: gradient on text without / with clip -> nothing / both `background-clip:text`.
- encode.rs:2650: tabular figures and features -> `font-variant-numeric`/`font-feature-settings` as given.
- encode.rs:2773: inset shadow with a border -> drawn over the border's inside (ours: plain box-shadow, check by pixel).
- encode.rs:2809: clip inset/polygon/none -> strings of 2.2, `transition-property:clip-path`, none writes nothing.
- encode.rs:2893: two filters -> space separated.

Ours, in web/checks (Chromium): one view with every look group -> computed style; a pixel check for a color matrix and
a mask; a look that LOSES each group -> property gone, animation cancelled; a stand-in "map" (a div with two buttons
that records `set`/`command`, tells `moved`, says size 300x200) driven through ATTRS, Tell, Tab in and out, removal;
ctrl-click on a link card -> no press; late KeepFont bytes -> first frame hidden then measured right; snapshot of a
drawing -> PNG signature and a pixel.

Attacks: 0 and 65535 filters/points/steps; polygon with 0 points; NaN or negative radius and blur; an element removed
during its own `set` or `tell`; removed while focused (focus must not fall to body unheard); same key, other name (new
view); 1 MB text attribute and nested values 16 deep; `\x1f` in told strings; `__proto__` as attribute or name;
`javascript:` as href (`safeUrl`); RTL: letters `direction`, `at` shares and clip insets are physical, not mirrored;
huge snapshot; DropPicture while shown; font file that is garbage, or WOFF (core reads no family from it).

## 7. Order (each step lands alone)

1. Looks CSS without SVG: blend, shape, mask, bg_in_text, smooth, steps, perspective, backface, accent, cursors,
   filters' blur/shadow; also in html.blood where static.
2. Color matrices (SVG defs, named saturate/brightness for backdrop).
3. Animations, transition timings, springs.
4. Letters, text extras, picture at/hard/blur.
(5 onward after the core package)
5. `readAccess` text skip, href and html.
6. Elements: kind 7, op 14, commands, events, input rules, registry, checks.
7. KeepFont + held first frame.
8. Kept pictures, PICTURE events.
9. Snapshot.

## 8. Not possible or not verifiable on this Linux machine

Safari and Firefox behaviour (continuous corners stay circular there; backdrop `url()`; `-webkit-` prefixes); iOS
canvas limits and fonts; screen readers on the new tags; plus-darker in Chromium; real third-party map libraries (CSP:
their tiles, workers and inline styles need a looser policy than build.sh prints; say so in the README); search engine
reading of real links; DOM snapshot of text or controls; GPU-dependent blur quality in headless Chromium.

## 9. Decisions and contradictions

1. Feature says "a real <a href>", but `base.link` leaves `href` empty with `opens: .App` (base/link.blood:94). nsh draws
   an `a` for every link with an address. Send it always (core/base change) or keep real links for `.System` only?
2. Snapshot of a node with text or controls: fail with a reason (suggested), or write a painter for them?
3. KeepFont with weight 0 / italic unset: the core should fill both from `face_of` (core_changes), or the host must
   parse the file's OS/2 table.
4. `cx.add_font(path)` (command 57) gives no family name and a page cannot read it from the file. Should the core turn
   it into KeepFont with the name from the file, or does the web ignore it (and say so once)?
5. Elements: `elements` option of `run()` (suggested) or `app.register(name, factory)`? nsh's registry is global to the
   page's player and filled before the app runs.
6. "Fade": belongs to the pictures package's widget, not the wire. Who builds it?
