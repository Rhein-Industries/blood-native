# Building plan: theme, classes and parts of components

Paths: ours are relative to the tree copy (`scratchpad/read`), nsh's to `scratchpad/nsh/src`. Nothing was compiled or run. "(unverified)" marks what was not checked.
Allowed to touch: base/ (not rich_* or editor*), classes/ (new), packages/theme, packages/tailwind, packages/kept. NOT native/ or hosts.

## 0. Decide first

1. Two sets of looks exist. base/look.blood is what every component draws with. packages/theme/{looks,field_looks,button_looks,surface_looks}.blood repeat radius, ring, Variant and Size, and no component uses them. Recommended: base/look.blood wins; delete those four files and looks_tests.blood. Keep theme.blood, tokens, scales, appearance, css reading (tailwind depends on them: packages/tailwind/package.blood:6). Before deleting, grep for `theme.State`/`theme.Variant` users (examples/web/main.blood has its own local `Theme`, not this package).
2. The theme needs no native change: `v.use_colors` (native/view.blood:219), `v.hand_down` (native/parts.blood:161) and inherited TextStyle (native/view.blood:641) are public and scoped to the container (close restores palette and handed: view.blood:656-667).
3. The focus ring item (feature 9) cannot be done well outside native/. See 2.9.

## 1. What exists, and what is already done

Done (do not rebuild):
- App style can reset what a component sets: `base.with(own)` knows what was said. packages/style/with.blood:29 `Style.with`, :240 `Style.reset([Prop])`; tests style_tests.blood:60, :99, :212. Components apply own style last (button.blood `button_look(..).with(own)`, select.blood). Remaining job: only audit that each component applies `.with(own)` after ring and dimmed (select does; spot-check the others).
- Token and theme reading: Theme.standard/of/from_json/from_css/with (theme.blood:59-138), palette(appearance) :142, number/font :147-149, selection() :175. Overrides for a program around the app = `Theme.with(tokens)`.
- Class parsing and resolving: tailwind/list.blood:40 parse, :92 resolve, :105 apply_with (classes, then app style, then `!`), :163 current_color; cache.blood `Tailwind.new`/read (kept up to 4096); tailwind.blood:52 position_of, :66 Group, :69 Container, :72 Context; styled.blood:29/32 Space.apply / apply_important; container, group, data-*, position, space and ch are all parsed. `max-w-prose` = Ch 65 (box_utilities.blood:301), ch = n * cx.ch (draft.blood:130). Font tokens (`font-sans`) read (text_tests.blood:140-158).
- Text inheritance from containers reaches native inputs (view.blood:866) and spans (:708). A font on the outermost box is therefore an app-wide font for text; overlays inherit from the declaring container (unverified for every `.Control` kind; hosts draw those with their own font).
- Scrollbar component: base/scrollbar.blood `ScrollbarOptions` (axis, show=.Hover, motion enter 300 exit 500 SlideAndFade, min_thumb 48, thickness 6, before, after, style, thumb_style). No app-wide setting.
- Tabs already draws its ring inward: base/tabs.blood:649 tab_ring `outline(2.0, -2.0, ring)`.
- Text scale per scope: `v.use_text_scale` (native/zoom.blood:43).

Not done: classes on nodes (nothing calls tailwind from a view); theme beyond colors; handed fonts, steps, density; per-part style/content pattern on button/select/tabs; data-dragging; app-wide scrollbar; unstyled-use example; ring not clipped in general.

Nobody depends on tailwind; only tailwind depends on theme. base depends on neither (base/package.blood). native deps: layout style draw kept keymap placement appdata (no css): do not add theme to native.

### 1.1 Where to work (file map)
| file | what is there | what you do |
|---|---|---|
| base/look.blood (84 lines) | Size :7, control_height :10, ring :13, dimmed :18, radii :23-24, panel :27, list_row :34, icon :52, touch_of :65 | tokens, step helpers |
| base/button.blood | Variant, ButtonOptions, `button`, priv `quiet_button`, `button_look` (also used by other components) | parts, pressed |
| base/select.blood | SelectOptions (only one `style`), `select`: trigger look, popup, rows via option_rows | parts |
| base/option_rows.blood | row drawing and planning shared by select, combobox, command, menus | item styles, sizes |
| base/popup.blood | priv popup helpers | pub for the example |
| base/tabs.blood | Tab :9, TabsOptions :32, `tabs` :87, `tab_panels` :138, tab_draw :445, tabs_look :582, tab_look :618, tab_ring :649 | parts |
| base/scrollbar.blood, scroll_area.blood | the bar; draw_bars :289-303 | app-wide look |
| base/list.blood :198, data_table.blood :45 | native scroll with platform bars / own bar row | take the look |
| base/drag.blood | draggable :68, drop_target :164 | data-dragging, over |
| examples/gallery/ | pages; main.blood is written by scripts/gallery.py (do not edit by hand) | theme switch, own-look example |

## 2. Features still open

### 2.1 Theme handed down (features 1, 2, 10)
nsh: one app theme, components read it on each draw (crates/nsh-base/src/theme.rs:68); tokens: 31 shadcn colors, radius, font_sans, font_mono; a missing token falls back to the default; unreadable values are ignored; `selection` is primary at 22% unless a `selection` token exists; a font list of only generic families counts as no family. Components of nsh/base do not read it except code colors and TextView typography. Ours goes further (components read the palette already).
Theme of an embedding program: overrides win by name, derived values follow, a dark-only override leaves the app light (theme_tests port these; nsh theme.rs tests 1928, 1956, 2015). Nothing embeds an app in our tree, so feature 10 = `Theme.with(overrides)` plus the app feeding JSON in from wherever; no host work here (wave 5 "windows, popups, embedding").
Form (new base/themed.blood; base gains dep `theme`, or put it in classes/ if base must not depend on css):
```
pub struct ThemedOptions { pub appearance: Option<theme.Appearance> = .None, pub density: Density = .Normal, pub style: style.Style = style.Style {} }
pub fn themed<Msg>(mut v, key: str, t: theme.Theme, move o: ThemedOptions = ThemedOptions {}, body: (mut native.View<Msg>) -> ())
```
Do: appearance = option else env.dark; `v.use_colors(t.palette(a))` (`radius` token already goes into Palette.radius, packages/theme/theme.blood:54; control_radius = radius-2, small = radius-4 at look.blood:23-24 then follow automatically); set font family from t.font_sans and size from `text-base` on the container style; hand_down "font.mono", and every number token as "num.<name>" (`handed_number`). `body` draws; the container's background should be `background`, color `foreground`. "Changed while running" is just app state: draw gets the new Theme; no storage in the core. A persisting `Theme` value inside app state: `theme.Theme` in a Storable state is (unverified).
- Order matters: use_colors must be called after `open` (so close restores) but the container's own bg must use the new palette: compute the palette first and put it into the style.
- Mono: replace literal "monospace" at diff_view.blood:22, editor.blood:120 (editor*: not yours; leave), editor_panels.blood:238 (leave), terminal.blood:19, text_pieces.blood:16 by `handed_text("font.mono")` falling back to "monospace".
- Text steps: 53 places say `font_size(14.0)` and 12/13. Read "num.text-sm" through one helper `look_text_sm(v)`; do it in look.blood + option_rows + button + select + tabs first, the rest belong to wave 3.
- Density: nsh has no density switch; its answer is number tokens (control-h "36px", text-body "14px", icon "16px") changed with setTheme (website/docs/tailwind.md:246-310). So: `Size.height` (look.blood:7: 32/36/40, touch +8 at :10) reads `num.control-h-sm|md|lg` with those defaults; Density is a preset that fills them (compact 28/32/36 is a suggestion, not from nsh). Row heights in option_rows (item 32/44 touch, text +18, header 28/32, line 9) are `priv` constants: hand them the same numbers or leave and say so.
- Dynamic text size: `v.use_text_scale` exists; no work beyond documenting.

### 2.2 `class` on a node (feature 3): package classes/ (deps native, style, theme, tailwind, css as needed)
nsh (website/docs/tailwind.md; crates/nsh-core/src/core/classes.rs:2985-3085 builds the context): context = env, window width = window of the class, rtl = resolved direction, states of the node, position, group, data, containers; inline style applies after classes; `!` wins over inline; space-* margins applied after. Component merges the caller's class after its own; later wins at equal rank; `class` then `classList`. Variants: active hover focus focus-visible focus-within disabled enabled selected checked indeterminate expanded aria-* data-* group-* group/name first last odd even only placeholder selection dark sm..2xl (640/768/1024/1280/1536) @sm.. portrait landscape ios android web terminal pointer-fine/coarse rtl ltr motion. A disabled element skips its own hover/active/focus classes. State bg replaces a gradient (ours: list.blood:105 doc).
Form:
```
pub fn view<Msg>(mut v, tw: tailwind.Tailwind?, key: str, classes: str, move o: ClassOptions = ClassOptions {}, body: (mut native.View<Msg>) -> ())
pub fn text<Msg>(mut v, key: str, text: str, classes: str)
pub struct ClassOptions { pub disabled, selected, checked, indeterminate, expanded, busy, invalid: bool, pub data: Vec<str>, pub position: Option<(u64, u64)>, pub style: style.Style, pub access: native.Access, pub wants: u32 }
```
(plus a function returning `Styled` for use with the platform controls: `classes.styled(v, id, classes, o) -> style.Style`).
- States: `v.mem.state(v.next_id(key))` before declaring (never `View.state(key)`, wrong for duplicate keys, look.blood:65); focus-within = `v.holds_focus(id)` (view.blood:352). Put WANTS_HOVER/ACTIVE/FOCUS into wants when `ClassList.tracked_states()` asks (list.blood:55), else hover never arrives.
- Context: tailwind's defaults are platform .Ios and pointer .Coarse (tailwind.blood:72): set both from Env (os, apple, touch), plus dark, reduce_motion, rtl, window=env.width, font_size/text_color/own_color from `v.text_style()`, ch from below.
- `currentColor`/text color: classes on a view inherit to children; our container inheritance already does that.
- ch: width of "0" in the node's font: `v.width_of("0", text_style)` (view.blood:328) is `None` the first pass; use 8.0 (nsh DEFAULT_CH, so max-w-prose = 520) until known; a redraw follows. nsh test: 20px font -> prose 650, 10px -> 325, `max-w-prose md:max-w-[100px]` at 2000 wide -> 100 (core/tests/layout.rs:1312). With the Estimate gauge the numbers differ; assert ratios.
- Caching: `draw` cannot mutate app state, and it runs twice per event. Either parse on every call (simplest, measure it), or keep the `Tailwind` with the window: kept is the persistence type (packages/kept, model variants like `.Select(m)` used through `v.model(id)`/`v.keep`), so add a variant holding the cache under one fixed id. That makes kept (and so every native build) depend on tailwind, theme, css (native deps include kept). Recommended instead: `v.keep_own(id, value)` / `v.own` (parts.blood:286, :298) if ClassList can be `bind.Pack` (unverified), else parse each time. Do not add the kept dependency without measuring.

### 2.3 group, container, position, space, data-drag (feature 4)
nsh:
- group(name): the NEAREST ancestor with that group name; none -> no match; its state bits and its data-* (classes.rs:2394-2411, :2527-2541). A group's change restyles only readers. Ours: classes.view with a `group/x` class hands down "tw.group.x" = states + data (`hand_down_own` of a Pack struct, or `.Number` for bits and `.Text` for data names). The group's state must be read with the id of the group node, so it is current on the pass after the event.
- container: `@container` / `@container/name`; `@md:` asks the nearest container of any name, `/side` the named; no container -> no match; CONTENT box width = width - border - padding, >= 0 (classes.rs:2433); min inclusive, max exclusive (tailwind/mod.rs ~:310-330). Ordered after window breakpoints.
- Cycle rule (classes.rs:2489-2525): after layout, if the width changed, restyle the subtree; if that width was already seen in this commit, mark stuck and keep the last resolve until the width changes to something else. Ours: `v.size_of(id)` (view.blood:297) records it and the scene redraws when it differs, at most PASSES=3 (native/scene.blood:511), then up to UNSETTLED=20 frames (:515, :645-649): a `@max-w` class that makes the container wider would flicker for 20 frames. Keep in the node's own memory the last two widths and, on A-B-A, hold. Padding and border come from the resolved style of the container itself (resolve it first, with containers of ITS ancestors).
- Position first/last/odd/even/only: among element siblings, not counting raw text, scrollbar decoration, tooltip overlays (classes.rs:2352-2390, :2566); 1-based odd (index 0 is odd); a root is first+last+only+odd. A view builder does not know the count: take `position: (index, count)` in options, or a `classes.list(v, key, count, body(v, i))` that hands it down; then `position_of` (tailwind.blood:52). Say so in the docs: it is explicit here.
- space-x/y: margin on each element child except the last (classes.rs:2545), x on the end side (left in rtl), and applied by the parent; `Space.apply` then `apply_important`. Needs the same (index,count) as position: the parent hands down its `Space` and each classes child applies it. Children that are not declared through classes/ do not get it (state this limit; alternative for plain `space-*`: turn into `gap`, which differs with hidden children).
- data-dragging / data-drag-over: nsh sets "dragging" on the source and "drag-over" on the target under the pointer (core/drag.rs:95, :97, :320, :363-385, :780-781; DRAG_SLOP 4.0). Ours: DropState.over (base/drag.blood `drop_target`) and `State.drag_over` (native/memory.blood:5-13, outside programs only) and the drag source test `d.source == id && d.stage == .Moving|.Landing` in `draggable`. Have draggable/drop_target `hand_down` "data-dragging"/"data-drag-over" flags so classes inside and on a child see them; classes.view reads `handed_flag`. The draggable's own box is built inside base, so also give DragOptions/DropOptions `dragging_style`/`over_style` (away_style already exists, opacity 0.4).

### 2.4 Style and content per part (features 5, 6)
nsh select parts, each with style+class (crates/nsh-base/src/select.rs): trigger, popup, backdrop (sheet), list, item (states highlighted=focus, selected, disabled), group header, search field, clear button; slots header, empty, render_item (never gets state: state comes from classes), render_group. Props: placement bottom, align start, offset, margin, cover (macOS true by default), default_open. Button (button.rs) has no look; states active, hover, focus-visible, selected, disabled; `selected` plus `selected_style`. Tabs (tabs.rs): indicator spring stiffness 280 damping ratio 0.85 (:19), first child, no pointer events, hidden from a11y, sits on first selected, hidden if none, no motion with reduced motion, terminal: none and gap 2 cells; Tab has selected_style and children; Tabs has indicator_style.
The pattern that neighbours already use (copy it, do not invent): base/tree.blood:37-43 state styles, :51 `enum TreePart`, :84 `tree_with(.., draw: (mut View, move TreePart) -> (), ..)`, :79 `tree` calls it with an empty closure. Applied order at :271-276 (base look .with(row_style) .with(open) .with(selected) .with(hovered) .with(focused)). Trait form for "own or usual": base/text_view.blood:236 `text_view_with<Msg, P: TextParts<Msg>>` (wants/draw -> PartDrawn) — use this one where the usual content must be replaceable, since a closure cannot say "I did not draw it".
Suggested names:
- button: `pressed: bool`, `pressed_style`, `hover_style`, `text_style`, `icon_style`; `button_with(v, key, msg, o, body: (mut View, move ButtonPart) -> ())` with `enum ButtonPart { Content(native.State) }`; a toggle sets `Access.pressed` (native/node.blood:252). Priv button_look stays the single base look.
- select: `pub struct SelectStyles { trigger, open, invalid, popup, list, item, lit_item, chosen_item, disabled_item, header, search, clear }` (all style.Style {}); `enum SelectPart { Trigger(Option<choices.Item>), Item(choices.Item, OptionState), Group(str), Header, Empty }`; `OptionState { highlighted, chosen, disabled }`. Item rows are drawn by option_rows.blood (draw_options takes a body closure already; option_look hardcodes accent bg when lit, pad_x 8, font 14: give it the styles, neighbours combobox/command/menus use it, so add parameters with defaults). Item height is computed beforehand (32/44, text +18): an own item content with another height needs `item_height` in options, else rows overlap.
- tabs: `TabsStyles { list, tab, selected_tab, disabled_tab, indicator }`, `enum TabPart { Tab(Tab, on: bool), Indicator }`; keep tab_look (tabs.blood:618) as base; the indicator for Underline/Pill is tabs_mark: apply `indicator` to it. A tab drawn by app must keep width measuring working (TAB_WIDEST 220, overflow menu, tabs.blood tab_draw :445) — apply `TabPart` to the content only, keep the box.
- The state order is always: base look, part style, state style (selected, hover, pressed, focus), ring, disabled; app's words win.

### 2.5 Models with the app's own drawing (feature 7)
The models exist and are pure: choices.Select (`new(Props)`, `update`, `press_trigger`, `key`, `press_item`, `hover`, `dismiss`, `arrived`, `gone` — see select.blood body), structure for tabs. Worked example: examples/gallery "own look" page: a select with the model kept in the APP state (not v.model), own trigger via `v.open_press`, popup via `base.open_popup(PopupOptions{to, match_width, takes_focus, tallest})`/`popup_away`/`close_popup`, keys via `v.key_at` and `press_of(..).mirrored(rtl)`.
All of these are `priv` today: `PopupOptions` and `open_popup` (base/popup.blood:5, :46), `close_popup` :94, `popup_away` :106, `panel_of` :101, `press_of` (base/input.blood:6), `plan_options`/`draw_options`/`tie_options`/`option_words` (base/option_rows.blood:129, :150, :225, :272). An example outside `base` cannot call them. Making the needed ones `pub` (popup trio, press_of, tie_options) is the real content of this feature; base is one flat namespace, so a new public name must not collide.
Acceptance for the example: opens by press and Enter/ArrowDown, arrows skip disabled rows, Escape and outside press close, a screen reader sees combobox + expanded + listbox (compare base/select_tests.blood:15 and :30, run the same two tests against the example's drawing).

### 2.6 One scroll bar look for the app (feature 8)
nsh (scrollbar.rs:755-870): `set_scrollbar_theme(ScrollbarTheme { mode (default Scrolling), motion (idle 2000, enter 0, exit 0, Fade), min_thumb_length 48, vertical: Option<Look>, horizontal: Option<Look> })`; an axis without a look keeps the platform indicator; a view with its own theme keeps it over later app themes; `scrollbar: false` none. Built-in bar precedence: own value > own JSON > app theme. Bars lie absolutely over the viewport, pointer box-none; the track ignores taps on touch. No app theme = platform bars.
Ours: scrolling.BarMode {Scrolling, Hover, Always} and BarMotion (packages/scrolling/bar.blood:12-37, default idle 2000, enter/exit 0, Fade; base/scrollbar overrides enter 300, exit 500, SlideAndFade).
Form: `pub struct ScrollbarLook { show, motion, min_thumb, thickness, thumb color, track color }` (Copy/Pack fields, no Style, so `hand_down_own` works; else separate handed numbers), `themed(.., scrollbar: ..)` hands it down; `scroll_area` draw_bars (scroll_area.blood:289-303) fills ScrollbarOptions from it when the area's own options are default; per-area option wins. Lists: list.blood:198 uses a native scroll with `bars: o.bar` (platform); data_table has its own bar row (data_table.blood:45). Make both draw `scrollbar` over their scroll node (`of:` id) with `ScrollAxes.bars: false` only when a look is handed down, so that without one nothing changes. Multiline text fields: the host scrolls them; a drawn bar cannot follow their offset (unverified) — record as not possible.

### 2.7 The app's theme over the program's, and 2.8 the app font
Covered by 2.1: `Theme.with(overrides)` and the font family on the themed container. Check once that a `.Control` (platform button, switch, progress) takes family and color from the container; if a host does not, record it, it is not yours to fix.

### 2.9 Focus ring not cut off (feature 9)
nsh (crates/nsh-core/src/core/focus_ring.rs, whole file, 162 lines): only nodes styled by a focus state; reach = outline width+offset (visible, offset >= 0) or a ring shadow spread (not inset, spread > 0, blur 0, offsets 0, visible color); walk ancestors up to the root/overlay/inline: a scroll or list clips at its CONTENT size (at least the viewport) — scrolled out of view does not count — overflow hidden clips at its frame; tolerance 0.5; if it would cut: outline offset = -width, ring shadows inset. Re-evaluated after layout, so it moves back when room returns. Test numbers (core/tests/focus.rs:1760-1880): clip without padding and `outline-2 offset-1` -> offset -2; padding 4 -> +1 stays; padding removed later -> -2; in a scroll view with padding 4 stays 0, padding 0 -> -2; `shadow-md ring-2`: ring inset, drop shadow stays outside.
Ours: look.blood:13 ring = `outline(3.0, 0.0, ring 50%)`; clips = `look.clip || kind == .Scroll` (native/scene.blood:317); the wire carries the offset (wire.blood:191), so negative works. A component cannot know whether its ancestors will clip. Best: about 30 lines in native after `place` (not your files: ask the core owner, or get leave). Within your files only: components that sit in a clipping box of their own (list rows, menu rows, tabs, table cells, accordion) use `outline(2.0, -2.0, ring)` like tab_ring (grep: 11 such uses already), and `themed`/clipping helpers may hand_down "ring.inside" which `ring()` reads (needs `v` in ring's signature). Recommend the native change.

### 2.10 State sources for classes (table)
| class state | tailwind bit (tailwind.blood:13-37) | where it comes from |
|---|---|---|
| hover, active, focus, focus-visible | HOVERED 2, PRESSED 1, FOCUSED 4, FOCUS_VISIBLE 2048 | `v.mem.state(id)` (native/memory.blood:5-13); needs WANTS_HOVER/ACTIVE/FOCUS (native/node.blood:326-329) |
| focus-within | FOCUS_WITHIN 16 | `v.holds_focus(id)` |
| disabled, selected, checked, indeterminate, expanded, pressed toggle, busy, invalid | DISABLED 8, SELECTED 32, CHECKED 64, INDETERMINATE 128, EXPANDED 256, TOGGLED 512, BUSY 1024, INVALID 4096 | set by the app in ClassOptions; also write them into `Access` (node.blood:237-265: checked/selected/expanded/pressed are Tri) and DISABLED into wants |
INTERACTION is 2071 and SET_BY_APP 6120 (tailwind.blood:39-42): only interaction bits need watching.
The Context to fill is tailwind.blood:72-103 (dark, platform, pointer, reduce_motion, terminal, window, rtl, states, position, data, groups nearest first, containers nearest first, text_color, own_color, font_size, ch, env). `env` holds the safe-area and keyboard insets for `env()` values: fill from Env insets or they are 0.

### 2.11 Token forms in classes (nsh website/docs/tailwind.md:262-310), check only
Token names are CSS variable names without `--` (`muted-foreground`, `radius`, `chart-1`). Classes: `bg-primary`, `(--name)`, `(color:--name)`, var() in brackets, `font-sans`/`font-mono`, `rounded-<step>` and `text-<step>` take theme numbers `radius-<step>`, `text-<step>`, `text-<step>--line-height`. Tailwind's own color names win over tokens. These are parsed by packages/tailwind already (tests port nsh tailwind/tests.rs:393, :489, :559, :2358, :2499, :2610); the bridge only has to pass the app's tokens: `Tailwind.set_tokens` (cache.blood:65) returns the changed-bits set.

## 3. Tests (name the nsh one they port)
- tailwind/tests.rs:222 space gives children margins; misc.rs:820 space-x margin is on the end side in rtl and follows a direction change.
- tailwind/tests.rs:1958 groups; core/tests/events.rs:132 a part shows its group's press; misc.rs:1156 a node joining a group in a state reads it; misc.rs:1199 group change restyles only readers (ours: just the result).
- layout.rs:975: window 390, container px-4 -> 358 <448: child x 8; window 1024 -> 32; 320 (content 288, `@max-[300px]`) -> 4; named 200 wide container with `@[100px]/side:p-4` -> 16.
- layout.rs:1028 insert into an already laid out container; padding change alone re-resolves. misc.rs:1119 no container -> `@sm:` does not match.
- tailwind/tests.rs:1989 stacked positional variants need all; live_row_reorders.rs:837 first/last/odd follow a reorder.
- layout.rs:1312 prose. tailwind/tests.rs:1749 data variants (values like data-[state=open] are not read).
- components.rs:2556 and :2672 token classes follow the theme, app tokens survive an override; :2499 override wins until cleared.
- focus.rs:1760-1880 as above. built_in_scrollbars.rs:125 platform indicator until the app draws bars; :806 own theme shows a bar, false none.
- Ours, rig (packages/rig: start, press, key, move_focus, access, frame; see base/select_tests.blood): theme switched while a select popup is open (popup takes new colors); own part draws for select item and tabs; reset() on a component's padding; a class string the app made up (10000 distinct) stays bounded; huge widths/NaN from number tokens (control-h 1e12, negative: clamp >= 0); rtl space-x and group; container or group node removed while a child reads it; data-dragging cleared when the dragged thing is removed mid-drag; empty classes; unknown classes reported once (`take_unknown`); nested `themed` restores the outer palette after close.
- Pictures: all gallery pages in two themes (scripts/gallery.py; sample form in examples/gallery/select.blood, `sample(v, key, title)` main.blood gallery).

- Attacks on parts: an app's part draws nothing (row still pressable and named for a reader); it draws a taller item than `item_height` (no overlap or documented); it declares its own key equal to a built-in key ("text", "icon"); it opens an overlay inside a part; the tab list is emptied or the selected tab removed while a custom part draws the indicator.
- Attacks on themed: font family string empty or only generic names (keep the platform font, as nsh); radius 0 and 1000 (control_radius stays >= 0, look.blood:23-24); appearance forced to Dark while env.dark is false, popups and toasts opened from inside must be dark too.

## 4. Order of landable steps
1. Delete the second looks (0.1). Small.
2. `themed` + palette, font, mono; gallery switch between two themes (examples/gallery/parts.blood:32 `frame`). Pictures from here on.
3. Number tokens: control heights, radius steps, text helper in look.blood, option_rows, button, select, tabs.
4. Parts pattern: button, then select (with option_rows), then tabs. One commit each; wave 3 waits for this, so land early.
5. Own-drawing example (makes helpers pub).
6. classes/ core: context, view/text, states, font/ch, tokens.
7. classes: group, container, position, space; drag flags.
8. Scroll bar look: scroll_area, then list and data_table.
9. Focus ring (with core owner).

Needs first: the three packages this one depends on ("ALL JOINS", "every style can be said", "core: app life, structure, surroundings"). "every style can be said" is visibly in the tree (with.blood reset, wire version 4 at native/wire.blood:8); whether all joins are in was not checked.
Each step must keep the gallery building; wave 3 "components: choosing / surfaces / data and controls" own most base files, so this package's edits there must be finished before they start.

## 5. Not possible or not verifiable on Linux
- macOS `cover` of select, AppKit/Win32/mobile/web host drawing of native controls in the theme (their font and accent): only GTK and tests here.
- Terminal: no tabs indicator, gap 2 cells; check only with console tests.
- A look-and-state for platform controls (`v.button` etc.) is the host's; theme reaches them only as far as the host takes color and font (unverified which).
- Theme from an embedding program: no embedder exists.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **A focus ring is cut off by a clipping ancestor** (useful, missing). Field as wide as a scroll view: ring shows on two sides only.
  nsh: crates/nsh-core/src/core/focus_ring.rs:1-17. Ours: base/look.blood:13-14 (outline always outside).

- **The default font ignores the theme's mono font** (marginal, missing). nsh uses theme().font_mono when the app gives no family; ours is always "monospace".
  nsh: crates/nsh-base/src/term/mod.rs:563. Ours: base/terminal.blood:19.

- **No view can be given a class string** (essential, missing). An app cannot write class="p-4 hover:bg-primary group-hover:underline first:border-t" on a node; states, groups, containers, positions, data marks and space-x/y therefore never take effect.
  nsh: nsh-core/src/core/classes.rs:1455. Ours: packages/tailwind/list.blood:105 (only produces a Styled; nothing outside packages/tailwind and a theme test calls it).

- **Theme beyond colors does not reach components** (useful, missing). A theme with radius, font-sans or number tokens, set or switched at run time or laid over by an embedding program, leaves component heights and fonts as they were.
  nsh: nsh-base/src/theme.rs:68. Ours: base/look.blood:7.

- **No style per part of a component** (useful, missing). An app cannot style one part, such as a select's item, the way it can in nsh.
  nsh: nsh-base/src/select.rs:377. Ours: base/select.blood.

- **No scroll bar look for the whole app** (useful, missing). set_scrollbar_theme has no counterpart; each scroll area takes its own options.
  nsh: nsh-base/src/scrollbar.rs:815. Ours: base/scrollbar.blood:19.

- **Focus ring is cut off by a clipping parent** (useful, missing). A focused control flush against a scroll view's edge loses part of its ring; nsh moves the ring inside.
  nsh: nsh-core/src/core/focus_ring.rs:79. Ours: base/look.blood:13.

- **Unknown classes are reported more than once and pile up without limit** (marginal, untrue claim). The doc at cache.blood:51 says each unknown class is reported once. read("foo p-1") then read("foo p-2") then take_unknown() gives ["foo", "foo"] (once per new string, and again after the 4096 lists are dropped). The list `news` is not bounded like the caches beside it, so an app that makes up strings containing an unknown class and never calls take_unknown (nothing outside the package calls it) grows it for ever.
  nsh: nsh-core/src/tailwind/tests.rs:3774. Ours: packages/tailwind/cache.blood:30.
