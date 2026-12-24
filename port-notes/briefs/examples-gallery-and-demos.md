# Building plan: examples: gallery and demos (`examples-gallery-and-demos`, wave 6, machine A)

Written from reading only; nothing was compiled or run. "Unverified" marks what was not opened or not tried.
nsh paths are relative to `nsh/src/examples/`, ours to `scratchpad/read/`.

## 0. Read this first

- The audit is older than the code. Gallery pages for text, image, canvas, list, scroll area and drag exist.
- "Game with a frame loop, keys and sound" is wrong about nsh. `hopper/` is "Hopper Lab", a phone dashboard for
  lander hop tests: no game loop, no keys, no sound (only `setInterval` at `hopper/store.ts:71`, `hopper/ui.tsx:307,318`).
  The nearest thing to a frame-loop program is `bench/falling-notes/App.tsx`.
- nsh has two galleries. `gallery/` (TSX) is the richer one. `gallery-rs/*.test.tsx` test the Rust app in
  `gallery-rs/native`, which differs (its order book toggles "5 → 10", `gallery-rs/native/src/demos/stocks/book.rs:234`;
  the TSX one has a Select of 1, 3, 5, 10, `gallery/demos/stocks/Book.tsx:17`). Follow TSX; use the Rust tests as ideas.
- There is no `View.map`. A demo with its own `State`/`Msg` cannot be mounted in a gallery page unless its `draw`
  takes a `send: (Msg) -> M` closure, as base components do (`base/rich_editor.blood:45`).
- Gallery pages cannot start jobs (`scripts/gallery.py` wires only `draw_`, `on_`, `hear_` and service layers, no
  `do_job`). The gallery has no `*_tests.blood`. So: demos with a model, threads or network are their own packages
  under `examples/` with `rig` tests; gallery pages stay small showcases.

## 1. What exists on our side

- Page contract `scripts/gallery.py`: `examples/gallery/<k>.blood` declares `<K>Page` (all fields defaulted), `<K>Msg`,
  `draw_<k>`, `on_<k>`, first line `/// Group: Title`, optional `hear_<k>`, services via `on_<k>(..) needs {..}`.
  A new group ("Apps", "Styling", "Motion") has to be added to `GROUPS` in the script. All pages share one namespace:
  give private names a page prefix. Do not commit the generated `main.blood` (PORTING.md:122, :253).
- Frame and helpers `examples/gallery/parts.blood`: `Shell` :8, `frame` :32, `sample(v, key, title, body)` :107.
- Deps of the gallery (`examples/gallery/package.blood`): base, native, style, charts, richtext, prose, editing,
  codeedit, dnd, scrolling, system, appdata, icons and more. Not: net, work, tailwind, css, textview.
- `examples/*` are workspace members, so a new folder is picked up. Smallest package files:
  `examples/counter/package.blood` (`test_deps: [rig]`), with jobs `examples/foldersizes/package.blood`.

Features already done (checked):

| Feature | Where |
|---|---|
| Text page: sizes, spans and link, truncation, sides, scripts and RTL, selection | `examples/gallery/text.blood:12,23,31,37,41,47` |
| Pictures: fits, shapes, missing file, inline SVG | `examples/gallery/image.blood` (:8 data URL) |
| Lists: 100k rows, unequal rows, sticky heads, grid, chat end, sideways, empty | `examples/gallery/list.blood:59-133` |
| Scrolling: bars, fading edges, pull to refresh, snapping, follow end | `examples/gallery/scroll_area.blood:21-59` |
| Drag and drop: basket, previews, sortable, board, 5000 rows, files | `examples/gallery/drag.blood:50-98` |
| Canvas | `examples/gallery/canvas.blood`, `shapes.blood`, `charts.blood`, `more_charts.blood` |
| Box looks and transitions (part of Styles) | `examples/gallery/view.blood:46,55` |
| Share through the system sheet (part of share example) | `system/ask.blood:112,122`; asked in `examples/gallery/system.blood:86` |
| Code editor page (no language server) | `examples/gallery/editor.blood` |
| Rich editor, text view pages | `examples/gallery/rich_editor.blood`, `text_view.blood` |
| Terminal list benchmark | `examples/terminal_bench/main.blood` |

Not there: video, web view, shader, native element pages (no node kinds: `native/node.blood:171-181` has only Text,
Image, Field, Control, Scroll, Canvas; `desktop/host/bn_wire.h:18` likewise), Tailwind/Styles/Patterns, motion pages,
Stocks, Chat, Photos, Block editor app, LSP demo, Hopper, post editor, copy-UI folder, benchmark app, speech.

Library facts a demo needs:
- Timers: `v.every(key, ms, msg)` `native/moments.blood:90` (keeps the beat, drops beats missed in sleep);
  `cx.after(ms, msg, key)` :20, `cx.stop(key)` :27. Frame time is the `.Frame` input (`native/app.blood:65`,
  `needs_frame` :200); no FPS monitor or frame-time feed was found.
- Canvas: `v.canvas(key, style, drawing, rev)`; ops `packages/draw/draw.blood:39-70`, `PathOp` :6-16, `Blend` :24
  (has DestinationOut), paints :30. No text measurement inside a drawing: measure with `v.text_size`.
- Gestures: `v.on_pan`, `pan_of`, `on_pinch`, `pointer_at` (`native/gestures.blood:165-236`); `Pan`/`Pinch` carry
  phase, delta, speed, scale, turn (`native/touch.blood:51-80`).
- Lists: `base.list` with `more_at_end`, `ListEvent.MoreAtEnd`, `ListScroll.to_end` (`base/list.blood:11-136`).
  Pull: `v.on_pull(key, far, msg)` `native/scrolls.blood:50`; `on_scrolling` for header collapse.
- Images: `Image` takes a file path or `data:` URL only (`native/node.blood:58-73`). `packages/images` has `http.blood`,
  `loader.blood`, `cache.blood` but only console and images itself depend on it: no remote pictures in a window app.
- Network and work: `net/fetch.blood:26-124` (stream :70, SSE `events` :109), jobs `work/start.blood:82,109`, pattern
  `examples/webreader/main.blood` and `webreader_tests.blood` (`work_off` runs jobs in the test, `net.Scripted`).
  Other programs: `work.talk` `work/program.blood:98`.
- Motion: `packages/animate` has springs, timelines, keyframes, presets and nothing depends on it. `style` has
  `transition`, `animation(Keyframes)` (`packages/style/look_builders.blood:258`, Spin/Ping/Pulse... `effects.blood:66`).
- Styling: `packages/style` has gradient, shadow, mask, blur, filter, backdrop, blend, 3D turns, truncate
  (`look_builders.blood:14-232`, `text_builders.blood:161`), grid (`layout_builders.blood:79-162`), sticky :319. Only the
  GTK host draws most effects (`packages/style/effects.blood:5-6`). `packages/tailwind` exists; no user outside it.
- Editors: LSP needs are all in `base/editor_state.blood`: `EditorEvent` :93 (Complete, Propose, Hover, Define, Act),
  `diagnose` :474, `offer` :488, `propose` :508, `explain` :553. Rich text: `prose.Editor.html/markdown/counts/apply`
  (`packages/prose/editor.blood`, `markdown.blood:6,15`).

## 2 and 3. Open features: nsh behavior and our form

### 2.1 Gallery shell (`gallery/App.tsx`)

- Groups :127-176. Apps: Stocks "A live watchlist and a stock: candles, depth, the tape, a tick every 50 ms", AI Chat
  "Local Claude / Codex, streaming replies, web simulation", Photos "A long recycled list: images, pull to refresh,
  paging", Block editor. Styling: Styles "Corners, borders, shadows, clipping, 3D transforms", Tailwind, Patterns
  "Press feedback, a sheet, layout animation, input accessory, dialog options". Motion: Animations, Gestures, Physics,
  Collapsing header. Elements: Text, Image, Scroll, List, Canvas, Shader, WebView, Video, Drag and drop.
- Search filters by name or group, Enter takes the exact name else the first, Escape clears (:415-456). The sidebar is
  one tab stop with Up/Down/Home/End (:466-506). Last demo is stored (`lastDemo`; env NSH_GALLERY_DEMO,
  NSH_GALLERY_SECTION, :886-942). Content slides in 220 ms ease-out cubic (:644). Keys mod+k, mod+b, mod+[, mod+]
  (:1002-1055). Quit asks first (:1102-1120). Terminal hides Shader, WebView, Video (:182).
- Compare with `examples/gallery/parts.blood` before adding any of this; which parts are there was not checked one by one.
- Form: an app demo gets a gallery page only if it needs no job: `/// Apps: Stocks`, page holds `stocks.State`, calls
  `stocks.draw(s.app, v, send)`.

### 2.2 Stocks (new `examples/stocks/`: `market.blood` pure, `views.blood`, `main.blood`, tests)

Market (`gallery/demos/stocks/market.ts`):
- TICK 50 ms (:9), 1 simulated second a tick (:13), open 9:30, close 16:00 (:15,16), start 10:12 (:17), 10 book levels
  (:21), tape 40 (:23), block 8000 (:25), index base 4120.55 (:27), 160 issues (:29).
- 22 stocks `[code, name, sector, prevClose, sigma]` :126-149 (copy the table). Sectors in order Technology, Health,
  Finance, Consumer, Industrials, Energy. Trade size buckets Small <=500, Medium <=2000, Large <=7999, Block.
- Random is mulberry32 (:152-160), gauss Box-Muller (:162). Port with wrapping u32 arithmetic to get the same day.
  Price rounds to tick: 0.005 if prevClose < 10 else 0.01. Lot = 100*ceil(-ln r*6). Seed index*7919+17 (`makeStock` :173).
- History: 120 days; minutes by `price + (lean + gauss*sigma*0.45)*price - 0.002*(price-prevClose)` (:198).
- Each tick: unfocused trades with p 0.3 (:366), focused 1..3 times (:371); move gauss*sigma*last - 0.003*(last-anchor)
  (:374); block with p 0.035, times 8..23 (:380); depth loses size*0.3, at least 100 (:390); anchor wanders (:394);
  depth drifts `max(100, s+(t-s)*0.06+gauss*t*0.012)` (:324-328); index redrawn when a minute is added or every 4th
  tick (:434); each second (:438-465): other issues drift, breadth with thresholds 0.02 (:291), flow, pulse, stats.
- Focus seeds flow shares [.34,.31,.21,.14] (:489).
- Format: price 3 decimals if tick < 0.01 else 2; thousands commas; compact >=1e9 "B" 2 dec, >=1e6 "M" 2, >=1e4 "K" 1;
  "+" when >= 0.

Screens (`gallery/demos/Stocks.tsx`, `stocks/*.tsx`):
- Filters All, Gainers (>0, falling), Losers (<0, rising), Active (10 by turnover). Order changes once a second with a
  move animation (380 ms spring .84, :14). Empty "Nothing here right now". Footer "Simulated, fictional companies ·
  tick 50 ms · {ms} JS/tick · {updates} quotes/s" (ours: drop "JS").
- Layout: list 380 wide (:350), 320 when pane < 860 (:362); stock beside list when pane-380 >= 860 (:461), two blocks
  side by side when >= 560 (:463); else push a detail page (`base.nav_stack` `base/nav_stack.blood:99`).
- Top strip: "Composite", value, signed %, chevron flips, clock HH:MM:SS. Breadth bar 6 pt up/flat/down, "{n} up",
  "{n} flat · 160 issues", "{n} down", sector bars 22 pt rows, label 84, scale max(0.5, |mean|)*1.1.
- Row 64 pt on phones, 54 wide; code weight 600; price column 84. Sparkline 84x22, 24 points smoothed over 4 (:137-147),
  quadratic through midpoints, fill alpha .22 to 0, first fifth faded with destination-out, previous close dotted [1,3],
  line 1.25; a pulse ring 700 ms ease-out, at most one per 600 ms (:149,:172-175).
- Chart (`Chart.tsx`): periods Intraday, 1m, 5m, 15m, 1D; averages 5/10/20; body widths 1,5,7,9,5; pad right 54, top 8,
  bottom 18; height 216 (:38; 340 wide); step body+2; intraday span min(SESSION, ceil(max(60,len)*1.06)) (:121); volume
  40 high, gap 12; margin 8 % of range; scale eases at 0.06 a step, reset on period change (:135); 5 grid lines; 3 time
  labels; scrub with a readout.
- Quote (`Detail.tsx`): price 36 pt, day range bar (track 4, knob 14, spring 220/24, :32), stats Open, Prev close, Avg
  price, Amplitude, then Volume, Turnover, 120d high, 120d low behind "More figures"/"Fewer figures"; ranges over
  5/20/60/120 days (:181). Order: Quote, Chart, Order book, Tape, Depth, Flow, Ranges. Phone: trade bar at the bottom
  and a sheet; wide: dialog 400 (:472).
- Book (`Book.tsx`): depth canvas 120 high, redraw every 5 ticks, 12 ticks each side (:13), note "±12 ticks ·
  cumulative", legend Bids/Asks/Imbalance %; book shows 5 levels by default, rows 26.
- Tape (`Tape.tsx`): 8 rows of 28 (:7,:9), holds 12, refresh every 5 ticks (:24), slides new rows in 220 ms, at most 4
  (:30-33); legend At ask/At bid/Blocks; block rows tinted.
- Ticket (`Ticket.tsx`): buying power 250,000, quantities 100/500/1000/5000 (default 500) (:10,11); limit = last on
  open; price steps of one tick ("Lower the price"/"Raise the price"); fee max(1, cost*0.0003) (:118); over power the bar
  is red; "Review buy|sell" then "LIMIT · DAY", "Place ... order", banner "... order placed" for 2200 ms, out in 260 ms
  (:24-26); "simulated · nothing is sent".

Our form: `Market { stocks: Vec<Stock>, rng: u32, n: u64, .. }`, `pub fn Market.step(mut m)`, driven by
`v.every("tick", 50.0, .Tick)`; canvases rebuilt only when their `rev` changes (pass the rev you bump in `step`).
Plain `layout`/`style` for all boxes. Row reordering animation waits for motion (or `transition` if it moves a row).

### 2.3 AI Chat (new `examples/chat/`)

- Script data `gallery/demos/chat/scripts.ts`: models Swift, Deep, Vision; scenarios story, guide, reason, search (tool
  1600 ms), weather (1000 ms, Lisbon 21, high 24), code (python sieve, 1800 ms, output 1229), vision (a picture and
  trip-notes.pdf 2.4 MB), error (says "...planning session agreed on" then fails "The model is overloaded right now
  (error 529)."), offline (2600 ms) (:90-223). Free prompt: quote cut to 57 + "…" above 60 (:241). History: days
  "Monday, October 12", "Yesterday", "Today" (:272), 20 pairs each.
- Streaming (`Chat.tsx:124-131`): tokens `\s*\S{1,4}|\s+`, pause (1000/rate)*(0.55+rand*0.9) ms, rate 75 reasoning,
  40 text; screen updates once a frame. Before the first step 450 ms (:207), after thinking 350 (:218), tool pending
  450 then running its ms then 400 (:221-226), fail after 900 (:230). "Thinking… N s" (:403) then "Thought for N s"
  (at least 1, :216). Offline: banner, after its ms online, banner gone 900 ms later (:283-286), "Waiting for a
  connection" under the message (:391).
- Done: sound "ready" at .35 (:162), scroll to end after 360 ms if following (:170). Stop keeps the text, unfinished
  tools "cancelled", badge "Stopped", "You stopped this reply" (:417,:471). Error row with Retry, which replaces the
  message in place (:177-185). Actions Copy (tick for 1600 ms :348), Regenerate, Good reply, Bad reply (:476-486).
- Empty: "How can I help?" (:511), text by platform (:513), four cards guide "Markdown, a table, code", reason
  "Reasoning first", search "A tool call", vision "A photo and a file" (:28-34), chips for the rest (:757).
- Column max 820 (:49), own bubble max 82 % (:373). "Jump to the latest message" when scrolled up (:643). Composer:
  placeholder "Message {provider|model}" (:816), grows 20..100 px of content (:818), "Add", "Send" (dim at .35 when
  empty), "Stop generating" while replying (:830-845). Side list 280 with "New chat" (:877). Pictures: at most 2048 px,
  quality .85, size "N KB" or "x.x MB" (:304-307).
- Native nsh runs local CLIs (`chat/local.ts`: `claude --print ... --output-format stream-json --tools ""`, or
  `codex exec --json --sandbox read-only -`; prompt on stdin, 120 s, stderr tail 3000, error "Install X on PATH and
  sign in..."). See questions.
- Our form: `ChatState { messages: Vec<ChatMsg>, run: Option<Run { id, step, pos, .. }>, online, .. }`; the reply is a
  state machine advanced by `cx.after(ms, .Step(run_id), "reply")`, `cx.stop("reply")` is Stop. No job, so it can also
  be a gallery page. Random jitter: own seeded generator, so tests are exact. Draw replies with
  `base.text_view(v, key, source, o { streaming: true, caret: true, copy_code: true, press_pictures: true }, send)`
  (`base/text_view.blood:8,231`), rows with `base.list { alignment bottom, follow_end }`.
- Unverified: `chat/parts.tsx`, `chat/glyphs.tsx`, the plus menu's rows (`Chat.tsx:580-583`, 718-750).

### 2.4 Photos (new `examples/photos/` or a gallery page; no job needed)

- `gallery/demos/Photos.tsx`: 1000 photos, 200 more at the end (:17,:126). Title "{place[id%9]} {id, 4 digits}",
  author id%5 of Ada, Linus, Grace, Ken, Barbara, views (id*7919)%9800+120, "1.2k" (:14-34). Phone: rows with 56x56
  picture. Desktop: grid of columns >= 200 pt, at most 8 (`ui.tsx` `columnsFor`: floor((w-64+gap)/(min+gap)), gap 16),
  picture 4:3. Hero "Photo stream", "{n} photos, 200 more at the end[. Pull to refresh]". Refresh replaces the list
  after 800 ms (:118-123). Footer "Loading 200 more…" (:169). Compact bar 44 fades in between scroll 56 and 88, slides
  from -8 (:236-237); hero parallax: scroll -200,0,300 gives 0,0,150 (:145).
- Pictures are 12 remote JPEGs (`nsh-gallery-ui/photos.ts`, sizes 360x360 and small). We cannot show a URL in a window:
  generate 12 `data:image/svg+xml` pictures (as `image.blood:8`) or ship files. No network in tests either way.
- Test `gallery/tests/photos.test.tsx:4-13`: open Photos, "Ridge 0001" shown, more than 5 tiles, "Dunes 0057" not;
  scroll 4000: "Dunes 0057" shown.

### 2.5 Block editor (depends on rich editor own nodes)

- `gallery/demos/BlockEditorDemo.tsx`: document :38 (headings, bullets, to-dos, quote, numbers, table); blocks :92-129
  (text, h1-h3, quote, bullet, numbered, todo, code, divider, callout, 2 columns, toggle, table; groups Style, Lists,
  Insert); bar blocks h1,h2,h3,bullet,todo :132; marks bold, italic, underline, strike, code, highlight :134; colors
  gray, red, orange, green, blue, purple :166. "/" menu takes Up, Down, Enter, Tab :203. Mod-Shift-Up/Down move, Mod-D
  duplicate (:945), Escape selects the block, Shift-arrows a run (:897). Touch bar: add, outdent, indent, up, down,
  duplicate, delete, undo, redo (about :1005).
- About 27 tests in `gallery/tests/block-editor.test.tsx` (:24 to :499); their names are the spec.
- First step without own nodes: text, headings, quote, lists, to-do, code, divider, table with "/" menu and block moving.
  Callout, columns, toggle need own nodes. Whether prose's suggestion and block-move commands reach this far: unverified.

### 2.6 Code editor with a language server

- `gallery/demos/EditorDemo.tsx` with `lsp/server.ts` (a fake server in the app, no process): TypeScript sample
  `lsp/sample.ts` gets diagnostics, color swatches, hover card, F12 or Mod-click definition, completion on "." and
  Ctrl+Space, inline suggestion, code actions on Mod+., find bar (Aa, W, .*, replace all). Other languages have fixed
  diagnostics. Answer delays in ms: lint 40 (:692), semantic 30 (:712), hover 25 (:749), definition 30 (:757),
  completion 30, member 60 (:811), suggestion 50 (:844), actions 20 (:869).
- Ours: extend `examples/gallery/editor.blood` or a new page: a pure `fake_lsp.blood` answering each `EditorEvent`
  with `cx.after(delay, ...)`, then `diagnose/offer/explain/propose`. Exact rules of server.ts were only grepped: read
  it before porting. A real LSP client over `work.talk` is not what nsh shows.

### 2.7 Styles, Tailwind, Patterns (group "Styling")

- Section titles to mirror. `Styles.tsx`: Corners :76, Liquid Glass :184, Progressive blur :224, Borders :257, Shadows
  and glow :303, Gradient text :433, Clipping and layers :478, Clip path :559, Mask :634, 3D transforms :757, Numerals
  :802, Right to left :832. `Tailwind.tsx`: Stat grid :93, Buttons :126, Cards :164, Flex/grid :188, Palette :221,
  Shadows/rings :239, Gradients :280, Typography :297, Filters :324, Animations :348, Structural :381, Inputs :399.
  `Components.tsx`: Layout animation :82, Sheet :115, Press feedback :182, Input accessory :208, Keyboard :264,:389,
  Dialog options :283, Platform :344.
- Exact values inside the cards were not read. `gallery-rs/styles.test.tsx:42,54`: layer tiles take taps; "flip" lays a
  card right to left and back.
- Ours: `styles.blood` from `style` builders (state what only GTK draws); `tailwind.blood` needs dep `tailwind` and a
  decision how classes are applied (read `packages/tailwind/styled.blood` first; unverified); `patterns.blood` from
  base sheet/dialog. Clip path and gradient text: no builder was found.

### 2.8 Motion

- `Animations.tsx` cards: Native motion :80, Presets :235, Staggered entrance (70 ms) :302, Keyframes :380, Aurora :501,
  Easing :637, Side by side 1.2 s :754, Composition :870, Springs :966, Interpolation :1079, Hiding header :1153, Bounded
  drag :1219, Layout animation :1264/:1333, Shared element :1416, Shared bounds :1494.
- `Physics.tsx`: a 128 card dragged, released by mode spring / coast (decay 0.992, then home) / snap (position +
  speed*0.2 picks the corner); feels soft 90/12, bouncy 180/11, firm 420/32 (:14-16); grab lift spring 400/26, release
  300/24 (:42,:177); corners inset 14.
- `CollapsingHeader.tsx`: header 168 (220 touch), bar 44 (56); 20 weeks of 8 entries "Entry w.i" "(w*7+i*3)%60 min",
  row 36, week heading 28 sticky under the bar; picture moves at half speed, stretches x2 when pulled, title shrinks to
  .58, "160 entries, by week" fades over the first half; footer "That's all 160 entries". Buildable now with
  `on_scrolling` and sticky heads.
- `Gestures.tsx`: pan/pinch/rotation :71, press events :251, hit slop :375, pointer :406, hover :459, wheel (Ctrl
  zooms) :480. Buildable now on `native/gestures.blood`.
- Springs, keyframes, stagger need `packages/animate` wired to a frame source ("components that move" / core motion).
  Without that: a page driving `animate.spring` from `v.every("frame", 16.0, ..)`; check its API first (not read).
- Tests: `gallery/tests/animations.test.tsx:4,22,32,64,76` (presets switch and play; bounded drag range; shared element
  opens and returns); `gestures.test.tsx:5,17` (drag pans and reports distance).

### 2.9 Elements blocked on packages: video, web view, shader, native element, sound

- nsh `Media.tsx`: web view with inline HTML and messages both ways :30, a web site :81, video :134. `Shaders.tsx`:
  Glow :206, Plasma :225, Code rain :281, Hero :322, effect :419, transition :444, screen :459.
- Each is one page written by (or right after) its package; see briefs `sound-and-video-linux-and-web.md` and
  `web-view-linux-and-web.md` (suggested `video(v, key, it, style, label)`, `web_view(v, key, grant, page, style)`).
  Tests: `gallery-rs/media.test.tsx:5,28` (video buttons; posted message shown).
- Sound page `SoundDemo.tsx` + `nsh-gallery-ui/sound.ts`: ten names and purposes tap, select, toggle, open, close,
  success, warning, error, ready, attention; play at volume .6, rate 1; off switch stored under "sounds" = "on"/"off";
  switch sounds lower turning off; toasts sound by kind. WAVs and their MIT LICENSE in `gallery/sounds/` (copy both).

### 2.10 Hopper (new `examples/hopper/`)

- Tabs Flights (log, tilt), Plan (flight plan, throttle profile), Vehicle (mass, thrusters); hidden tabs stay mounted;
  "Hop log" page with 12 rows.
- `hopper/store.ts`: random a=1664525 c=1013904223 m=2^32 seed 11 (:6-10); 40 hops; failures at 6 abort "throttle low",
  17 hard "leg sensor", 23 abort "tilt 7°", 31 hard "gimbal sat." (:42); "now" refreshes each 30 s (:71). Plan defaults
  Hover, throttle 74, gimbal 6, hover 12 s, target 0/0/120, terrain nav on, legs at 30 on, auto abort off (:96-105).
  `flyHop` takes 900 ms (:138): throttle < 62 abort; apogee > 150 abort "over ceiling"; gimbal < 4 hard "gimbal sat.";
  else "hover N s"; drift 0.4 with terrain nav else 1.1 (:142-159). nsh's reset leaves auto abort as it was (:121-123).
- Profile canvas height 240, pad 20/20/28/28, draggable bezier handles, easings linear, easeIn .42,0,1,1, easeOut
  0,0,.58,1, easeInOut .42,0,.58,1, spring .3,1.25,.6,1; five phases Ignition 0, Climb 1.8, Hover 6, Descend 16,
  Touchdown 22; "Add phase" +2 s (Flare, Safe, Vent, then "Phase n"); "Preview"/"Playing…".
- Vehicle: dry 412, propellant 260, N2 12, max takeoff 720, dry cg 2.1, tank 1.4..3.6, height 5.2, load .85. Tilt chart
  24 s, limit 5, 3.4 sin(2.3t)e^-0.11t + 4.6 e^-((t-9.2)^2/0.5) + 0.35 sin(7.1t). Thrusters Q1..Q4 18.4/17.9/12.6/18.1,
  nitrogen 214/300. Mass and thruster drawings are hit-tested paths: ours hit-tests by own geometry.
- Colors: page #0d1014, card #151a20, inset #10141a, raised #1d232b, line #242b34, text #e8edf2, muted #8794a3, faint
  #566271, accent #3dd6c6, caution #f5b041, alert #f0607a; radii 20/12/999.
- `hopper/cards/*.tsx` and `ui.tsx` were only grepped: read them when building the cards.

### 2.11 Post editor (new `examples/post_editor/`, after rich editor inline atoms and suggestions)

- Triggers `$` stock "股票", `@` user "用户", `#` topic "话题"; trends 中立/看多/看空 = "0"/"1"/"2"; locale zh-CN;
  most block kinds off (`post-editor/App.tsx` head). HTML forms in `post-editor/README.md`: stock span with counter_id,
  name, trend; mention with member_id, name, text "@name"; hashtag with name, value "#name#"; `#` removes and adds a
  chip. Length is weighted (`post-editor/native/src/weighted.rs`, not read: read it).
- 13 test names in its tests: HTML round trip; `$` + Enter; keys cannot pick a stale result; "no matches" only on an
  empty reply; `@` by arrows; `#` to chips; press a row; Escape closes and typing does not reopen; press a tag opens the
  trend menu, undo; moving the caret does not export; Backspace removes a tag whole; HTML read back fills the name.

### 2.12 Component set to copy, benchmarks, share and speech

- `nsh-gallery-ui/README.md`: a set maintained with the examples, not a published API; looks import only theme, popup
  and icons, colors from tokens, no literals. Ours is `base` (styled, themed). `examples/copy_ui/` would copy a few looks
  (button, switch, field, menu) over `core` behaviors. Which `core` behaviors exist was not checked.
- Benchmarks `bench/README.md`: 200 buttons grid, 1000 recycled rows, 200 static cards, 1000 classes, inputs, table
  100000x20 (first page 200), rich editor 1000 paragraphs of 80, 5000-line document, markdown 40 KB, 300 node views,
  2000 link hints, falling notes (52 keys, 4 s fall, 32 s loop, 10 or 40 notes/s, seed*16807, six colors, glow 16).
  `bench/jank`: 10,000 rows of 44, spinner 1200 ms and pulse 600+600 ms loops; budgets frame 8.3 ms at 120 Hz, median
  gap <= refresh + 1 ms (`jank.py:16-21,:120`). Memory from `/proc/<pid>/smaps` (`gallery/tools/memory.py`).
- Ours: `examples/bench/` with one window app and a page chooser, plus `bench_tests` timing with `rig`/headless as
  `checks/speed.blood` and `examples/terminal_bench` do. A frame-time readout needs a source that was not found.
- Share and dictation `extra/App.tsx`: "share sheet: yes|no|checking", "shared: none"; trip "Weekend in Kyoto",
  https://example.com/trips/kyoto; "Share link", "Share file" (writes `kyoto-itinerary.txt`: "Saturday: Fushimi
  Inari\nSunday: Arashiyama\n"), "Share text", each anchored at its button (`Share.at`). `extra/tests/share.test.tsx:17-55`:
  no sheet gives "ERR_FEATURE_UNAVAILABLE_ON_PLATFORM"; a second share dismisses a held one. Speech (zh-CN, states
  idle/starting/listening/final/ended, errors "no-speech", "network", `speech.test.tsx:19-49`): we have no speech API.

## 4. Tests worth having

nsh tests that pin behavior:
- `gallery/tests/photos.test.tsx:4-13` (above).
- `gallery-rs/stocks.test.tsx:10`: clock advances after 500 ms; press Composite shows "Technology" and "... issues";
  Gainers hides ORBX; press ORBX shows Prev close, Order book, Time & sales; Sell, "Review sell", "Place sell order"
  gives "Sell order placed".
- `gallery-rs/chat.test.tsx:38`: offline shows "Waiting for a connection", then a reply with "Tuesday, November 3".
- `gallery-rs/chat.test.tsx:47`: reasoning shown while streaming, folded when done, "Thought for " reopens it.
- `gallery-rs/chat.test.tsx:59`: failed reply keeps partial text, "Retry"; retry yields "Planning: the launch moves to
  November 3." and no Retry.
- `gallery/tests/drag-and-drop.test.tsx:14-56` (refusing category, Escape, click selects, lower half moves after,
  drag near the bottom scrolls): check `drag.blood` and `base` tests before adding.
- `gallery/tests/sidebar.test.tsx:10`, `quit.test.tsx:6`, `storage.test.tsx:13` (opening count and note survive).

Attacks: market run for 100,000 ticks (no NaN, price > 0, tape <= 40); filter that empties the list; stock removed from
a filter while its detail is open; ticket quantity and price at limits, cost over power; chat: Stop before the first
token, Retry while another runs, New chat or page switch while a timer is pending (stale run id ignored), 100 KB prompt,
right-to-left prompt, emoji split by the token cut; photos: fling to the end, refresh during load-more; hopper: text
in the target fields, throttle 0 and 100, drag a handle outside the canvas; page change with a sheet or menu open.

## 5. Order of work (each step lands alone)

1. `examples/stocks/market.blood` with tests (seeded, pure). Then the views and `main.blood`.
2. `examples/photos` (generated pictures) and a gallery page; add "Apps" to `GROUPS`.
3. `examples/chat` scripted, over `text_view`; gallery page; local CLI only if decided.
4. Gallery pages that need nothing new: Styles, Gestures, Collapsing header, Physics (plain spring math), Patterns.
5. Editor with the fake language server.
6. `examples/hopper`.
7. `examples/bench` (falling notes, long list, grids); share demo in gallery or `examples/share`.
8. Tailwind page (after deciding dep and form); `examples/copy_ui`.
9. After other packages: motion pages (core motion, components that move); sound, video, web view pages; shader page;
   native element page; block editor and post editor (rich editor own nodes).

Not possible or not verifiable on Linux: speech and dictation; share sheet (`system/ask.blood:110-112`, read what Linux
does before promising a row); touch-only behavior (pinch by real fingers, pull to refresh by finger, sheets on phones:
testable with `rig` inputs only); embed-ios/android; H.264/AAC playback without extra GStreamer plugins (sound and video
brief); comparable frame budgets on a loaded machine or under xvfb. Web builds of these packages were not checked.
