# Building plan: docs: a page for each component

`ours:` paths are relative to `read/`, `nsh:` paths to `nsh/src/website/`. Nothing was compiled or run; line numbers are
from the fixed copy. Items marked (unverified) were not checked.

## 0. What matters most

- All four features are open. There is no `docs/elements/`, no generator, no picture script, no page check.
- Do not hand-copy options into pages. There are 182 public view functions in 75 files of `base/` and 125 option or
  item structs with about 1300 fields (counted by script, approximate). Generate those tables; write only use, keys,
  screen readers and notes by hand.
- The three "components: ..." packages this depends on add options to most components (`package.py components-choosing`,
  `-surfaces`, `-data-and-controls`). Check they have landed before writing hand text. The generator absorbs later
  changes; the prose does not.
- Document our code, never nsh's props. nsh's pages give the outline and the checklist for "what differs".
- No library behaviour changes, nothing through the byte stream.

## 1. What exists

| What | Where |
|---|---|
| Guide "Components": common signature, names of options (`title`, `label`, `hint` ...) | ours: `docs/components.md:6-52` |
| Contributor rules: form of a component, behaviour | ours: `docs/dev/components.md:6-47` |
| Writing rules: say what it is, smallest example, then options; say what does not work | ours: `docs/dev/writing-docs.md` |
| Sample compiler: every `blood` block in `docs/` becomes a package under `docs/samples/` | ours: `scripts/docs.py:124` `sample_package`, `:190` `write_samples`, `:326` which pages |
| Generated block between markers in a page (the model to copy) | ours: `scripts/docs.py:210-228` `write_packages` |
| Link check: links, `href`/`src`, backticked paths; anchors | ours: `scripts/docs.py:257-288` |
| Gallery, one page per subject; first line `/// Group: Title` | ours: `scripts/gallery.py:6-9, 18, 30`; `examples/gallery/*.blood` |
| Gallery opens one page from its argument | ours: `scripts/gallery.py:85` |
| Light/dark button, right-to-left toggle; list hidden under 720 wide | ours: `examples/gallery/parts.blood:18-21, 46-53`; `sample()` `:107` |
| Screen reader pass over every gallery page (names only) | ours: `checks/access.py:285` `pages` |
| `scripts/check.sh docs` runs `docs.py --check` and `gallery.py --check` | ours: `scripts/check.sh:46`; CI `.github/workflows/linux.yml`, `docs.yml:19` |
| Doc index says guides are not written | ours: `docs/README.md:42-62` |
| Screenshot helper outside the repo (xdotool + ImageMagick `import`) | `scratchpad/shot.sh` |

Feature status:
1. ~65 pages and an index: missing. Doc comments exist on the public functions looked at; many option fields have none
   (about 560 of 1300, script count: `DateWords`, `ColorWords`, `DiffWords`, `EmojiButtonOptions`,
   `ShortcutSettingsOptions`, `PagerOptions` are nearly bare).
2. Pictures in light and dark: missing (`docs/` has only `first-app.png`, `gallery-linux.png`, `tasks-linux.png`).
3. Check page + gallery entry + samples compile: samples are covered by `docs.py` once pages exist; the other two
   checks are missing. `gallery.py --check` only says `main.blood` matches the gallery files.
4. Differences from nsh and per platform: only per-function doc comments and `README.md` "What works where" (:91 is Linux).

## 2. How nsh does it

### Pages and index
- 65 pages + `index.md`. Front matter `title`, `description`, `group` (`primitives`|`base`), `order` (primitives only),
  `demo` (nsh: `README.md:91-112`). Base components list by name; primitives by order: view 10, text 20, image 30,
  scroll 40, list 50, canvas 60, shader 70, web-view 80, video 90, overlay 100, safe-area 110, keyboard 120,
  text-selection 130, drag-and-drop 135, control-flow 140.
- Index (nsh: `elements/index.md`): intro, then "Primitives" (:82, table element | function | native view | page),
  "Base" (:103, component | function | what it does | page), "Common props" (:158), "Ref methods" (:773),
  "Why handlers never block the UI" (:819).
- Page shape (nsh: `elements/select.md`): what it is and when (:8-30), a whole example, one `##` per concept
  (Items :155, Value :178, Open state :207, Entrance and exit :214, Search :234, ...), then `## Props` :331
  (Prop | Rust | Type | Default | Description), `## Events` :376 (with the order they arrive in), `## Types` :393,
  `## Parts` :405, `## Keyboard` :426, `## On each device` :450, `## Accessibility` :462. `button.md` adds
  "Styling" :104, "Disabled" :176, "A small target with hitSlop" :240, "Platform notes" :320.
- Prose rule nsh: `README.md:75-90` is "only positive statements". Ours is the opposite (say what does not work,
  `writing-docs.md`). Follow ours.

### What nsh's tests pin
- Every page has title and description (nsh: `tests/content.test.ts:37`); every element page names a demo that exists
  (:77, :86); each section demo exists (:101). Ours: every page has a picture and a sample.
- A primitive page has an order, a base page none (`tests/elements.test.ts:34`); the gallery's lists are in the pages'
  order / by name, and each gallery entry is a page title or "A and B" (:46, :57). Ours: every page names one gallery
  page that exists and calls one of its functions.
- Internal links reach a page and an anchor, images reach a file (`tests/links.test.ts:48, :87`). Ours: `docs.py`.
- nsh shows live demos, not pictures (`README.md:250-290`). Pictures are our substitute.

## 3. Form on our side

### Files
- `docs/elements/README.md` (index, GitHub shows it for the folder), `docs/elements/<name>.md`,
  `docs/elements/pictures/<name>-light.png` and `-dark.png`.
- `scripts/docs.py`: generated blocks and the page check, so CI needs no new step.
- `scripts/pictures.py` (new): the pictures.
- Link the index from `docs/README.md` (under "Start here"/"Then") and `docs/components.md`. The docs-guides package
  edits the same index near :61; merge the trunk first.
- Add a row for `scripts/pictures.py` in the script table, `docs/dev/repository-map.md:44-51`.

### Page template
```text
# Select
One or two sentences: what it is, when to use it, what to use instead.
<picture><source media="(prefers-color-scheme: dark)" srcset="pictures/select-dark.png"><img src="pictures/select-light.png" alt="..."></picture>
## Use            smallest complete sample: State, Msg, draw, on  (+ one `test` with rig)
## <concept>      only where needed (value, search, open state, ...)
## Options        generated
## Keyboard       table Key | Does
## Screen readers roles, name to give, states announced, what is missing
## Platforms      touch, terminal, Mac keys, reduced motion, right to left
## Differs from nsh
## See also       source file, gallery page
```
Sample skeleton (the style of `docs/components.md:182 onward`):
```text
    @derive(Copy) pub struct Demo { pub on: bool = false }
    ...
    test "..." { provide { native.Gauge.Estimate } {
        let r = rig.start<Demo, DemoMsg>(Demo {})
        r.press(["key"])  r.key("Down")  assert r.access(["key"]).expanded == .Yes
    } }
```
`Rig.press/key/shows/has_text/access` are at `packages/rig/rig.blood:186-217`, `wait` :156. A partial statement needs
`<!-- blood: in fn page(mut v: native.View<Msg>) -->` (see the header of `scripts/docs.py`).

### Generated options block
Marker in the page, same idea as `write_packages`:
```text
<!-- api: select SelectOptions -->
(script writes: the signature(s) in a `text` block, the function's /// lines, one table per struct:
 Option | Type | Default | What it does)
<!-- end of api -->
```
Parser notes (Python, over `base/*.blood`, plus `packages/*` for item types such as `choices.Item`, `menus.Item`):
- Signatures span lines (`base/accordion.blood:44`); balance parentheses up to the body's `{`.
- Structs are sometimes one line (`base/table.blood:36`), sometimes several fields per line (`ButtonOptions`-style or
  with `@derive`); split on `pub name:` outside brackets; a `///` block belongs to the next field.
- Generic ones: `InputOptions<Msg>` with `InputOptions.new<Msg>()` (`base/text_input.blood:54`).
- Escape `|` in cells. Use a `text` fence for signatures, or the sample compiler takes them.
- Doc comments pasted into a page go through the link check: a backticked path there must exist.
- `--check` fails when a block is out of date, like the package table.
- A field without `///` must not yield an empty cell silently: either add the comment in `base/` (comment-only commit,
  outside `touches`) or fail the check. See questions.

### The page check (in `docs.py`, run by `--check`)
1. Each public fn in `base/` whose first parameter is `(mut )v: native.View` is named in exactly one `api:` marker.
2. Each page has a picture pair, at least one `blood` sample, `## Keyboard`, `## Screen readers`, a gallery link.
3. The named `examples/gallery/<g>.blood` exists and calls `base.<one of the page's functions>`.
4. Each page is in the index.
Do not require every function in the gallery: these are not called there today: `color_area color_swatch color_chip
combobox_row editor_boxes editor_offset menu_bar_events popover_is_open rich_toolbar open_scroll_area
close_scroll_area autoscroll selectable stat_with open_switch table_head_with window_buttons`.
Also add `srcset="..."` to the link regex at `scripts/docs.py:266`, or the dark picture is never checked.

### Sample packages
`docs.py` makes one package per page, each depending on `base`: about 70 more workspace members (`workspace.blood` has
`docs/samples/*`). Measure `blood check docs/samples/*` after the first five pages (unverified cost). If it is too slow,
make `sample_package` put all of `docs/elements/` into one package with a namespace per page.
`scripts/test.py:20` counts tests per package, so the samples' tests run in the normal test pass.

### Pictures (`scripts/pictures.py`)
- Build `gallery.main` once. For each page run `gallery <gallery page>` under `xvfb-run -a -s "-screen 0 800x2000x24"`.
- Dark: `$TMP/dark/gtk-4.0/settings.ini` with `[Settings]` + `gtk-application-prefer-dark-theme=1`, start with
  `XDG_CONFIG_HOME=$TMP/dark` (`docs/dev/components.md:49-64`; `GTK_THEME` does not work). Light: an empty config dir.
- Resize the window below 720 wide with `xdotool windowsize` (e.g. 700) so the page list is hidden and only the header
  and samples show; the gallery fixes height 680 (`scripts/gallery.py:87`), so raise it the same way for long pages
  (unverified without a window manager).
- Wait about 1.5 s on a loaded machine before `import -window`. Set `GSK_RENDERER=cairo` as `check.sh` does.
- Crop to content and reduce colours (`convert -trim -colors 256`) to keep the repo small (today `docs/` is 384 KB).
- Overlay pages show only their triggers when closed. Allow a per-page drive list (clicks before the shot) for dialog,
  alert dialog, sheet, popover, menu, menu bar, context menu (button 3), select, combobox, command, date picker,
  tooltip and hover card (hover), toast.
- Pictures are not byte-stable; the check tests only that they exist. LOOK at every one.

## 4. Which pages

Default rule: page `<nsh-name>.md` = `base/<name_with_underscores>.blood` = `examples/gallery/<same>.blood`.

Pages that follow the rule (nsh has the page too): accordion, alert-dialog, avatar, button, calendar, carousel,
checkbox, collapsible, color-picker (+`color_parts`), combobox, command, data-table (+`data_table_state`), date-picker
(+`dates`), dialog, diff-view (+`diff_thread`, `diff_state`), dock, editor (+`editor_*`), emoji-picker, hover-card,
link, list, menu (+`menu_bar`, `context_menu`, `menu_panel`; gallery `menu`, `menu_bar`, `context_menu`),
nav-stack, number-input, otp-input, pagination, popover, progress, radio, resizable, rich-editor (+`rich_toolbar`),
safe-area, select, sheet, slider, split-view, switch, table, tabs, terminal (+`terminal_*`), text-view, time-field,
title-bar, toast, toggle, toolbar, tooltip, tree (+`tree_state`).

Exceptions:

| nsh page | ours: source | gallery page |
|---|---|---|
| input | `base/text_input.blood` (`input`, `text_area`); `base/input.blood` has key names, no view function | input |
| plot | `base/chart.blood` + `packages/plot` | charts, more_charts, shapes |
| drag-and-drop | `base/drag.blood`, `base/sortable.blood` | drag |
| scrollbar | `base/scrollbar.blood` | scroll_area |
| scroll | `v.scroll` (`native/view.blood:684`), `base/scroll_area.blood` | scroll_area |
| shortcut-input | `base/shortcut_input.blood` | shortcuts |
| text-selection | `base/selectable.blood` | text_view |
| view, text, image, canvas | `native/view.blood:670, :695, :731, :737` | view, text, image, canvas |
| overlay | `v.open_overlay` `:888`, `v.overlay` `:912` | overlay |
| keyboard | keys, focus, `v.on_key` `:440`, keymap | keyboard |
| control-flow | nothing to document: plain Blood `if`/`for`; one paragraph in the index about keys |  |
| shader, video, web-view | not in our tree (`README.md` "Also missing" names sound and video); list in the index as absent |  |

Ours without an nsh page: alert (+empty), badge, bottom-bar, breadcrumb, card (+separator, aspect ratio),
description-list (+stat), label (+kbd), loading (spinner, skeleton), shortcuts (list, sheet, settings), sidebar,
status-line, updater-prompt; platform controls (`v.button/checkbox/switch/slider/progress/spinner`,
`native/view.blood:815-853`, gallery `platform`). That is about 70 pages. Gallery page `system` is not a component.

Index: group by the gallery's groups (`scripts/gallery.py:18`: Views, Basics, Choosing, Typing, Dates, Layout,
Navigation, Overlays, Data, Charts, Documents, Desktop); columns page | function | what it does. In place of nsh's
"Common props" link `docs/components.md`; in place of "Ref methods" list the commands `v.ask(.Focus(id) .Blur
.Reveal(id) .ScrollTo .Select .Copy .Paste ...)` (`native/` `Command`; also the `Cx.*` forms).

## 5. Keyboard tables: where to read ours, what nsh gives

Write each table from OUR code and its tests, then compare with nsh. Models with a `key` function:
`packages/choices/{select,combobox,listbox,palette,radio,roving,toggle,grid}.blood` (+`dropdown.blood:172-200`,
`options.blood:151`); `dates/{calendar,date_field,date_picker,time_field}.blood`; `menus/{menu,bar,context}.blood`;
`numbers/{field,slider}.blood`; `pickers/{color_picker,emoji_picker}.blood`; `panes/{group,split_view}.blood`;
`lists/scroll.blood:103`; `richtext/keyboard.blood`; tables `base/data_table_state.blood`, tree `tree_state.blood` +
`tree.blood`, editor `editor_update.blood`; the rest handle `v.key_at` in their `base/` file.
Example, checked: our open select keeps Home, End, Space and letters for the search field when there is one; Tab leaves,
Escape cancels, a held Enter chooses nothing (`dropdown.blood:172-205`); closed, Down/Enter/Space open on the chosen
item, Up too (`choices/select.blood:93-118`).

nsh reference (page:line of the Keyboard section):

| Page | Keys |
|---|---|
| select:428 | closed: Down/Up/Return/Space open (none chosen: Up last, others first), typeahead chooses. Open: Down/Up wrap over enabled, Home/End, PageUp/Down, Return, Space (not with search), typeahead resets after 1 s, Escape, Tab closes and moves |
| combobox:291 | as select, letters filter; Return toggles when `multiple`; Cmd/Ctrl+Return closes and confirms; Home/End stay in field |
| command:250 | type filters; Down/Up wrap; PageUp/Down; Return; Escape clears then cancels; Home/End, Space, typeahead only without field |
| emoji-picker:219 | grid: Down/Up same column; Left/Right only with empty query; PageUp/Down; Return; Escape clears then cancels |
| calendar:310 | arrows day/week, Home/End week, PageUp/Down month, +Shift year, Return/Space; month/year views :328 (page = 20 years) |
| date-picker:359 | Return opens/closes; Delete/Backspace clear while closed; Escape |
| time-field:148 | Left/Right segment, Up/Down step (wraps), digits, A/P, Backspace/Delete reset, Tab leaves at the ends |
| color-picker:288 | arrows 1 step, Shift+arrow or Page 10, Home/End ends; swatch Space/Return |
| slider:265 | arrows 1 step, Page a tenth of range (at least a step), Home/End; mirrored horizontally in RTL |
| number-input:190 | Up/Down 1, PageUp/Down 10 |
| radio:198 | Tab enters at checked; arrows move and check, skip disabled; Space |
| tabs:230 | Tab enters at selected; arrows move (by orientation), Home/End, Space/Return |
| toggle:215, toolbar:200 | one Tab stop; arrows wrap, Home/End, Space/Return; arrows press nothing |
| tree:235 | Down/Up wrap; Right expand/first child; Left collapse/parent; Home/End; Return; Space; typeahead |
| data-table:239 | arrows, Tab through cells, PageUp/Down, Home/End, Shift extends range, Enter activates, Escape clears then releases, copy shortcut |
| carousel:327 | Left/Right (Up/Down vertical), Home/End, Space/Return |
| plot:1375 | Left/Right rows, Home/End, Up/Down for cells, Escape clears hover |
| accordion:202 | each header a Tab stop; Space/Return |
| dialog:216 | first control focused; Tab cycles; `autofocus` off focuses nothing |

All mirror Left/Right in RTL. Also see `scroll.md` "Keyboard", `editor.md` "Keys", `overlay.md` "Dismissing",
`popover.md:87` (focus stays on open).

## 6. Screen readers and platforms: raw material

- Roles per file: grep `role: \.` in `base/<file>`; e.g. select `.Combobox` with popup `.Listbox`, `expanded`, `value`,
  `invalid`, `hint`, `described_by` (`base/select.blood:55-60`). Check each claim against that file's tests
  (`r.access(path)`). nsh's "Accessibility" sections say what a name and description should be.
- Only Linux's accessibility interface is checked, and only that controls have names (`README.md:91`,
  `checks/access.py`). No claim about speech on any platform. Say that once in the index.
- Files that branch on the platform (grep counts, read the branch before writing):
  - touch: most; heavy in emoji_picker, combobox, date_picker, data_table_state, scrollbar, sidebar, breadcrumb,
    selectable, tabs, nav_stack, editor, diff_view, toast. None in button, checkbox, radio, toggle, table, progress.
  - Mac keys/`os`: command, diff_*, dock, editor*, input, label, menu_bar, menu_panel, nav_stack, rich_editor,
    selectable, shortcut_input, shortcuts, tabs, terminal_state, text_blocks, time_field, title_bar.
  - terminal (`is_terminal`): checkbox, choice, divider, dock, editor_update, float, hover_card, loading, menu_bar,
    number_input, option_rows, radio, slider, status_line, switch, tooltip, tree.
  - reduced motion: carousel, chart, collapsible, data_table, diff_view, dock, drag, editor, emoji_picker, list, nav_stack,
    presence, progress, scroll_area, scrollbar, split_view, tabs, toast, tree and a few more.
- "Differs from nsh": start from each file's first lines ("changed") and its doc comments that name a difference; then
  walk nsh's Props and Events tables and name what we lack. No TSX, no classes: styles are `style.Style` values, parts are
  `*_style` options or `_with` functions.
- Platform status: link `README.md` "What works where"; do not repeat it per page.

## 7. Tests worth having

In the check (try each by breaking a page): a new `pub fn` view in `base/` with no page fails; a function on two pages
fails; an edited option default makes `--check` fail; a missing dark picture fails; a marker without end fails; a struct
on one line, multi-line signature, generic options and a `|` in a type all render.
In page samples (one per claim worth pinning, borrowed from the component's own tests): keys of the Keyboard table that
are easy to get wrong (Escape clears then cancels; arrows skip disabled; RTL swaps Left/Right with
`native.Env { rtl: true }`); a value the app refuses stays; `enabled: false` sends nothing; empty list, very long title,
overlay removed while open (focus returns).

## 8. Order of work (each lands alone)

1. Generator + check + `docs/elements/README.md` + 3 pages (button, select, table: plain, popup, parts). Check only
   enforces pages that exist at this step. Time the sample compile.
2. `scripts/pictures.py` and the pictures of those three; `srcset` in the link check.
3. Pages by gallery group, one commit per group: Basics, Choosing, Typing, Dates.
4. Layout, Navigation, Overlays.
5. Data, Charts, Documents, Desktop, Views.
6. Switch check 1 (every function has a page) to mandatory; link the index; note in `docs/dev/components.md` "Files"
   table that a new component needs a page.

Not possible or not verifiable here: pictures or behaviour of macOS, Windows, iOS, Android, web hosts (pictures are GTK
under X11 only, say so in the index); what a screen reader speaks; GitHub's rendering of `<picture>` (not checked);
touch on real devices.

## 9. Open points

- "A gallery entry": this plan reads it as "each docs page names a gallery page that calls it", not one gallery page per
  component (shortcut_input, scrollbar, selectable, sortable, stat have none of their own).
- Missing `///` on option fields: add them in `base/` (best, `blood show` gains too, but touches files others own) or
  write descriptions in the pages (they drift). Suggested: add them, comment-only commits, after the component packages.
- "About 65" matches nsh's set; ours comes to about 70 pages with this split.
- Languages: nsh has a Chinese mirror; the package asks for none.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **docs say every public name has a comment; many have none** (marginal, untrue claim). docs/README.md says guides are not written and 'the comments in the code are: every public name has one', and points to `blood show NAME`. base.alert and base.description_list, both main components, have no /// line, and a scan of base/ found 61 top-level `pub fn` without one (and many option structs). `blood show base.alert` therefore explains nothing. nsh has a reference page per element instead.
  nsh: website/elements/button.md:61. Ours: docs/README.md:61; base/alert.blood:22; base/description_list.blood:32.
