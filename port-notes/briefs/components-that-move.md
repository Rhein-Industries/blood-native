# Building plan: components that move (`components-that-move`)

Paths: `ours/` = `/tmp/claude-0/s/582132403189/scratchpad/read`, `nsh/` = `/tmp/claude-0/s/582132403189/scratchpad/nsh/src`.
`nsh/base` = `nsh/crates/nsh-base/src`, `nsh/core` = `nsh/crates/nsh-core/src`.
Read only, nothing compiled or run. "NOT VERIFIED" marks what I did not check.
Touches (from the package): `base/` (not editor*, rich_*, terminal*, text_*, selectable*), `packages/{dnd,surfaces,lists,tables}`.

Goal: components use the new motion and gestures instead of their own timers.

## 0. Read this first

- The read copy has no "core: motion": `native` has no `v.bind/enter/exit/follow/shared/value/on_frame`
  (grep for those functions found nothing). `ours/packages/animate` exists (pure model, no component uses it).
  What that package will give is described in `briefs/core-motion.md`; do not re-derive it here.
- About half of the list is already there. Check section 1 before writing code.

## 1. What we have, per feature

| Feature | State | Where |
|---|---|---|
| 1 popups come and go | DONE with a fixed motion; "app can change it" OPEN | `base/popup.blood` `open_popup` uses `stay`/`zooming`/`sliding` of `base/presence.blood` |
| 2 rows slide | tree, sortable, dock DONE; list, table, data_table OPEN | `base/tree.blood:285`, `base/sortable.blood:324`, `base/dock.blood:718,734` |
| 2 mark under tab follows | tabs DONE; general follow OPEN | `base/tabs.blood:325-343`, `packages/structure/tabs.blood:158-197` |
| 3 list in sheet hands finger over | core and model exist; sheet component does not use them | `native/touch.blood:589-648`, `packages/surfaces/sheet.blood` `takes_scroll` |
| 3 fling = one slide | nearest-slide rule only | `packages/scrolling/carousel.blood:120,178` |
| 3 pull to refresh | scroll_area DONE (own pull); list OPEN; host gesture exists unused | `base/scroll_area.blood`, `native/scrolls.blood` `View.on_pull` |
| 4 swipe back with progress | DONE | `native/back.blood`, `base/nav_stack.blood:27-31,54-59,110,264-304` |
| 4 header shrinks | DONE (large title) | `base/nav_stack.blood:348,412-477` |
| 4 header hides on scroll | OPEN | |
| 4 shared elements | OPEN (`.Shared` acts as fade) | `packages/structure/transitions.blood:53` |
| 5 drags carry any type | OPEN (two strings, kind and value) | `base/drag.blood`; unused generic `packages/appdata/drag.blood` |
| 5 looks while dragging | DONE as options (no `data-*` marks from drag) | `base/drag.blood` `DragOptions.away_style/preview_style`, `DropOptions.highlight`, `DropState` |
| 5 dragged row stays alive | DONE: sortable and list; table/tree/data_table NOT VERIFIED | `base/list.blood:300-307`; test `base/drag_tests.blood:554` |
| 5 finger drags after rest | core DONE; host side partial | `base/drag.blood:94`, `base/sortable.blood:344`, `native/gestures.blood:149` |
| 6 materials behind popups | style and wire exist; popups do not set them; no host shows them | `packages/style/effects.blood:27-41,113-115`, `look_builders.blood:6,149-151` |
| 7 one mechanism | OPEN: three exist | see 2.7 |

More "there already" facts:

- `ours/base/presence.blood`: `IN_MS` 180, `OUT_MS` 130, sheet `SLIDE_IN_MS` 280 / `SLIDE_OUT_MS` 200, zoom from 0.95,
  in-easing (0.16,1,0.3,1), out-easing (0.4,0,1,1), shade `0x00000080`. `stay(v,id,open,out_ms)` keeps a
  `placement.Presence` in `.Model(.Presence)`.
- Who uses `stay`/`popup_shows`: select (`select.blood:63`), combobox (`:129`), date_picker (`:223`), menu (`:150`),
  menu_panel (`:128,155,189,198`), context_menu (`:97`), menu_bar (`:142`), color_picker, emoji_picker, command,
  dialog (`:77`, has `.Zoom/.Fade/.Slide/.None`), alert_dialog (`:74`), sidebar (`:361`), shortcuts (`:59`).
- App-changeable motion exists only here: `ours/base/float.blood:19-27`
  `PopupMotion { enter=150, exit=100, opacity=0, scale=0.96, shift=4 }` for popover, hover_card, tooltip.
  `steps_of` (`:33`) gives none on a terminal; `FLOAT_LONGEST` 2000 (`:30`); `open_float` (`:87`) builds the transition.
- Tests that exist: `base/popover_tests.blood:193` (reduced motion), `base/select_tests.blood:134` (search narrows while leaving),
  `base/drag_tests.blood:154` (finger rests before drag).

## 2. What is open, and how nsh does it

### 2.1 Popup motion the app can change

nsh has no preset motion for popups: the app gives looks, and the popup's own transitions run between them.

- Props: `popupStartingClass/Style`, `popupEndingClass/Style` (tooltip: `startingClass`, `endingClass`)
  (`nsh/website/elements/popover.md:131-135,187-188`, `tooltip.md:83-84`, `hover-card.md:90-95`).
- Status Starting, Open, Ending. State looks win over the base look (`nsh/base/popup.rs`, StateLooks).
- Starting only if not reduced motion, not "at once", and a starting look exists. Without a look for a state, or with
  reduced motion, that state is skipped entirely and nothing extra is sent (`dropdown_presence.rs:307,320`).
- `FIRST_FRAME_MS` 50 (`popup.rs:229`); exit waits for the transition time, capped at 2 s (`popup.rs:233`).
- Ending: takes no presses (pointer-events none); keyboard focus returns to the trigger when the close STARTS; a press
  outside is not a second close attempt; reopening takes the same popup back (no `onClose`/`onOpen` pair);
  `onClose` fires when it is gone (`dropdown_presence.rs:245,273,289`).
- Exception: if the choice that closed a select moved focus elsewhere in `onChange`, reopening does not take it back
  (module doc of `dropdown_presence.rs`).
- A searchable list keeps its rows and query until gone (same module doc). Ours: tested, `select_tests.blood:134`.
- Return on the trigger during a menu's exit reopens the menu and chooses nothing (`popups.rs:569` and the next test).
- Phone sheets instead of popups: in 280 ms ease-out, out 200 ms ease-in, fade plus translate (`popup.rs:603-604`).
- Tooltip shown within 300 ms after another one went: no starting look (`tooltip.rs:118`, test `popups.rs:1552`).
- Menu constants, unchanged by this package: hold 400 ms (`menu.rs:75`), submenu open 120, close 300 (`menu.rs:87,91`), slop 10 (`:133`), preview linger 1 s (`:137`).

Form in our library (follow `float.blood`):

- Move `PopupMotion` next to `presence.blood` (all of base is one namespace) and add `motion: PopupMotion` to
  `PopupOptions` (`base/popup.blood`) and to the options of select, combobox, date_picker, menu, context_menu,
  menu_bar, color_picker, emoji_picker.
- The defaults must keep today's pictures: popups are 180/130, scale 0.95, no shift; floats are 150/100, 0.96, 4.
  Either a `PopupMotion.popup()` constructor with the old numbers or `Option<PopupMotion>` with `.None` = today.
- `PopupMotion { enter: 0, exit: 0 }` must mean no `stay` at all (matches nsh "without looks it goes at once").
- Reduced motion keeps winning over the option. A terminal keeps none.
- Only styles with `style.Transition` cross the byte stream; presence state stays in core.
- "An app's own starting and ending LOOK" (nsh's model) is a bigger step: `starting: Option<style.Style>`,
  `ending: Option<style.Style>` merged over the panel while the status says so. See question 1.

### 2.2 Rows of lists and tables slide

nsh behaviour (`nsh/core/core/list_motion.rs`, 207 lines; `nsh/website/docs/animation.md:873`):

- Only under a layout animation that the app asks for. Rows that are KEPT slide from where they showed
  (old frame plus the total scroll the list did meanwhile); new rows, and rows on a recycled cell, appear at once.
- No fade for coming or going rows.

Ours: `tree.blood:285` is the pattern: `o.animate && !env.reduced_motion && !dragging` then
`style.Transition { ms: 200.0, props: style.TRANSITION_FRAME }` on the row. Add `animate: bool = false` to
`ListOptions` (`base/list.blood:11-55`), table and data_table options, and put the same transition on row boxes.

Traps:

- A list row is keyed by cell reuse: `packages/rows/rows.blood:72-75` tags rows `row-${key}`, so a kept row keeps its
  node and the host eases its frame; a new row has no earlier frame. Good. Verify that `key_at` follows the app's key.
- The transition must be off while the list scrolls to keep its anchor (rows are placed absolutely, `put`,
  `list.blood:386-389`; a re-measure moves every row). Put it on only for the frames after the keys changed
  (keep "moving until now+200" in the model), never on measure-only passes.
- Data_table rows are positioned by `g.at(...)` (`data_table.blood` near `:520-580`); sorting is the visible case.

### 2.3 The mark under a tab as a general follow

nsh (`nsh/core/element/builder.rs:3136-3170`, `nsh/core/core/follow.rs`, 285 lines):

- `follow(target)`: the follower is absolute; along the parent's main axis it spans the target minus its own margins
  (vertical if the parent is a column); the cross axis comes from its own style. Placed after layout.
- A transition applies only when it moves from one target to ANOTHER. First placement, resize, shown again: at once.
  Target gone or `None`: only its style places it. Scroll views between are counted; it spans only the visible part.
- Default transition none (jump). Tabs and carousel use a spring, response 280 ms, damping ratio 0.85
  (`tabs.rs:19`, `carousel.rs:72`); reduced motion: none.

Ours: tabs compute it in the component (`structure.Indicator.follow/span`, `v.animate()` each frame).
When core: motion lands: `v.follow(key, target: Option<u64>, transition: Option<animate.Pace>)` (name from
`core-motion.md`; NOT built yet) replaces `tabs.blood:325-343`, and carousel dots / bottom_bar / pagination may use it.
Keep `indicator_spring()` numbers. Without core: motion there is nothing to do here.

### 2.4 Sheet: a list inside hands the finger over

nsh:

- Sheet pan has `pan_scroll_handoff`; Android also `sheet_scroll_handoff` with movable detents
  (`nsh/base/sheet.rs`, panel pan; `nsh/core/core/props.rs:1819-1827`).
- iOS rule: at the top of the list a drag down moves the sheet. Android: a drag up first grows the sheet to the largest
  detent, then scrolls; a drag down scrolls to the top, then lowers (`nsh/website/elements/sheet.md:79-103`).
- Release glides: inner moves while it can, the rest goes to the outer; turning back gives the outer back first
  (`nsh/core/scroll/handoff.rs`, header).
- Close if distance >= 0.3 x height or velocity >= 800 (`sheet.rs:171-172`, `menu.rs:1859-1860`);
  flick threshold 500 (`sheet.rs:167`); detent spring 320 ms, damping 0.9 (`:163-164`).
- Rubber band beyond the largest: pull [-600,-300,-150,-75,-30,0] gives [-41.9,-37.2,-30.3,-22.2,-12.3,0].
- Pan start dismisses the on-screen keyboard. A cancelled drag never closes.

Ours:

- `native/touch.blood:589-648` already does the handover for `pan_at` with `PanOptions.first = false`
  (`:43-46`): the inner scroll view goes first, the drag begins at its end and hands the finger back once it is where
  it began. No base component uses `pan_at` yet.
- `base/sheet.blood:184-265` (`edge_panel`) uses `WANTS_POINTER` on the overlay and `edge_drag`; scroll views in the
  body keep their fingers. Change to `v.pan_at(panel, PanOptions { way: .Any, first: false, ... })`, feed
  `surfaces.Sheet.drag_begin/drag_to/drag_end(speed)/drag_cancel` with `Pan.by` and `Pan.speed`.
- For "grow first, then scroll" (expands_first) `takes_scroll(view, by)` in `packages/surfaces/sheet.blood` says who
  gets it; `first: true` while `drag.at` is below the largest detent and the finger goes up gives the same.
  Tests of the model: `packages/surfaces/sheet_tests.blood:428-436`.
- A fling handed from list to sheet: `packages/scrolling/handoff.blood:57-110` (`Handoff.move_by/release`) is ported
  and unused. With `pan_at` it is probably not needed for drags. NOT VERIFIED.
- NOT VERIFIED: that GTK/iOS hosts deliver the moves while their own scroll view has the finger
  (`BN_OP_FINGER`, `bn_wire.h:46,991`). Win32 reads `BnTouch.ways` (`win32.c:1068`) and Android reads `n.leaves`
  (`Touch.java:158,313`).

### 2.5 Carousel: a fling goes one slide on

nsh: the track sets `disable_interval_momentum(true)` with snap offsets (`carousel.rs:977`), so one fling is one slide
(test `carousel.rs:524`). `EPSILON` 0.5 (`:54`), `RECENTER_MS` 600 (`:60`). A rest between snap points scrolls to a
slide, then DragEnd, then Change; a controlled carousel that refuses springs back (`carousel.rs` tests `:930-966`).

Ours: fingers scroll natively and "the nearest slide it is" (`scrolling/carousel.blood:178`); pointer drags use
`NUDGE` 10 (`:11,120`). Open: a short hard fling stays or goes back, a long one can pass several.

Options: (a) in `Carousel.land` with `how.touch`, clamp the target to the slide at drag start +-1 and use the
direction of the last movement; this still shows the host's glide first. (b) `pan_at` on the track and move it
ourselves (loses native scrolling). (c) a host "one snap per fling" flag: a wire change, not in this package.
Take (a); it needs `scroll_state`/`on_scrolling` (`native/scrolls.blood`) to know when the finger lifted.

### 2.6 Pull to refresh with the host's gesture

nsh: `refreshing`, `onRefresh`, optional `refreshIndicator { height }` plus `pullValue` (0 at rest, grows with the
pull; while refreshing the room is `height`) (`nsh/website/elements/list.md:129-132`,
`nsh/core/element/scrollable.rs:188-231`).

Ours: `scroll_area` has `refreshing: Option<bool>` with a core-driven pull from pointer events and over-scroll;
it does not call `View.on_pull`. `list` has nothing. Do: give `ListOptions` `refreshing`/`refresh_height` and use the
same parts; prefer `v.on_pull(key, far, msg)` where the host can do it (read its doc in `native/scrolls.blood`; it
relies on bounce). Hosts without bounce (desktop) keep the pointer pull. Never both at once.

### 2.7 One mechanism

Today: (A) `base/presence.blood` `stay` over `placement.Presence` (popups, dialogs, menus, sidebar);
(B) `base/float.blood` `PopupMotion` on `placement.Popover/HoverCard/Tooltip` lives (popover, hover card, tooltip);
(C) `packages/surfaces` own course for sheet drawer and toasts (`base/sheet.blood:216`, `toast.blood:319,361`).
`base/split_view.blood:148-257` is a fourth user of `placement.Presence`.

Reasonable target: one `PopupMotion` type and one `stay` for enter/exit looks everywhere; drag-driven sheets and
toast stacking keep their models. When core: motion lands, `v.enter/exit` (ghosts) replaces `stay` in one place.
Note `placement.Presence` and `surfaces.Presence` (`packages/surfaces/presence.blood`) look like duplicates;
NOT VERIFIED who uses the second.

nsh toast/sheet values to keep: unchanged from today; do not retune during the merge.

### 2.8 Pages

nsh (`nsh/website/elements/nav-stack.md:237,245-249,266-290`):

- `animation` "default | slide | fade | shared | none"; `popOnBack`, `popOnSwipe` default true.
- Shared elements: same key on both pages; in the release commit it starts at the old frame and moves to its own;
  default 300 ms ease in/out; scoped; the page's `onDismiss` comes as they land; on a back gesture it follows the
  finger (iOS; Android predictive back 14+).
- Header hide-on-scroll: `diffClamp(0, h)` of the scroll offset, optional snap: left partly shown when scrolling
  stops it settles to the nearer end in 200 ms; hides only after scrolling at least its height
  (`nsh/website/docs/animation.md:626-650`). Interpolations clamp, so over-pull keeps the end state.

Ours:

- Hide on scroll can be built now in `nav_stack`: keep `hidden: f64` in the model, add scroll delta, clamp to
  `0..h`, `translate` the header; snap with a 200 ms `TRANSITION_TRANSFORM` after scrolling rests
  (`on_scrolling`). Suggested: `NavPageOptions.hides_header: bool = false`. It costs a redraw per scroll step;
  `v.bind` later removes that.
- Shared elements need core: motion (`v.shared(key, name, bounds, resize, pace)`). Then `.Shared` in
  `transitions.blood:53` stays a fade of the pages and elements with a name move.

### 2.9 Drag and drop

nsh (`nsh/core/drag.rs`, `nsh/core/core/drag.rs`):

- Value: `DragValue` holds any type (`Arc<dyn Any>`), read back by `downcast_ref`; equality by identity
  (`drag.rs:24-52`). `canDrop` is asked once per drag and target. Event: `value`, `position` (in the target's border
  box, scrolling counted, transforms not), `size`.
- Slop 4.0, tick 16 ms (`core/drag.rs:88,92`), long press 500 (`input.rs:49`). Touch must rest 500 ms except on a
  desktop; moving earlier leaves the finger to scrolling. Only the first single finger; a second cancels a pending
  drag. Innermost source; disabled ones take no part (a disabled inner target lets the outer take).
- Events: DragEnter/Leave/Over; Over only when (target, position) changed; innermost wins, of unrelated ones the
  smaller area. Escape or touch cancel: DragLeave only. Marks `dragging` on source, `drag-over` on target
  (`core/drag.rs:95-97`). Edge autoscroll is instant, inverted lists are not autoscrolled.
- Keyboard and screen readers do not drag (`nsh/website/elements/drag-and-drop.md`). Ours does more; keep ours.

Ours:

- Any type: Blood has no `dyn Any` use here. Options: keep `(kind, value: str)` and say so (the app keys its own
  map by `value`); or make `draggable`/`drop_target` generic over `T: Storable`. The stored drag model is one
  `kept.Model` variant, so a generic value needs serialisation. Recommend keeping strings and deleting or joining
  `packages/appdata/drag.blood` (`Drag<T>`, `DragEvent<T>.is_upper_half/is_left_half` are useful: move those two
  helpers onto `DropEvent`).
- Dragged row alive: copy `list.blood:300-307` (`drag_path` then `set_kept`) into tree (if it virtualises) and
  data_table/table rows. NOT VERIFIED that those have draggable rows at all.
- Finger after rest: core asks with `leave_ways(id, .Any)`. Still needed in hosts: GTK and iOS show no handling of
  `BnTouch.leaves` (grep of `mobile/ios/*.m`, `desktop/host/gtk*.c` found none; web/js none). Host work belongs
  outside this package's "touches"; report it.

### 2.10 Materials

nsh: `popupMacos`/`popupWindows` backdrop options, e.g. `{material:"menu", blending:"behindWindow"}`, Windows
`{material:"blur"}` (`nsh/website/elements/menu.md:704` region); the material is not animated; types in
`nsh/core/effects.rs:1112-1298`.

Ours: `Style.mac_material(MacMaterial{kind: .Menu, behind_window: true})`, `Style.material(.Regular)`,
`Effects.blur_behind_window` are on the wire. Popups take the app's `style`, so an app can set them today if the
popup merges `style` onto the panel (check `open_popup`). Only worth doing: give menus/popovers a
`material: Option<style.MacMaterial> = .None`, or just document it. No host draws them: nothing to see.

## 3. Tests worth having

nsh (input, expected):

- `dropdown_presence.rs:231` open select: first frame has starting look (opacity 0), after 50 ms opacity 1.
- `dropdown_presence.rs:245` choose an option: still there at 100 ms, opacity 0, inert; gone by 250 ms; then `close`.
- `dropdown_presence.rs:273` Escape then press elsewhere during exit: one close, no extra open change.
- `dropdown_presence.rs:289` open, close, open within the exit: stays, opacity 1, no `close` in the log.
- `dropdown_presence.rs:307` reduced motion: opacity 1 at once, gone in the closing turn.
- `dropdown_presence.rs:320` no looks: gone in the closing turn, no style sent.
- `popups.rs:569` menu Escape then Enter during exit: nothing chosen.
- `popups.rs:1552` second tooltip inside grace: no starting look.
- `tabs.rs:661` select Three: only the mark moves, spring 280/0.85. `:689` resize 390 to 300: at once, no layout
  animation. `:718` column with margins: inside them. `:731` reduced motion: jumps. `:765` none selected: hidden,
  then shows at once. `:805` tab growing as selected: animated once.
- `carousel.rs:524` snap one per fling. `:536` scroll to 200: dragStart, dragEnd, index 1, animated scroll to 300.
  `:948` refused swipe springs back; `:966` at once with reduced motion.
- `sheet.rs:125` drag on a blocking control inside: sheet still. `:140` 20 pt drag: no close request.
  `:157` cancelled drag past threshold: no close. `:219` refused close: returns.
- `core/tests/drag.rs:202` finger swipe: no drag; held 600 ms: drags; desktop: at once. `:237` Escape and cancel:
  leave only. `:269` disabled. `:296` target gone mid-drag: outer gets drop. `:312` source gone ends it.
  `:804` a list row dragged out of the window keeps its cell.
- `tests/base/drag_and_drop.rs:182` hold near the edge of a scroll view: scrolls to the end, drop lands there.

Ours to write (rig: `Rig.wait(ms)` runs frames every 16 ms, `packages/rig/rig.blood:156`):

- Per popup component: custom motion exit 400: present at 300, gone at 450; `enter=exit=0`: gone in the same turn.
- Popup removed by the app (owner not drawn) while it leaves: no leftover overlay, focus sane.
- Reopen during exit for select, menu, date picker.
- List with `animate`: insert at top gives kept rows a transition, new row none; scrolling gives none; reduced none.
- List with 100 000 rows: reorder all with `animate` does not keep every row alive.
- Right-to-left: sheet from the side, header translate, carousel fling direction mirrored (`slides.mirrored`).
- Sheet with list: finger down at list top moves sheet; scrolled list moves list; turning back returns to the list;
  second finger; sheet closed by the app mid-drag (no stuck pan, `.Cancel` delivered); list shorter than the sheet.
- Carousel: hard fling of 30 pt goes one on; fling of 5 slides' length still one; at the ends without loop.
- Refresh: app never clears `refreshing`; list shorter than the view; empty list.
- Header hide: content shorter than header + view; jump to top by code shows it again.

## 4. Order of work (each lands alone)

Without core: motion:

1. `PopupMotion` option on all popup components, defaults unchanged (2.1, part of 2.7).
2. `animate` on list, table, data_table rows (2.2).
3. Sheet on `pan_at` with scroll handover (2.4). Largest and riskiest.
4. Carousel one slide per fling (2.5).
5. List pull to refresh, `on_pull` where possible (2.6).
6. Header hides on scroll (2.8).
7. Drag: keep-alive in table/tree, helpers from appdata, delete the unused generic (2.9).
8. Material option or docs (2.10).

After core: motion:

9. Follow for tabs (and others) (2.3).
10. Shared elements in nav_stack (2.8).
11. Replace `stay` with core enter/exit ghosts; scroll-bound header without redraw.

## 5. Not possible or not verifiable on this Linux machine

- Pictures: the package waits for "motion on linux, windows, terminal". Until then the rig shows styles and
  transitions, not movement.
- Finger behaviour (rest, handover, fling, pull, swipe back) needs a touch host: rig only here. Real Android/iOS
  behaviour cannot be checked; GTK touch needs a touch screen or injected events (NOT VERIFIED).
- macOS/iOS/Windows materials: nothing draws them anywhere yet.
- nsh's `transitionShader` for pages (350 ms) needs shaders: not possible, leave out.
- Terminal: no motion (`float.blood:33`); check only that nothing waits for it.

## 6. Questions and contradictions for the builder

1. nsh motion is app-styled looks (any property); ours is `PopupMotion` numbers. Is the number set enough?
2. Popup defaults: 180/130/0.95 (presence) or 150/100/0.96/4 (float)? nsh has no default motion for popovers at all
   without looks; ours moves by default. Keep ours.
3. Package text says "a fling goes one slide on"; our carousel comment says "the nearest slide it is". Change it for
   touch always, or only when `looping`? nsh: always.
4. "Drags carry any type": strings, or generic `T: Storable`? Decide before touching `base/drag.blood`.
5. nsh asks `canDrop` once per drag and target; ours recomputes `takes` on every draw. Differs if the answer depends
   on state that changes mid-drag.
6. "The host's gesture" for pull: replace `scroll_area`'s core pull too, or only add it to list?
7. Rows: nsh has no fade for coming and going rows; the audit asked for one. Follow nsh (no fade)?
8. Do steps 1-8 land now, with 9-11 waiting for core: motion, or does the whole package wait?
