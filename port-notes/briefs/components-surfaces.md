# Build plan: components: surfaces (slug components-surfaces)

Paths starting `base/`, `packages/`, `native/`, `desktop/` are our tree (the `read` copy). Paths starting `nsh:` are
relative to `nsh/src`; `nsh-base/` there means `crates/nsh-base/src/`. Nothing was compiled or run.
"(unverified)" marks what was inferred, not read.

## 0. Read this first

- The audit is older than the code. Seven things it lists are done or nearly done (section 1). Do not rebuild them.
- Apps store no closures; `draw` runs twice per event. New things follow the neighbors: options struct,
  `send` last, `body: (mut native.View<Msg>, Part) -> ()` for app content (as `base/dock.blood:93`).
- Base is one flat namespace: prefix private names and test types with the component's name.
- Adding a variant to an enum apps match (`PopupEvent`, `DockPart`, `ResizableEvent`) breaks exhaustive matches.
  Prefer a new enum or an opt-in option (as `own_tabs` does, `base/dock.blood:30`).

## 1. What exists, and what is already done

### Done (check the test, then tick it off)

- Toggle group inside a toolbar joins its arrows: `base/toggle.blood:128` (`is_in_bar`, role `.Group`, no keys of its
  own), `base/toolbar.blood:51,61,67`; test `base/toolbar_tests.blood:145`. nsh: `nsh-base/toolbar.rs` module doc.
- Own views at a page header's start and for the title: `nav_page_slots`, `NavSlot {Start, Title, End}`
  (`base/nav_stack.blood:371,396`); test `base/nav_stack_tests.blood:442`. nsh `headerLeft` replaces the back button;
  ours: `back: false` plus `.Start`.
- See-through header over the content, ground coming with scroll: `NavPageOptions.floats`
  (`base/nav_stack.blood:361,421-425`); same test. Matches `nsh:website/docs/navigation.md:245`
  (`headerBackgroundOnScroll`). Ours fades over 8 pt of the page's own scroll view. nsh follows the largest visible
  scroll view starting at the top; with `scroll: false` ours never gets a ground (minor, leave).
- Bottom bar that leaves on pushed pages: declare `bottom_bar` inside the first page (`base/bottom_bar.blood:1-5`).
  nsh's `hidesBottomBarWhenPushed` is for the system tab bar only. Gap left: a test that pushes a page over it.
- Current page on links: `LinkOptions.current` (`base/link.blood:20,93`); also pagination, breadcrumb.
- Back, status bar, orientation declared by a page: `View.on_back`, `View.back_at` (`native/back.blood:32,39`),
  `View.status_bar` (`native/ask.blood:56`), `View.orientations` (`native/ask.blood:73`), reset on each draw
  (`native/memory.blood:168`), sent as `.StatusBar`/`.Orientations` (`native/event.blood:302,304`).
  The last declaration wins per value. A covered page that is kept still declares, so a top page that says nothing
  inherits it. nsh: "the one under it applies again" (`nsh:website/elements/nav-stack.md:251`). `nav_stack` also has
  `pop_on_back` (`base/nav_stack.blood:49`). Gap left: one test of status bar and orientations across push and pop.
- Drawer (not sheet, not dialog) tells the attempt and the reason: `surfaces.Event.Cancel` then
  `OpenChange {open, reason}` through `drawer(.., send)` (`base/sheet.blood:129`, `packages/surfaces/presence.blood:7,31`).
- Vertical carousel: `CarouselOptions.axis` (`base/carousel.blood:28-29`). Only `carousel_tests.blood:258` turns it on.
- Toast motion and duration: `ToasterOptions.motion`, `.duration`, `.limit` (`base/toast.blood:106`).
- Finger takes a tab after a hold while a swipe scrolls: done when all tabs fit (`base/dock.blood:566`,
  `HOLD` 400 ms `packages/docks/drop.blood:11`, `base/dock_tests.blood:952`). Not when the bar overflows.
- Dock drawer takes the focus and gives it back (`base/dock.blood:447`), hides what is behind from readers, Escape and
  backdrop close it (`base/dock_tests.blood:515,579`). Drop line and drag chip exist, unstyleable (`dock.blood:724`).

### Partial or open (section 2)

accordion/collapsible, tabs, dock looks and drawer insets, dialog and sheet attempts, undimmed height, handle and
footer looks, toast content/pull/announce, popover spot, floating motion styles, tooltip on disabled, link looks,
resize handle, stack-in-column test, carousel parts and drag events, scrollbar name.

## 2. How nsh behaves, per open feature

### 2.1 Accordion and collapsible

Ours: `AccordionSection {id,title,icon,note,enabled,label}`, `AccordionOptions {variant,multiple,unfold,enabled,
level=3,label,style}`, `accordion(.., body)` (`base/accordion.blood:8,30,44`); `Unfold {animated, spring, keep=false}`,
`reveal`, `collapsible(v,key,title,open,send,o,body)` (`base/collapsible.blood:6,14,27,52`). A closed kept body is
`display: none` and hidden (`tucked_away`, `base/tabs.blood:157`).

- Value: a press on an open item removes it; on a closed one appends it (multiple) or replaces the list
  (`nsh-base/accordion.rs:139-147`). A disabled item still shows what the value says
  (`nsh:website/elements/accordion.md`, "Disabled").
- No arrow keys between triggers; each is a Tab stop (test `nsh-base/../tests/base/accordion.rs:305`).
- Keeping: accordion `keepMounted` default false; without it content leaves "and comes back as it was"
  (accordion.md, AccordionPanel table). Collapsible content "is made once and kept while collapsed", so text and
  scroll survive (`nsh:website/elements/collapsible.md:92`).
- Ours without `keep`: nodes that are not declared are forgotten by `Memory.settle` (`native/memory.blood:325-360`):
  scroll positions, component models, selections go. Typed text is app state and survives.
- Reveal: spring 180 ms response, critically damped (`collapsible.rs:23`); leaving content waits for the spring run,
  fallback 1000 ms, clamp 10000 ms (`collapsible.rs:108-122`).
- Header: the app composes heading, trigger and extra controls (badge, switch, action); `level` default 3
  (`accordion.rs:161-164`); trigger has `expandedStyle` plus active/hover/focus/disabled styles; item and panel are
  styled separately (accordion.md Parts table).

### 2.2 Tabs

Ours: `Tab {id,title,icon,badge,enabled,label,fixed}`, `TabsOptions` with one `style`
(`base/tabs.blood:9,32`), private `tab_draw`/`tabs_mark`/`tab_look` (:445,606,618).

- Any content in a tab: `children` (`nsh-base/tabs.rs:56`).
- `accessibilityDescription`, read after the name (`tabs.rs:47,92`). `native.Access.description` exists
  (`native/node.blood:284`).
- `selected_style` per tab (`tabs.rs:40`); list `indicator_class`/`indicator_style`, no indicator with neither
  (`tabs.rs:121`). Indicator sits behind the tabs, spans the selected tab inside its margins, hidden when none,
  spring 280 ms damping 0.85 (`tabs.rs:19`), jumps with reduced motion; a resize moves it at once
  (tests `tests/base/tabs.rs:644,689,718,731,765`).
- Looks in the docs: underline `bottom-0 h-0.5`; pill `inset-y-1`, rounded, `bg-background shadow-sm`
  (`nsh:website/elements/tabs.md:172-182`).
- `hit_slop` per side or one number (`tabs.rs:53`). Core has it: `View.press_area(key, layout.Sides)`
  (`native/gestures.blood:131`, `native/node.blood:439-441`).

### 2.3 Dock

Ours: `DockOptions` (`base/dock.blood:30`), `DockPart {Panel,Prefix,Toolbar,Header,Empty,Tab}` (:58), looks are fixed
in `dock_bar`, `dock_tab`, `dock_handle`, `dock_surface` (:515), `dock_drag` (:724).

- Style slots in nsh: group, tab bar, tab (`selected:`), content, drop indicator, handle line (1 pt, full length),
  handle thumb (upright, turned a quarter on a horizontal line), dock frame, drawer, sheet, backdrop
  (`nsh:website/elements/dock.md`, Props and Parts tables, around lines 390-450).
- App content: drop indicator inside (`group`, `side`; not over a tab bar), drag preview (`tab`), handle (split
  handles only, redrawn on state change).
- Drop zones (to keep, already ported in `packages/docks/drop.blood`): outer 35% of each side splits; middle joins;
  over a tab bar a 2 pt insertion line in `ring` color, no tint.
- Events: `onLayoutChange`, `onPanelActiveChange`, `onPanelRemove`, `onZoomChange(panel|null)`,
  `onDockOpenChange {placement, open}` (also on presentation switch; an area compact from the start reports each
  layout-open dock hidden), `onPanelDropOutside`.
- Ours: user opens/closes arrive as `Edit.DockOpen`/`Edit.Present` (`packages/docks/live.blood:6-25`); zoom and
  app-made changes are the app's own calls (`Area.zoom`, `packages/docks/area.blood:343`);
  `Area.changes(before)` gives `Shown/Hidden/Removed/Added` (`area.blood:366-377`). Only "it became compact or full"
  cannot be heard (`base.dock_compact` can be polled).
- Compact (< 600 pt of the area's width): side docks are drawers as wide as the dock, bottom dock a sheet, one at a
  time, slide 200 ms in ours (`live.blood:45`). Insets and keyboard: drawer and backdrop keep the area's edges; bottom
  edge is `max(area inset, keyboard_lift)`; a lifted bottom sheet is capped at window height minus top inset minus
  lift (`nsh-base/dock/compact.rs:205-260`, `popup.rs:592-600`; `keyboard_lift = max(0, keyboard - safe bottom)`).
  Ours: `base/dock.blood` and `packages/docks/arrange.blood` read no insets at all.
- Ours may let Tab reach the center behind the drawer: it is hidden from readers but still declared and focusable
  (`dock.blood:677-690`). nsh's drawer is an overlay with a focus scope. (unverified: write the test first)
- Finger on an overflowing bar: nsh scrolls on swipe and drags after long press (dock.md:351). Ours drops the grip
  (`dock.blood:566`) because a node that wants the pointer stops the scroll. Needs the hosts to hand a held touch
  over (for-others: "(dnd) Hosts: hand a touch over to a draggable after a long press inside a scroll view").

### 2.4 Dialog, sheet, drawer

Ours: `base/dialog.blood:16,53` sends `close` only when `dismissable && open` (:67,92); `base/sheet.blood:6,37` `sheet`
collects surfaces events and drops `.Cancel`; `DrawerOptions` (:93).

- `onCancel`: the user tried to close (Escape, back, backdrop, swipe) whether or not a flag let it close
  (`nsh:website/elements/dialog.md`, Props table; `nsh-base/sheet.rs:140-160`). It comes before `OpenChange`.
  Reasons: `cancel`, `backdropPress`, `swipe`. Recipe "ask first": all close flags off, listen to cancel.
  `backdrop press and escape keep emitting cancel while it stays open` (`tests/base/sheet.rs:2269`); once while
  closing (:2199). Models already do this (`packages/surfaces/dialog.blood:112`, `sheet.blood:120-124`).
- `largestUndimmedDetent`: "up to this detent, what is behind the sheet stays undimmed and takes touches"
  (dialog.md Props; iOS system sheets only). Ours: `largest_undimmed` in `packages/surfaces/dialog.blood:45,144`
  only; `surfaces.SheetOptions` (`sheet.blood:6`), which `drawer` uses, has no such field.
- Sheet parts: `grabber_class/style/content`, `footer`, `footer_class/style` (`sheet.rs:95-121`). The grabber looks
  like nothing until styled; content is drawn inside it and a press still cycles; the footer is pinned at the bottom
  of the visible part at every detent (tests `tests/base/sheet.rs:1622,1854`).
- Constants for reference (check ours in `packages/surfaces/sheet.blood`, not compared here): detent spring 320 ms,
  damping 0.9, flick 500, close velocity 800, close share 0.3 (`sheet.rs:163-172`); overdrag table
  `PULL [-600,-300,-150,-75,-30,0]` to `STRETCH [-41.9,-37.2,-30.3,-22.2,-12.3,0]` (:179-180).

### 2.5 Toast

Ours: `ToasterOptions {position,swipe,limit,duration,close_on_escape,close_button,width,margin,motion,style}`,
`ToastClosed {id,action}`, `toaster(.., send: (ToastClosed) -> Msg)` (`base/toast.blood:106,132,141`); only `.Closed`
is forwarded (:176); `toast_card` draws title/text/progress/action/close (:312). The model has `threshold=50`,
`toward`, and events `Announce {text,urgent}`, `ExpandedChange` (`packages/surfaces/toaster.blood:46,74-80,445-448`).

- Content is the app's (`children`); swipe direction default right, `null` = none; threshold 50 pt
  (`nsh-base/toast/root.rs:38-66`). Claims the pointer after 10 pt along the direction (main > cross); release past
  threshold or faster than 500 pt/s dismisses (`root.rs:12,15,244`); settle 200 ms (:17).
- Motion defaults 400 in, 200 out, peek 14, gap 14, scale step 0.05, 3 visible (`toast/manager.rs:44-52`).
- Announce: the label is read once after it appears; a toast re-mounted with the same label in one update is not
  read again (`root.rs:105,165,183`). Role default alert (`root.rs:277`). Tests `tests/base/toast.rs:121,145,156,168,178`.
- Stack: Escape takes the newest (not the back button: `tests/base/toast.rs:221,237`);
  `onExpandedChange` (`toast/stack.rs:69`).
- Ours today: urgent toasts have role `.Alert`, others `.Status` (`base/toast.blood:262`). The GTK host announces an
  alert when it appears but not a new status (`desktop/host/gtk_access.c:163-193`), and its command switch has no
  `BN_OP_ANNOUNCE` (`desktop/host/gtk.c:566-626`, falls to `default`). Android, AppKit, Windows and iOS handle it.
  So a non-urgent toast is silent on Linux, and naively sending `.Announce` would read urgent ones twice elsewhere.

### 2.6 Popover, tooltip, hover card, link

Ours: `PopupEvent {Change, Tried, Shown, Gone}` and `PopupMotion {enter 150, exit 100, opacity 0, scale 0.96, shift 4}`
(`base/float.blood:6,19`); `open_float` reads `v.spot_of` (:91). `placement.Placed {frame, side, available}`
(`packages/placement/place.blood:50`). Options: `base/popover.blood:5`, `tooltip.blood:6`, `hover_card.blood:6`.

- Position event: placement, bounds, available size, on popover and hover card (`nsh-base/popover.rs:118,251-253`,
  `hover_card.rs:117,309`). Docs example limits a list's max height to `available.height`. Tooltip has none.
  The popup id is internal, so an app cannot call `v.spot_of` for it today.
- Whole styles for coming and going: `starting_class/style` (first frame, animates from) and `ending_class/style`
  (animates to, then leaves) on popover, tooltip (`tooltip.rs:65-72`) and hover card. No looks: goes at once
  (`tests/base/popups.rs:206,224,242,270`).
- Tooltip defaults: top, offset 4, margin 4, delay 500 (`tooltip.rs:39-56`); ours match (`HINT_DELAY` 500,
  `packages/placement/hint.blood:8`). `disabled` = never shows (tooltip.md:107).
- Tooltip on a disabled control: the audit says nsh shows it (its trigger is a wrapper view around the button). In
  our core a node that is `DISABLED` is never `hovered` (`native/memory.blood:346-348`), and `open_tooltip` only adds
  `WANTS_HOVER` to the named node (`base/tooltip.blood:73`). So it fails in the core and rig, not only in GTK.
  GTK also makes a disabled widget insensitive (`desktop/host/gtk.c` or neighbors, `gtk_input.c:147-160`; unverified
  whether motion still arrives).
- Link: states come from `hover`/`active`/`focus-visible`/`disabled` styles; visited is the app's own
  (`nsh:website/elements/link.md`); `hit_slop` per side (`nsh-base/link.rs:65`). Ours `LinkOptions`
  (`base/link.blood:14`): one `slop`, fixed hover/press/disabled looks.

### 2.7 Resize handle and a stack inside a column

Ours: `Grip`, private `PaneHandle`, `pull_of`, `pane_handle` (`base/divider.blood:7,19,44,71`), used by
`resizable.blood` and `split_view.blood:360,366`. `panes.HANDLE_PAD` 4, `TOUCH_SLOP` 10, `STEP` 10
(`packages/panes/handle.blood:7,11,13`). Line 1 pt, 3 when lit.

- A handle of its own, for an app's layout: props `axis`, `edge` (`Leading`/`Trailing`, or straddling), `disabled`,
  `accessibility_label`, thumb class/style, children (`resize_handle.rs:89,402,459`). Padding 4, line 1, touch slop
  10 across the axis off desktop (:14-20). Band 9 wide straddling, 5 at an edge; thumb centered, turned on a
  horizontal line (:523,538).
- States `Idle, Hovered, Pressed, Dragging` (:28); Pressed on grant, Dragging after the first non-zero move.
  Events `DragStart`, `DragMove(offset)`, `DragEnd(offset)`, `StateChange(state)` only on change (:435-439).
  Disabled mid-drag ends with the last offset (test `tests/base/resizable.rs:1047`). Test `:560` reports the drag of
  the edge it hugs. Disabled: no hover, out of Tab order (:1189,1366).
- Own content and looks: `renderHandle(index, axis, state)`, `handleClass`, `thumbClass`
  (`nsh:website/elements/resizable.md`, about 115-175).
- Split view: each of sidebar/content/detail "is a NavStack" (`nsh-base/split_view.rs:395`). Ours never tried
  together. A column keeps its pages across narrow and wide (`tests/base/split_view.rs:302`).

### 2.8 Carousel and scrollbar

Ours: `carousel(v,key,count,index,send,o,slide)` with `arrows`, `dots` (`base/carousel.blood:63`); arrows and dots are
drawn by us. `scrollbar(v,key,of,o)` is `hidden: true` to readers (`base/scrollbar.blood:19,63,125`).

- nsh parts, all app-drawn: content, item (own size and label), previous, next, pagination (with indicator class:
  spring 280/0.85 across items), pagination item (any child: dot, thumbnail, number; `selected_style`; index past the
  end is disabled) (`nsh:website/elements/carousel.md`, about 160-225).
- Events: `Change(index)`, `DragStart` (user drags content: finger or touchpad), `DragEnd` (comes to rest), `Focus`,
  `Blur` (focus enters or leaves the whole carousel; moves inside report nothing)
  (`nsh-base/carousel.rs:1059-1079`, emit at 660,691). Mouse wheel reports no drag. A scroll the app's `index` caused
  reports nothing. Test `tests/base/carousel.rs:536` (change between start and end), :632, :653.
- "Sizes": slide basis per item (`basis-1/3`, `85%`); ours `per_view`, `gap`, `peek`, `slide_style`. No per-slide size.
- Vertical: Up/Down keys, slides sized by height; test :1083.
- Scrollbar `accessibilityLabel` (`nsh-base/scrollbar.rs:185`).
- "Beside a text area": nsh bars can follow a multiline input (`tests/base/scrollbar.rs:772`). Ours: the audit says
  the core does not learn the scroll of a native field (unverified; a core/host matter).

## 3. The form in our library (suggestions)

1. **Accordion** (`base/accordion.blood`): add beside `accordion` a parts form like `open_toggles`
   (`base/toggle.blood` `Toggles`): `open_accordion(v,key,sections,open,o) -> Accordion`, `open_header(v,i)` /
   `close_header`, `open_body(v,i)`, `close(v) -> Option<Vec<str>>`. Or smaller: `AccordionOptions { own_header: bool }`
   with `body: (mut native.View<Msg>, AccordionPart)` where `AccordionPart { Header(str), Action(str), Body(str) }`
   (changes the signature; prefer the first). Looks: `heading_style, trigger_style, open_style, body_style: style.Style`,
   merged with `.with`. Keep the heading/trigger roles ours.
2. **Keeping closed content**: flip `Unfold.keep` to default `true` (nsh keeps state; a closed body is then built on
   every draw), `keep: false` for heavy ones. Check `accordion_tests.blood` for tests that assume false.
3. **Tabs** (`base/tabs.blood`): `Tab.description: str`; `TabsOptions { tab_style, selected_style, mark_style:
   style.Style, slop: layout.Sides, own_tabs: bool }`; `tabs_with(v,key,tabs,selected,o,send, body: (mut View, TabsPart))`
   with `TabsPart { Tab { id: str, selected: bool } }`, same shape as `DockPart.Tab`. Apply slop with `press_area`.
4. **Dock**: `DockOptions { group_style, bar_style, tab_style, selected_style, content_style, drop_style, line_style,
   handle_style, side_style, drawer_style, backdrop_style, own_preview, own_drop, own_handle: bool }` and
   `DockPart.{Preview(str), Drop { group: u64, side: Option<placement.Side> }, Handle { state }}` behind those flags.
   Events: an `Edit.Compact(bool)` would break matches, so document `dock_compact` + `Area.changes` instead
   (question 4). Insets: pass `env.insets` into `docks.Room` and shrink the drawer
   and sheet frames in `packages/docks/arrange.blood` (test there, pure).
5. **Attempts**: `DialogOptions<Msg>.tried: Option<Msg>` and `SheetOptions<Msg>.tried: Option<Msg>`, or
   `(Reason) -> Msg` as `tried_with`; send it whenever `gone` is true, before `close`. Includes the cross when
   `dismissable` is off. In the drawer nothing changes.
6. **Undimmed**: `surfaces.SheetOptions.largest_undimmed: Option<Detent>` (copy `Dialog.is_dimming`), mirrored in
   `DrawerOptions`. In `edge_panel`, while not dimming: overlay without `MODAL`, shade with `NO_POINTER` and clear,
   no focus taking.
7. **Handle and footer**: `DrawerOptions { grabber_style, footer_style, own_grabber }`; `drawer_footer` exists
   (`base/sheet.blood:152`); the node with Slider role and keys (`edge_grabber`, :292) stays ours, only its child drawn
   by the app.
8. **Toast**: `ToastContent` must stay plain data in the list, so own content is drawn by a
   `toaster_with(.., o, send, body: (mut View, str /*id*/))` with `o.own: Set` or a `ToastContent.own: bool`; keep
   `label` for readers (`title` doubles as label). `ToasterOptions { toward: Option<surfaces.Toward>, threshold: f64 }`
   (None = from anchor). Announce: in the event loop at `toast.blood:176`, `v.ask(.Announce { text, assertive: urgent })`
   (`native/view.blood:361`); see question 1. `ExpandedChange`: a new `toaster_with` argument or skip (not listed).
9. **Spot**: options hold no closures. Either a second send:
   `popover_placed(.., send: (placement.Placed) -> Msg)` or a `View.popover_spot(key) -> Option<native.Spot>` helper
   that computes the float's id as `open_float` does. The helper is simpler, costs one function, and no new event.
10. **Motion looks**: add to the popup options
    `starting_style, ending_style: style.Style` applied in `open_float` while `.Starting` / `.Ending`, over the numbers.
    Only transitionable props move.
11. **Disabled tooltip**: simplest is a wrapper: `tooltip_box` around the control (the wrapper takes the hover). First
    test that the parent gets `hovered` while the child is disabled (unverified). Otherwise a core change in
    `Memory.settle` (keep hover for disabled nodes) plus hosts; then check button looks do not light up.
12. **Link**: `LinkOptions { hover_style, pressed_style, disabled_style, current_style, sides: layout.Sides }`.
13. **Resize handle**: make public `resize_handle(v,key,send: (ResizeHandleEvent) -> Msg, o)` in `divider.blood` with
    `ResizeHandleOptions { axis, edge: Option<HandleEdge>, enabled, label, grip, line_style, own }` and
    `ResizeHandleEvent { DragStart, Drag(f64), DragEnd(f64) }`, plus `resize_handle_with(.., body: (mut View, state))`.
    Reuse `pull_of` (distance from the press) and keep handle and line nodes separate as `pane_handle` does (the node
    stays put while held). `resizable`: `ResizableOptions.own_handle` + body part for index and state.
14. **Carousel**: `CarouselOptions { own_dots, own_arrows }` with `carousel_with(.., part: (mut View, CarouselPart))`
    (`CarouselPart { Previous, Next, Dot { index, current } }`) keeping our press nodes and roles; events as
    `carousel_with` `send: (CarouselEvent) -> Msg` (`Change(u64), DragStart, DragEnd, Focus, Blur`), keeping
    `carousel` as is. Drag events: pointer drag in ours is `m.press/drag_to/release` (`carousel.blood`); touch scrolls
    natively, so "start" needs the first `.Scroll` not asked for by us, "end" the model's rest (unverified, look at
    `packages/scrolling/carousel.blood:138-180`).
15. **Scrollbar**: `ScrollbarOptions.label: str`; when set, access `role` for a scroll bar (check the role list in
    `native/node.blood`), range from the track, and drop `hidden: true`.

Nothing here needs new wire bytes except what the host fix for GTK announce and the touch hand-over need; all else is
nodes, styles and existing commands (`.Announce` is wire command 38, `native/wire.blood:743,766`).

## 4. Tests worth having

nsh's own (file:line, input, expected):
- accordion.rs:183 (`tests/base/`) press second while first open (single): value is only the second; press again: empty.
- accordion.rs:331 kept content, item closed: in the tree, out of sight, focus order and readers.
- accordion.rs:361 not kept: content is made when opened.
- collapsible.rs:399 open again while closing: same content stays, no remake.
- collapsible.rs:511 closing: hidden from readers and pointer at once, not after the motion.
- tabs.rs:317 description reaches readers; :352 a tab outside a list is its own stop.
- tabs.rs:765 nothing selected: mark hidden, then shows at once (no spring); :833 mark not read, takes no press.
- dock.rs:870 drawer on its way out leaves Escape to what is under it.
- dock.rs:1047 lock during a drag: cancel, no drop outside; :1156 same for zoom.
- dock.rs:1390 compact from the start, then widen and narrow: each dock's hidden/shown reported.
- sheet.rs:204 close permission changes while open: content kept, swipe stops; :219 app declines: sheet returns.
- sheet.rs:2199 backdrop press and Escape while closing: one cancel; :2269 stays open: a cancel each time.
- sheet.rs:869,930 keyboard up: sheet above it, below the status bar.
- toast.rs:168 two toasts, same label, no status: each announced; :221 Escape takes newest, then goes to the app.
- popups.rs:286 popover reports the side it went on; :224 stays with ending look until exit ran; :242 reopen takes
  it back.
- popups.rs:1641 disable an open tooltip: closes and ignores hover.
- resizable.rs:1047 disable mid-drag: drag ends once, later moves ignored.
- carousel.rs:536 swipe: DragStart, Change, DragEnd; :1055 focused next turns disabled: focus to the carousel;
  :1148 a slide removed: settles with no scroll between.
- split_view.rs:302 a column keeps pages and state across narrow and wide.
- scrollbar.rs:318 phone: tap on the track passes through; :409 hidden bar takes no touches.

Attacks to add:
- Accordion: 1000 sections kept closed (draw time); section removed while its body has the focus; own header with a
  button inside: its press must not toggle.
- Tabs own content: empty body (tab keeps a touch size and a name from `title`); huge body (clipped, max 220 wide);
  right to left mirrors slop sides.
- Dock: drawer open, then keyboard inset 300 on a 500 pt window; all docks removed while the drawer is open;
  Tab 20 times with a drawer open: never leaves it; panel closed while its drag preview shows.
- Attempt: dialog removed in the same update as the press; two Escapes before the app answers.
- Undimmed: drag the drawer across the detent while a press behind is held.
- Toast: 100 toasts at once: each said once, only shown ones; empty title and text: nothing said; toast dismissed
  before the second draw pass.
- Handle: parent removed mid-drag; zero-size parent; right to left horizontal drag sign.
- Carousel: 0 and 1 slides with own dots; count shrinks while dragged (no DragEnd lost).
- Nav stack in a split column: Escape goes back in the focused column only; narrow window, drawer and stack: order of
  back (compare `base/nav_stack_tests.blood:422`).

## 5. Order of work (each step lands alone)

1. Small and safe: attempts (`tried`) on dialog and sheet; `Tab.description`; `Unfold.keep` default; link looks and
   sides; scrollbar label; tests for stack in split column, bottom bar under a pushed page, status bar across pages.
2. Toast: announce, `toward`/`threshold`, own content.
3. Resize handle public, then `resizable` own handle.
4. Tabs own content and looks; accordion parts and looks.
5. Dock looks and parts; dock insets and keyboard (in `packages/docks/arrange.blood`); drawer Tab test and fix.
6. Popups: spot helper, starting/ending styles, disabled tooltip.
7. Undimmed drawer, grabber and footer looks.
8. Carousel parts and events.
Each step: its `examples/gallery/` page; keep `examples/gallery/main.blood` equal to trunk.

Not for this package: finger drag from an overflowing tab bar (hosts hand a held touch over); GTK
`BN_OP_ANNOUNCE` (host); scroll of a native multiline field reaching the core.

Not verifiable on a Linux machine: how VoiceOver/TalkBack/NVDA read toasts and handles; real keyboard and safe-area
behavior on phones (rig with `env.insets` and `env.touch` only); long-press against scroll on real touch hosts;
status bar and orientation on devices; iOS-only system sheet behavior.

## 6. Questions for the builder to settle

1. Toast announce: send `.Announce` and give cards a role the hosts do not read by themselves (breaks tests that
   expect `.Alert`/`.Status`), or keep roles and fix only non-urgent ones on GTK in the host? The task says
   "Announce events passed on"; do not let urgent toasts be read twice.
2. `Unfold.keep` default true (as nsh) or keep false and only document it?
3. Undimmed height is iOS-only system behavior in nsh. Ours would do it on every platform. Intended?
4. "Events for form" of the dock: is `dock_compact` plus `Area.changes` enough, or does the app need a message?
5. Disabled tooltip: wrapper (app's job or inside `tooltip`) or core change?
6. Covered pages still declare status bar and orientation. Leave as is (close to nsh) or let only the top page count?

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **The toaster drops the model's Announce events** (useful, missing). Only .Closed is read; a toast that appears or a task that settles is not spoken through announce.
  nsh: crates/nsh-base/src/toast/root.rs:141. Ours: base/toast.blood:214.

- **A side sheet or dialog does not tell of a refused attempt to close** (useful, missing). With close_on_escape false, base.sheet and base.dialog send nothing on Escape.
  nsh: crates/nsh-base/src/sheet.rs:142. Ours: base/sheet.blood:61.

- **A popover or hover card never tells the app where it was placed (onPosition: side, frame, room)** (useful, missing). PopupEvent has Change, Tried, Shown and Gone only.
  nsh: crates/nsh-base/src/popover.rs (PopoverEvent::Position); hover_card.rs (HoverCardEvent::Position). Ours: base/float.blood PopupEvent.

- **Closed accordion or collapsible content drops component-kept state unless keep is set** (useful, behaves differently). Scroll positions and component models inside are lost on close by default. nsh keeps them.
  nsh: crates/nsh-base/src/collapsible.rs:74. Ours: base/collapsible.blood:14.

- **Accordion header cannot hold the app's own trigger content or actions, and has no styles per part** (useful, missing). Only title, icon and note; no switch or button beside the trigger, and only the outer box can be styled.
  nsh: crates/nsh-base/src/accordion.rs:199. Ours: base/accordion.blood:8.

- **Carousel reports no drag start or end and no focus or blur** (marginal, missing). Only the chosen index is sent.
  nsh: crates/nsh-base/src/carousel.rs:789. Ours: base/carousel.blood:63.

- **Carousel slides all have one length, and its parts are not the app's** (useful, missing). Slides of different widths (200 pt beside 400 pt) cannot be made, and arrows or dots cannot be drawn by the app.
  nsh: crates/nsh-base/src/carousel.rs:1078. Ours: packages/scrolling/carousel.blood:39.

- **Dock drawer lets Tab leave and ignores keyboard and safe areas; no styles for drawer, sheet, backdrop** (useful, missing). Known audited gap.
  nsh: crates/nsh-base/src/dock/compact.rs:230. Ours: base/dock.blood:517.

- **Dock has no styles or parts for groups, tab bars, tabs, content, handles, drop indicator and drag preview** (useful, missing). Known audited gap.
  nsh: crates/nsh-base/src/dock/dock_area.rs:1682. Ours: base/dock.blood:724.

- **No dock messages for zoom, dock opened or closed, or change of form** (marginal, missing). Known audited gap.
  nsh: crates/nsh-base/src/dock/dock_area.rs:1154. Ours: packages/docks/live.blood.

- **A finger cannot drag a tab in a bar that has more tabs than fit** (useful, behaves differently). Known audited gap.
  nsh: crates/nsh-base/src/dock/tab_group.rs:434. Ours: base/dock.blood:566.

- **Resize handle is not offered on its own, and has no looks by state or content of the app's** (useful, missing). Known audited gap.
  nsh: crates/nsh-base/src/resizable/resize_handle.rs:459. Ours: base/divider.blood.

- **Tabs have no app-drawn content or styles for the mark and the selected tab** (useful, missing). Only title, icon and badge, with three built-in looks.
  nsh: crates/nsh-base/src/tabs.rs:40-130. Ours: base/tabs.blood (Tab, TabsOptions).

- **Tabs have no own description per tab and no orientation-free mode where all four arrows move** (marginal, missing). In a default row, Down and Up do nothing, while nsh without an orientation moves with them.
  nsh: crates/nsh-base/src/tabs.rs:92,113. Ours: base/tabs.blood (axis defaults to Horizontal).

### No other package covers these 27: repair them first

A test that fails first, then the repair at its cause; essential ones land before the rest of the package. If one is wrong or ours is better on purpose, say so in the report.

- **An action sheet (or an alert with only destructive actions) puts the focus on the destructive action** (essential, defect). surfaces.alert().action_sheet().destructive("delete","Delete").cancel("no","Cancel"): alert_sheet takes the first non-cancel action as `first` whatever its role, and line 89 focuses it, so Return (e.g. the Return that opened it, pressed again or repeating) deletes. Expected, as the alert form states at line 189, that Return destroys nothing: focus on Cancel or a harmless action. The alert form has the same hole with only .destructive("delete","Delete"): `first` stays None (line 190), and the overlay then focuses its first stop (native/scene.blood:757), which is Delete. nsh leaves this to the platform's alert, not to such a rule.
  nsh: crates/nsh-base/src/alert_dialog.rs:268. Ours: base/alert_dialog.blood:220.

- **A list shown as a bottom sheet is squashed while the on-screen keyboard is up (keyboard counted twice)** (essential, defect). On a phone, take window height 800, top inset 40, bottom inset 34, keyboard 340 (combobox sheet with its search field focused, or a searchable select). Ours sets max_h = 800-40-340-48 = 372 on the panel, which also has bottom padding 8+340 = 348 and top padding 8 inside that height (border-box). About 14 points remain for the title, search field and list. nsh puts the panel on top of the keyboard (bottom = keyboard - safe.bottom = 306), with max height 800-40-306 = 454, padded only by the safe area: about 420 points remain. packages/placement already has keyboard_lift and bottom_panel_height, which popup.blood does not use.
  nsh: crates/nsh-base/src/popup.rs:598 (and :592, :1124). Ours: base/popup.blood:58-61.

- **On a phone, opening a dialog, sheet or drawer focuses its first field and raises the keyboard** (useful, behaves differently). A drawer or dialog whose first control is a text field, opened on a touch device: follow_overlays focuses the first stop with no look at the device, so the keyboard comes up at once (and a drawer then stands at its tallest height). nsh moves focus into an opening modal on desktops and web only, for this reason; our surfaces.focus_trap says the same (packages/surfaces/focus.blood) but the base components do not use it.
  nsh: crates/nsh-core/src/core/focus.rs:323. Ours: native/scene.blood:757.

- **Dragging a drawer leaves the software keyboard up, and the drawer springs back to the top** (useful, behaves differently). Phone, drawer with detents [.Medium, .Large], a field focused, keyboard up; the user pulls the panel down to Medium. nsh dismisses the keyboard when the pan starts, so it rests at Medium. Ours calls drag_begin and asks for no Blur (although the model's doc at packages/surfaces/sheet.blood says the keyboard should then go): the keyboard stays, the detent changes, and Sheet.target keeps the panel at the tallest while the keyboard is up, so it jumps back up under the finger's release.
  nsh: crates/nsh-base/src/sheet.rs:397. Ours: base/sheet.blood:274.

- **A drawer forgets the height the user chose once it closes** (useful, behaves differently). Uncontrolled drawer (no `detent`) with [.Medium, .Large]: drag to Large, close, open again. nsh keeps its own detent in the component, so it opens at Large. Ours takes the model out (line 199) and returns without keeping it once the sheet is gone (lines 218-220), so the next opening builds a new Sheet and opens at `first`/Medium.
  nsh: crates/nsh-base/src/sheet.rs:543. Ours: base/sheet.blood:218.

- **The update prompt runs numbered lists, code blocks and links into plain paragraphs** (useful, behaves differently). notes "1. Faster start\n2. Fixed a crash": nsh renders Markdown (selectable) and shows a numbered list; ours knows only '#', '- ' and '* ' and joins the rest, showing '1. Faster start 2. Fixed a crash' as one line. Links show as [text](url), '#42 is fixed' becomes a heading '42 is fixed', and the text cannot be selected. base.text_view is not used.
  nsh: crates/nsh-base/src/updater_prompt.rs:389. Ours: base/updater_prompt.blood:107.

- **A popover takes the focus when it opens; in nsh the focus stays on the trigger** (useful, behaves differently). Tab to the trigger of a popover holding a button 'Delete', press Enter. In nsh the focus stays on the trigger: a second Enter closes the popover, and the app moves the focus in on Open if it wants that. Ours defaults to takes_focus = true, so the focus jumps to 'Delete' and the second Enter deletes. A popover with starts_open also takes the focus at startup. The option's doc does not say that this differs from nsh.
  nsh: website/elements/popover.md:89 (src/popover.rs:176 only gives focus back). Ours: base/popover.blood:24 and :74.

- **Clicking a tooltip's node does not hide the tooltip unless the node itself takes presses** (useful, behaves differently). Put a tooltip on a plain status icon or label, a platform control, or a text field, rest until it shows, then click the node. nsh hides it on any press on its anchor, until the pointer comes anew. Ours learns of a press only through is_pressing or state.pressed. GTK returns without any event for a node without WANTS_PRESS, for BN_KIND_CONTROL and for a field, so the tooltip stays over what is being used. tooltip() adds only WANTS_HOVER to the node.
  nsh: crates/nsh-core/src/core/overlay.rs:2203 (hint_touches) and :2033. Ours: base/tooltip.blood:143; desktop/host/gtk_input.c on_pressed.

- **The popover trigger does not tell screen readers that it opens a popup** (useful, missing). For base.trigger("more") plus base.popover("more"), nsh announces a button with a popup, collapsed. Ours sets only access.expanded and access.controls, never access.popup = .Dialog (the color picker sets it for its own). The reader hears a plain expandable button. The same holds for a hover card's trigger on touch.
  nsh: crates/nsh-base/src/popover.rs:208 (has_popup: true); hover_card.rs on touch also sets has_popup. Ours: base/popover.blood:102-106; base/hover_card.blood (touch amend of expanded only).

- **System back does not dismiss the drawer or sheet of a compact dock** (useful, defect). Narrow dock with Area.presented = .Some(.Left), the user presses Android back or browser Back (or a GoBack key). nsh: the drawer is an overlay with on_cancel, so it closes. Ours: the dock only looks at v.key_here() == "Escape" (GoBack does not match), never calls v.on_back, and the drawer is a plain node (dock.blood:520), not an overlay that back dismisses (native/back.blood). Back goes to something behind, and if nothing wants it the app is left. The split view drawer is a MODAL overlay and is not affected. The back note in for-others.md names sheets, wizards and split views, not the dock.
  nsh: crates/nsh-base/src/dock/compact.rs:264. Ours: base/dock.blood:132.

- **Toolbar groups and separators do not take the toolbar's axis** (useful, behaves differently). Take toolbar(axis: .Vertical) holding toolbar_group("g") with two buttons and toolbar_separator(mut v, "line"), with no axis on the inner calls. In nsh the group reads the toolbar's axis, so the buttons stack in a column, and the separator knows the toolbar is vertical. Ours both default to .Horizontal: the group puts its buttons side by side inside the column, and the separator is a 1x20 upright stroke instead of a line across. The app has to repeat the axis on every group and separator.
  nsh: crates/nsh-base/src/toolbar.rs:97-103,121. Ours: base/toolbar.blood:100-102,122.

- **A sidebar item or group the user opened closes when the app sets open = true** (useful, defect). Visibility is `it.open != folds.contains(id)`. An item starts with open: false and the user opens it, so folds holds its id. The app then passes open: true, for example because the current page is now inside it. The result is true != true, so the item closes. A collapsible group behaves the same way the other way round (app sets open: false after the user closed it, and it opens). The doc says open is only how the items show at first and the user controls it afterwards, so the expected result is that the item stays as the user left it.
  nsh: none (nsh has no sidebar). Ours: base/sidebar.blood:164 (groups: 150); doc at 18-19.

- **Picking the selected tab from the All tabs menu sends nothing and does not bring it into view** (useful, defect). Take 30 tabs with tab 1 selected, scroll the row to the end, open the list and choose tab 1. The menu's Select model has value = selected, so choosing it yields no .Change and tabs_menu returns .None. No .Select is sent, and tab_follow does not scroll because selected is unchanged, so the row stays at the end. The doc of tabs() says send gets the picked id also when it is the selected one, and a direct press on the tab does that.
  nsh: none (nsh has no overflow menu; its Tab reports a press on the selected tab too, tabs.rs:99). Ours: base/tabs.blood:679,711; claim at 86.

- **Content that arrives after the dialog opened never gets the focus** (marginal, behaves differently). A dialog that first shows a spinner and on the next update a form: nsh waits up to 2 more commits and focuses the first field. Ours decides once, at the first picture: the dialog itself keeps the focus, or, when base.dialog has its cross, the cross is the only stop and gets it, so Return closes the dialog.
  nsh: crates/nsh-core/src/core/mod.rs:155. Ours: native/scene.blood:757.

- **The drawer's handle comes last in Tab and reading order** (marginal, behaves differently). nsh declares the grabber before the content; ours declares it after the body (drawn on top by absolute position), so a screen reader reaches 'Resize' only after all of the drawer's content and footer, and opening focus goes to a body control instead of the handle at the top.
  nsh: crates/nsh-base/src/sheet.rs:369. Ours: base/sheet.blood:251.

- **More than 64 toast orders before a draw silently drop dismiss and settle orders** (marginal, defect). In one update: toasts.dismiss(loading_id) (a toast with infinite duration), then 64 toasts.show(..). The oldest order is removed from the queue, so the loading toast never goes. The same for a settle() whose order is dropped: its task entry is already removed, so the spinner stays for good. nsh's manager applies every call at once.
  nsh: crates/nsh-base/src/toast/manager.rs:171. Ours: base/toast.blood:47.

- **On macOS a popover that was open before any input leaves the focus nowhere instead of on its trigger** (marginal, defect). On a Mac, a popover with starts_open: true (or opened by the app before the user did anything), then Escape. nsh gives the focus to the trigger. The model has Host.untouched for exactly this, but the component never sets it, so it answers ToOrigin. With takes_focus the window then returns the focus to what had it at opening, which was nothing.
  nsh: crates/nsh-core/src/core/focus.rs:249-257 (an origin is noted only for pointer input). Ours: base/float.blood:72 (host_of never sets Host.untouched); packages/placement/popover.blood:61; base/popover.blood:95-97.

- **Buttons in a hover card are dead when its trigger sits in a disabled container** (marginal, behaves differently). A disabled toolbar holds a mention with a hover card containing 'Apply'. In nsh the card's button still works. In ours the overlay is declared inside the DISABLED container, so is_shut and View.shut reach it: the card opens on hover (if the trigger is not itself disabled) but 'Apply' is disabled.
  nsh: crates/nsh-base/tests/base/hover_card.rs:546. Ours: native/scene.blood:692-699 (is_shut follows the declaring parent); base/toolbar.blood:38.

- **A tooltip's shortcut is not part of what a screen reader is told about the node** (marginal, defect). base.tooltip("save", "Save the document", shortcut: "Ctrl+S") shows both, but the label defaults to the text alone, so the node's hint is 'Save the document' and Ctrl+S is missing from it. The shortcut option is our own addition.
  nsh: crates/nsh-base/src/tooltip.rs (shortcuts are children of the bubble; website/elements/tooltip.md, a shortcut's Kbd is shown as content). Ours: base/tooltip.blood:38-39 and :74.

- **A compact dock whose panels are all hidden stays presented** (marginal, defect). Compact, left dock with the one panel 'files', drawer shown, then the app sets files visible: false. nsh dismisses the presented drawer (the check uses visibility), so the next toggle presents and the drawer does not return by itself. Ours: the drawer slides away (arrange.blood:327 checks hidden) but Area.presented stays .Some(.Left) (tidy and present use Set.new()). The next toggle_dock(.Left, true) sets .None and nothing is seen to happen; making 'files' visible again instead brings the drawer back unasked.
  nsh: crates/nsh-base/src/dock/dock_area.rs:1181. Ours: packages/docks/area.blood:198.

- **A dock size under 100 points is stored and shown as is in the compact drawer** (marginal, behaves differently). area.set_dock_size(.Left, 1.0), or a stored layout with "size": 1. nsh raises it to 100 (Dock::new and set_size). Ours keeps 1 (area.blood:335 takes any positive number); the full form clamps what is drawn, but lay_compact uses d.size with only an upper bound, so the drawer is 1 point wide, and to_json writes 1.
  nsh: crates/nsh-base/src/dock/dock_placement.rs:163. Ours: packages/docks/arrange.blood:308.

- **No per-panel zoomable option** (marginal, missing). nsh panels: [{id: 'terminal', zoomable: false}] makes toggleZoom do nothing while that panel is displayed. Ours DockPanel (base/dock.blood:8) has no such field and Area.zoom(id) zooms any group, so the app has to check this itself.
  nsh: crates/nsh-base/src/dock/dock_area.rs:1124. Ours: packages/docks/area.blood:343.

- **DropOutside is reported on every platform, not only desktops** (marginal, behaves differently). On a web page or a phone, drag a tab and let go past the edge of the app's surface. nsh reports nothing outside desktop systems (and nothing in a terminal). Ours sends Edit.DropOutside wherever the point is outside env width and height, so an app that opens a window for it does so also where nsh apps never would.
  nsh: crates/nsh-base/src/dock/tab_group.rs:896. Ours: base/dock.blood:301.

- **sidebar_button is wrong in a narrow split view that shows one column** (marginal, defect). narrow: .OneColumn, window 400 wide, visibility .Automatic: the sidebar is the column on screen (split_view.blood:112 uses compact_column), but the button reports expanded: No, because it takes narrow to mean drawer and asks visibility == .All. Pressing it sends .All (split_view.blood:68) and nothing on screen changes; pressing again sends .Automatic, again with no change. nsh has no such button, so this is a fault of our own addition. The nsh line is where the compact column is chosen.
  nsh: crates/nsh-base/src/split_view.rs:738. Ours: base/split_view.blood:400.

- **Window buttons: the Restore button does nothing in full screen, and on a maximized Mac window it goes full screen** (marginal, defect). With window_buttons placed by the app, or controls: .Always, in a full screen window on Linux, the middle button is labelled Restore. Pressing it asks .Maximize, and the GTK host's toggle_maximized returns early when the window is full screen, so nothing happens. With os MacOs and a window that is maximized but not full screen, the label is also Restore, but the press asks Fullscreen(true).
  nsh: none (nsh draws no window buttons; title_bar.rs keeps clear of the system's). Ours: base/title_bar.blood:194,208; desktop/host/gtk_window.c:73.

- **A bottom bar's dot badge is silent for screen readers** (marginal, defect). Destination badge: " " is documented as a dot alone, and the badge node is hidden from screen readers. The place's value is badge.trim(), which is empty here. A sighted user sees a red dot, while a screen reader hears only the title, the same as with no badge. With badge: "3" it hears 3.
  nsh: none (nsh's bar is the system's own). Ours: base/bottom_bar.blood:72-73.

- **Pagination's left-out pages are hidden from screen readers** (marginal, behaves differently). On page 50 of 100, a screen reader in nsh reads 1, …, 49, 50, 51, …, 100. Ours reads 1, 49, 50, 51, 100 with nothing to say that pages are left out.
  nsh: crates/nsh-base/src/pagination.rs (place(): the ellipsis view carries the text "…" and is not hidden). Ours: base/pagination.blood (page_row, gap-$i opened with Access { hidden: true }).
