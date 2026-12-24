# The unified core

Written from the report of the agent who made it (commit 6c7884a). A reviewer may replace this with a fuller table.

Branch core has one core in native/ in place of what the component branches had each added on their own. It is ready to merge: the last commit is 6c7884a, its subject starts with "Unify the core", and the first ready version was dcb191f. It is built on port/h-core, with port/layout (the full solver), port/richtext and nsh-port merged in. It is committed but NOT landed on nsh-port and not pushed.

What each need became:
- Keys: one keymap with contexts, actions and shortcuts. The keyboard focus decides who gets a key; a node can hold all keys (hold_keys).
- Places: bounds_of, size_of, extent_of, spot_of, hits_at, bounds_now, is_reachable. Whoever asks about the layout is drawn again in the same update when the answer changes.
- Texts: text_size and width_of measure; point_in and caret_at find a letter or the caret; texts_in, text_of and tint_text serve selecting and searching across texts.
- Typing: WANTS_TEXT with Typed, Compose and Paste, plus the TypeAt and Paste commands.
- Events: components can pass events to each other. What a component sends in any draw reaches the app.
- Identity: next_id, latest, skip and beside let two components with one key work side by side.
- Overlays: placed by packages/placement, with fit, flip, margin and spot_of.
- Accessibility: range, orientation, pressed, invalid, required, busy, position and count, described_by, controls, active and hidden.
- Right to left: goes through layout.Style.rtl and the solver, so rows turn by themselves.
- Update.used says whether an event was used. Drops carry their position. Posts are the messages to and from the platform.

The wire is version 3. bn_wire.h matches it, and what each host has to do is written at its end. The GTK host has its side of it, except for the open issues below.

New since dcb191f:
- A doc line on every public function.
- What is marked hidden is now really left out of the tree that screen readers get. GTK 4.14 showed it all the same.
- A real-window check for posts.
- View.scroller (c-list), View.is_reachable (c-dnd), View.skip and View.is_off (c-sheets).

Speed, measured on a loaded machine with about 10,000 nodes: a whole press takes about 28 ms in the flat list and 33 ms in the grouped one, of which drawing is 3 to 4 ms and the diff 2.5 ms. An earlier comparison under similar load showed the flat list unchanged and the grouped list perhaps 15 to 20 % slower than before the full solver.

## Old names, new names
- c-scrolling: View.focus_within / Memory.focus_within -> holds_focus
- c-dnd: Input.Drop(.Item { at, .. }) -> Input.Drop { what, at } with Drop.Item { kind, value }
- c-dnd, c-terminal, h-testing, h-tui, h-web, h-android: every Input.Drop(x) -> .Drop { what: x, at }
- c-dnd: Memory.bounds_now -> Memory.bounds_of (View.bounds_now stays)
- c-dnd: Memory.laid / laid_at -> Memory.places / index; is_reachable keeps its name
- c-panes: View.hears() -> not needed, what is sent in any draw arrives; send at once and drop the PanesLate detour, or keep it as it is with `true`
- c-keys: its free functions -> methods of Scene; settle -> decide
- c-small: event 25 (loaded) -> event 27, as Input.Loaded(bool)
- c-textview: Scene.answer -> Memory.answer (inside the core)
- c-hover, c-chrome: anchor_at / place_beside -> Tie.place(...).frame or View.spot_of
- all: Memory.forget -> settle (inside the core); Memory.is_outdated, is_outgrown, tell_bounds and Scene.redraw, is_due, wake are gone, the update does it
- c-system: View.post gives an owned copy instead of a view
- all with right to left: `RowReverse` when rtl must go, as rows turn by themselves: bottom_bar, menu_bar, nav_stack, title_bar, toolbar (chrome), option_rows (combobox), date_picker, dates, sortable (dnd), dock, menu_panel (chrome, menus), sidebar (panes), progress, slider, data_table, choice, toggle (toggles), tree
- all with right to left: v.env().rtl -> v.is_rtl() where the direction of a container counts; mirrored_across in base/combobox.blood goes
- c-inputs: otp_input must add WANTS_SELECT to hear Select
- base/popup.blood of combobox, menus, sheets: the options of a popup are the union (at, sheet, wants, tallest, press_through, margin, popup_shows)
- all hosts: WIRE_VERSION 2 -> 3, see the end of desktop/host/bn_wire.h

## Taken from the branches
- h-core: the base of everything (scene, memory, view, wire, GTK host in several files), with its later fixes for quick clicks and random drawings
- layout, richtext, nsh-port: merged as a whole; the full solver replaces all changes the component branches had made in packages/layout
- c-keys: keymap contexts, actions, shortcuts, labels of keys, keys that wait for a second stroke, can_run, keys_held; as methods of View and Scene
- c-hover: View.latest, View.has_pointer, and that a press outside of a popup which goes on to something focusable leaves the focus there
- c-dnd: hits_at, bounds_now, pass, hold_keys and release_keys, Drop.Item, next_id, is_reachable with its tests
- c-sheets: focus given back as an overlay starts to leave, delivery of what is sent in every draw, next_id, skip, is_off with their test
- c-list: size_of and drawing to fit it from the first picture, holds_focus, delivery of messages sent while drawing, View.scroller with its test; packages/rows
- c-scrolling: extent_of, scroll_of, focus inside of a node (as holds_focus); packages/scrolling
- c-panes: kept.Model.PanesLate, cursors and keys on handles through the common key path
- c-inputs: Field.label, WANTS_SELECT, multi-line fields that wrap in the estimate, visible selection in one-line fields of the GTK host
- c-combobox: fit, margin and limits of overlays, keys of a list while the focus stays in the field (Access.active), visible selection in fields
- c-textview: texts_in, text_of, tint_text, point_in, caret_at and the questions to the platform behind them
- c-editor, c-terminal, c-rich: typed text into a drawn surface (Typed, Compose, Paste, TypeAt), width_of, links in texts; packages/prose as of 558c859
- c-system: posts between the app and the platform (Post, Outside, View.post, Cx.post)
- c-small: event for a picture that was loaded or failed, WANTS_LOAD
- c-plot: packages/charts and its kept state (without the newest kept.Model.Charts)
- c-chrome: Frame in Env for the app's own title bar, window commands in Cx
- c-menus, c-dates, c-pickers, c-table, c-tabs, c-tree, c-slider, c-toggles, c-dock, c-diff: their fields of kept.Model and the rig, roles, ranges and positions for screen readers, tab_stops and tab_only, is_pressing, was_pressed, key_up_at, focus_past, WANTS_ESCAPE

## Not taken
- all component branches: their own files in base/ and their pages in examples/gallery, which come with the branches
- c-chrome, c-hover, c-sheets, c-small, c-textview: their changes in packages/layout, replaced by the full solver
- c-panes: View.hears, as messages sent in any draw are delivered
- c-rich: the newest version of packages/prose, because it needs commit 0df4771 of port/markup, which is not reviewed yet
- c-plot: kept.Model.Charts(charts.Seen), added after charts was taken over; it merges without conflict from the branch
- c-dnd: the newest packages/dnd (drag, sort); take the branch's side when merging
- c-textview: the newest packages/textview, take the branch's side when merging
- c-editor, c-terminal, c-table: what only these components use stays in their own files
- h-core: its commits after it merged core (border counted when keys scroll, weights over 1000, GTK input work); they belong to the GTK host work and merge without conflict

## Known open
- core is committed but not landed on nsh-port: I did not run land.sh, as it pushes and the task did not ask for it.
- Merging, by a trial at 6c7884a: branches that already merged core (chrome, dates, editor, keys, plot, table, h-core, h-macos, h-windows) merge again without conflict in native, rig, kept or desktop. c-list conflicts only in native/component_tests.blood, where both sides add the same test at the end: take core's side. The others conflict in native/*, packages/rig and desktop/host, and c-sheets also in packages/kept/grip.blood: take core's side there. Then come base/popup.blood (combobox, menus, sheets), base/select.blood (combobox), base/button.blood (hover, tabs), base/presence.blood (sheets), packages/dnd (c-dnd's side), packages/textview (c-textview's side), packages/prose (rich), and package.lock (run `blood pkg lock`).
- Every host but GTK and the ones that merged core still speaks wire version 2; the list of what to do is at the end of desktop/host/bn_wire.h.
- Left to the GTK host work on port/h-core: requests 1 to 4 of PORTING.md, Backspace and Page keys in an empty one-line field, presses on fields, the font and least height of multi-line fields, long press as Context, clipping inside the border, the middle button in drags, and a screen reader's increase and decrease as arrow keys (described in bn_wire.h, not built in GTK).
- can_run and chord_of answer from the previous update.
- A node that holds all keys and does not use Escape swallows it.
- A layout that never settles is drawn again every frame.
- Horizontal scrolling that starts from the right (Placed.from_right) is not wired up in every place.
- packages/kept makes every native build depend on many packages.
- The nested list of the speed check is perhaps 15 to 20 % slower with the full solver; still linear.
- The doc line of Scroll in packages/layout/style.blood says it gives unlimited room, which the full solver does not do; native keeps children of a scroll view from shrinking instead.
- Lint advice remains in packages/charts and packages/textview, which I do not own.
- README.md still describes the first version.
- Asked for by branches and not built: dragging out of the window, a touch hold before a drag, a ScrollBy command, an eyedropper, an Announce command, live and has-popup in Access, submit with Enter in multi-line fields, the font scale in Env.

## What is public
```
// Everything public in native/ that is new or changed since f4eea86. Private fields are left out.
// native/app.blood
pub fn due<Msg: Storable>(mut later: Vec<Later<Msg>>, now: f64) -> Vec<Msg>
// native/event.blood
pub struct Key { pub key: str pub text: str = "" pub code: str = "" pub base: str = "" pub mods: u32 = 0 pub down: bool = true pub repeat: bool = false }
pub enum Drop { Files(Vec<str>) Text(str) Item { kind: str, value: str } }
pub enum Input { Press { mods: u32 = 0, clicks: u32 = 1 } Link(str) Context(layout.Point) Hover(bool) Active(bool) Focus { on: bool, visible: bool } Key(Key) Pointer(Pointer) Wheel(Wheel) Text(str) Select { from: u64, to: u64 } Submit Number(f64) Toggle(bool) Scroll(layout.Point) DragOver(bool) Drop { what: Drop, at: layout.Point = layout.Point {} } Typed(str) Compose { text: str, from: u64, to: u64 } Paste(str) Loaded(bool) Post(Post) Dismiss { outside: bool = false, on: u64 = 0 } }
pub struct Frame { pub maximized: bool = false pub fullscreen: bool = false pub bare: bool = false pub bar: f64 = 0.0 pub left: f64 = 0.0 pub right: f64 = 0.0 }
pub struct Env { width, height, scale, dark, reduced_motion, high_contrast, rtl, active, os, apple, touch, insets as before; new: pub frame: Frame = Frame {} pub core_keys: bool = false pub fonts: u32 = 0; pub now: f64 = 0.0 }
pub enum Command { Focus(u64) Blur Reveal(u64) ScrollTo { id: u64, to: layout.Point, smooth: bool } Select { id: u64, from: u64, to: u64 } Title(str) Copy(str) Paste(u64) TypeAt { id: u64, at: layout.Rect } OpenUrl(str) Resize { width: f64, height: f64 } Minimize Maximize Fullscreen(bool) Quit Post(Post) }
pub fn Cx.paste<Msg>(mut cx: Cx<Msg>, path: [str])
pub fn Cx.blur<Msg>(mut cx: Cx<Msg>)
pub fn Cx.select<Msg>(mut cx: Cx<Msg>, path: [str], from: u64, to: u64)
pub fn Cx.resize<Msg>(mut cx: Cx<Msg>, width: f64, height: f64)
pub fn Cx.minimize<Msg>(mut cx: Cx<Msg>)
pub fn Cx.maximize<Msg>(mut cx: Cx<Msg>)
pub fn Cx.fullscreen<Msg>(mut cx: Cx<Msg>, on: bool)
// native/hit.blood
pub struct Hit { pub id: u64 pub bounds: layout.Rect pub kind: Kind pub offset: layout.Point = layout.Point {} pub extent: layout.Size = layout.Size {} }
pub fn Memory.is_reachable(m: Memory, id: u64) -> bool
pub fn View.is_reachable<Msg>(v: View<Msg>, id: u64) -> bool
pub fn Memory.hits_at(m: Memory, at: layout.Point) -> Vec<Hit>
pub fn View.hits_at<Msg>(mut v: View<Msg>, at: layout.Point) -> Vec<Hit>
pub fn View.bounds_now<Msg>(v: View<Msg>, id: u64) -> Option<layout.Rect>
pub fn View.pass<Msg>(mut v: View<Msg>, id: u64, move input: Input)
pub fn View.hold_keys<Msg>(mut v: View<Msg>, id: u64)
pub fn View.release_keys<Msg>(mut v: View<Msg>)
// native/keys.blood
pub struct Keys (all fields private)
pub fn Env.key_os(e: Env) -> keymap.Os
pub fn Env.apple_keys(e: Env) -> bool
pub fn Key.as_event(k: Key, env: Env) -> keymap.KeyEvent
pub struct KeyTables { pub user: str = "" pub defaults: bool = true }
pub fn View.use_keys<Msg>(mut v: View<Msg>, app: str, move tables: KeyTables = KeyTables {})
pub fn View.keys_mistake<Msg>(v: View<Msg>) -> str
pub fn View.keymap<Msg>(v: View<Msg>) -> Option<keymap.Keymap>
pub fn View.key_context<Msg>(mut v: View<Msg>, context: str)
pub fn View.key_context_at<Msg>(mut v: View<Msg>, id: u64, move context: keymap.KeyContext)
pub struct ActionOptions { pub enabled: bool = true }
pub fn View.on_action<Msg>(mut v: View<Msg>, name: str, move msg: Msg, options: ActionOptions = ActionOptions {})
pub fn View.on_action_with<Msg>(mut v: View<Msg>, name: str, options: ActionOptions = ActionOptions {}, send: (keymap.Action) -> Msg)
pub fn View.action_at<Msg>(mut v: View<Msg>, id: u64, names: [str]) -> Option<keymap.Action>
pub struct ShortcutOptions { pub when: keymap.When = .Auto pub repeat: bool = false }
pub fn View.on_shortcut<Msg>(mut v: View<Msg>, keys: str, move msg: Msg, options: ShortcutOptions = ShortcutOptions {})
pub fn View.keys_of<Msg>(v: View<Msg>, action: str) -> str
pub fn View.chord_of<Msg>(v: View<Msg>, action: str) -> Option<keymap.Chord>
pub fn View.key_label<Msg>(v: View<Msg>, keys: str) -> str
pub fn View.can_run<Msg>(v: View<Msg>, action: str) -> bool
pub fn View.keys_held<Msg>(v: View<Msg>) -> str
pub fn View.run<Msg>(mut v: View<Msg>, move action: keymap.Action)
pub fn Cx.run<Msg>(mut cx: Cx<Msg>, name: str)
pub fn Scene.keys_wait(s: Scene) -> Option<f64>
pub fn Scene.expire_keys<S, Msg: Storable>(mut s: Scene, mut state: S, draw: (S, mut View<Msg>) -> (), on: (mut S, move Msg, mut Cx<Msg>) -> (), mut later: Vec<Later<Msg>>) -> Update needs { Gauge }
// native/memory.blood
pub struct Memory { pub env: Env pub locale: str pub texts: Texts = Texts {} pub wants_frame: bool pub wake_at: Option<f64> }
pub fn Memory.holds_focus(m: Memory, id: u64) -> bool
pub fn Memory.size_of(m: Memory, id: u64) -> Option<layout.Size>
pub fn Memory.extent_of(m: Memory, id: u64) -> Option<layout.Size>
pub fn Memory.spot_of(m: Memory, id: u64) -> Option<Spot>
pub struct Texts (all fields private)
pub fn Texts.new() -> Texts
pub fn Texts.size_of(t: Texts, text: str, s: style.TextStyle) -> Option<layout.Size>
pub fn Texts.ask(mut t: Texts, text: str, s: style.TextStyle)
pub fn Texts.guess(text: str, s: style.TextStyle) -> layout.Size
// gone: pub fn Memory.forget(mut m: Memory, live: Set<u64>)
// native/node.blood
pub struct Field: new pub label: str = ""
pub enum Role: new Meter, SpinButton
pub enum Orientation { Unset, Horizontal, Vertical }
pub struct ValueRange { pub now: f64 = 0.0, pub min: f64 = 0.0, pub max: f64 = 1.0 }
pub struct Access { pub role: Role = .None pub label: str = "" pub hint: str = "" pub value: str = "" pub range: Option<ValueRange> = .None pub orientation: Orientation = .Unset pub checked: Tri = .Unset pub selected: Tri = .Unset pub expanded: Tri = .Unset pub pressed: Tri = .Unset pub disabled: bool = false pub read_only: bool = false pub required: bool = false pub invalid: bool = false pub busy: bool = false pub level: u32 = 0 pub position: u32 = 0 pub count: u32 = 0 pub described_by: u64 = 0 pub controls: u64 = 0 pub active: u64 = 0 pub hidden: bool = false }
pub const WANTS_SELECT: u32 = 0x80000
pub const WANTS_LOAD: u32 = 0x100000
pub const WANTS_TEXT: u32 = 0x200000
pub const WANTS_ESCAPE: u32 = 0x400000
pub struct Node: new pub up: u64 = 0, pub stamp: u64 = 0
pub struct Anchor { pub to: u64 = 0 pub side: Side = .Bottom pub align: Across = .Start pub gap: f64 = 0.0 pub along: f64 = 0.0 pub margin: f64 = 8.0 pub flip: bool = true pub fit: bool = false pub match_width: bool = false pub point: layout.Point = layout.Point {} pub at_point: bool = false }
pub struct Spot { pub placed: placement.Placed, pub anchor: layout.Rect }
pub fn Spot.equals(a: Spot, b: Spot) -> bool
// native/places.blood
pub struct TextPoint { pub byte: u64 = 0 pub letter: Option<u64> = .None }
pub fn Memory.point_in(mut m: Memory, id: u64, at: layout.Point) -> Option<TextPoint>
pub fn Memory.caret_at(mut m: Memory, id: u64, byte: u64) -> Option<layout.Rect>
// native/post.blood
pub struct Post { pub of: str pub bytes: Vec<u8> = [] }
pub service Outside { fn opened() fn send(post: Post) fn next() -> Option<Post> fn settled() }
pub fn View.post<Msg>(v: View<Msg>, of: str) -> Option<Post>
pub fn Cx.post<Msg>(mut cx: Cx<Msg>, of: str, move bytes: Vec<u8>)
// native/scene.blood
pub struct Update { pub ops: Vec<Op> = [] pub commands: Vec<Command> = [] pub quit: bool = false pub used: bool = false }
pub fn Scene.send<S, Msg: Storable>(mut s: Scene, move given: Event, mut state: S, draw: (S, mut View<Msg>) -> (), on: (mut S, move Msg, mut Cx<Msg>) -> (), mut later: Vec<Later<Msg>>) -> Update needs { Gauge }
pub fn Scene.tick<S, Msg: Storable>(mut s: Scene, mut state: S, draw: (S, mut View<Msg>) -> (), on: (mut S, move Msg, mut Cx<Msg>) -> (), mut later: Vec<Later<Msg>>) -> Update needs { Gauge }
pub fn Scene.deliver<S, Msg: Storable>(...) : same parameters as before, needs clause changed (see native/scene.blood)
// native/signal.blood
pub enum Signal { Idle Input(Event) Env(Env) Locale(str) Frame Close Post(Post) }
// native/texts.blood
pub struct TextPart { pub id: u64 pub apart: bool pub mark: bool }
pub fn View.texts_in<Msg>(v: View<Msg>, id: u64) -> Vec<TextPart>
pub fn View.text_of<Msg>(v: View<Msg>, part: TextPart) -> str
pub fn View.tint_text<Msg>(mut v: View<Msg>, part: TextPart, from: u64, to: u64, color: style.Color)
// native/view.blood
pub fn View.scroller<Msg>(v: View<Msg>) -> Option<u64>
pub fn View.next_id<Msg>(v: View<Msg>, key: str) -> u64
pub fn View.latest<Msg>(v: View<Msg>, key: str) -> Option<u64>
pub fn View.skip<Msg>(mut v: View<Msg>, key: str)
pub fn View.is_off<Msg>(v: View<Msg>) -> bool
pub fn View.is_rtl<Msg>(v: View<Msg>) -> bool
pub fn View.numbers<Msg>(v: View<Msg>, id: u64) -> Vec<f64>
pub fn View.kept_text<Msg>(v: View<Msg>, id: u64) -> str
pub fn View.beside<Msg>(mut v: View<Msg>, id: u64, name: str) -> u64
pub fn View.size_of<Msg>(mut v: View<Msg>, id: u64) -> Option<layout.Size>
pub fn View.extent_of<Msg>(mut v: View<Msg>, id: u64) -> Option<layout.Size>
pub fn View.spot_of<Msg>(mut v: View<Msg>, id: u64) -> Option<Spot>
pub fn View.text_size<Msg>(mut v: View<Msg>, text: str, s: style.TextStyle) -> layout.Size
pub fn View.width_of<Msg>(mut v: View<Msg>, text: str, s: style.TextStyle) -> Option<f64>
pub fn View.point_in<Msg>(mut v: View<Msg>, id: u64, at: layout.Point) -> Option<TextPoint>
pub fn View.caret_at<Msg>(mut v: View<Msg>, id: u64, byte: u64) -> Option<layout.Rect>
pub fn View.holds_focus<Msg>(v: View<Msg>, id: u64) -> bool
pub fn View.key_at<Msg>(mut v: View<Msg>, id: u64) -> Option<Key>
pub fn View.key_up_at<Msg>(mut v: View<Msg>, id: u64) -> Option<Key>
pub fn View.key_here<Msg>(mut v: View<Msg>) -> Option<Key>
pub fn View.is_in_field<Msg>(v: View<Msg>) -> bool
pub fn View.is_pressing<Msg>(v: View<Msg>, id: u64) -> bool
pub fn View.was_pressed<Msg>(v: View<Msg>, id: u64) -> bool
pub fn View.focus_past<Msg>(mut v: View<Msg>, id: u64, back: bool)
pub fn View.amend<Msg>(mut v: View<Msg>, id: u64, change: (mut Node) -> ()) -> bool
pub fn View.is_inside<Msg>(v: View<Msg>, id: u64, around: u64, same_layer: bool = false) -> bool
pub fn View.has_pointer<Msg>(v: View<Msg>, id: u64) -> bool
pub struct TabStop { pub id: u64, pub role: Role, pub enabled: bool }
pub fn View.tab_stops<Msg>(v: View<Msg>) -> Vec<TabStop>
pub fn View.tab_only<Msg>(mut v: View<Msg>, stops: [TabStop], only: Option<u64>)
pub struct PressOptions { pub enabled: bool = true pub role: Role = .Button pub label: str = "" pub expanded: Tri = .Unset pub pressed: Tri = .Unset }
pub fn View.overlay<Msg>(mut v: View<Msg>, key: str, anchor: Anchor, move s: style.Style, move dismiss: Msg, wants: u32 = 0, move access: Access = Access {}, body: (mut View<Msg>) -> ())
pub fn View.finish<Msg: Storable>(move v: View<Msg>) -> (Vec<Node>, Memory, Vec<Msg>) requires v.open.len() == 1
// native/wire.blood
pub const WIRE_VERSION: u32 = 3
```
