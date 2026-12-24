# Building plan: linux: looks and own widgets

Paths: `T/` = /tmp/claude-0/s/582132403189/scratchpad/read (our tree, HEAD 29d30ff). `N/` = .../scratchpad/nsh/src/crates/nsh-platform-linux/src. `E@` = commit 193304c, the core's native element, NOT in trunk (read with `git show 193304c:<path>`).
Written from reading only: nothing was compiled or run. "(unverified)" marks what was inferred and not checked.

## 0. Before you start

- Look at the trunk first. The element core (branch port/w-core-looks-texts-pictures-native-element: 7e5bc87, ac4f5f1, 193304c) had not landed, and its worktree had uncommitted changes to desktop/host/gtk.c, gtk_content.c, gtk_input.c, gtk_view.c, gtk_host.h, bn_element.h, bn_wire.h and desktop/package.blood (contents not read). The core builder may already be hosting elements in GTK. Check `ls T/desktop/host/element.c` and `grep -n BN_KIND_NATIVE desktop/host/gtk*.c` before writing any of step 4.
- Most of the looks features are done already (section 1). The real work: element hosting plus the example, skip-ink, fallback line height, span boxes, picture blur, load size and reason, PNG.

## 1. What is in the trunk already (checked in the source, not by picture)

| Package feature | State | Where |
|---|---|---|
| Border over clipped children | done another way: children are clipped inside the border | T/desktop/host/gtk_view.c:397-402 |
| Outline solid, dashed, dotted, smooth | done | gtk_look.c:342 (bn_add_ring), :300 (stroke_of); ring drawn after the clip, gtk_view.c:406 |
| Repeating conic gradients | done | gtk_look.c:167 (tile_stops), :175 (bn_add_gradient) |
| Filters in order, drop shadow | done | gtk_look.c:364-395 (bn_push_filters) |
| Clip path, masks | done, presses follow the shape | gtk_look.c:96-128, :397 (bn_push_effects); gtk_view.c:735-744 |
| Gradient text | done | gtk_view.c:315-321 |
| Continuous corners | done | gtk_look.c:41-90 |
| 3D steps, perspective, hidden back | done, flat fallback | gtk_look.c:432-477; gtk_view.c:415-457 |
| Underline form, color, thickness, offset | done | gtk_text.c:467-510 |
| Font axes, features, sub and superscript | done | gtk_text.c:151-193 (add_letters) |
| Ellipsis place (start, middle) | done, the core cuts itself | native/fit_text.blood; gtk_text.c reads cut mode |
| Line height | per span, absolute | gtk_text.c:72. Fallback fonts NOT handled (2.3) |
| Link looks, Tab from link to link | done in the core | native/links.blood (:114-136 enter/leave/next_link); native/scene.blood:822, :1045-1047 |
| Picture place and hard pixels | done | gtk_view.c:15-46 |
| Loaded or failed | done as a bool | gtk_content.c:479; gtk_input.c:639; native/signal.blood:109 |
| Widget from a package's C code | missing (core too, E@ only) | |
| Span boxes (radius, pad), `lang`, `copies` | missing in every host | bn_wire.h:497-499, :1036-1038 |
| Blur of a picture itself | missing | bn_wire.h:576-586 reads `blur`; gtk_view.c:15-46 ignores it |
| Skip-ink underline | missing | |
| Load size, progress, reason | missing (core too) | |
| Drawing or view as PNG | missing (core too) | |

So the gap list's "children cover the border" and "outline is always solid" are stale. nsh instead draws the border OVER the children of a clipping view (N/view.rs:314-325, :908, also for Native kinds). Ours is a deliberate difference unless a picture shows a seam.

## 2. How nsh behaves, for what is open

### 2.1 Widgets from C (nsh: a Rust trait; ours: BnElementClass)

- Trait (N/native.rs:84-126): `widget`, `set_prop(name, Option<json>)` (None = removed), `command(name, args)`, `set_animated_number/color` (default: set_prop), `focus(direction) -> bool` (default false), `blur`.
- Registry is per app; names under `nsh/` are reserved (warn, ignored); registering again replaces; unknown name warns once and shows an empty view (N/native.rs:196-240; website/docs/native-components.md).
- Made: factory called, the widget fills the whole frame and is resized with the view; below 1x1 pt it is child-invisible (N/native.rs:431-447, :854-882). All props follow right after creation, then only changes; commands are not deduplicated and run after earlier prop changes (docs page). Deleted: component dropped and taken off the focus list (N/native.rs:381-389).
- Sizing: the style wins, else the reported size, never reported = 0 (docs page).
- Focus:
  - Stop only if the element is `focusable` (N/native.rs:629-633).
  - Tab / Shift+Tab into it: component.focus(Forward/Backward) puts focus on its first/last control; if it declines the view holds focus (N/native.rs:646-668, :697-724).
  - View already focused: Tab moves on. Focus already on a child: traversal stays inside the widget.
  - Programmatic focus: focus(Programmatic) (N/native.rs:673-687).
  - Focus is reported once per entry (N/native.rs:728-747; the old bug was Focus,Focus,Blur). Focus entering by a press inside counts as the view's focus (:752-773). Leaving calls blur once (:777-795).
  - A view without area is skipped by Tab (N/key_focus.rs:86-96, unverified lines).
- Presses: a press on a hosted widget fires no press on views around it (N/input.rs:2397-2400). A press outside open overlays only closes them (N/input.rs:1083). Window drag/resize areas do not act over a widget (N/input.rs:1873, :1893, :1914). No indicator drag over it (N/input.rs:2284-2288).
- Wheel: if the picked widget or an ancestor below the view is Scrollable or a ScrolledWindow, the widget keeps the wheel and no outer scroll view moves; a WebView with css class `nsh-unscrollable` lets it pass (N/input.rs:3955-3990).

### 2.2 Underlines that skip letters (N/text.rs:3184-3300, nsh-core/src/style.rs:520-609)

- Only SOLID underlines break. Not line-through, not the other forms.
- Band = the line itself: top..top+thickness, relative to the baseline. Do not grow it upwards (bowls of o, e, CJK bottoms would break words).
- Per glyph: cairo glyph path, flattened (`copy_path_flat`), min and max x of the segments inside the band = the gap. Bitmap glyphs (color emoji) have no outline and cross nothing. Glyph y offsets are ignored.
- Clearance on each side: 0.08 em of the glyph's font.
- A glyph with advance >= 0.9 em is drawn over (CJK, kana, hangul, full width).
- Pieces shorter than 0.5 pt are dropped; gaps are sorted and may overlap.
- Cache per (font, glyph, band top, band bottom), cleared at 4096 entries.
- Thickness and top are rounded to whole device pixels, at least 1; nsh takes the monitor with the fewest pixels per point.
- Color defaults to the text color. Position: the style's offset; else, with an own thickness, the browser rule; else the font's underline position.
- Small differences of the other forms, change only if a picture asks: nsh double = lines at top-t and top+t (ours y and y+2t); dotted = round dots [0,2t] only when t >= 3 px, else square [t,t] (ours always round); dashed = whole dashes at both ends of the whole line (ours [3t,2t]).

### 2.3 Line height with fallback fonts

Texts (N/text.rs:744-898, natural_line_heights):
- Runs in a fallback font (CJK, emoji) get exactly the primary font's line height plus a rise that moves their box onto its ascent and descent. Glyphs stay on the baseline.
- Needs one layout pass over runs; skipped for ASCII text (unless shifted spans or several fonts on a fixed line height).
- A span on the root's line height (smaller size) is moved onto the strut's box the same way.
- Attachment placeholders keep their own box.
Fields (N/text_input.rs:1576-1610, paragraph_box), per paragraph, pixels:
- height <= 0: above=0, below=0, shrink=1.
- baseline = floor(max(height - round(main.height), 0) / 2) + main.ascent
- excess = max(metrics.ascent - baseline, 0); shrunk = max(metrics.height - 2*excess, 1)
- above = round(max(baseline - metrics.ascent, 0)); below = max(height - above - round(shrunk), 0); shrink = shrunk / max(metrics.height, 1)
- Placeholder of a multiline field is lifted to the first typed line's baseline (N/text_input.rs:1616-1640).
Behavior pinned by tests (2.6): same height and baseline for Latin, mixed, CJK-only and emoji-only lines, with and without line height, also empty lines.

### 2.4 Span boxes (N/text.rs:4077-4140; nsh-core/src/text.rs:89-200)

- Per line, pieces in visual order (glyphs, each with its run's ascent and descent, moved along for raised runs; attachments with 0 height).
- Neighbours with the same background join into one box; box height = tallest ascent + top pad to tallest descent + bottom pad; cut to line x..x+width (hanging spaces are not painted). Every line a span reaches has its own box with all four corners rounded.
- Radius = min(radius, width/2, height/2), never below 0.
- Our wire (bn_wire.h:968-970): box as high as the font; `bg_pad_x` is room within the line at the two ends of the span, filled by `bg`; `bg_pad_y` only makes `bg` higher. `lang`: letter forms, line breaking, reader voice. `copies`: a copy takes this instead of the span if any letter of it is selected.
- Note bn_wire.h:952-953: `bg_pad_x` and `lang` change measuring, so native_measure and drawing must agree.

### 2.5 Load events and PNG

Load (N/image.rs):
- Order: Progress{loaded,total} only if listened (:894-910); LoadStart only if a load is really pending, never for a cached picture (:942-946); then Load(size) or Error(message), then LoadEnd (:1170-1193).
- Size = pixels of the file, or an SVG's whole points (:247-254).
- Ours: one `Loaded(bool)` (native/event.blood:184), sent for a new picture and again when a node comes to want it (bn_wire.h:1056).
- The pictures plan (briefs/pictures.md) already puts News Waiting/Progress/Ready{natural}/Failed{message} in the loader. Do not build a second source of progress in the host (question 1).

Own blur of a picture (N/image.rs:1376-1390): radius in points; clip to the picture rect intersected with the view box, gtk blur, picture drawn grown by 2*radius on each side so the transparent fringe falls outside. Tint applies inside the blur.

PNG (N/canvas/offscreen.rs:34-165, system.rs:1161):
- Drawings only; nsh has no view capture. Pictures used by the drawing are loaded first, then replayed into a Cairo ARGB32 surface of size (w,h) with device scale; background transparent; encoded on its own thread.
- Upload as B8g8r8a8 premultiplied GdkMemoryTexture, gdk_texture_save_to_png_bytes. PNG only; another format is an error.
- Invalid size or no memory -> TooLarge ("the system could not allocate a WxH bitmap"); Cairo takes at most 32767 per side.
- The answer comes later as an event carrying the request id.

### 2.6 Platform differences

nsh draws continuous corners on Linux although its page says otherwise; it has no mix-blend or backdrop filter on Linux (N/decor.rs:1-32), ours has both. Widgets: GtkWidget here, NSView/UIView/HWND elsewhere (E@ bn_element.h), so keep GTK types out of anything shared.

## 3. The form in our library

### 3.1 Element hosting (after the core lands)

The core side is in E@: `native/element.blood` (Value, Data, `native.element(name)`, `.number/.text/.flag/.color/.with`, `View.element(key, e, s, options) -> u64`, `View.told_by(id, name)`, `Cx.tell(path, name, data)`), `Kind.Native`, ops BN_OP_ATTRS, BN_OP_TELL, BN_OP_FOCUS_INTO, events BN_EV_TOLD 43, OWN_SIZE 44, LEAVES 45, `desktop/host/bn_element.h` and the shared `element.c` (class table, attrs, commands, place, end). The header's rules: the view lies inside the padding, cut to the node's corners, over its background; a press on it is its own (no BN_EV_PRESS) but still dismisses open overlays; BN_EV_FOCUS when focus comes to anything inside and when it leaves all of it; BN_OP_FOCUS without FOCUS_INTO is BN_FOCUS_HERE; main thread only; `make` returns a widget with one reference the host owns (g_object_ref_sink).

GTK host work (a new `gtk_element.c` is cleanest; it holds `BnElement *` in BnView):
- desktop/package.blood linux c_sources: add `host/element.c` (and gtk_element.c). E@'s first commit did not list it.
- Before the first change buffer: `bn_element_host(push)`, a thin wrapper over bn_push (gtk.c:57).
- gtk.c create(): `kind > BN_KIND_CONTROL` rejects kind 7 (:369); raise it. Native takes no children (the parent test at :373 already refuses).
- Content of a Native node = the name. Make once, when content arrives: `bn_element_make`; take the widget with `bn_element_view`, hand it to `bn_view_set_inner` (gtk_content.c:47, same path as controls). Use one extra g_object_ref discipline: set_inner parents it, and the host's own reference is dropped at end.
- That gives for free: drawn after content as a child (gtk_view.c add_children), press left to it (is_native, gtk_input.c:23 and :257-262), focus of any descendant counts as the node (bn_owner in focus_view, gtk_input.c:86-89 and bn_focus_moved :91-105).
- size_allocate (gtk_view.c:514-550): element branch = padding box, like the `inner` branch but WITHOUT the control rules (no growing to the measured minimum, no lift). If GTK's minimum is larger than the box, allocate the minimum and clip. Under 1x1: gtk_widget_set_child_visible(FALSE), as nsh.
- Clip: in snapshot push `bn_inner_outline(&l, shape, v->pad)` around the element (precedent: the image branch, gtk_view.c:326-332). GTK picking then needs the same shape in contains() or overflow hidden on a wrapper (unverified: a press in a rounded-away corner).
- Removal: remove_view (gtk.c:391) calls bn_drop_focus first, keep that; then per removed node (also in forget() (:386) for subtrees): get the view, `bn_element_end`, unref. Also in dispose (gtk_view.c:765) and at window close. Exactly once.
- Ops: ATTRS -> bn_element_attrs; TELL -> bn_element_command; FOCUS then FOCUS_INTO -> bn_element_focus(how); 0 means grab the view.
- grab_focus (gtk_view.c:553-560): element branch: `bn_element_focus(e, BN_FOCUS_HERE)`, else the parent class grab if BN_FOCUSABLE. bn_command_focus is at gtk_input.c:128.
- Tab: move_focus returns FALSE (gtk_view.c:563): the core decides. A widget with several controls must handle Tab itself and call bn_element_leave at the ends. Check what the key controller does with Tab/Enter/Escape while a descendant has focus (gtk_input.c send_key, unverified): the widget must get typing keys, and Tab must not be taken from it by the core.
- Wheel: check the scroll handler: if the picked widget has a GtkScrollable/ScrolledWindow ancestor below the BnView, the core must not scroll (nsh rule 2.1). Not verified how ours decides today.
- placed: after allocate, on scroll (on_scrolled, gtk_content.c), on visibility, transform, window scale: compute BnPlace in window points plus the seen part (intersection of clipping ancestors); element.c dedupes by memcmp, so zero the struct first.
- Unknown name: element.c prints once and returns NULL; all calls accept NULL.

### 3.2 examples/own_widget/ (new; workspace.blood already takes `examples/*`)

Precedent for a package with its own C that includes desktop/host headers: E@ packages/hostwire/package.blood (`ffi: Ffi { symbols: ["bn_*"] common: Link { c_sources: ["wire.c"], c_flags: [...] } }`, `pub extern service ... = "bn_..."`). Precedent for dep with `allow_ffi: true`: examples/counter/package.blood.
- package.blood: c_sources ["badge.c"], include path to ../../desktop/host and the GTK -I flags repeated from desktop/package.blood (Blood runs no pkg-config). Whether relative include_dirs out of a package and repeated flags work is unverified: try first, 10 minutes.
- badge.c: a real widget (a GtkButton and a GtkEntry in a box shows focus handling): attrs text, color; command pulse; event tap with a count; own size via bn_element_size(measure); focus FORWARD -> first, BACK -> last; on Tab past the ends bn_element_leave.
- badge.blood: `extern service` for `bn_add_badge`, called before the app runs; a typed wrapper `pub fn badge<Msg>(mut v: View<Msg>, key: str, o: BadgeOptions, move s: Style) -> bool` over native.element("acme/badge") as in the doc example of native/element.blood (E@).
- A test with `rig.StandIn` (E@ packages/rig/elements.blood) so the app logic runs without C.

### 3.3 Skip-ink, fallback height, span boxes, picture blur (host only, no wire change)

- gtk_text.c add_rules (:491-510): for which==1 and solid form, walk the line's glyph runs (PangoLayoutLine runs), collect gaps, draw pieces. Flattening: cairo_glyph_path + cairo_copy_path_flat on a scratch cairo_t. Put the pure part (segment in band, pieces) into small static functions so checks/host.c can call them.
- Fallback height: in gtk_text.c where the layout is built (bn_text_attrs caller near :368), apply nsh's per-run rise; measuring uses the same function so sizes stay equal (check native_measure goes the same way). Fields (GtkTextView/GtkText) cannot take per-paragraph boxes through CSS: nsh uses text tags with rise/size; do texts first, fields as a separate step.
- Span boxes: draw in bn_add_text before the letters instead of pango background attrs (gtk_text.c:66-70) when radius or pad is set; pad_x needs a shape attribute or letter spacing at the two ends, and must be in measuring too.
- Picture blur: in add_image after the clip push, gtk_snapshot_push_blur(r) (nsh passes the radius straight to GTK) and grow the paintable rect by 2r. Note our box filter passes radius*2 (gtk_look.c:366-395); do not copy that here without comparing pictures.

### 3.4 Load size and reason (needs core, own commit)

Suggestion: keep `Loaded(bool)` and add the rest from the loader (base.picture News). If it has to come from the host: extend BN_EV_LOADED with b,c = natural size in pixels, text = reason; the decoder at native/signal.blood:109 stays compatible. GTK has the size from the texture (gtk_content.c set_image :470-482) and the reason from the GError in bn_texture (gtk_text.c:835-857, dropped today).

### 3.5 PNG (needs core and wire, own commit)

Suggestion, in the manner of Cx.paste (native/event.blood:406): `Cx.picture_of(path: [str], o: PictureOptions { scale: f64 = 1.0 })` -> command op with node id and scale; answer event with an id and either a PNG file path (the pictures pattern of passing paths) or bytes, plus an error text. Host: canvas node -> cairo ARGB32 + bn_canvas_paint (gtk_canvas.c:374; pass pango context and ink, load its pictures first); any other view -> snapshot into a GskRenderNode and draw with gsk_render_node_draw as checks/host.c does for the window (cairo ignores some nodes such as blur and shadows: compare; gsk_renderer_render_texture is the faithful way, unverified). Save and share take the file; clipboard: gdk_clipboard_set_texture (next to BN_OP_COPY, gtk.c:608).

## 4. Tests worth having

nsh's own (input -> expected):
- N/native.rs:1427 registry clones share one registry -> a registration is seen by all.
- N/native.rs:1486 focus on an entry inside the hosted widget -> it is the view's focus.
- N/native.rs:1518 widget in a view that is no host -> focus not reported.
- N/native.rs:1578 component takes the handed focus -> one Focus, one Blur.
- N/native.rs:1615 two windows -> each window's hosted focus is blurred in its own.
- E@ native/element_tests.blood:51 made with all set, then only changes; :75 unset -> None, removed -> ended; :91 tells in order, also twice the same; :102 own size, style wins; :118 Tab in from the side and out; :139 told text read however odd.
- N/text.rs:6173 "Grace" vs "Grace" plus CJK or emoji -> same height.
- N/text.rs:6186 CJK only, emoji only, mixed -> height and baseline of "Grace", all runs on it.
- N/text.rs:6246 empty text, line after final break, line height 0/20/40 -> same height and baseline as with letters.
- N/text.rs:5751 code span with bg radius 4 -> one box inside the text; wrapped at 70% -> two or more, lower one below.
- N/text.rs:4466 font variations change the measured width.
- N/canvas/offscreen.rs:251 60x40 at 2x, red band 30x10 pt -> those pixels red, y down; :268 40000x1 -> TooLarge; :276 cairo size and memory errors -> TooLarge; :287 3x2 -> PNG signature and IHDR.
- N/decor.rs:1656 continuous corners ease; :1719 conic repeat covers the turn exactly, stops monotone 0..1; :1732 red to transparent keeps red hue; :1739 sepia matrix row order (spot checks for existing gtk_look.c: a picture in `checks looks` is enough).

Attacks:
- Element: name "", unknown, 10 000 characters (said once); 65535 attrs; a 16-deep value; truncated ATTRS; TELL or ATTRS for a removed or non-element node; 0x0 and 1e9 sizes; own size NaN or negative.
- Element removed: while focused (focus goes nowhere, no event for a dead id), during its own signal handler (a tap that removes it), while a menu is open over it, while pressed or dragged, inside a removed subtree, window closed. Run under checks/host.sh (address and thread sanitizers); add kind 7 and the three ops to checks/host.c's random ops.
- Element: a GtkEntry inside -> typing, IME, Ctrl+A, Escape, Enter reach it; Tab from the last control leaves once; press on it with a menu open closes the menu only.
- Skip-ink: right-to-left and Arabic with deep descenders, emoji, CJK, a 200 px font, thickness larger than the descent, 100 000 characters (time it).
- Span boxes: right-to-left span, span wrapped over lines, mixed direction (visual order), pad larger than the line, radius 1e9.
- Picture blur 0, 0.1, 1e9. PNG of 0x0, 32768x1, 20000x20000, a broken data: picture inside the drawing, removed while encoding.
- Host speed: for-others.md:18 reports single frames up to 111 s under random ops (dashed borders around rounded corners in skewed views). Do not add a per-frame cost of that kind; a cap or a solid fallback is welcome.

## 5. Order of work (each lands alone)

1. Check done looks by picture: `checks looks` and `checks letters` (T/checks/looks.blood, checks/main.blood:647-650), border over a clipping view with rounded corners, dashed and dotted outline, repeating conic. Answers for-others.md:159 and :161 (clip inside the border).
2. Picture blur (small, host only).
3. Skip-ink underlines.
4. Span boxes, then `lang`, then `copies`.
5. Fallback line height for texts, then fields.
6. Element hosting in GTK, examples/own_widget, checks in host.c (needs the core landed).
7. Load size and reason (after the pictures decision).
8. PNG (core + wire + host).

Not possible or not verifiable here: screen reader output of a foreign widget, touch, input method with a real engine, the 1.25/1.5 fractional scale on a real monitor, GPU renderer differences (checks force GSK_RENDERER=cairo, checks/host.sh); web view, video and map widgets (their libraries are not to be installed). A GtkGLArea as an element gives most of the "own GPU renderer" gap, but needs a GL context to verify.

## 6. Open decisions

1. Load progress, size and reason: from the Blood loader (pictures package) or from the host event? Recommended: loader; host adds nothing but what the loader cannot know.
2. PNG of any view goes beyond nsh (drawings only). The package goal asks for it. Recommended: drawings first, views as a second step.
3. Border: keep clipping inside the border (ours) or draw it over the children (nsh)? Recommended: keep, look once.
4. nsh lets the widget fill the whole frame; E@ bn_element.h says inside the padding, cut to the corners. Follow our header.
5. nsh animates attributes (set_animated_number/color); E@ has no such path (attributes change by ATTRS only, unverified that animation reaches them).
6. Span boxes, `lang`, `copies` are in no gap of nsh's widgets list but in the package goal ("span backgrounds, scripts"): do them on all of bn_wire.h:968-971.
