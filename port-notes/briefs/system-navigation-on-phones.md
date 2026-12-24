# Plan: system navigation on phones (`system-navigation-on-phones`)

Paths: `R/` = scratchpad/read (our tree), `N/` = nsh/src/crates, `NW/` = nsh/src/website,
`NI/` = `N/nsh-platform-ios/src`, `NJ/` = `N/nsh-platform-android/java/com/longbridge/nsh`.
Nothing was compiled or run. "UNVERIFIED" = not opened or an assumption.

## 0. Short answer

- The drawn side of most of this exists in `base`. The package is the SYSTEM side plus a few drawn gaps.
- The trunk has NO native element (`R/native/node.blood:6` Kind = View, Text, Image, Scroll, Input, Canvas,
  Control; no `native/element.blood`). Controls that sit in the page (tab bar, segmented control, date picker,
  menu/context-menu triggers) need it, or a new core Kind. Briefs report the core branch (7e5bc87 / 193304c)
  unlanded after a conflict (briefs/android-looks-and-own-views.md:13-17, ios-looks-and-own-views.md:8-9). Re-check.
- Alerts, action sheets and popup menus need NO core change: they are posts (section 3.1). Start there.
- There is no `phone/` package yet.

## 1. What exists, feature by feature

| Feature | State |
|---|---|
| Stack, header, large title, swipe back | DONE drawn: `R/base/nav_stack.blood:99` nav_stack, `:266` edge_strip (EDGE 20, `:95`), `:382-396` nav_page/_with/_slots, `:492` large title (34 pt touch), `:500` back_button (Apple phone shows previous title). Own views in the title place: DONE (`NavSlot.Title`, `:371`, `:396`). Floating header with ground on scroll: DONE (`floats`, `:345-368`, fade over 8 pt, `:432`). |
| Predictive back progress | DONE in core and stack (audit is older): `R/native/back.blood:13-49` BackPhase/Back{progress,edge}, `View.back_at`; `R/base/nav_stack.blood:206-214`; Android sends it: `R/mobile/android/java/blood/host/Newer.java:138-182`, `AppView.java:949-958` (registered only while something goes back). iOS edge pan: `R/mobile/ios/uikit_touch.m:602-615` (commit: velocity > 300, or past half and > -300). |
| Back previews for dialogs/sheets | OPEN: an overlay gets only `Dismiss` at Commit (`R/native/back.blood:108,120-127`). |
| Shared elements following back, zoom | OPEN. `PageAnimation.Shared` exists but only fades (`R/packages/structure/transitions.blood:23-55`); no shared-element API in native/base (grep). |
| Tab bar | DONE drawn: `R/base/bottom_bar.blood:34`; badge (" " = dot, `:9-19`), titles on/off, reaches screen edge. OPEN: selected icon, system bar. |
| Tab bar model for the host | Model only, used by nothing (grep): `R/packages/appdata/tab_bar.blood:8-88` TabIcon, Tab{title,icon,selected_icon,badge}, TabBar, `to_json` -> {items, selectedIndex, hidden, labelVisibility}; tests `tab_bar_tests.blood:6-30`. |
| Tab bar hidden on pushed pages | DONE for the drawn bar by placing it inside the first page (`R/base/bottom_bar.blood` header comment). No per-page "hide" flag. |
| Split view | DONE drawn: `R/base/split_view.blood:89` (narrow: drawer or one column, `:8-15`). |
| Sheets with heights | DONE drawn: `R/base/sheet.blood:93-150` drawer with detents (Medium/Large/Height/Fraction, `R/packages/surfaces/detents.blood:6-28`), grabber, detent reported, closed by the `open` flag. OPEN: a scroll view's drag handing over to the sheet: `surfaces.Sheet.takes_scroll` (`sheet.blood:140`) is called by no host or component. |
| Full-screen dialog, alert, action sheet | DONE drawn: `R/base/dialog.blood:44` full_screen, `R/base/alert_dialog.blood:23` (form .ActionSheet, input), closed by `open`. OPEN: system UIAlertController / AlertDialog. |
| Status bar, orientations (also of a dialog) | DONE: `v.status_bar`, `v.orientations` (`R/native/ask.blood:56-73`): declared while drawn, last one wins, so a dialog body that declares them covers the page's. Hosts handle them (`AppView.java:806-811`, `R/mobile/ios/uikit_controller.m:140-169`). |
| Menus, context menus | DONE drawn: `R/base/menu.blood:36` (a bottom sheet on phones, `menu_panel.blood:390-394`), `context_menu.blood:32,41`. OPEN: UIMenu, PopupMenu, preview. |
| Segmented control | DONE drawn (`R/base/toggle.blood:78`). Date picker: DONE drawn (`R/base/date_picker.blood`). OPEN: system ones (see question 1). |
| Bar over the keyboard | OPEN as a component. Pieces: `Env.insets.keyboard/keyboard_ms/keyboard_easing` (`R/native/surroundings.blood:16-26`), `safe_area` with `keyboard: true` (`R/base/safe_area.blood:10-24,82`). |
| Fallback elsewhere | It is what we have now; keep the drawn components as the single public entry. |

## 2. How nsh behaves (open features)

### 2.1 Stack and system header (iOS `NI/navigation.rs`, Android `NJ/StackBox.java`)
- Changes: nothing if same list; animated only when the top changed, there was a page before, and the animation
  is Default/Slide; Fade/Shared crossfade FADE_SECONDS 0.25 (`navigation.rs:2737`, `:2874-2975`). Keyboard of a
  leaving top page is ended.
- Order at a change: willShow (bar moves with the transition) -> TransitionStart -> didShow -> TransitionEnd ->
  then the popped page is reported (`:1560-1670`). A cancelled swipe can end without didShow.
- Swipe back begins only if the stack can pop and the top page allows; it ends editing at once and gives the
  keyboard back if cancelled (`:1634-1660`, `:1600-1615`). Scroll views of the top page wait for it
  (`:1090-1115`). iOS 26 content swipe defers to descendant horizontal pans in the back direction
  (`:1011-1060`; RTL mirrors).
- A popped page stays until the app removes it; the last page never pops (`N/nsh-core/src/navigation.rs:227-273`).
- Header fields (`navigation.rs:3188-3370`): title, title view, left/right: item list wins over system item,
  wins over symbol, wins over app view; left items supplement the back button; backVisible, backTitle;
  largeTitle (display Always/Never); background, title color (both title attributes), tint, shadow visible,
  transparent, backgroundOnScroll (clear at the scroll edge, standard once scrolled; follows the largest
  visible scroll view starting at y <= 0.5, `:352-414`). Buttons with the same identity are updated in place,
  never rebuilt (no flash).
- System items: add, done, close, edit, compose, search, share (= UIKit Action), trash, save, cancel (`:2407`).
  nsh has NO search field: "search" is only that button (no UISearch* anywhere in NI; question 2).
- Item: title/label/symbol/systemItem, key (accessibility id), disabled (also disables the menu button),
  sharesBackground (iOS 26), badge ("" = dot "●" U+25CF, 9 pt systemRed on clear; VoiceOver says the system
  "new items" word), menu. Before iOS 26 a badged symbol becomes `name.badge`, `x.fill` -> `x.badge.fill`,
  red + tint palette; disabled stays one color (`:2231-2300`). Unknown symbol -> the label as text.
- Menu items (`:1924-2070`): label, symbol, enabled, destructive, checked, submenu (inline flag); separators
  split into inline groups; a disabled submenu disables its children. Selections after the page is gone are
  ignored (`NW/docs/navigation.md:301`).
- Android header: framework Toolbar, 56 dp bar inside the header height; leading item inset 4 dp; end margin
  12 dp; title centered optionally; up arrow described by backTitle else system "Navigate up"
  (`StackBox.java:1180-1290`). Colors: theme colorBackground (0xff121212 / 0xffffffff), text (0xffffffff /
  0xff1f2328); ground cross-fades 150 ms once scrollY > 0 (`:1011-1060`, `HeaderScroll.java`). No large title.
- Android motion: push 300 ms decelerate(1.5), pop 300*(1-progress); lower page moves -0.25 w
  (`StackBox.java:333-405`); scrim 0.12, edge shadow alpha 0.2 over 12 dp (`:408-412`). Predictive back: page
  moves progress*0.4*w (fade: progress), cancel 200 ms; an app change during the gesture finishes or abandons it
  so ONE gesture pops at most the page it dragged (`:570-745`). Stack previews only if something wants back, no
  shown modal, no fullscreen web, no selection, no app back listener, and it can swipe (`BackCallbacks.java:51-52`).
- Back order on Android: top dialog, app back listeners (newest first), top stack, exit
  (`NW/docs/navigation.md:656-664`). A listener disables the preview.
- Zoom (iOS 18+): `preferredTransition = zoom(sourceView)`, source held weakly (zooms from center if gone); set
  before the push (`navigation.rs:3383-3413`).
- Heroes on interactive pop (iOS `NI/hero.rs:778-1100`): copies in the transition container above both pages,
  driven by the transition coordinator; hero and source hidden; cancel restores; if the app removed the page but
  the swipe was cancelled, fly back with the app's pop. Android: needs API 29 (`StackBox.java:757-765`).

### 2.2 Tab bar
- Common: items; selectedIndex 0, index past end selects none; hidden false; labelVisibility visible
  (`N/nsh-core/src/mobile.rs:213-232`, `NW/modules/nsh-mobile.md:135-139`). Event: change(index) on a user tap.
  `hidden` (app) and hidesBottomBarWhenPushed (stack) combine by OR; the app's value survives push/pop
  (`NI/bottom_bar.rs:19-37`, tests `:43-89`). A stack's bar is hidden while ANY page in it asks
  (`navigation.rs:3001-3040`, `StackBox.java:489-496`); in an expanded split, any shown column.
- iOS (`NI/system_tab_bar.rs`): UITabBar; SVG icons rastered 24 pt as templates (`:321-329`); tint = theme
  primary; dot badge U+25CF 9 pt systemRed on clear (`:481-510`); labels hidden -> title as
  accessibilityLabel (`:525-534`); hidden = translate by height+200 and really hidden once still
  (`:185-241`); moves alongside the page transition; items re-laid when width changes (`:271`); iOS 14/3 pt
  image drop for untitled classic bars (`:404`).
- Android (`NJ/TabBarComponent.java`): 64 dp, grows with font scale (`:131-141`); indicator 56x32, icon 24,
  label 12 sp, dot 6, badge 16 (text 11 sp), top 6, gap 4, bottom 6 (`:59-66`). Reaches under the system
  navigation bar, adds the inset (`:474-506`), nav contrast scrim off (`:545-564`). Hide: translationY 250 ms
  decelerate(1.5) when navigation causes it, instant for `hidden` (`:197-253`).
  Colors dark/light (`:409-428`, `:794-812`): surface ff211f26/fff3edf7 (API 31+: system_neutral1_900/50);
  element background over theme background over that, opaque; indicator = tint alpha 0x1f else
  ff4a4458/ffe8def8; selected icon tint else ffe8def8/ff1d192b; unselected ffcac4d0/ff49454f; selected label
  ffe6e0e9/ff1d1b20; badge fill fff2b8b5/ffb3261e, text ff601410/white; ripple alpha 0x1f.
  Badge "" is read as system "New notification"; description "title, badge"; badge text max 28 dp ellipsis;
  collection info 1xN, class TabWidget (`:580-672`). Icons: drawable name, "android:" prefix for system, warn
  once on unknown (`:829-846`).

### 2.3 Alerts and action sheets
- Buttons {text, style default|cancel|destructive}; answer = button index or -1 (dismissed); exactly one answer.
  Input {text, placeholder, selectAll, required}: not on sheets; answer carries the text.
- iOS (`NI/system.rs:626-765`): UIAlertController alert/actionSheet in the app's appearance, tint = theme
  primary. With a field: preferred action = the last default button; `required` + empty disables all non-cancel.
  iPad/Mac sheet without cancel gets an untitled cancel answering -1; popover anchored bottom center, no arrow;
  NOT on iPhone. No window -> answer -1 at once.
- Close from code (`:770-790`): no event is reported; if still presenting, dismiss after presentation ends.
- Android (`NJ/SystemUi.java:110-260`): DeviceDefault (Light) Dialog_Alert; max 3 buttons: last = positive,
  before = negative, before that = neutral. Sheet: list of non-cancel items, first cancel is the negative button,
  always cancelable, message without title becomes the title. IME Done presses the last default button.
  `closeDialog` at `:428`. Activity gone -> -1.
- A modal closed while system UI is above it stays (inert, polled every 250 ms) until that UI closes, so the
  alert is not torn down unanswered (`navigation.rs:3770-3866`).

### 2.4 Sheets as windows, full-screen dialogs (iOS only; Android ignores `presentation`)
- presentation fullScreen (default; OverFullScreen, clear, app draws backdrop) | pageSheet | formSheet;
  closeOnSwipe/Escape/BackdropPress default true (`NW/elements/dialog.md:108-140`).
- A swipe that may close: RequestClose("swipe") then Dismiss; one that may not: RequestClose only
  (`navigation.rs:560-597`). Escape: RequestClose("cancel"), closes if closeOnEscape, ignored under another
  modal (`:725-750`).
- Detents (`:788-910`): medium, large, height pt, fraction of the max; custom needs iOS 16 else share < 0.75 ->
  medium else large; duplicates dropped; opens at detent else defaultDetent else smallest; app `detent` moves it
  only when it changes; user moves are reported and stand. Grabber, largestUndimmedDetent.
- Status bar of a modal: its own statusBar over the pages'; orientations empty = presenter's (`:520-556`).
- Dismiss waits for a running transition (`dismiss_settled`, `:3727-3770`); dismissing a lower modal takes the
  upper ones, which are presented again if the app still shows them (`:3560-3640`).
- Android predictive back on a modal (`NJ/ModalBackPreview.java`): eased = sqrt(clamp(progress)); panel travels
  58 dp*eased (fade only after 0.4), scale 1-0.05*eased, alpha 1-0.1*eased; a full-bounds first child (backdrop)
  stays; a lone full-bounds child: nothing follows.

### 2.5 Menu button (`NI/system_menu_button.rs`, `NJ/MenuButtonComponent.java`, `SystemMenus.java`)
- Item {id,label,subtitle (Apple only),icon SF name / Android svg,checked?,disabled,destructive,items,inline,
  singleSelection}; MAX_DEPTH 8 (`rs:54`); disabled submenu disables children; only event select(id), after
  the menu closed. title heads it; new items apply at next open (iOS 16 keeps the given order).
- iOS: transparent UIButton over the app's trigger, menu is its primary action (no round trip); preview is the
  trigger clipped to its corners (`:335-351`); single selection rebuilds next turn unless newer items came.
- Android: transparent Button; PopupWindow (own rows, not PopupMenu): width 112..280 dp, row 48, padding 12,
  icon 20, gap 12, list padding 8, corner 12, elevation 8, offset 4, margin 8 dp, label 16 sp, title 14 sp,
  disabled alpha 0.38; night/day container ff2b2930/ffffffff, text ffe6e0e9/ff1d1b20, secondary
  ffcac4d0/ff49454f, error fff2b8b5/ffb3261e, divider 1fffffff/1f000000. Gravity END when the anchor's middle is
  in the end half (RTL aware) (`SystemMenus.java:126`). Outside tap closes on release; back closes only the menu;
  one menu at a time; submenu replaces the level in place.

### 2.6 Context menu (`NI/system_context_menu.rs`, `NJ/ContextMenuComponent.java`)
- Events: open("touch"|"pointer") -> select | previewPress -> close; the choice arrives with the dismissal, one
  turn after the animation (`rs:195-249`). No new menu while one is leaving (`:254-275`). None when disabled,
  empty or nothing under the finger. A shown menu keeps its items (`:572`). open=false dismisses; iOS cannot open
  one (`:598-605`), Android can (below the trigger).
- iOS preview: the trigger itself, or a laid-out preview view >= 1x1; preview press with commit style Dismiss
  -> previewPress (`:174-184`).
- Android: aligned to trigger END, below the trigger or below the held point if the bottom is off screen; long
  press haptic; cannot show -> emits close at once (`java:116-153`). preview unused.

### 2.7 Split view (iOS `NI/split.rs`)
UISplitViewController with a nav controller per column; visibility/display mode map `:260-314`; compact stack
shows up to the first visible column (Automatic|All 1, DoubleColumn 1+triple, DetailOnly 2+triple); 0.3 s unless
reduce motion; reports only user changes. Android has none. Keep drawn unless the core gives containers.

### 2.8 Bar over the keyboard
iOS only: UIKit inputAccessoryView, matched by nativeID = input's inputAccessoryViewID, window wide, content
tall, moves with keyboard; Android: empty hidden view (`NW/modules/nsh-mobile.md:230-255`).

## 3. Form in our library

New package `R/phone/` (deps: native, base, appdata, layout, style, icons). Every function falls back to the
base component when `v.env().os` is not Ios/Android (`R/native/surroundings.blood:13`) or the host lacks the
feature. One public entry per thing, shaped like its base neighbour (app never branches).

### 3.1 Alerts, action sheets, popup menus: posts (no core change)
Plumbing that exists: app -> host `v.ask(native.Command.Post(..))` or `cx.post` (`R/native/post.blood:80`);
host -> app `v.post("phone")` (`:69`). Draw-asked posts are commands of the update (UNVERIFIED that every
session path carries them; `R/native/app.blood:125-136` keeps `on`'s posts apart). Android: Java side is
`AppView.setPostListener(of, ..)` / `AppView.tell` (`AppView.java:142-155,517-522`), `PostListener`; register the
built-in "phone" listener in AppView (the app may not override it). The `no-JDK` stubs are in
`R/mobile/android/host/jni.c:26-36`. iOS: MISSING outbound path: `mobile.Alone.send` drops posts
(`R/mobile/host.blood:60-66`). Add `fn post_out(of: [u8], bytes: [u8]) = "bn_post_out"` to `mobile.Host`
(`:6-13`) or to a layer of its own, implement in `ios/`, stub in `host/no_host.c`; answers come back with
`bn_post("phone", ..)`. Android's `run.blood:156` already routes posts to Java.

```blood
// like base.alert_dialog (R/base/alert_dialog.blood:23): same options, same answer type
pub fn alert<Msg>(mut v: native.View<Msg>, key: str, open: bool, alert: surfaces.AlertOptions,
    move o: base.AlertDialogOptions = base.AlertDialogOptions {}, send: (surfaces.AlertAnswer) -> Msg)
```
- On a phone: on open false->true post Show{id, form, title, text, actions, input, cancelable}; keep `id` in
  `v.keep`; on open->false or the key no longer declared post Close{id}; answer post {id, index, value} ->
  `surfaces.AlertAnswer`. Ignore an answer whose id is not the open one. An app that keeps it open: show again
  with the typed text (what alert_dialog promises in its doc comment).
- "Removed while open": nothing runs for a node that is not declared. Look at how `View.status_bar` uses
  `Wanted` (`R/native/ask.blood:76-90`) for the problem; either the app must keep declaring it (document) or the
  host closes it when a later update stops naming it. Cheapest: document "declare it all the time", as
  alert_dialog already asks.
- `surfaces.AlertOptions` (`R/packages/surfaces/alert.blood:39-95`): `closes_on_escape/backdrop` -> cancelable.
  Encode with a small length-prefixed format as `system.Ask.post` does (`R/system/ask.blood:235-246`); Java and
  ObjC decode by hand. Put a version byte first.
- Popup menu at a rect: `phone.menu_button(v, key, text, items: [menus.Item], o, send)` -> drawn button; on
  press post Menu{id, node rect in window points, title, items}; reply {id, chosen id | closed}. This gives the
  system popup without a native element. iOS offers no dependable way to open a UIMenu from code (UNVERIFIED), so on iOS this needs
  the native element (a UIButton over the trigger) or stays drawn. Android: works today.
  Map `menus.Item` to nsh's fields; drop shortcuts.

### 3.2 Views in the page: needs the core element (track core)
Tab bar, segmented, date picker, iOS menu button and context menu overlays. Ask core for exactly: element kind
by name, attributes as one string/bytes, events back as (name, bytes), measured size, and for the context menu
a way to clip/preview the element's children (nsh lifts the trigger itself). Then:
```blood
pub struct TabsOptions { pub labels: bool = true, pub hidden: bool = false, pub label: str = "", pub style: style.Style }
pub fn tab_bar<Msg>(mut v, key: str, tabs: appdata.TabBar or [base.Destination], chosen: str, move o, send: (str) -> Msg)
```
Prefer extending `base.Destination` with `selected_icon` and `symbol` (SF/drawable name) and keeping the
`bottom_bar` signature (`R/base/bottom_bar.blood:34`); convert to `appdata.TabBar` for the host. Note
`Destination.badge` uses " " for a dot and "" for none; `appdata.Tab.badge` uses Some("") and None: convert.
Payload = `TabBar.to_json` (already nsh's prop names). Host -> app: change(index); the app answers by new
`selectedIndex` (Android selects at once; send the index back anyway so a refusal snaps back).
Stack hides the bar: a `NavPageOptions { covers_bar }` is only needed for the system bar (the drawn bar is
covered by placement). The stack must then report "any page asks" to the bar (same pass, `v.keep` like NAV_PAGE,
`R/base/nav_stack.blood`).

### 3.3 Containers (system header, page/form sheets, zoom, split): recommendation
UINavigationController, sheet presentation and UISplitViewController need page subtrees hosted in separate view
controllers/windows; our hosts draw one tree in one view. That is new host+core work, comparable to "windows of
their own" (embedding packages). Recommend: do NOT start it in this package; keep the drawn stack and make it
match (below). If done anyway: an element "phone.stack" with one child element per page; host events
popped(depth)/start/end map to `structure.NavEvent` (`R/packages/structure/nav_stack.blood:37-46`); add
`NavStep.Popped(u64)` to `R/base/nav_stack.blood:24` for pops the system already made (must not animate again).

### 3.4 Drawn gaps that need no core work
- `bottom_bar`: selected icon (`Destination.selected_icon: Option<icons.Icon>`).
- nav header: background on scroll exists as `floats`; header button badges/menus: app content in `tools`; a
  `base.badge` on a button is enough. Nothing to add unless a host asks.
- Overlays following predictive back: `Scene.back` sends only Dismiss to overlays (`back.blood:120-127`); passing
  Back phases to dialog/sheet is a core change (request it); then apply 2.4's numbers in dialog/sheet.
- Keyboard bar: `phone.keyboard_bar(v, key, for_field: u64, body)`: an overlay pinned at the bottom, lifted by
  `env.insets.keyboard`, shown while the field has focus. A drawn one serves both platforms; a UIKit
  inputAccessoryView would need the element with children.
- Sheet scroll handover: needs hosts to report drags of a scrolling child; belongs to the input packages.

## 4. Tests worth having

nsh tests to port (input -> expected):
- `NI/bottom_bar.rs:43-89`: app hidden=true, push/pop -> stays hidden; app updates keep the stack's choice.
- `N/nsh-core/src/mobile.rs:449,461,481,505`: titles+icons, symbols+svgs, selected icons, badge "" kept.
  (Ours covers these, `tab_bar_tests.blood:6-30`; add the Destination -> Tab conversion.)
- `mobile.rs:430`: app-settings refusal codes (already `AppSettingsRefusal`).
- `NI/navigation.rs:4138`: didShow with no page -> ignored. `:4167`: "bell.fill" -> "bell.badge.fill",
  "envelope.open" -> "envelope.open.badge". `:4174`: content swipe defers to pans in the back direction only,
  never to edge pans or vertical ones.
- `NI/system_menu_button.rs:513` items past depth 8 dropped; `:528` sections/submenus/states; `:559` single
  selection is one choice.
- `NI/system_context_menu.rs:630`: no menu opens until every dismissal finished.
- `NI/split.rs:664,703`: display modes show the visibility; compact stack up to first shown column.
- `ModalBackPreviewTest.java`: follow(0) identity; follow(1) 58*d, 0.95, 0.9; follow(.25) 29d, .975, .95;
  progress clamped; fade: 23.2d and no shrink at the end; which panels move.
- `HeaderScrollTest.java:16-74`: scrollY>0 is scrolled; transparent and unscrolled = 0 color; a view starting
  below 0.5 dp has area 0.
- `BottomBarVisibilityTest.java` (not read), `StackPopOrderRegression.java`, `AlertFocusRegression.java`,
  `MenuOutsideTouchTest.java`, `HeroFlightRegression.java` (not read; skim before the matching step).

Attacks:
- Alert: close from code before the host answered; answer arrives after close (ignored); two alerts at once;
  app keeps it open after an answer; 0 and 20 actions (Android shows 3 at most: say which, or fall back to
  drawn when > 3); empty title and text; 100 kB text; required field with only spaces (check nsh's `enables`,
  UNVERIFIED); app restored by `bn_app_start` with an alert open (show again); background kill.
- Menu: empty items; 1000 items; depth 9; duplicate ids; rect off screen; RTL gravity; closed while the node
  is removed; reply for an old id.
- Tab bar: no tabs, one, nine; index past end; long title at font scale 2; "", "99999" badges; bad SVG; hidden
  during a swipe; cancelled swipe.
- Fallback: `os` Linux/Web draws base components; a host that does not answer the capability hello: draw.
- Back: predictive gesture while app pops; two stacks; RTL edge.
Rigs: Blood tests for the post protocol (feed `.Post` signals, read commands); Robolectric via
`R/mobile/android/checks/run.sh` (pom at `checks/pom.xml`; min API 28; LooksTest runs sdk 28 and 36 per the android-looks brief) for AlertDialog,
PopupWindow, tab view.

## 5. Order of work (each step lands alone)

1. `phone/` package skeleton + protocol codec + fallback to base; capability hello (host posts "phone" at start
   listing what it can; without it everything is drawn). Blood tests only.
2. Android alert/action sheet (Java + posts; port the SystemUi mapping). Robolectric.
3. Android popup menu button + context menu (posts + rect; port SystemMenus numbers).
4. iOS outbound posts (`bn_post_out`), then UIAlertController (2.3). Type-check only.
5. Drawn gaps: selected icon in bottom_bar, keyboard bar.
6. After the core element lands: system tab bar Android, then iOS; then iOS menu button/context menu overlays;
   then segmented control/date picker if question 1 says yes.
7. After the core sends back phases to overlays: dialog/sheet preview (2.4).
8. Only with a decision on question 3: system sheets, stack, zoom, split.

Not possible or not verifiable here: everything in `ios/` (compiles only against declarations and an imitation,
`R/mobile/ios/README.md`; new UIKit symbols must be declared there); Android: no device, so no real predictive
back animation, IME, window insets on hardware, Material look; Robolectric covers logic and layout only.
Android library has framework widgets only (no androidx/Material): port nsh's hand-made views.

## 6. Open questions (builder decides, or asks the coordinator)

1. The package list names segmented control and date picker; nsh's runtime has neither
   (`NW/modules/nsh-mobile.md:37`, `N/nsh-core/src/mobile.rs:8-9`: external nsh-system-controls; its source is
   not in our copy). Skip, or design from the platform widgets?
2. "search" in feature 1: nsh has only a search bar BUTTON. Add a search field, or treat as done?
3. System containers (3.3) vs a drawn stack that matches: the feature list asks for UINavigationController and
   system sheets, the host model does not allow them cheaply.
4. Is `phone.*` a set of wrappers over base (proposed) or should base components switch by themselves on phones?
5. Deps say "embedding on ios/android" (wave 6): posts, alerts, menus and the drawn gaps do not need them;
   windows-of-their-own for dialogs would.
