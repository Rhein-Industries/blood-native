# Building plan: docs: guides

Paths of ours are relative to the fixed copy `read/`; `nsh:` paths are relative to `nsh/src/website/docs/`.
Line numbers come from that copy. Nothing was compiled or run. Signatures marked "read" were seen as a grep line or
excerpt: run `blood show NAME` before you build a sample on one. The nsh pages were surveyed by their headings and
sampled by section, not read in full: they give the outline, our code gives the facts.

## 0. What matters most

- You document OUR library. Never carry over an nsh behaviour that is not in our code. Section 2 names the traps.
- Every block marked `blood` is compiled by `scripts/docs.py`. A page is done when its samples check and test.
- Lead each page with one or two sentences, then the smallest working example, then options and limits, then
  "What does not work" (`docs/dev/writing-docs.md`, rules: short sentences, no advertising, no plans as facts).
- "Built early" packages (PORTING.md:3) may change languages and pictures. Before those two pages, `$S/sync.sh`
  and check whether `w-languages-in-the-app` and `w-core-looks-texts-pictures-native-element` landed. In the
  copy read here, `packages/i18n` is used by no package and `$S/early/` is empty.

## 1. What exists

### Pages (`docs/`)
`README.md` (index), `installation.md`, `first-app.md`, `project-structure.md`, `state.md`, `components.md`,
`background-work.md` (timers, `work.start`, `work.Load`, slices, threads, motion), `window.md`, `networking.md`,
`architecture.md`, and `docs/dev/` for contributors. There is no `docs/guide/` yet.

Features of the package that are done already:
| Feature | State |
|---|---|
| Network (get, send, stream, stop, WebSocket, hosts, tests) | done: `docs/networking.md` (177 lines). Link it, do not rewrite |
| Background work, progress, timers, loading a value | done: `docs/background-work.md` |
| Keys and identity, start/change/end of an app | partly: `docs/state.md` |
| Window, drop on the window, last selection | done: `docs/window.md` |
| First test with `rig` | partly: `docs/first-app.md` "Test it" |
| Everything else in the package | open |

Stale text to repair with this package:
- `docs/README.md:61` says guides for styling, layout, lists, forms, accessibility and packaging are not written.
- `README.md:102` says functions for requests over the network are missing. `net/` and `docs/networking.md` exist.
  The same paragraph (hot reload, a tool that makes and packages apps) is still true: `packages/bundler` is a
  library, and nothing in the tree is a command that calls it.
- `console/package.blood:23` and `console/driver.blood:3` speak of a package `testing`. There is none in this
  tree. Do not document it. (Source comment, not yours to change: report it.)

### How samples work (`scripts/docs.py`, docstring lines 1-33)
- `docs/guide/styling.md` becomes `docs/samples/guide_styling/` (package `docs_guide_styling`); the workspace
  member `docs/samples/*` takes it (`workspace.blood:19`). Commit the generated folder.
- All samples of one page share a namespace. `<!-- blood: new NAME -->` starts a fresh one.
  `<!-- blood: in fn page(s: State, mut v: native.View<Msg>) -->` wraps statements, `<!-- blood: with ... -->`
  adds hidden code, `<!-- blood: needs Dep { ... } -->` adds a dependency line.
- Dependencies are guessed from `name.` prefixes. Only `base`, `desktop`, `net` get extra grants (docs.py:121).
  A sample using `system` needs `needs Dep { name: "system", allow_ffi: true }` (unverified: `system/package.blood`
  has FFI and may want more). `i18n` pulls in `yaml` and `toml` from Blood: the lock file changes
  (`blood pkg lock`; `land.sh` writes `package.lock`, do not merge it by hand).
- The link check (docs.py:257-288) fails on a backticked path with `/` whose first part is a top folder and that
  does not exist. Do not backtick a page before you create it, and check `#anchors`.
- `scripts/check.sh:46` runs `scripts/docs.py --check` and `scripts/gallery.py --check`.
- Blood: closures cannot be stored; `.Some(x)` needs an expected type; `Vec` literals need the type.

## 2. Pages to write (`docs/guide/`)

For each: nsh page to take the outline from, the API to show, what to say plainly.

### 2.1 styling.md (nsh: styling.md:53 combining, :97 units, :104 defaults, :121 colors)
- Builders: `packages/style/layout_builders.blood` (size, pad, gap, flex, position) and `look_builders.blood`
  (bg :12, gradient :14, rounded :18, border :29, outline :55, shadow :64, ring :75, opacity :88, cursor :117,
  blur :123, transform :162, transition :247, animation :258, ripple :264, object_fit :273).
- Combine: `style.Style.with` (`with.blood:228`), `reset(props)` (:439).
- Colors: `v.colors()` (`native/view.blood:215`), light or dark by `env.dark` (:64); own palette `v.use_colors` (:219).
- State looks: there is no `hover:` builder. Read `v.state(key)` (`native/memory.blood:5`: hovered, pressed,
  focused, focus_visible, drag_over) and change the style; the example `entry` in `docs/components.md` does this.
- Units are points (f64). Percent through `width(.Percent(0.5))` (`layout_builders.blood:204`, 0.5 = 50 %).
- Our defaults are NOT nsh's: column, `align_items: .Stretch`, `shrink: 1.0` (`packages/layout/style.blood:198-216`;
  nsh has shrink 0, styling.md:104-118). `TextStyle.size` and `weight` are 0 = "not said"
  (`packages/style/style.blood:131`). What the platform then draws: not verified, check before you give a number.
- Some effects exist only on some hosts (spring transitions: GTK only, `style.blood:75-77`). Say "where the
  platform can" and do not list per host what you did not try.

### 2.2 layout.md (nsh: layout.md:15 flex, :99 sizes, :127 grid, :185 absolute, :214 measuring, :249-292 areas, RTL)
- `v.view` / `v.row` / `v.scroll` (`native/view.blood:670-690`); `style.new().row()/col()/wrap()/grow/flex/center/fill`.
- Grid: `grid(n)` (`layout_builders.blood:79`), `columns(tracks)` :82, `columns_from(least)` :95, `col_span` :162.
- Position: `absolute` :296, `fixed` :306, `sticky` :319 (needs `CAN_STICK`, else scrolls along).
- Measuring: `v.bounds_of/size_of/extent_of` (view.blood:290-312), `text_size`/`width_of` (:321-335). They answer
  from the last layout; asking draws again when the answer changes (CORE.md "Places").
- Safe areas: `base.safe_area` (`base/safe_area.blood:82`), `env.insets` incl. `keyboard`.
- RTL: rows turn by themselves; `pad_start/pad_end`, `start/end` follow the direction, `left/right` do not.
  `style.ltr()`/`rtl()` (:15-17), `v.is_rtl()` (view.blood:207). Never tell readers to use RowReverse for RTL.
- Size classes: `env.width_class()` (`surroundings.blood:202`), Regular from 600 points (:91).

### 2.3 text-and-fonts.md (nsh: text.md:59 spans, :284 truncation, :333 system size, :354 selection; fonts.md)
- `v.text(key, text, style, scale:)` (view.blood:695), `v.rich(key, native.Text, style)` :707, `Span` and `Text`
  in `native/node.blood:22-54` (lines, cut, align, selectable, wrap, shrink_to, links).
- Links: `Span.link`, the press arrives as `Input.Link`. Views inside text: `View.mixed`
  (`native/mixed.blood:22`), and only the GTK host leaves room for them (mixed.blood:21).
- Truncation: `style.lines(n)` (`text_builders.blood:158`), `truncate(at)` :161, `shrink_text(0.5)` :181.
  Selection: `selectable()` :192, `selection(color)` :201. `pretty()` :187, `nowrap()` :172.
- Text size: `env.text_scale`; per text `TextScale` `.Auto/.UpTo(x)/.Fixed` (`native/zoom.blood:32`),
  `v.use_text_scale` :43; app setting `cx.text_scale(.Some(1.3))` :17. Fixed row heights do not grow (say it).
- Fonts: `cx.add_font(path)` (`native/event.blood:447`), then `style.family(name)` (`text_builders.blood:42`), the
  name is the family in the file. `feature(tag)` :129, `axis(tag, value)` :136, `weight`, `italic`.
  Not there: fonts bundled by an asset macro, WOFF handling of nsh, fallback lists (unverified: check
  `families` use before you claim either way). Which hosts honour `add_font`: unverified, grep `BN_CMD_FONT`.

### 2.4 tailwind-and-themes.md (nsh: tailwind.md:43, :87 variants, :203 theme)
- `tailwind.Tailwind.new(theme)`, `.read(classes)` (`packages/tailwind/cache.blood:20-25`), `ClassList.resolve(cx)`
  (`list.blood:92`) gives `Styled { style, space }` (`styled.blood`). One shot: `tailwind.styled` (`list.blood:48`).
- `tailwind.Context` (`tailwind.blood:72`): dark, platform, pointer, reduce_motion, window, rtl, states (PRESSED,
  HOVERED, ... lines 20-36), position, groups, containers. Its defaults are `.Ios` and `.Coarse`: an app on a
  desktop must set them. Show one helper `fn tw(v, key, classes) -> style.Style` that fills it from `v.env()`
  and `v.state(key)`.
- Important: no component and not `native` use Tailwind. The app keeps the `Tailwind` (where: in state is the
  natural place; whether `State` may hold it under the Storable rules is unverified, and `draw` gets `s` read-only
  while `read` takes `mut`). If caching in state does not compile, document `tailwind.styled(theme, ...)`.
- Unknown classes: `take_unknown` (`cache.blood:53`) and `ClassList.unsupported` (`list.blood:71`): show both.
- Themes: `theme.Theme.standard()`, `from_css` (`theme.blood:107`, shadcn variables), `from_json` :90,
  `palette(.Dark)` :142, applied with `v.use_colors`. `theme.Scheme.resolve` for system/light/dark
  (`appearance.blood:18`); native controls and title bar follow `cx.appearance(.Dark)` (`native/zoom.blood:29`).
- CSS values: `css.apply(mut style, "padding: 4px")` (`packages/css/apply.blood:47`) returns problems.

### 2.5 pictures.md (nsh: images-and-assets.md:29, :95 SVG, :117 pixels, :138 remote, :211 resize, :305 events)
- `v.image(key, native.Image { uri, fit, tint, density, at, hard_pixels, blur }, style, label:)`
  (view.blood:731, `node.blood:58`). `Fit`: Contain, Cover, Fill, None, ScaleDown.
- `uri` is a file path or a `data:` URL (node.blood:59). SAY: no remote images in the node. The GTK host reads
  `http://...` as a file name and fails (`desktop/host/gtk_text.c:835-847`); the web host sets `img.src` and so
  may load it (`web/js/images.js:30`). nsh's disk cache (256 MiB) has no counterpart in the app.
- `packages/images` (loader, cache, SVG, animated timing) is a model that the desktop hosts do not use. Mention
  only what you can show as a sample. Whether hosts show SVG or animated GIF: unverified.
- Load result: a node with `WANTS_LOAD` hears `Input.Loaded(bool)`. `base/avatar.blood:93` asks for it through
  `v.add(..)` and reads it from the event; check for a friendlier function before documenting.
- Icons: `base.icon(mut v, "k", icons.CHECK)` (`base/look.blood`). Assets ship next to the program; how a path
  is found when installed: unverified (`packages/bundler` copies `assets`, app.blood:142).

### 2.6 canvas.md (nsh: canvas.md:73, :125 operations, :242 gradients, :466 touch, :528 performance)
- `v.canvas(key, style, drawing, rev)` (view.blood:737). `rev` stands for the drawing in comparisons
  (`node.blood` `Content.Canvas`): a new drawing with the same `rev` is NOT shown. First trap, say it first.
- `draw.new()`, ops `packages/draw/draw.blood:39-72`; shortcuts :80-95. Angles are radians, clockwise from x
  (draw.blood header). `Paint`: Color, Linear, Radial, Conic. `marks` (:74) for screen readers.
- Size: `v.size_of(id)` then draw for it (answer is from layout).
- Pointer: `v.pointer_at(id, hover)` (`gestures.blood:236`), position inside the node.
- Charts: `packages/charts`, `base/chart.blood`.

### 2.7 animation.md (nsh: animation.md:24, :279 transitions, :367 keyframes, :1083 reduced motion)
- Transition: `style.transition(style.Transition { ms: 150.0, delay, easing, props, spring })`
  (`style.blood:69`, `TRANSITION_*` :79-88). `v.on_transition_end(key, msg)` (`moments.blood:191`).
- Keyframes: only `Spin, Ping, Pulse, Bounce` (`effects.blood:66`), `Animation { ms: 1000, times: 0 = for ever,
  delay, easing, fps }` :78. Ripple: `style.ripple()`.
- Own motion in `draw`: `v.animate()` asks for a frame (view.blood:266), time is `v.env().now`, never a clock.
  `background-work.md` "Motion" already shows it: link it.
- Reduced motion: `env.reduced_motion`. State what our code does for transitions only after you checked it.
- SAY: no animated values, composites, layout animation, shared elements or gesture-driven animation as in nsh.
  `packages/animate` has them as a model but no package depends on it. Do not show it as app API.
  Entrances and exits: `base/presence.blood` is private to `base` (180 ms in, 130 ms out, :7-8).

### 2.8 gestures.md (nsh: touch-and-gestures.md:15, :90, :166, :243, :349)
- Press: `pressable` (view.blood:790); `on_press_down/up/at` (`gestures.blood`); long press
  `v.on_long_press(key, msg, after: 500.0, label: ...)` (:51, default 500 ms at :40; no Press follows; without
  `label` a screen reader does not offer it); `on_aux_click` :89; `on_wheel` :119.
- Bigger targets: `v.press_area(key, sides)` :131 (nsh hitSlop).
- Pan and pinch: `v.on_pan(key, options) { p => ... }` :165, `on_pinch` :201, raw `pointer_at` :236, `fingers`,
  `take_finger`, `leave_finger`. Pinch from a touchpad or Ctrl+wheel (`node.blood` `WANTS_PINCH`).
- Inside a scroller: `v.leave_ways(id, way)`.
- Drag and drop: `base.draggable` (`base/drag.blood:68`), `drop_target`, `base.sortable`
  (`base/sortable.blood:85`); from outside: `v.on_drop` (`native/goods.blood:111`), files to drag out: `v.carry`.
- Fingers: `env.touch` (no hover, targets 44 points). Which gestures each host delivers: unverified, say that
  touch is tried on no real device (README "What works where").

### 2.9 scrolling.md (nsh: scrolling.md:15, :120 paging, :253, :392 refresh, :495 zoom, :566, :619 keyboard)
- `v.scroll(key, style, axes: native.ScrollAxes {...}) { }` (view.blood:684; fields `node.blood:120`: x, y, bars,
  by_user, bounce, wheel, smooth_wheel, fling, zoom_min/max, drag_keyboard, tap_keyboard).
  The scroller needs a size from its parent (flex), as in nsh.
- From code: `cx.scroll_to(path, y, smooth)` (`event.blood:395`), `cx.reveal(path)` :386, `v.scroll_of` :277.
- Events: `v.on_scrolling` (`scrolls.blood:41`, phase, past, speed), `v.on_pull(key, far, msg)` :50,
  `cx.zoom_to` :67.
- `base.scroll_area` (`base/scroll_area.blood:97`): bars `.Hover`, fades, to_top, `refreshing`, returns
  `Scrolled.is_near_end(within)` (:86).
- SAY: no paging/snap props on `ScrollAxes` (`packages/scrolling` has a model); no scroll-linked animation.

### 2.10 lists.md (nsh: lists.md:62, :224 grids, :254 sticky, :345 chat, :625 load more, :866 settings)
- `base.list(mut v, key, keys: [u64], chosen: [u64], name: (u64) -> str, row, options) { e => ... }`
  (`base/list.blood:136`). Keys are stable u64, not places. `ListOptions` :11: `row_size` (else measured,
  `estimated: 40.0`), `columns`, `headers` (sticky), `inverted`/`follow_end` (read their doc), `in_page`,
  `choosing`, `opens`, `empty: "Nothing here"`, header/footer via `LIST_HEADER/FOOTER/EMPTY` (:7-9).
- Events `ListEvent` (:99): `Choose(keys)`, `Open(key)`, `MoreAtEnd` (once, again when the row count changed),
  `MoreAtStart` (:107, only with the option `more_at_start`). Show load-more with a flag against double loads.
- From code: `ListScroll.to_row/to_start/to_end/to_offset` (:120-129); read how it is passed in the options.
- Rows to choose are at least 44 points high with fingers. Only rows in view are declared: state kept in a row
  component is dropped with it (verify against `v.model` rules in `native/memory.blood:15`).
- Also `base.data_table`, `base.tree`, `base.table`; short lists are just `v.view` + `for`.

### 2.11 navigation.md (nsh: navigation.md:156, :217, :234, :485 keep the user, :656 back, :776 tabs)
- State holds `structure.NavStack<Route>`: `base.nav_routes(routes)` (`base/nav_stack.blood:41`),
  `base.nav_update(mut nav, step)` :50 returns events; `push/pop/pop_to_root/replace/set_routes`
  (`packages/structure/nav_stack.blood`). Draw: `base.nav_stack(mut v, "nav", s.nav, send) { route, mut v => }`
  (:99), pages with `base.nav_page` (:382). Edge swipe width 20 points (:95). Default animation slides where
  fingers point, none elsewhere (:39-40). Route type needs `std.Clone + std.Storable`.
- Back: `system_back` option; `v.on_back(msg)` (`native/back.blood:32`). Back gesture and Escape close overlays.
- Tabs: `base.tabs` (`tabs.blood:87`), `tab_panels` :138, `document_tabs` :96; `base.bottom_bar`, `sidebar`,
  `menu_bar`, `breadcrumb`, `pagination`.
- Dialogs and sheets: `base.dialog(mut v, key, open, close_msg, options, body)` (`dialog.blood:53`),
  `alert_dialog`, `base.sheet` (`sheet.blood:37`), `drawer`, toasts `base.toaster` (`toast.blood:141`).
- Keep the user: `v.on_close { why => Msg }` (`life.blood:90`) only while there is unsaved text; answer with
  `cx.quit()`, `cx.close_window()` or `cx.stay()` (:130). `Leave`: Window, Quit, Logout, Terminate.
- Deep links: `system.App.schemes` / `web_links`, `Event.Link` (`system/app.blood:25-30`). No URL router.

### 2.12 forms-and-keyboard.md (nsh: forms-and-keyboard.md:63, :275, :321, :406, :432, :562, :712)
- Controlled field: value in, `send` gives the whole new text; the app may refuse by keeping its own.
  `base.input` (`base/text_input.blood:58`; options lines 6-52: title, text, error, placeholder, purpose,
  revealable, prefix/suffix, clearable, max_len, counted, autofocus, submit, focus, blur), `text_area` :157,
  platform field `v.field` (view.blood:859) with `native.Field` (`node.blood:79`).
- Return key: `ReturnDoes` Auto/Send/SendAndLeave/Break (`native/fields.blood:64`); `submit` or `v.on_submit`.
- Keyboard on screen and autofill: `Keyboard` (fields.blood:36), `Autofill` (:49). Say: only matters where there
  is such a keyboard.
- Focus: `cx.focus(["form","name"])` (a field component passes it on, `base/field.blood:30`), Tab order is the
  order declared where `env.core_keys`, else the platform's. `cx.select`, `cx.insert` (fields.blood:201),
  `v.on_composing` :172, paste of files and pictures `v.on_paste` (`goods.blood:216`).
- Keyboard insets: `pad_bottom(env.insets.keyboard)` with `env.keyboard_transition()` (surroundings.blood:25-32),
  or `safe_area` with `edges.keyboard`.
- Other controls: checkbox, switch, radio_group, select, combobox, slider, number_input, otp_input,
  date_picker, time_field. There is no form object: validation is state plus `error:`.
- Shortcuts: `v.on_shortcut("mod+s", msg)` (`keys.blood:319`; fields keep their editing keys unless
  `when: .Always`), tables and actions `v.use_keys/on_action/key_context` (:180, :267, :243), sheet
  `base.shortcut_sheet` (`base/shortcuts.blood:47`), user rebinding `shortcut_settings` :104.

### 2.13 device-and-environment.md (nsh: device-and-environment.md:80, :125, :215, :273, :417, :460, :572)
- `v.env()` in draw, `cx.env` in on (`surroundings.blood:127-191`: size, scale, dark, reduced_motion,
  high_contrast, rtl, active, os, touch, insets, frame, text_scale, zoom, accent, screen_reader, background,
  wakes, network, device, version, abilities, now, unix, utc_offset). Hosts fill some only: a 0 or default may
  mean "does not say". Do not promise any without checking `bn_wire.h` users.
- `cx.regional` / `v.regional()` :219: languages, time_zone, hours, first_weekday, units, temperature.
- React to change: `v.on_change(key, value, msg)` (`moments.blood:114`), `on_env_change`. Life:
  `env.life()` Active/Inactive/Background; `on_quit`, `on_closed`, `on_reopen` (`life.blood`); save on
  Background. `env.wakes` after sleep; `env.network.is_online()`.
- Abilities: `env.can(native.CAN_ANNOUNCE)` (`surroundings.blood:107-124`).

### 2.14 accessibility.md (nsh: accessibility.md:12, :20, :100, :247, :327, :435, :472)
- What comes free: platform controls, fields, texts, `base` components' roles and names.
- `Access` (`native/node.blood:237` region: role, label, hint, value, range, checked/selected/expanded/pressed,
  level, position/count, described_by, controls, active, hidden, skipped, one, live, current, popup, actions,
  text, test_id). Set with `v.describe(key) { mut a => }` (view.blood:743); actions `v.on_access_action` :764;
  `cx.announce(text, assertive)` (`ask.blood:22`), `cx.focus_reader` :26.
- Keyboard and focus: everything reachable by Tab; `MODAL`, `TAKES_FOCUS`; ring on `focus_visible` only.
- Settings: `text_scale`, `reduced_motion`, `high_contrast`, `screen_reader`.
- Test it: `rig.access(path)`, `rig.labelled(role, label)` (`rig.blood:217-228`). Real readers: only the Linux
  accessibility interface was checked (README "What works where"). Say so.

### 2.15 languages.md (nsh: i18n.md:34, :121, :175, :207, :325; CHECK what landed first)
- Texts: `i18n.Translations` (`set` `translations.blood:21`, `add_file(path, text)` `files.blood:40`,
  `from_json` :74), `Messages` (`translations.blood:168`: `set_locale`, `locale`, `text`, `fill`, `count`,
  `amount`, `place`, `choose`, `right_to_left`). Fallback: a sibling does not count (:89). A missing key gives
  `<tag>.<key>` (:99). Plural keys `key.one`/`key.other`, `.zero` taken for 0 (:108).
- File naming rules: read `is_locale_file` and `add_file` (files.blood:20-60) and state them exactly.
- Numbers, dates, lists, relative time: `Formats` (`number.blood:63-81`, `date.blood:105-116`, `list.blood:10`,
  `relative.blood:30`). How to make a `Formats` and a `Messages`: read `locale.blood` and the constructors (not
  verified here). User's languages: `cx.regional.languages`.
- Components do not translate themselves in this copy: pass `words` / `*_label` options. 19 languages of dates
  in `packages/dates`.

### 2.16 files-and-storage.md (new; nsh parts: device-and-environment.md:636 data folder)
- In a job: `work.read/read_text/write/list/stat/remove/rename` (`work/files.blood:18-150`). Limits: 64 MiB a
  read (`MOST_BYTES` :9), 10,000 names a listing (:11). A pipe or device is not read.
- Where: `appdata.AppDirs.of(id, appdata.Platform.host())` (`dirs.blood:79`), `support_dir`, `cache_dir`.
- Keys and values: `appdata.Storage` (quota 5 MiB, `storage.blood:5`; `get/set/get_as/set_as/remove`), kept on
  disk with `StorageFile.open(dir)` / `save` / `close` (`storage_file.blood:61-119`, file `storage.json`,
  a damaged file is set aside and reported, :40-58). Who calls `save` is the app. Run `take_unsaved` story from
  the code, not from nsh. Web: `web/page.blood` keeps values differently (read it first).
- Picking files: `system.ask(mut cx, .Files { tag, request: appdata.FileDialog{..}.open(..) })`
  (`system/ask.blood:238`, `file_dialog.blood:68`), answer through `system.listen` (`event.blood:117`) as
  `Event.Files`; `system` is Linux-complete, other hosts differ (`FileRequest.is_supported` :106).
- A concurrent package ("files, storage, log") may add to this: check the trunk before writing.

### 2.17 programs-errors-cancelling.md
- Programs: `work.run(program, t)` / `talk` (`work/program.blood:80-99`); `Program { name, args, folder, env,
  input, limit }` :9 (limit 0: `run` gives 30 s, `talk` no limit). `Ran { end, out, err }`.
- Errors: `work.Failure { of, why }` (`work/failure.blood:4-36`), `net.Failure` + `why.is_passing()`
  (`net/failure.blood:95`: retry only for reading requests), `work.Load` keeps value and error
  (`load.blood:34`). `system` answers `Event.Failed { tag, why, reason }`. A mistake in app code:
  `v.on_failure` (`life.blood:111`) and `Backup` (read `life.blood` docs first; which hosts restore: unverified).
- Cancel: `work.cancel(mut cx, name)`, `cancel_group` (`start.blood:109-112`), same name replaces; options
  `within`, `limit`, `late`, `room`, `lasts` (:31-49); `cx.stop(key)` for timers. A job sees `t.is_over()`.
- Permissions: there are no nsh capabilities. Say what exists: the app's `package.blood` grants (`caps`,
  `allow_ffi`), layers that stand in for the system, and `net.Only` (networking.md). No web view, no video, no
  camera/audio. Say it in one short section and do not invent a permissions API.

### 2.18 testing.md (nsh: testing-and-trace.md:20, :361 time, :427 steps, :678 expectations, :710 real platform)
- `rig` (`packages/rig/rig.blood`): `start` :48 under `provide { native.Gauge.Estimate }`, `press(path)`,
  `key(name, mods)`, `send(id, input)`, `wait(ms)` (frames of 16 ms, :152-156), `has_text`, `shows`, `access`,
  `frame`, `set_time`, `close`; hands (`hands.blood`): `tap`, `click`, `hold` (600 ms), `swipe`, `drag`, `pinch`,
  `turn_wheel`, `drop`, `paste`, `type`. Impl `rig.App<Msg> for State` as in first-app.md.
- Work and network without either: `work.answers<Job, Msg>(r.asked, do_job)` (`work/desk.blood:564`),
  `net.Scripted` (networking.md "Tests").
- By what the user sees: `console.open(state)` -> `Driver` (`console/driver.blood:40-260`: press, type_text, key,
  wait, resize, screen, snapshot) with selectors `id:`, `label:`, `text:`, `role:button[Save]`, `nth=`,
  `state=`, `>>` (table in `console/selector.blood`). Needs `std.sys.Fs`. It tests the terminal look.
- Real widgets: `checks/main.blood` drives GTK through `Probe` for the library itself, not an app API.
  Estimated text sizes are not real ones: no pixel or layout claims from `rig`.
- Run: `blood test app` (name the folder, else the whole library, more than 9 GB; first-app.md).

### 2.19 debugging-and-command-line.md (nsh: dev-server-and-debugging.md, cli.md)
- Tool is `blood`: `new`, `check`, `lint`, `test [-k TEXT]`, `run pkg.main -- args`, `build -o`, `show NAME`
  (docs of any function), `guide`, `pkg add|lock` (`blood-src/skills/blood/SKILL.md` "The CLI"; the workspace pins
  toolchain 0.0.20). `BLOOD_CC=clang-19`. Run `blood --help` to confirm flags.
- Debugging: print to standard error with `std.sys.Stdio.eprintln` (needs the effect provided: verify which
  layer `main` must give). Terminal apps: Ctrl+H then E shows the log (`console/package.blood:9`). Switches:
  `console.switches` (`console/switches.blood:46`). GTK: `GDK_DEBUG` is read by the host (`gtk_window.c:35`).
- SAY: no hot reload, no error overlay, no inspector, no trace of update costs, no source maps.
- Web: `web/build.sh my_app out` (`web/README.md`); `blood run` in a terminal for the console host.

### 2.20 packaging-and-updates.md (nsh: packaging.md, app-updates.md, publish.md)
- `bundler.pack(app, os, program, folder, out, time, profile)` (`packages/bundler/pack.blood:69`, doc :58-68):
  macOS `.app` unsigned (+ entitlements), Linux folder, `.tar.gz`, `.deb`, `.rpm`; Windows folder, `.zip`,
  installer script, `.msix` if there is an icon. `bundler.App` (`app.blood:130`: name, id, version "1.0.0",
  build 1, icon, assets, schemes, file_types, locales, single_instance). `time` makes output repeatable.
  It needs a small program of the app's own that calls it: show that as the sample. Flatpak has a module
  (`flatpak.blood`) but `pack` does not list it. Signing: `signing_steps` (read `sign.blood`). Nothing was tried
  on macOS or Windows: say so. No store publishing.
- Updates: `updater.Config` (`config.blood:38`: id, version, name, github or url, public_key, channels),
  `Feed.check` (`manifest.blood:111`), `Available.download`, `Installation.current(..).install`,
  `updater.Prompt` and `base.updater_prompt` (`base/updater_prompt.blood:57`). SAY FIRST: `updater.Transport`
  (`transport.blood:12`) has no layer outside tests (`scripted_tests.blood:86`): the app writes one over `net`.
  Either give that layer as a compiled sample (check the three methods against the doc, lines 4-21: no cookies,
  `Accept-Encoding: identity`, 60 s silence, 20 redirects) or say updates are not ready to use.
- No over-the-air updates of code.

Also `docs/guide/README.md` or a section in `docs/README.md` that lists all pages.

## 3. Form

- Folder `docs/guide/`; links from a page go `../networking.md`, `../state.md`. Index in `docs/README.md` under a
  "Guides" heading, replacing :61-62. In root `README.md` add one link and remove the stale sentence.
- One page one subject; 80 to 200 lines. No library code changes; nothing goes through the byte stream.
- A page's samples: a `State`/`Msg`, a `draw`, an `on`, and at least one `test` with `rig` where behaviour is
  claimed. A test in the sample is what keeps a number in the text honest.
- Pages of non-public or unwired packages (animate, images loader) show nothing from them.
- Do not add `///` comments or fix code from here; list wrong comments in your report.

## 4. Tests worth having (as `test` blocks in the samples)

nsh has no test of its docs (no check of them found in `nsh/src/scripts`); its test files were not read. These
come from our code.
- styling: `with` merges, the later one wins -> assert the field.
- layout: a row of two `grow(1.0)` in 800 points under `rtl: true` env -> first child's frame is on the right.
- layout: `shrink` default: two 600 point children in an 800 row both shrink (guards the page's claim).
- text: `lines(1).truncate()` on a huge text with `rig.access` still reads the whole text (verify first).
- fonts/size: `env.text_scale: 2.0` doubles a text's height under `Estimate` (verify), `.Fixed` does not.
- tailwind: `"flex gap-2"` -> gap 8 points; an unknown class appears in `unknown()`; empty string is empty.
- canvas: same `rev`, new drawing: assert the page's statement through the diff, or leave it as text only.
- animation: `reduced_motion: true` -> the sample shows no `animate`.
- gestures: `rig.hold(center, 600.0)` sends the long press and no press; `hold(400.0)` sends a press.
- scrolling: `cx.scroll_to` moves `scroll_of`; past the end it is clamped.
- lists: 100,000 keys, only rows in view exist (`rig.shows(last row)` false); empty list shows "Nothing here";
  `MoreAtEnd` comes once, not at every draw; rows removed while chosen.
- navigation: push then `rig.go_back()` pops; a stack of one does not; dialog open then removed from state.
- forms: `rig.type` into a field, app refuses a letter and the field shows the old text; Enter sends `submit`;
  paste over `max_len` cuts.
- shortcuts: `mod+s` in a field and outside.
- languages: missing key -> `en.key`; `count` with 0, 1, 2; an RTL locale gives `right_to_left()`.
- files: `Storage.set` over quota fails with `StorageFull`; `read` of a missing file is `.NotFound`.
- errors: `rig.wait` past a `Cx.after` that was stopped: nothing comes.
- packaging: `App.check()` fails on a bad id (cheap, no files). Do not call `pack` in a doc test.
- updates: `Feed.check` with an unsigned manifest and a key set fails.

## 5. Order of work (each step lands alone)

1. Set up: `docs/guide/`, index, fix `docs/README.md:61` and `README.md:102`, with styling + layout.
2. forms-and-keyboard, lists, scrolling, gestures (most asked, all API is in `native` and `base`).
3. navigation, animation, canvas.
4. testing, debugging-and-command-line (check `blood` flags by running them).
5. files-and-storage, programs-errors-cancelling (after checking the trunk for the files/log package).
6. accessibility, device-and-environment.
7. text-and-fonts, pictures, tailwind-and-themes, languages (after the early packages landed).
8. packaging-and-updates (needs the Transport decision).
After each: `scripts/docs.py`, `$S/bb blood check docs/samples/guide_*`, `$S/bb blood test docs/samples/guide_x`,
`scripts/docs.py --check`, commit pages and samples together.

Cannot be verified on Linux: macOS, iOS, Windows behaviour (packages, signing, fonts, gestures, readers); touch
and on-screen keyboards on real devices; Safari. Web pages only in Playwright browsers as the README says.

## 6. Open points for the builder

- `docs/guide/` (package's `touches`) against the flat `docs/`: this plan uses `docs/guide/` and leaves the
  existing pages where they are.
- `dep "components: data and controls"`: names in `base` could still change; samples will show it.
- The gaps ask for web view, video and permissions pages: these features do not exist, one short statement only.
