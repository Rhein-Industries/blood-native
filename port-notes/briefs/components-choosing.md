# Building plan: components: choosing

Paths: `base/`, `packages/`, `native/`, `desktop/` are in the fixed tree (`scratchpad/read`). `nsh:` means
`nsh/src/crates/nsh-base/src/`, `nsh-test:` means `nsh/src/crates/nsh-base/tests/base/`, `docs:` means
`nsh/src/website/elements/`. Nothing was compiled or run. "Unverified" marks what was not read to the end.

## 0. The main finding

Almost every message and state the package asks for already exists in the model packages; the components drop them.

- `choices.Select.Event` has Change, QueryChange, OpenChange{open,reason}, Cancel, Open, Close
  (packages/choices/select.blood:40-55); base/select.blood:97 forwards only Change. Props has `open`, `query`,
  `default_query` (packages/choices/select.blood:19-38) and SelectOptions passes none (base/select.blood:5-25).
- `choices.Combobox.Event` has the same plus Confirm (packages/choices/combobox.blood:45-61), already reachable
  through `combobox_events` (base/combobox.blood:87). Props has `open`, `default_open` (combobox.blood:10-40),
  not passed by base/combobox.blood:123-126.
- `choices.Palette.Event`: Select, HighlightChange, QueryChange, Cancel (palette.blood:53-63); `commands_with`
  forwards all (base/command.blood:58-64). `Palette.highlight`, `matched_count` (palette.blood:138,171) are not exposed.
- `dates.DatePickerEvent` has OpenChanged{open,reason}, Opened, Canceled (packages/dates/date_picker.blood:80-85),
  options `open`/`controls_open` (:48-52), `set_open` (:192). base/date_picker.blood:280-286 drops them.
- `menus.Event` has Opened/Closed per level (packages/menus/menu.blood:42-53), `Menu.open_path` (:220).
- `menus` presentation `swiped_away(distance, velocity, height)` (packages/menus/presentation.blood:43), unused.
- `pickers.EmojiPicker` has set_query/highlight/go_to (packages/pickers/emoji_picker.blood:197-214) and the events
  Query, Highlight, Group, Select, Cancel (:54-70).
- `pickers.EyeDropper` model (packages/pickers/color_picker.blood:425-448), unused; no host offers one
  (base/color_parts.blood:7).

So most of the work is option fields, event forwarding and drawing slots, not new behaviour.

## 1. Already done (do not redo)

- Menu root open state is the app's: MenuOptions.open (base/menu.blood:62-85,101-107), ContextMenuOptions.open
  (base/context_menu.blood:6-28). Submenu contents can be loaded on `Opened` (doc, base/menu.blood:88-89).
- Date picker: start of a range `sends_start` (base/date_picker.blood:283); `side`, `align` options.
- Pagination tells the current page: `current: .Page` (base/pagination.blood:158), role Navigation (:128).
- Combobox: side, align, max_height, query, default_query, list_title/list_note, `foot` slot and row slot
  (`combobox_with`, base/combobox.blood:99-106).
- Command: own rows (`commands_with`/`palette_with`, base/command.blood:58,77), initial highlight `start`
  (:175-178), query, default_query.
- Calendar: content under a day (`calendar_with`, base/calendar.blood:54); days off by rule without a function:
  `dates.Matcher` Weekdays, Outside, Within, Dates (packages/dates/matcher.blood:10-18).
- Menu items: check and radio marks, icons by name, heading rows, a `title` line (base/menu_panel.blood:163-164,342-367).
- Shortcut input: every key but plain/Shift Tab is stopped while recording (base/shortcut_input.blood:121-126).
  One hole: the Windows host takes F11 without modifiers for full screen before any node sees it
  (desktop/host/win32_input.c:1176-1180). nsh says F11 is recorded (nsh:shortcut_input.rs:4-7). Fix is in the host:
  skip it when the focused node wants all keys (no such flag today, unverified); cannot be run on Linux.

## 2. How nsh behaves, and what to add

### 2.1 Select (nsh:select.rs)

Props (nsh:select.rs:232-422): `open` :247, `placeholder` :255, `search_accessibility_label` :264, `query` :272,
`default_query` (what each opening starts with) :274, `cleanable` :279, `presentation` auto|popover|sheet :297
(auto = popup on desktops, sheet on phones AND tablets; a change while open applies at the next opening,
nsh:popup.rs:967-999), `placement` default bottom, flips :301, `align` default start :303, `offset` (gap) default 0 :307,
`margin` from safe-area edges default 0 :310, `cover` :318, slots `trigger` :406, `header` :411 (above search and
rows, stays while scrolling, no controls), `empty` :414, `render_item` :418, `render_group` :421.
Events (:425-455): Change(Option), QueryChange, OpenChange(bool, reason), Open (sheet: once it came in), Close (gone,
also if the app closed it), Cancel (Escape/back, press outside or backdrop), Position(placement, bounds, available),
popup only. Order on dismiss: Cancel, then OpenChange. Choose: Change only if the value differs, then close with
reason Select. Disabled never shows, even with open=true, and resets own open (:546 on).
Position test: nsh-test:select.rs:3129 (placement, bounds, room), :3170 (also with cover), :3207 (not for a sheet).

Parts with own style (:321-396): popup, popup starting/ending (enter/exit), backdrop, list, item (states focus,
selected, disabled), group, search, clear button. The clear button is a sibling after the trigger, no Tab stop.

Cover ("row over the button"): default true on macOS desktop only (:809-816); false elsewhere; nothing chosen
opens on the side; terminal always side. Geometry (nsh/src/crates/nsh-core/src/core/overlay.rs:3113-3140): x = trigger's left,
y = trigger.y + (trigger.h - row.h)/2 - row's top inside the popup; both clamped into the window area.
Tests: nsh-test:select.rs:1715 (over trigger on macOS), :1733 (with header), :1767 (cover false: below, 160x30
trigger at 40,100 gives list at 40,130, width 160), :1782 (cover true elsewhere; nothing chosen gives y=130).

Ours: SelectOptions has none of these. Popup opens with `match_width`, fixed gap 4 and computed margin
(base/select.blood:66, base/popup.blood:5-32,68-72).

Build:
- SelectOptions, new fields: `open: Option<bool> = .None`, `query: Option<str> = .None`, `default_query: str = ""`,
  `search_label: str = ""`, `side: placement.Side = .Bottom`, `align: placement.Align = .Start`, `gap: f64 = 4.0`,
  `margin: f64 = 8.0`, `presentation` (reuse `menus.Presentation`, packages/menus/presentation.blood:6),
  `over_trigger: Option<bool> = .None`, `header`/`empty` texts stay, part styles
  `popup_style, list_style, item_style, lit_style, selected_style, group_style, search_style, clear_style,
  shade_style: style.Style = style.Style {}`.
- Events: add `select_events` beside `select`, same shape as `combobox_events` (base/combobox.blood:87:
  `send: (choices.Select.Event) -> Option<Msg>`). Do not change `select`'s signature; the gallery uses it.
  Position: a second small enum or `placed: Option<(placement.Placed) -> Msg>` is not possible as a stored closure;
  return it through the events closure as an own `SelectEvent { Model(choices.Select.Event), Placed(placement.Placed) }`,
  read with `v.spot_of(overlay)` (native/view.blood:318) and sent only when it changed (keep the last one).
- Own drawing: `select_with(v, key, items, value, send, o, parts)` where the row is
  `(mut native.View<Msg>, u64, move choices.Item, bool) -> ()` like combobox_with. Own trigger, header, empty and
  group title are more closures; closures cannot be stored, so pass them down as parameters through `select` into
  the drawing function (pass empty ones from `select`). `group_title` must go into `draw_break`
  (base/option_rows.blood:283), whose height is planned at 32/28 (:105-122): a taller title needs the height as an option.
- PopupOptions: add `margin: f64 = 8.0` and `flip: bool = true` (popup.blood: add only, others rely on it). Keep the
  `match_width` clamp.
- Cover in the component, no core change: `plan.tops[chosen] - plan.at` (option_rows.blood:128-191) plus pad 4,
  border 1, search 37 and header height give the row's top; open with `at: .Some(point)`, gap 0, flip false, at
  point.y = trigger.y + (trigger.h - row.h)/2 - that. Needs the trigger's bounds (`v.bounds_of(id)`), so the first
  frame may have none: hold it back until known. How `at_point` interacts with `match_width`/`fit` is unverified;
  if it does not work, add a cover node id to `native.Anchor` (native/node.blood:470-491), which touches every host.
  At a point with align Start, right-to-left containers put the overlay left of the point (for-others, sheets):
  give the trigger's right edge when `v.is_rtl()`.
- Desktop/phone split: PopupOptions `sheet: Option<bool>` exists; latch the choice while open (model or v.keep).

### 2.2 Combobox and command

Combobox (nsh:combobox.rs:100-291; docs:combobox.md:205-245): open/default_open; placement, align start, offset 0,
margin 0; presentation; `auto_focus` desktop only; slots trigger_button (after input, opens/closes), prefix (before
input: chips, icon), suffix (after trigger button), header (above rows), empty (not while loading), footer,
render_item, render_group. Events: Change, Confirm (once per opening, list closed), QueryChange, OpenChange, Open,
Close, Cancel, Position. Behaviour (:391-760): mod+Return confirms and closes; multiple toggles and stays open;
focus goes back to the input only on desktop and unless reason PressOutside or Focus.
Ours missing: `open`, `default_open`, `gap`, `margin`, `presentation`, position; prefix/suffix/button/header/empty
as drawn parts; group title; part styles (list, item, group, input, footer, popup, shade, clear, trigger button).
`popup` is opened at base/combobox.blood:206-217 with `press_through: true`; keep it.
Note LIST_TITLE 32, LIST_NOTE 32, SHEET_SEARCH 48 (:304-306) feed the height plan; own header needs its height.

Command (nsh:command.rs:419-575; docs:command.md:135-200): `search_accessibility_label` (default:
accessibility_label), `loading`, `separator` default true, slots header (above search), footer (below rows), empty,
search_prefix, search_suffix, render_item, render_group. Parts: search bar, search, list, item (focus, checked,
disabled, hover, active), group, separator. API: focus(), highlight(id) (scrolls into view; not shown, disabled or
unknown does nothing and logs), matched_count() (disabled ones count). HighlightChange fires for keys, pointer, new
query/items and highlight(). Escape: clears the query, with an empty one Cancel.
Ours missing: header/footer/empty/prefix/suffix/group slots, part styles, `search_label` (today the placeholder is
the label, base/command.blood:204-206), a highlight set later, the count.
Suggest: `highlight: Option<str> = .None` applied when the value differs from the last one seen (as `start` is,
:175-178), and add `matched: Option<u64>`-changing event on a new base enum, or a pure
`choices` helper `matched_count(commands, query)` the app calls (check first that `Palette.matched_count`'s matching
can be called without a model; unverified).

### 2.3 Menu (nsh:menu.rs, docs:menu.md)

- Own content / mark: nsh items are elements; `indicator` is the part before the content, shown while checked
  (docs:menu.md:285-365,733-745). Ours are data. Add `menu_with(..., row: (mut View, menus.Item) -> Option<..>)`:
  a closure that draws the inside of the row (base/menu_panel.blood:342-367 `menu_row_body`), keyed by item id;
  keep role, keys, typeahead by `title`. Row height is precomputed (`menu_row_height`, :71-77), so take a
  `height` per item or a `MenuOptions.row_height`. Mark: `check_icon` option is the small form.
- Header: stays above the items while they scroll and while a sheet shows a submenu; a submenu popup has none;
  popup with a header is at least 128 wide (nsh:menu.rs:82), a longer header wraps in the popup's width. Tests
  nsh-test:menu.rs:511, :611. Ours has only a one-line truncated `title` (menu_panel.blood:163-164, height 28
  counted in :132). Add `header: (mut View) -> ()` plus measured height in `total`.
- Submenu by the app (docs:menu.md:479-520, nsh:menu.rs:262-330): a controlled submenu only asks (reason hover,
  focus, triggerPress, cancel, or the menu's own on close) and shows what the app sets; nothing is reported when the
  app closes the menu. Suggest `MenuOptions.open_path: Option<[str]>` (submenu ids), mapped to rows and given to
  `Menu.open_path`, which is silent (menu.blood:218-228). Re-apply only when it or the items change, and do not let
  hover/keys change the model in controlled mode: the component must turn them into Opened/Closed requests
  (model change needed, packages/menus, its own commit). Late items: already works.
  Timings: submenu opens after 120 ms, closes after 300 ms (nsh:menu.rs:87,91), already in menus.Options.
- Press outside (docs:menu.md:454-478; nsh:menu.rs:2303-2320): desktop: the press closes and also reaches what is
  under it, EXCEPT a secondary click, which only closes. `close_on_press_outside=false`: stays open, Cancel is
  reported, a secondary click opens the menu asked for. Touch: the press only closes (transparent backdrop).
  Tests nsh-test:menu.rs:1767, :2157, :2174, :2077. Ours: PRESS_THROUGH only for `stays_open`
  (menu_panel.blood:145) and it does not tell buttons apart (native/node.blood:380, scene.blood:769-776). Needs a
  core flag "lets only the main button through" (for-others line 87): native/ + bn_wire.h + each host
  (gtk_input.c:747, win32_input.c:574). Then set it for every desktop popup menu; remember menu_run filters the
  Away on its own trigger (base/menu.blood, menu_run).
- Margin and place: offset 0, margin 0 by default; event Position(placement, bounds, available) (docs:menu.md
  prop table). Add `margin: f64` to MenuOptions/MenuPanels and a placed event as for Select.
- Sheet grabber and swipe (nsh:menu.rs:1856-1865, 2143-2225): closes if not cancelled, distance > 0 and
  (distance >= 30% of height or velocity >= 800 pt/s); otherwise comes back; panel never rises above rest; backdrop
  fades with the drag; items scroll first, at their top a downward drag moves the sheet; a refused close (controlled)
  comes back; reason Swipe. Grabber is off by default, unstyled, pinned above the items.
  Ours: no drag on popup sheets (base/popup.blood:46-92). Reuse the drawer's machinery: `surfaces.sheet` model,
  `edge_drag`, `edge_grabber` (base/sheet.blood:261-300, private in `base`, so callable). Best put drag in
  popup.blood behind `PopupOptions.drags` so Select, Combobox and DatePicker do not get it by accident.
  Scroll hand-off with a list needs core gesture support (core: input, gestures, fields); unverified what exists.
- Menus in a toolbar as a menu bar (docs:menu.md:199-210; nsh:menu.rs:2595-2660): with one of the toolbar's menus
  open, the pointer over another trigger opens that one instead; arrows move between triggers; a column toolbar
  keeps Up/Down for itself (trigger opens with Return/Space only). Tests nsh-test:menu.rs:3169 (unmount the open one),
  :3237 (disabled trigger neither opens nor closes the active one). Ours: no hand-off (no such code in
  base/menu.blood or base/toolbar.blood). base/menu_bar.blood has `bar_act`/`bar_keys` to copy from: keep
  "open menu id" at the toolbar's id and let `menu_button`/`menu` inside a toolbar read it. With a MODAL or
  dismissing overlay open, hover on the other trigger may not be delivered; how menu_bar solves this: read it first.

### 2.4 Calendar, date picker, time field

Calendar (nsh:calendar.rs:630-723; docs:calendar.md:150-345): items are previous, monthToggle, yearToggle, next,
weekday, day, month, year; `render_item(entry{kind, value, date, year, month, today, outside})` draws content only,
never from state. States to style: selected, disabled, focus, range start/end/middle, preview start/end/middle,
today, outside. Weeks: first day default 0 (Sunday); year page 20 years in rows of 5; months in rows of 3.
Parts: header, body, month, row, item. Events Change, ChangeStart. `disabled_matcher`: weekdays, before/after,
from/to, or function of the ISO date (asked once per shown day).
Ours: `CalendarOptions` (base/calendar.blood:6-41) has no own items or part styles; day look is fixed (:375-411).
Suggest `calendar_items(..., item: (mut View, CalendarEntry) -> (), ...)` replacing the content of every item
(day_face :375, head :260, `calendar_days` :345), and a `CalendarStyles { header, body, month, row, day, selected,
today, outside, disabled, range_start, range_middle, range_end }` of `style.Style` merged after the default.
Function rule: `disabled: (dates.Date) -> bool` as a closure parameter of the `_items` form, applied together with
`disabled_days`; the model's key moves must skip those days too (test nsh-test:calendar.rs:1002), so it needs
either the list of disabled shown days passed into `dates.Matcher.Dates` before `update` (simplest, do that) or a
model change.

Date picker (nsh:date_picker.rs:350-620; docs:date-picker.md:303-345): `open`/`default_open`, `disabled`,
placement bottom, align start, offset 0, margin 0, presentation; slots `trigger`, `header` (above presets and
calendar), `footer` (below: Cancel/Apply), `render_item`, `time_label`, `clear_button`; parts popup, backdrop,
content, presets, preset, preset description, calendar + calendar parts, time row, time field, segments.
Events Change, ChangeStart, OpenChange, Open, Close, Cancel. Behaviour: desktop with time keeps the popup open
after a day and the selected day again closes it (:890-905); sheet: one tap picks and closes. With `open` the app's,
a pick only asks to close (reason select). A range start the app does not set goes at close. Tab order: header,
calendar, time, footer. Return toggles on trigger; Delete/Backspace clear only when closed and cleanable.
Tests nsh-test:date_picker.rs:492, :648, :699, :728, :767, :791, :1153, :1386-1674.
Ours: add `open: Option<bool>` (map to `open`+`controls_open`), `date_picker_events` with the model's events,
`trigger`/`header`/`footer` closures, `gap`, `margin`, `presentation`, part styles, own days via the calendar form.
With `confirm` our picker already has its own Apply/Cancel (base/date_picker.blood:283-285); a footer must coexist.

Time field (nsh:time_field.rs:400-445): parts segment (focus on selected, disabled), separator, each with style;
`render_segment` redraws only on value change. Ours fixed look (base/time_field.blood:220-286, segment :260-262:
min_w 32/18, h 36/22, selected primary). Add `segment_style`, `selected_style`, `separator_style`, and a
`segment` closure in a `_with` form; DatePickerOptions passes them on. nsh's min/max/step behaviour is ours already
(unverified).

### 2.5 Color and emoji picker

Color (nsh:color_picker/mod.rs; docs:color-picker.md:150-230): the app composes parts: area (panel, thumb,
`fill_thumb`), slider (track, thumb, `fill_thumb`, `checkerboard_color`, `checkerboard_size` default 4), field,
swatch (selected style, checkerboard, children), eyedropper. Ours: parts exist (base/color_parts.blood:48-356);
thumb white border 2 fixed (:89), checker side 4 (:106), no part styles. Add `panel_style`, `track_style`,
`thumb_style`, `fill_thumb: bool`, `checker: Option<style.Color>`, `checker_size: f64 = 4.0` on
ColorAreaOptions/ColorSliderOptions (:140,186), a swatch content closure; ColorPickerOptions (color_picker.blood:33-47)
passes them on. RTL tests nsh-test:color_picker.rs:295-345 (check ours cover these).

Eyedropper (nsh:color_picker/mod.rs:1275-1341): button, disabled where the platform has none (`disabled:hidden`
hides it) or the picker is disabled; a press starts the system picker once (no second while pending); a cancel
gives nothing; an answer arriving after it got disabled is ignored; a pick sets the color, reports onChange then
onChangeEnd, then Pick(color). Test nsh-test:color_picker.rs:487, :1784.
Needs (for-others line 106): flag in Env, a command, an answer event, in native/ and the wire. Hosts: macOS
NSColorSampler and web EyeDropper only; nsh has no Linux one. So on Linux: build flag+command+event+button with
`pickers.EyeDropper`, test with a made-up answer in the rig; hidden in GTK. Real sampling is unverifiable here.

Emoji (nsh:emoji_picker/mod.rs:290-430; docs:emoji-picker.md:110-239): query/default_query controlled; events
Select, HighlightChange, QueryChange (typing or Escape), GroupChange (another group at the top, scrolled or
scrollToGroup, never while a query shows matches), Cancel (Escape with empty query). Ref: focus, highlight(emoji)
(scroll into view; not shown: nothing), scrollToGroup(group, animated=true), entry(emoji), matchedCount.
Slots header, footer, empty, loading, search_prefix, search_suffix, render_item, render_group. Parts search bar,
search, list, row, item, group. Keys: Down/Up same column; Right/Left only while query empty (swapped in RTL);
Page by rows in view; Home/End without a search field only; IME composition keeps Return/Escape.
Ours: sends only EmojiPick; `query` initial only; events used internally (base/emoji_picker.blood:210-276); empty
view fixed "No emoji found" (:470-475). Add `query: Option<str>`, `highlight: Option<str>`, `group: Option<str>`
(each applied on change: set_query/highlight/go_to), `emoji_events(send: (EmojiEvent) -> Option<Msg>)` forwarding
Query, Highlight, Group, Pick, Cancel (Escape the model passes on, :236-245; keep it unused then, so a popover
still closes), closures for header/footer/empty/cell/heading, part styles. The model already has every event:
Query, Highlight, Group, Select, Cancel, plus Announce and Scroll (packages/pickers/emoji_picker.blood:54-70).

### 2.6 Pagination (nsh:pagination.rs, docs:pagination.md:60-120)

visiblePages min and default 5; side = (visible-3)/2; `render_item(state{kind previous|page|ellipsis|next, page,
start, end (excluded), current, disabled})`; ellipsis takes no press of its own, a menu drawn in it lists pages
start..end; app children sit after the pages, before Next; `compact` = Previous, children, Next. Default content:
number, "…", label else "‹"/"›". Item states: selected (current), disabled, focus. Current page reports nothing.
Ellipsis is hidden from screen readers in ours (base/pagination.blood:143-149); with own content it must not be
`hidden`, or the menu button inside is lost. Add `pagination_with(..., item: (mut View, PageItem) -> (),
children: (mut View) -> ())` around `page_row` (:122-173), with `enum PageItem { Previous {page, enabled},
Page {page, current}, Gap {start, end}, Next {...} }`, and `item_style`, `current_style`. Keys must stay the ids
they are so focus survives a page change (nsh-test:pagination.rs:473, :495). A menu inside a button role node
does not work: for Gap open a plain `.View` node, not a press node.

## 3. Form in our library, and the wire

- Follow PORTING "Form of a component": required parameters, `XOptions` defaults, `send` last. New slots make a
  second function `x_with` (pattern: combobox_with, commands_with, calendar_with); never change the existing ones.
- Styles: today only `style: style.Style` per component. The wave 2 package "theme, classes and parts of
  components" defines the one pattern for part styles and own content (shown there on button, select, tabs). It is
  not in the tree read here (no part styles in base/select.blood or base/button.blood). Wait for it or at least use
  its field names; select's parts may arrive with it: check before writing 2.1's styles.
- All of `base` is one namespace: prefix new types (`SelectEvent`, `CalendarEntry`, `PageItem` checked for clashes).
- Through the byte stream: only (a) eyedropper flag/command/event, (b) the main-button-only press-through flag,
  (c) a full-screen-key hold for the Windows host, (d) a cover node in Anchor only if the at_point way fails.
  Everything else stays in core/components.
- Models stay in `packages/`; changes there (controlled submenu) go in their own commits.

## 4. Tests worth having

From nsh (rewrite in Blood, beside `base/<name>_tests.blood`; we have select 7, combobox 29, command 20, menu 17,
calendar 18, date picker 28, pagination 9, emoji 25, color 25 tests):
- nsh-test:select.rs:2078 app controls open: nothing shows until the app sets it.
- select.rs:1299 app's query is used as given; :1326 each opening starts from default_query; :1358 no search field,
  app query filters nothing.
- select.rs:1098 app kept it open then closed it: focus returns to trigger; :1087 press outside keeps focus there.
- select.rs:683,:751,:787 disabling while open, default_open disabled, controlled open disabled: closed, no pick.
- select.rs:1426 header stays above search and a long list scrolls.
- select.rs:1715,:1733,:1767,:1782 cover positions (numbers in 2.1).
- nsh-test:combobox.rs:464 every close confirms once; :486 mod+Return confirms and closes; :539 header above rows;
  :1635 empty shows while nothing matches, not while loading; :2021/:2057 position popup only.
- nsh-test:command.rs:333 empty not while loading; :499 highlight/focus/count by the app.
- nsh-test:date_picker.rs:648 kept open, picks pending until Apply; :699 first press reports only the start.
- nsh-test:menu.rs:511 header stays; :2157 secondary click outside only closes; :2174 left open, secondary click
  opens the other menu.
- nsh-test:pagination.rs:430 render_item gets every item with state; :400 named navigation, current page.
- nsh-test:shortcut_input.rs:46 records instead of running the shortcut; :113 disabled while focused blurs.
- nsh-test:emoji_picker.rs:285 Escape clears then cancels; :340 scroll to group is reported.

Attacks:
- Empty items with app `open=true` (select, combobox, menu: `Menu.open` refuses an empty menu, menu.blood:163-164;
  with items arriving late it must then open).
- 100,000 items with own row closure: only rows in view drawn; chosen at 99,999 with cover on (clamped, scrolled).
- Huge header/footer taller than the window; own rows taller than planned height.
- Right-to-left: cover x, at_point edge, pagination gap menu, emoji Left/Right, swatches.
- Removed while open: component not declared next draw (focus back, no stuck shade); toolbar menu that hands the
  open menu to a removed or disabled trigger; app removes the highlighted command then calls highlight on it.
- App keeps `open=true` after Escape: stays, and a later own close gives focus back.
- Eyedropper answer after the picker was removed; swipe released while the app refuses to close.
- `open_path` naming an id that is gone or not a submenu.

## 5. Order of work (each step lands alone)

1. Events and app state, no new drawing: `select_events`, `open`/`query` for select and combobox, date picker
   `open` + events, command `search_label` + `highlight`, emoji query/highlight/group + events.
2. PopupOptions `margin`, `flip`; side/align/gap/margin/presentation/placed for select, combobox, menu, date picker.
3. Own content: select_with (rows, titles, trigger, header, empty); combobox and command slots; pagination_with.
4. Calendar items and styles, then date picker trigger/header/footer/own days, time field parts.
5. Color part styles and swatch content; emoji slots and styles.
6. Menu: header, own row content, controlled submenus (model commit).
7. Menu sheet grabber and swipe; toolbar menu hand-off.
8. Select over the trigger (cover).
9. Core additions, one commit each with tests: main-button-only press-through; eyedropper; Windows F11 hold.
Gallery: add to each component's page in examples/gallery (land.sh writes main.blood).

## 6. Not possible or not verifiable on Linux

- Eyedropper sampling (macOS and web only in nsh); only the rig path is testable.
- Windows F11 and host code for win32/AppKit/web press-through flags: can be written, not run.
- macOS default of cover, phone/tablet sheets, iOS/Android system menus: only through `env` set in the rig.
- Swipe velocity feel and scroll-to-drag hand-off: rig pointers only.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **Command search field is named by its placeholder, not by the palette's label** (useful, behaves differently). commands(label: "Themes", placeholder: "Type a command or search"). nsh: the field is named 'Themes' (or the separate search label) and the placeholder stays a hint. Ours: the field is named 'Type a command or search', and with placeholder "" it has no name. A separate search label is listed in the open package, but the fallback to label is the fault.
  nsh: crates/nsh-base/src/command.rs:1076-1080. Ours: base/command.blood:205.

- **Select open state, search text, open/close/cancel messages, placement, own rows and parts are not offered to the app** (useful, missing). SelectOptions has no open, query, side, align or slots, and only Change is sent.
  nsh: crates/nsh-base/src/select.rs:247-458. Ours: base/select.blood:5-27.

- **Combobox open state and command highlight/match count are not passed through the components** (marginal, missing). The app cannot open the combobox, move the command highlight while it is shown or ask for the number of matches, though the models can.
  nsh: crates/nsh-base/src/command.rs:556-575. Ours: base/command.blood:8-48, base/combobox.blood:5-55.

- **No eyedropper part; the model is unused and no host answers** (useful, missing). nsh has a ColorEyeDropper button that picks a screen color on macOS and the web; ours has only pickers.EyeDropper with no view.
  nsh: crates/nsh-base/src/color_picker/mod.rs:1305. Ours: base/color_parts.blood:7.

- **Emoji picker component does not set or report query, highlight, group or Cancel** (useful, missing). The app gets only the pick; query is an initial value only, and Escape on an empty search tells an inline picker's app nothing.
  nsh: crates/nsh-base/src/emoji_picker/mod.rs:1000. Ours: base/emoji_picker.blood:267.

- **No app-drawn cells, headings, header, footer, empty view or part styles in the emoji picker** (useful, missing). EmojiPickerOptions has one style and on/off switches; nsh's renderItem, renderGroup, slots and per-part styles have no counterpart.
  nsh: crates/nsh-base/src/emoji_picker/mod.rs:290. Ours: base/emoji_picker.blood:44.

- **Color parts have no per-part styles, thumb fill, checkerboard settings or swatch content** (marginal, missing). Thumb ring, track, checker color and size are fixed, and a swatch takes no content of the app's.
  nsh: crates/nsh-base/src/color_picker/mod.rs:580. Ours: base/color_parts.blood:89.

- **Date picker cannot be opened or closed by the app, and open/close/cancel are not reported** (useful, missing). No open option and no messages, although the model has them.
  nsh: crates/nsh-base/src/date_picker.rs:809-830. Ours: base/date_picker.blood:6.

- **No own trigger, header, footer or days, no part styles; no offset, margin or popover/sheet choice** (useful, missing). The app can style only the outer box and cannot draw calendar items.
  nsh: crates/nsh-base/src/date_picker.rs:577. Ours: base/date_picker.blood:6; base/calendar.blood:7.

- **Time field parts cannot be styled or drawn by the app** (marginal, missing). Only the outer style.
  nsh: crates/nsh-base/src/time_field.rs:720. Ours: base/time_field.blood:5-24.

- **Days cannot be disabled by a function of the app's** (marginal, missing). The app has to list the days.
  nsh: crates/nsh-base/src/calendar.rs:420-440. Ours: packages/dates/matcher.blood.

- **color_parts says no host offers an eyedropper, but package system picks a color from the screen** (marginal, untrue claim). The doc gives this as the reason why there is no eyedropper part. system.Ask.PickColor asks the desktop for a color anywhere on the screen (checked against the portal in system/checks/desktop.py), and README advertises it. nsh has ColorEyeDropper and ours has no counterpart.
  nsh: website/elements/color-picker.md:249. Ours: base/color_parts.blood:7; system/ask.blood:109.

- **A select or combobox changes between popup and sheet while it is open** (marginal, behaves differently). On Windows env.touch changes at run time (desktop/host/win32.c:446, tablet mode). Open a searchable select, then fold the laptop. nsh keeps the popup until it closes and uses the sheet from the next opening. Ours switches at once to a sheet with other node ids (panel_of), so the typed field and the scroll state are remade. Menus latch this (menu_panel passes sheet); Presentation.is_sheet(shown) exists and popup.blood does not use it.
  nsh: crates/nsh-base/src/popup.rs:980 (the presentation is latched until the dropdown is gone). Ours: base/popup.blood:52 (slides = sheet ?? env.touch, read every pass); base/select.blood:66.

- **Right or Enter on a submenu whose items load late leaves the focus on its row** (useful, behaves differently). 'Open Recent' has no items until Opened. The user presses Right. nsh focuses the first item as soon as it arrives. Ours keeps the focus on 'Open Recent'; Down then goes to the next row of the parent menu and closes the submenu.
  nsh: crates/nsh-base/src/menu.rs:4085 and 1215 (focus_first waits until the items are there). Ours: packages/menus/menu.blood:645 (focus moves only if a row exists at that moment).

- **A press outside a popup menu on desktops does not reach what is under the pointer** (useful, behaves differently). With a menu open, clicking a button elsewhere only closes the menu; in nsh the same click also presses the button.
  nsh: crates/nsh-base/src/menu.rs:2303-2320. Ours: base/menu_panel.blood:145.

- **No item content of the app's own, no header view, margin or placed event, sheet grabber and swipe, or app-controlled submenu** (useful, missing). Listed features of nsh's Menu that are not here yet.
  nsh: crates/nsh-base/src/menu.rs:2339-2450, 3769-3792. Ours: base/menu.blood:62-85; base/menu_panel.blood:163.

- **Pagination items cannot be drawn by the app** (marginal, missing). There is no renderItem, so for instance no menu at the gap.
  nsh: crates/nsh-base/src/pagination.rs:189. Ours: base/pagination.blood (PaginationOptions).
