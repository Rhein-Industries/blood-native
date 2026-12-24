# Building plan: components: data and controls

Read-only study; nothing was compiled or run. "read/" = the scratchpad's fixed copy of our tree; our paths are relative to it, nsh paths to `scratchpad/nsh/src`. "not verified" marks what was not opened.
`gap.py` lists 43 gaps; several are older than the tree (section 1).

## 1. What we have, and what is already done

### Done (do not rebuild; at most add a gallery sample or a test)

- List header/footer (app-drawn), `LIST_HEADER`/`LIST_FOOTER`: base/list.blood:61; own empty view `draws_empty`: base/list.blood:66; list inside a scrolling page `in_page`: base/list.blood:50 (tests base/list_tests.blood:809,830); lines between rows `lines`: base/list.blood:44 (only *own* separators are open).
- Data table Space for checked rows: table leaves Space to the surrounding (base/data_table_tests.blood:1099-1143), gallery sample examples/gallery/data_table.blood:128-166 (box in cell with `tab_stop: false`).
- Data table part styles: `DataTablePart` base/data_table.blood:57, `data_table_with(.., look, draw, ..)` :99. Separate bars `bar_y`/`bar_x` :46.
- Animated `scroll_to`, `scroll_to_row`, `scroll_to_column`: base/data_table_state.blood:470,484,491 (320 ms ease-out cubic, `GRID_GLIDE`).
- `set_value` for live data, order kept: base/data_table_state.blood:508 (test base/data_table_tests.blood:1074). The *measurement* is open.
- Momentum (fling x0.998 per ms, stops under 0.02 pt/ms; `move_on` in data_table_state.blood) and wheel passing to the page after 250 ms rest (`GRID_REST`; `grid_wheel_past` base/data_table.blood:346; test tests:1145).
- Grid role/busy/active base/data_table.blood:122; rows and cells have position/count (:425,:486), group rows level/expanded (:524).
- Tree looks by state: `row_style, open_style, selected_style, hovered_style, focused_style` base/tree.blood:35-42.
- Radio direction, invalid, error told: group has `orientation` when `arrows` is set, each radio `invalid` + `described_by` (base/radio.blood:59,127,167; matches nsh radio.rs:94-117).
- Checkbox `invalid`, `described_by`, `role`, `slop`, `box_style` (base/checkbox.blood); switch `invalid`, `described_by` (base/switch.blood:69); group options have invalid/hint.
- Progress and meter numbers for readers: base/progress.blood:141, :110. Slider thumbs: range, orientation, described_by (base/slider.blood:202); own labels `label/labels` (:39-41).
- Number input is a spin button with range (base/number_input.blood:188).
- Tick texts by the app: `plot.Wording.Texts(Vec<str>)`, prefix/suffix (packages/plot/ticks.blood ~248-262). A stored function is impossible (closures are second class); the app computes the list.
- Own tooltip: `chart_tip` (base/chart.blood, under `chart_hover`). No second entrance in lists: `chart_scope` (same file; test base/chart_tests.blood:314).
- Diff looks per part: `DiffOptions.look` / `parts: DiffParts` base/diff_view.blood:44-81. Against nsh's list (crates/nsh-base/src/diff/parts.rs:50-110) only `side` (border between sides) and `line` (every row) have no counterpart; `line_*`, `word_*` are colors, not styles.
- Core already offers: `View.press_area(key, sides)` (native/gestures.blood:131, slop per side); `View.on_scrolling` / `on_pull` / `scroll_state` (native/scrolls.blood:41,50,28); `ScrollAxes { bars, bounce, wheel, smooth_wheel, fling, bar_inset, .. }` (native/node.blood:119-145); `Keyboard { capitals, correct, spelling }` and `Autofill.OneTimeCode` (native/fields.blood:36-61, carried by `native.Field`, node.blood:94-97); `Access.actions` + `View.access_action_at(id)` (native/view.blood ~764-778).

### Touched files, short map

- base/button.blood: `ButtonOptions` :9-24, `quiet_button` :37-52 (uses `open_press`, native/view.blood:801; `PressOptions` :781 has no hint/selected/busy), `button_look` :55-72.
- base/toggle.blood:16,31-36 (one `slop` number, wrapper box). base/checkbox.blood / radio.blood / choice.blood (`choice_look` :72, `choice_mark` :123).
- base/list.blood: options :11-97, events :99, `list` :136, scroll node :198 (passes only x, y, bars).
- base/scroll_area.blood: has pull-to-refresh, `Snap`, fades, own bars (`open_scroll_area`, `OpenScrollArea.fade`, `draw_bars`, private `refresh_sign`). packages/scrolling: `Pull` (pull.blood), `Behavior` (behavior.blood; `REFRESH_PULL` 64 :63, `REFRESH_ROOM` 56 :65).
- base/tree.blood: `row_height` :31, `TreeGeo` :210-230 (every position is `row * row_h`; also :141,277,455,469,507).
- base/slider.blood:195-210 thumb. base/number_input.blood `step_button` :234. base/otp_input.blood `typed_text` :76, `code_cells` :134-166. base/text_input.blood:80. base/avatar.blood options :6-33, `show_avatar` :59-95. base/chart.blood `put_chart`, `chart_input`.

## 2. and 3. Each open feature: nsh's behaviour, then our form

Our pattern for app content (no stored closures): a second function `*_with(.., draw: (move Part, mut v) -> bool, ..)` with a `pub enum XPart`, false = draw the default (data_table_with, tree_with :84 base/tree.blood). Looks per state: `style.Style` fields named `<state>_style`, applied over the default in a fixed order (tree). Events beyond the one message: a second function with `send: (XEvent) -> Msg` (avatar's `watched_avatar`). `base/` is one flat namespace, so prefix private helpers. No core change seems needed for anything below.

### A. Button and toggle

nsh (crates/nsh-base/src/button.rs:10-70): props `disabled`, `selected` (+`selected_style`, applied only when not disabled), `busy`, `expanded`, `has_popup`, `accessibility_label`, `accessibility_hint`, role, `hit_slop` (per side), any `children`; events Press, PressDown, PressUp (PressUp on release, move away or cancel). website/elements/button.md:72-81: selected = current item or open menu's trigger (on/off is a Toggle); **busy: screen readers say so and presses still count** (set disabled to refuse). State styles: active, hover, focus-visible, selected, disabled (button.md:61-65).
Toggle: crates/nsh-base/src/toggle.rs:26 `pressed_style`, :35 `hit_slop`, :53-55 PressDown/PressUp.

Ours:
- `ButtonOptions` add: `selected: bool`, `hint: str`, `role: native.Role = .Button`, `has_popup` only if `Access.popup` fits (the field exists; values not checked), `slop: layout.Sides`, `hover_style`, `pressed_style`, `selected_style`, `disabled_style`.
- In `quiet_button` use `v.open(key, look, wants, native.Access{..})` directly (copy the wants from view.blood:803) instead of `open_press`, so `busy`, `hint`, `selected: native.Tri` can be set without touching core. Then `v.press_area(key, slop)` right after.
- `selected` default look when no `selected_style`: not defined by nsh (look is the app's). Suggest accent bg for Ghost/Outline; mark as our choice.
- Any content: `button_with(mut v, key, msg, move o, body: (mut v) -> ())` (cf. `View.pressable`, view.blood ~790). `label` then matters for readers.
- Press down/up: `pub enum ButtonEvent { Press, Down, Up }`, `button_events(mut v, key, text, o, send)`. The host sends `Input.Active(bool)` because `WANTS_ACTIVE` is set; read it from the same id after the press check. Not verified: whether keyboard activation produces Active, and cancel delivery per host; write a rig test for both.
- Toggle: `ToggleOptions` add `pressed_style` (held), `on_style`, `slop_sides`; `toggle_events` with Down/Up. Keep the number `slop` or replace it with `layout.Sides` + `press_area` (changes callers; grep `slop:`).
- Busy: ours refuses presses (base/button.blood:40; test base/button_tests.blood:19). See questions.

### B. Checkbox, radio, switch, slider, progress

nsh checkbox (crates/nsh-base/src/checkbox.rs:22-64): `checked_style`, `indeterminate_style` (indeterminate wins over checked), `hit_slop`, indicator class/style, `indicator` slot = app's mark; children = label. Radio same shape (radio.rs:41-45). Switch: thumb slot (switch.rs:64-68), `hit_slop` :47. Slider thumb content `render_thumb` (slider.rs:262, :882): per thumb, told only which end (`start`), laid out in the thumb box, takes no pointer, hidden from readers, the range-end thumb over the start one. Progress (progress.rs:15-93): value clamped 0..100, NaN = 0; `children` after the track; one element for readers whose label is the children's text unless `accessibility_label`.

Ours:
- `CheckboxOptions`/`RadioOptions`: add `checked_style`, `mixed_style` (checkbox), `hovered_style`, `pressed_style`, applied to the mark, in the order checked, mixed, hover, pressed; `invalid` edge stays. `checkbox_with(.., mark: (mut v, bool checked, bool mixed) -> ())`, `radio_with(..)`, drawn inside the box `choice_mark` makes; the node stays the control. Groups (`open_radios`/`open_item`) need the same hook.
- Touch per side for checkbox/radio/switch: `v.press_area(key, sides)` with `slop_sides: layout.Sides`. `choice.blood:87-88` computes slop for bare marks from the one number; keep that and add sides on top.
- Slider: `slider_with(.., thumb: (mut v, u64) -> ())`, called inside the node opened at base/slider.blood:200 before `slider_bubble`; wrap in a box with `look.inert = true`, Access hidden.
- Progress: `progress_with(.., body)`: the Progress node wraps track and body; body nodes hidden from readers, and the app's `label` (or `value_text`) is what is said. Ring already has a middle text (not re-checked).

### C. Number input, code entry, password

nsh: number-input.md:16-21, :41-44 and number_input.rs:68-96: `decrement_button`, `increment_button`, `prefix`, `suffix` are app content; readers' increment/decrement step by `step`. OTP (otp_input.rs): caret blink 500 ms (:52), pause after typing 300 ms (:55), cell states `focus:` and `data-filled:`, `cell_style` :119, caret style; field: `auto_fill(OneTimeCode)` :513, `auto_correct(false)` :514, capitals for alphanumeric :516; `masked` = secure field shows bullets (otp-input.md:114); alphanumeric upper-cased ASCII (:111).

Ours:
- `number_input_with(.., draw: (move NumberPart, mut v) -> bool)`, `NumberPart { Less, More, Prefix, Suffix }`. The step buttons keep their press, hold-repeat and Access; only the content changes. `NumberInputOptions` is `<Msg>` generic (base/number_input.blood:5).
- OTP: `OtpInputOptions` add `active_style`, `filled_style`, `caret_style`; apply in `code_cells` :154-161 (today: filled edge muted_foreground 0.5, caret 2 x h*0.5, radius 1, foreground; cells 28/36/44 wide, h = w+8). `cell_style` exists.
- OTP field at :76: `native.Field { .., autofill: .OneTimeCode, keyboard: native.Keyboard { correct: .Some(false), spelling: .Some(false), capitals: if alphanumeric { .All } else { .None } } }`. Test the node's field, since autofill itself cannot be seen on Linux.
- Password (base/text_input.blood:80): revealing turns purpose into `.Text`, so the system would correct and suggest. For `purpose == .Password` (shown or not) set `keyboard: { correct: .Some(false), spelling: .Some(false), capitals: .None }` and `autofill: .Password` unless the app said otherwise (`.Auto` follows the purpose and would be lost when shown). Also check base/input.blood and number fields for the same (nsh number_input.rs:478 turns correction off).

### D. Avatar

nsh (avatar.md:71-96; avatar.rs:51-70, :192): states idle/loading/loaded/error; `fallback_delay` ms (0 default; NaN/negative = 0; Infinity or above i32::MAX = never while loading); `fallback` slot replaces initials; picture is laid out from the start with opacity 0, 1 once loaded, **then** the fallback leaves; a `transition-opacity` on the image fades it, reduced motion shows at once; fallback and picture hidden from readers. Initials, delay and group are already ported (packages/numbers/avatar*, base/avatar_tests.blood).
Ours: `avatar_fallback_with(mut v, key, name, source, o, fallback: (mut v) -> ())` (inside the node at base/avatar.blood:81). Fade: `AvatarOptions.fade_ms: f64 = 0.0` (nsh has none by default); image opacity 0 until `Loaded(true)` (:77,:93), keep the fallback for `fade_ms` after that, `v.wake`/`on_transition_end` (native/moments.blood:191). GTK sends Loaded (desktop/host/gtk_content.c:479); web/AppKit/Win32 mention it, Android/iOS/terminal not checked: where Loaded never comes, a picture at opacity 0 would stay invisible, so hide only while fade_ms > 0 or verify each host.

### E. List

nsh (website/elements/list.md:108-142, :168-182; scroll.md "Scrolling", "Pull to refresh", "Events"):
- `separator`: one after each row but the last (before it in an inverted list), inside the row's cell, one column only (virtual_list.rs:353).
- Pull: `refreshing`, `on_refresh`; platform spinner refreshes at 64 pt and keeps 56 pt above (nsh-core/src/mount.rs:268-271); `refresh_indicator {height}`: app draws, refreshes at `height`, keeps `height`; height <= 0 = none; `pull_value` = how far pulled (scroll.md).
- Snapping: `pagingEnabled` (multiples of viewport), `snapToInterval` (0 off), `snapToOffsets`, `snapToAlignment` start/center/end (default start), `disableIntervalMomentum` (one snap point per fling). `decelerationRate` normal 0.998, fast 0.99. `bounces` true. `smoothWheel` false: notches glide 100-200 ms, not under reduced motion. `wheelLineHeight` 0 = platform.
- `contentInset`, `scrollbarInset` (content still scrolls under), `fadingEdgeLength {start,end}` (only where more content lies beyond; bar stays whole), `scrollbar` bool or own theme.
- Events: drag start/end, momentum start/end (a glide caught by a new drag still ends with momentum end), scroll end = came to rest, each with offset; content size change at most once per commit, after visible rows are measured, without needing a scroll.

Ours, `ListOptions` in base/list.blood:
1. Pass-through (small): `bounces: native.Bounce`, `smooth_wheel`, `wheel: f64`, `fling: f64`, `bar_inset: layout.Sides` into the `ScrollAxes` at :198. `padding` already is contentInset for layout.
2. `draws_separators: bool` + constant `LIST_SEPARATOR` for `row`: the row node is a row (flex), so wrap as a column {row content box; separator}; the separator then belongs to the measured size. None on the last (inverted: first) row, none in grids; with `row_size` it must lie inside that height.
3. Events: `ListEvent.DragStart/DragEnd/GlideStart/GlideEnd/Rested(f64 offset)` behind `scroll_events: bool`, and `ContentSize(layout.Size)` behind `sized: bool`. Derive from `v.scroll_state_of(port)` phase changes, keeping the last phase in the model (`rows.Rows`), with `v.on_scrolling("rows", ..)` so that hosts report. Order: Drag->Glide = DragEnd, GlideStart; Glide->Drag = GlideEnd, DragStart; Drag/Glide->Rest ends and then Rested. A new ListEvent variant breaks exhaustive matches in callers; grep.
4. Pull: `refreshing: Option<bool>`, `refresh_height`, `refresh_label`, `ListEvent.Refresh`; copy open_scroll_area's use of `scrolling.Pull` (pointer and overscroll paths) and `refresh_sign`. An app-drawn sign = header row or a `draws_refresh` row told the pull.
5. Snap: `snap: Snap`, `snap_align` (both types exist), applied at rest as `close_scroll_area` does (`Behavior.next_rest` in packages/scrolling/area.blood:111). `disableIntervalMomentum` is `Behavior.one_step` (packages/scrolling/behavior.blood:26,143).
6. Fades: make `OpenScrollArea.fade` a free helper taking (viewport, content, offset, fading, color) and call it from both. Own bars: `bars: ScrollBars` + `draw_scrollbar` (needs a wrapper box around "rows"); keep `bar: bool` meaning platform bars.
With `in_page` the outer view scrolls: refuse or ignore 1, 4, 5, 6 there and say so in the docs.
`table.blood` needs nothing of this.

### F. Data table: bounce and measurement

nsh data-table.md:550-560: `bounces` default true, "where the platform does so"; also `verticalScrollbar`, `horizontalScrollbar`. The nsh table passes it to both scroll views (crates/nsh-base/src/data_table/view.rs:438,485).
Ours scrolls by itself (offsets in `DataTableState`), so there is no platform bounce. Option `DataTableOptions.bounces`: on touch only, let a drag/fling go past with `scrolling.dragged` (the rubber-band function pull.blood uses) and spring back; do not let it break the wheel hand-off (`is_past` uses g.y). If judged too much, record it as not done.
Measurement: a rig test/bench with `grid_rows(100_000)` (already used at tests:124): N calls of `set_value` per frame on visible and hidden cells, sorted and unsorted, time per frame printed. `set_value` is at base/data_table_state.blood:508-514; check what `line_of` and `probe_columns` cost at 100,000 rows.

### G. Tree: rows of different heights

nsh: rows are a virtual list, so each row is *measured* from its class and content (tree.rs ~1155-1200; tree.md:141-145; `estimated` not checked). Ours: one `row_height`; 28, 44 touch, one cell in a terminal (base/tree.blood:105).
Cheapest form: the app declares heights: a per-item `height: f64 = 0.0` (0 = row_height) in TreeState's item type, and `TreeGeo` gets prefix sums: replace `row_top`, `row_at` (binary search), `furthest`, `bring`, drop `fraction` (:243), guides (:455), drop mark (:469-474), field height (:410), mark/check heights (:381,396), PageUp/Down count (:507, count rows by summed height). Touch keeps at least 44 for rows that take presses (list does). Measured rows would need `packages/lists` machinery instead; see questions.

### H. Charts (packages/plot, packages/charts, base/chart.blood)

- Stepping for readers. nsh: actions `increment`/`decrement` on interactive plots (plot/mod.rs:1420,1502-1503) keep *row* order also on a reversed scale; arrows follow the screen; Home/End first/last; Up/Down only on grids; unplaced rows skipped; no hover: Right/increment starts first, Left/decrement last; ends stay (plot/keys.rs, plot.md:1384-1400). Ours: `plot.Hover.adjust(l, forward)` already exists (packages/plot/hover.blood:241). Add `charts.State.adjust` like `State.key` (packages/charts/chart.blood:296), put `actions: [increment, decrement]` in the Access of `put_chart` when `live`, handle `v.access_action_at(id)` in `chart_input`. Whether each host forwards the actions: not checked.
- Tags at data. nsh PlotLabel (plot.md:1239-1290): text at (x value or row index, y value), `align` left/center/right about the point, top edge at the point, own class/style including background and padding, glide with domain changes, fade with appear, pointer passes through. Ours `plot.Note` (packages/plot/marks.blood:191) has text, x, y, on, align, text style. Add `fill: style.Color`, `pad: layout.Sides`, `radius`, `dx`, `dy: f64` (nsh: `-translate-y-full`, `ml-2`), paint a rect before the text in packages/plot/paint.blood (`.Note` near :680) with the measured text size. Theme colors come from `v.colors()` through charts.Theme.
- Elements at places of data. nsh plot.md:135: app views laid over the plot. Ours: `chart_with(mut v, key, c, o, over: (mut v, plot.Places) -> ())` where `Places` wraps `Laid`: `at(x, y, on) -> Option<Point>` (use `l.x/l.y` `Ruler.at`, packages/plot/scale.blood:255, rows as index), `row_point(row)` (`point_of`, hover.blood:313), `frame`. Add `chart_origin` minus border as the tooltip does. `Ruler.at` output space (frame-relative or drawing) not verified. No places before the first layout: call `over` only with a laid plot.
- Motion curves. nsh PlotMotion (plot.md:1296-1324; plot/mod.rs:133-150): `appear`, `update`, `enter`, `exit` timings `{duration, easing, delay}`, `pointer` a spring `{stiffness, damping, mass}`; none by default; instant under reduced motion. Ours `charts.Timing` (packages/charts/chart.blood:6-16) appear 0, update 400, fade 120, glide 160 ms, fixed ease-out cubic (`progress`). Add `easing`, `delay` per kind and an optional spring for glide; use whatever easing/spring type core has (look in native/ moments and style.Transition; not checked; core-motion is a later wave, so keep it in packages/charts). Keep our defaults.

## 4. Tests worth having

nsh tests that pin behaviour (file:line, input -> expected):
- crates/nsh-base/src/avatar.rs:331 initials("Jason Lee")="JL", ("huacnlee")="HU", ("")="" (ported: packages/numbers/avatar_tests.blood:7).
- avatar.rs:341 "é"-with-combining + "ric" -> two whole characters; a ZWJ emoji stays one; avatar.rs:352 "王小明" -> "王".
- plot/keys.rs:141 rows [0,NaN,50,100]: none+Next=0, none+Prev=3, 0+Next=2, 3+Next=3, gone row 9 -> 3; nothing placed -> none. (Attack the same through increment/decrement actions.)
- plot/keys.rs:163 mirrored: Next<->Previous, First/Last unchanged.
- nsh-core/src/scroll.rs:3551 -63 no refresh, -64 refresh; app indicator 100: -64 no, -100 yes, keeps 100.
- scroll.rs:3571 refresh ended while the spinner shows keeps full progress, no jump to 0.875.
- otp_input.rs:837 "987-654" into "12" (len 6) -> "987654"; "3-4" appends -> "1234" (ported, packages/numbers/code*, not re-checked); :868 6 cells in 2 groups = 3+3, 7 in 3 = 3,2,2.
- tree.rs:1259-1403: flatten, steps skip disabled and wrap, typeahead, cursor; ported logic, rerun with mixed heights.

New tests and attacks:
- Button: busy told (read the node's Access.busy), selected told, hint; slop per side changes `touch.slop` only, not layout; Down then Up on release, on moving away, on removal of the button while held (no panic, no late message).
- List: 100,000 rows with separators and fades still draw only near rows; pull on an empty list, on `in_page`, on an inverted list; refreshing toggled during a pull; snap with content shorter than the view, interval 0 / NaN / negative / huge offsets; separators with 0 and 1 rows; RTL horizontal list: fades and snap mirrored.
- Tree: height NaN, negative, 1e9; all different heights with drag-and-drop, guides, Page keys; row removed while its rename field is open.
- Checkbox/radio `_with`: mark closure that declares a pressable (document: hidden/inert); long RTL label; disabled.
- Slider thumb content wider than the thumb; min == max; RTL.
- Number input own buttons at bounds (disabled look and told); OTP masked keeps value out of Access.value.
- Password: shown field node has correct/spelling false; hidden again stays so.
- Avatar: source changed mid-fade; Loaded(false) after true; removed during fade (wake not repeating forever).
- Chart: increment on 0 rows, on all-gap rows, while data shrinks under the hover; Note with empty text, 10,000-char text, at NaN; `over` closure with rows gone.
- Data table: set_value storm on 100,000 sorted rows; bounce with table shorter than viewport.
- Every new option in gallery pages under examples/gallery/ (checkbox, button, list, tree, charts, number_input, otp_input, avatar); do not commit a regenerated examples/gallery/main.blood.

## 5. Order of work (each step lands alone)

1. Field fixes: password keyboard/autofill, OTP autofill/keyboard. Tiny.
2. Button: selected, hint, role, busy told, slop, state styles; then `button_with`; then Down/Up; then toggle the same.
3. Checkbox/radio state styles and own mark; slop per side for choice/switch; slider thumb; progress body.
4. Number input parts, OTP cell/caret styles, avatar fallback closure and fade.
5. Chart increment/decrement; Note backgrounds; `chart_with` places; motion curves.
6. List: ScrollAxes pass-through; separators; scroll/content-size events; pull; snap; fades and own bars (refactor of scroll_area helpers in its own commit).
7. Tree heights.
8. Data table: measurement, then bounce. Diff `side`/`line` parts if wanted.

Ported files start with `// Ported from nsh crates/<path> (Apache-2.0, Copyright 2026 Longbridge), changed.`; colors only from `v.colors()`; direction from `v.is_rtl()`, not the raw `env.rtl` (list.blood:143 overwrites `env.rtl` with the list's own reading direction, so code inside it may use that).

Not possible or not verifiable on Linux: platform bounce and momentum of a real finger (GTK: check, else rig only), pull feel on phones, one-time-code autofill and keyboard correction (only the node's fields can be tested), screen reader gestures (only Access and Action events), press cancel on touch hosts, picture-loaded events on Android/iOS. Which parts of `ScrollAxes` (fling, smooth_wheel, bounce, bar_inset) the GTK host honours: not checked.

## Open questions for the builder

- Busy button: nsh lets presses through (button.md:74), ours refuses and a test pins it. Suggest: keep ours, add `busy_presses: bool = false`, or follow nsh and fix the test.
- Tree heights: app-declared (cheap, proposed) or measured as nsh does (large rewrite of TreeGeo)?
- Tabs' per-side touch area (tabs.rs:53) is in the same gap, but base/tabs is not in this package's `touches`; who owns it?
- Carousel slides of different sizes (carousel.md:155) appears among the gaps but is not in the feature list; assumed out.
- Content fades use one color over the content (scroll.md:64 wants a mask); needs core/host work, assumed out.
- New `ListEvent` variants vs a separate `list_events` function, so existing matches do not break.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **Remaining option gaps: button selected, hint, role, touch area, own content, press down and up, styles per state, busy told; toggle press events; own mark and looks per state for checkbox and radio** (useful, missing). Already in the open package's feature and gap list.
  nsh: crates/nsh-base/src/button.rs:14-66. Ours: base/button.blood:8-23.

- **Avatar fallback takes no content closure and the picture does not fade in** (marginal, missing). Only a text or an icon can stand in for the picture.
  nsh: crates/nsh-base/src/avatar.rs:68. Ours: base/avatar.blood:13.

- **Lists offer no keyboard dismissal, bounce or wheel settings** (useful, missing). A chat on a phone cannot make dragging the list put the keyboard away (nsh keyboardDismissMode on-drag/interactive; also tap keyboard, bounces, smooth wheel, wheel step, deceleration, which lists share with Scroll). base.list passes only x, y and bars to ScrollAxes and ListOptions has no field for the rest, although native ScrollAxes has them.
  nsh: website/elements/list.md:135. Ours: base/list.blood:198.

- **A list does not tell the size of its content** (marginal, missing). nsh sends onContentSizeChange once rows are measured (to size a popup to its list, say); ListEvent has no such case.
  nsh: crates/nsh-core/src/core/lists.rs:88. Ours: base/list.blood:83.

- **Code field lacks one-time-code autofill and turns correction on for letter codes** (useful, missing). No autofill .OneTimeCode, so iOS and Android do not offer the code from a message; an .Alphanumeric code is purpose .Text, so it is autocorrected with sentence capitals.
  nsh: crates/nsh-base/src/otp_input.rs:513-519. Ours: base/otp_input.blood:76.

- **A shown password is corrected and learned by the keyboard** (useful, defect). Reveal turns purpose into .Text, so the field is no longer secret and autocorrect applies (the package's plan already names this).
  nsh: crates/nsh-base/src/number_input.rs:478. Ours: base/text_input.blood:80; native/fields.blood:112.

- **No own content for number buttons and affixes or slider thumbs; no cell looks by state or caret look for codes** (useful, missing). nsh takes app slots and per-state styles; ours takes text, icons and one cell style.
  nsh: crates/nsh-base/src/number_input.rs:68-96. Ours: base/number_input.blood:37-39; base/otp_input.blood:39-40; base/slider.blood:201-207.

- **A screen reader cannot step through a chart's rows** (useful, missing). nsh offers increment and decrement actions on the plot; ours has role Image with a value and no actions.
  nsh: crates/nsh-base/src/plot/mod.rs:1420. Ours: base/chart.blood:143.

- **Tick texts cannot come from a function of the app** (useful, missing). nsh takes a tickFormat function of value and index; ours offers fixed wordings and a list of texts.
  nsh: crates/nsh-base/src/plot/axis.rs:65. Ours: packages/plot/ticks.blood:248.

- **No app content at places of the data or own motion curves** (useful, missing). nsh takes easing, delay and springs per motion and lets the app put elements and styled texts at data points; our Timing is four durations and a Note is bare text.
  nsh: crates/nsh-base/src/plot/mod.rs:138. Ours: packages/charts/chart.blood:6.

- **Table header, body and footer are said as plain groups, not row groups** (marginal, behaves differently). A screen reader on a base.table with header and body hears generic groups; nsh gives all three the RowGroup role (table.rs:45, 53, 61). native.Role.RowGroup exists (for-others.md:10 asks for the change).
  nsh: crates/nsh-base/src/table.rs:45. Ours: base/table.blood:56.
