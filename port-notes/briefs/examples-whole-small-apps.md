# Building plan: examples, whole small apps

Paths: nsh paths are relative to `scratchpad/nsh/src`; ours are relative to the repository (read in `scratchpad/read`).
Nothing here was compiled or run. "Unverified" marks what was not checked in code.

## 0. Read this first

- The dependency "one app for every platform" is not in the tree. Each platform gets a hand-written entry package
  (pattern: `examples/terminal_tasks` reuses `examples/tasks`).
- A web package links for the browser only; keep tests in another package (`web/host.blood`, top comment).
- No package in the tree builds `base` for wasm, and `base` depends on `termview` with `allow_ffi`
  (`base/package.blood`). Build `base` + `web` once before planning the web task app. Unverified either way.
- Drivers for tests: `rig` (`packages/rig/rig.blood:48`) and `console.open` (`console/driver.blood:40`).
- "components: surfaces" is in part here: `base/alert_dialog.blood:23`, `base/context_menu.blood:32`.
- "requests and sockets" is here (`net/`). "macos: services and surroundings" does not block anything on Linux.

## 1. What exists, and which features are done

| Feature | State | Where |
|---|---|---|
| Task app, pages, saved data, 3 platforms | partly | one page `examples/tasks/main.blood:22-102`; tests `examples/tasks/tasks_tests.blood:8,21,32`; terminal entry `examples/terminal_tasks/main.blood`. No detail page, no nav, no saving, no web entry |
| Own title bar and menu bar app | parts only | `examples/gallery/title_bar.blood`, `menu_bar.blood`, `context_menu.blood`; `base/title_bar.blood:78`, `base/menu_bar.blood:33` |
| Tray app that lives on | parts only | `examples/gallery/system.blood` (tray, autostart, `ShowWindow` at :138); `system/ask.blood:101` |
| Page showing each key | no | `examples/gallery/keyboard.blood:13-19` shows the last key down only: no code, repeat or release |
| Form, checked and sent to a local server | no | parts: `base/field.blood`, `base/input.blood`, `net/request.blood:130,149` |
| Files + socket + running program | no | `examples/foldersizes` (files, a program), `examples/webreader/main.blood` (requests); nothing has a socket |
| Own C code behind the interface | no example | `web/checks/main.blood:145-147` + `web/checks/package.blood:6` (own JS functions); `checks/package.blood:5-7` (own C file) |
| Tests with the driver and pictures | for existing examples | screenshots: `scratchpad/shot.sh` under Xvfb; console: `Driver.snapshot` (`console/driver.blood:74`) |

## 2 and 3. Each open feature: nsh behavior, then our form

### 2.1 keys (`examples/keys`)

nsh (`examples/keyboard-capture/App.tsx`):
- Title "Keyboard capture" 26 bold `#1f2328`. Text (15, `#57606a`): "Tab to the button. Hold Space, press Shift, release
  Space: nothing is counted. A plain Space counts once. Escape and Shift+Space are taken by the policy." (:35-38)
- Page `#f4f5f7`, padding 24, top 64, gap 16; card white, radius 16, padding 24, gap 12; button `#0969da`, radius 12,
  vertical padding 14, text "Count: N" 18 bold white, accessible name "count"; lines monospace 13, gap 4 (:33-57).
- The card captures `escape` and `shift+space` and hears down and up (:39-41).
- Line: `<down|up> <key> <code or em dash> <held>[ repeat][ defaultPrevented]`; held is `ctrl+alt+shift+platform`
  joined with `+`, or `plain` (:20-28). Newest first, at most 8 (:28).
- Release of Space while Shift is held counts nothing, although the press was a plain Space (:6-9).

Ours:
- Outer view: `v.capture_keys(["Escape", "shift+Space"], ...)` (`native/captures.blood:27`; spelling of the Space
  stroke unverified, check `keymap`). Downs come to it; ups with `v.key_up_at(id)` (`native/view.blood:404`); downs not
  captured with `v.key_at(id)` (`:383`). `native.Key` has `key, code, mods, down, repeat`.
- State `{ presses: u64, events: Vec<str> }`, `Msg { Heard(native.Key), Count }`. Count with `base.button`.
- There is no browser default, so `defaultPrevented` has no meaning. Print " captured" for keys the capture took.
- Differences to show honestly: GTK turns Space/Enter on a press node into a press and sends the app no key down or up
  (`desktop/host/gtk_input.c:875-889`), so "up Space" never appears there on the button; Escape with an overlay
  becomes dismiss (`:879`). The doc of `key_up_at` says a terminal reports no key ups (`native/view.blood:403`); `console/run.blood:347` asks for
  the kitty keyboard protocol, so some may (unverified). Web listens keydown and keyup
  (`web/js/input.js:103-104`); what it sends for Space on a button is unverified.
- Whether `capture_keys` also swallows the up, or lets the button press on release, is unverified: write the test first.

Tests (rig; `Rig.key` sends a down only, without code and repeat, `packages/rig/rig.blood:192`, so build ups with
`r.send(id, .Key(native.Key { key: " ", down: false }))`):
- Tab to button, Space: count 1, a line starts "down".
- Space down, Shift down, Space up with SHIFT: count 0.
- Escape: line shows captured; focus stays on the button.
- 9 keys: 8 lines, newest first. A repeat shows " repeat". A composing key: no crash. An empty `code` prints the dash.

### 2.2 tray (`examples/tray`)

nsh (`examples/tray/App.tsx`, `nsh.json`, `tray.svg`):
- Window "Focus", 300x280, not resizable, not maximizable, close does not close (`nsh.json`). id `com.example.focus`.
- Lengths 15, 25, 50 min (:15); start 25:00 (:22-23). Clock `m:ss`, seconds padded to 2 (:18).
- Tick 1000 ms; at 0: stop and bring the window forward (:35-41). Start at 0 first reloads the length (:33).
  Reset stops and reloads (:44-47). Choosing a length sets it and resets (:48-51).
- Close hides the window (:55). Tooltip: running `Focus: <ceil(left/60)> min left`, else `Focus` (:75).
- Menu: "Hide Focus" or "Show Focus" by visibility; "Pause" or "Start"; separator; "Open at Login" (checked as the
  system says); quit role (:81-86). Click on the icon focuses the window (:80).
- Login state is read at start, on each show/hide, and after each change; a failed change is only a warning (:61-70).
- Status: "Focusing" / "Session done" (left 0) / "Paused" (left < length) / "`<n>`-minute session" (:92-99).
- View: big tabular clock, small status, progress bar `(1 - left/length) * 100` named "Session" (:102-113); three
  buttons "15 min" etc, the chosen one marked (:114-126); "Pause" / "Resume" (0 < left < length) / "Start"; "Reset"
  disabled when not running and full (:127-143); footer "Focus stays in the tray when closed." ("menu bar" on macOS, :144-146).

Ours:
- `system.run` with `system.App { id: "com.example.focus", name: "Focus", width: 300, height: 280 }`
  (`system/app.blood:13-45`, `main` shape in the comment above `run`). `WindowOptions` has no maximizable; resizable
  false with `cx.window(...)` (`native/event.blood:442`).
- Tick: `cx.after(1000.0, .Tick, key: "tick")`, `cx.stop("tick")` (`native/moments.blood:20,27`). Use `Env.now` to
  avoid drift only if wanted; nsh counts ticks.
- Close: `v.on_close(.Leaving)` (`native/life.blood:90`). On `.Window`: `system.ask(mut cx, .ShowWindow { tag:
  "window", show: false })`. On `.Quit`/`.Logout`: `cx.quit()`, or the app cannot be quit (`life.blood:86-92`).
- Do NOT rely on `v.quit_mode(.Asked)`/`cx.show_window` on Linux: the GTK host reports no `hide` ability
  (`desktop/host/gtk.c:319` says only `stick`), so closing would end the app (`native/life.blood:188`).
  `Ask.ShowWindow` works there through `system` (`system/host/linux_window.c:570-571`). Whether the app loop stays
  alive with the window hidden is unverified; try it first.
- Visibility: keep `shown: bool` in the state, updated on every show/hide and from `.Window` events
  (`system.WindowState.visible`, `system/window.blood:35`); how to get that event is unverified.
- Tray: `.Tray { tag: "tray", tray: menus.Tray { icon, tooltip, menu, takes_clicks: true } }`
  (`packages/menus/tray.blood:10-24`). `takes_clicks` is needed for a click to reach the app
  (`system/host/linux_menus.c:459`). Re-ask only when tooltip, shown, running or login change.
  Events: `system.listen` (`system/event.blood:117`), `.TrayClicked`, `.MenuChosen { id, role }`; role `.Quit`
  calls `cx.quit()` (as `examples/gallery/system.blood`). Whether the Linux host loads an SVG path is unverified.
- Autostart: `.Autostart { tag, set: .None }` reads, `.Some(bool)` writes; answer `.Autostart { tag, on }`,
  failure `.Failed` (`system/desk.blood:59`, `system/autostart.blood`).
- Progress: `base/progress.blood:21`.
- Linux without a tray panel shows no icon (`system/host/linux_menus.c:487` waits for one). Then a hidden window can
  only come back by starting the app again (`App.single`, `.Launched` -> show). Handle `.Launched`.

Tests: nsh's only one, window visible and not minimized at start (`examples/tray/App.test.tsx:5-8`). Ours, with
`system.Event.post` (`system/event.blood:133`) and `Ask.of` on the posts (`system/ask.blood:246`): close asks hide and
does not quit; `.Quit` quits; tick from 0:01 gives "Session done" and asks show; Pause keeps the rest, "Resume";
choosing while running stops; Start at 0:00 gives full length; failed autostart keeps the old check mark.

### 2.3 desk (`examples/desk`, own title bar and menu bar)

nsh (`examples/desktop/App.tsx`, no nsh test):
- Title "nsh desktop" (rename). Log newest first, at most 12 (:22); wrap on (:20); title bar hidden (:21), height 40 (:71).
- File: New mod+n "File > New"; "Open..." mod+o "File > Open"; Save mod+s disabled; separator; Recent > notes.txt
  "Recent > notes.txt"; off macOS separator + quit role labelled "Exit" (:25-36).
- Edit: undo, redo, separator, cut, copy, paste, selectAll (:39-47). View: Word Wrap (check), "System Title Bar"
  mod+shift+t (checked when not hidden), separator, full screen (:50-61). Window: minimize, zoom, separator, close (:65).
  macOS app menu first: about, sep, hide, hideOthers, showAll, sep, quit (:76-87).
- Bar: padding left/right = window controls + 8, gap 2, `#e8eaef` light / `#1b1e25` dark; app name 13 weight 600,
  margin right 8, `#1f2328` / `#e6e8ec`; off macOS the menu buttons (pad 10x4, radius 6, hover 10%, pressed 15%,
  stays pressed while open) open the menu below the bar; spacer; "Search" field 180x26, pad 8, radius 6, font 13,
  `#ffffff` / `#111318` (:100-146). Divider 1, `#d5d8de` / `#2a2e37` (:149).
- Page `#f4f5f7` / `#111318`, padding 24, gap 12; "A title bar of the app's own" 22 bold; text 14 `#59636e` /
  `#9aa1ad`: "Drag the bar to move the window, double-click it to maximize. The search field and the menu buttons stay
  clickable. Title bar area: H high, L left, R right." (:150-157).
- "Context menu" `#4f46e5` (pad 14x8, radius 8): "Say hello" -> "Context > Say hello", "Disabled" disabled, sep,
  "Word Wrap" check (:159-171). "Toggle title bar" `#0f766e` (:172-177). "Word wrap: on|off"; log lines "bullet line" (:180-183).

Ours:
- `base.title_bar(mut v, "bar", options) { ... }` (`base/title_bar.blood:64-80`; its heights are per OS, pass
  `height: 40`). It draws the window buttons and drag area itself. Hidden or system bar is `cx.window(native.
  WindowOptions { framed: !hidden })` (GTK: `desktop/host/gtk_window.c:168`); with the system bar draw a plain row.
- `base.menu_bar(mut v, "menu", items, base.MenuBarOptions { ... }) { id => .Menu(id.clone()) }`: draws itself only on
  Linux, Windows and terminals (`base/menu_bar.blood:45`), handles shortcuts and F10. Items with `menus.submenu`,
  `menus.action`, `menus.check`, `menus.standard(role)`, `menus.separator()` (`packages/menus/item.blood:61-73`).
  Put it inside the title bar (nsh's buttons are a menu bar there). Fit inside a title bar is unverified.
- A role item without id: Quit and Close ask `.Quit`, Minimize, Zoom are done (`base/menu_panel.blood:459-467`);
  others come back by name (`:475-483`; names `packages/menus/role.blood:40-55`). The app maps `undo`..`selectAll`
  to `cx.edit(...)` (`native/fields.blood:212`) and `toggleFullScreen` to `cx.fullscreen(!v.env().frame.fullscreen)`.
  `cx.edit` acts on the focus: after a pick from the bar the focus may no longer be in the field. Test it.
- Label "Exit": set `title` on the standard item (check `menus.Item` for how).
- Context button: `base.menu_button` (used at `examples/tasks/main.blood:57`) is the simplest "menu below a button".
- The package says "own title bar and menu bar": no need for `system`; `.MenuBar` of `system` is the platform's bar.

Tests: rig: Ctrl+N logs "File > New"; Ctrl+S logs nothing; Word Wrap flips the text and the check; Ctrl+Shift+T swaps
bars and asks `framed: true`; 13 lines keep 12; menu open while the bar is toggled off (removed while open);
right-to-left locale: controls side swaps; window 200 wide: bar does not push the buttons off.

### 2.4 form (`examples/form`)

nsh (`examples/gallery/demos/Form.tsx`):
- E-mail pattern `^[^@\s]+@[^@\s]+\.[^@\s]+$` (:293). Rules: "8 or more characters", "Upper and lower case",
  "A number", "A symbol" (`[^\w\s]`) (:296-301). Score 0 if empty else rules met; labels Empty, Weak, Fair, Good,
  Strong; tones neutral, danger, warn, info, up (:303-305).
- An error shows only once the field was left or a submit happened: name (trimmed empty) "Enter your name"; e-mail
  "That address needs an @ and a domain" or, if empty, "Enter your e-mail"; password (< 8) "Use at least 8 characters" (:537-540).
- A check mark: name trimmed length > 1, e-mail matches (:593,609). Phone "+1 555 0100" is free (:639).
- Submit touches all three; errors: status (danger) "1 field needs attention" / "N fields need attention"; else no
  second submit, button "Creating…", after 900 ms "Account created for NAME <EMAIL>" (:549-564).
- Placeholders "Ada Lovelace", "ada@example.com", "At least 8 characters"; password masked with a button "Show the
  password" / "Hide the password"; name capitalizes words (:590-636). Return moves to the next field (:126-127).
- An error shakes the field (9,-8,6,-4,2,0; 45 ms each; not with reduced motion), again on every submit (:84-103).

nsh sends nothing (a timer). The package asks for a server: POST JSON `{name,email,password,phone}` and show the
success line on 2xx. Decide the failure text (nsh has none); suggest "The server did not answer" and keep the input.

Ours:
- `State { name, email, password, phone, touched: u8, reveal, sending, status }`; fields with `base/field.blood` /
  `base/input.blood` (option names as used at `examples/webreader/main.blood` and `examples/tasks/main.blood:27`; check
  the field component for error text, password, autocomplete).
- `run_working` + `net.Live` as webreader; job `Send(body)` with `net.post(url).with_json(...)`
  (`net/request.blood:130`); `work.start(mut cx, "send", job)` replaces a running one.
- Server: `net` has no public server. Either a small program on `std.sys.Net` (as `net/server_tests.blood` does) or a
  script like `net/checks/server.py`, bound to 127.0.0.1. Never log the password.

Tests: `examples/gallery/tests/form.test.tsx:44-50` (empty submit: "3 fields need attention", "Enter your name"; typing
"Ada" removes it); `:52-60` ("Ada Lovelace", "ada@example.com", "Analytical1!": "Creating…" then "Account created for
Ada Lovelace..."); `:62-70` ("abc1" is "Weak"; reveal; add "DEF!" -> "abc1DEF!", "Strong"). Ours with
`net.Scripted([net.answers_with(...), net.breaks(...)])` (`net/scripted.blood:34,60`) and `work.answers`
(`work/desk.blood:564`): assert method, URL and body in `Script.asked`; status 500; refused; second press while
sending sends once; spaces-only name; 1 MiB name; right-to-left name and e-mail; Return in the last field submits.

### 2.5 files (`examples/files`)

No nsh example of this exists; the package text is the specification: load, show, save and send files, with a socket
and a running program.
- Suggest one window: path field + "Open" (dialog through `system` `.Files`, `examples/gallery/system.blood:42-45`),
  text view or input, "Save", "Send", a socket pane (connect, say a line, hang up), a program pane (start, type a line,
  end input, stop).
- Jobs: `work.read_text` / `work.write` (atomic) / `work.stat` (`work/files.blood:51,60,109`; 64 MiB and 10000 names
  limits). Send: `net.post(url).with_parts([...])` (`net/request.blood:143-157`).
- Socket: job runs `net.talk(socket, t, hear)` (`net/socket.blood:334`), `on` uses `net.say`, `net.hang_up`
  (`:308,315`). Program: `work.talk` (`work/program.blood:98`; `.Started/.Out/.Err` at :50-57) with `work.send_text`,
  `work.end_input`, `work.cancel` (`work/start.blood:109-122`). Which program: `cat` on Linux and macOS; none
  guaranteed on Windows.
- The same local server as 2.4 gives `/upload` and a WebSocket echo (`net/checks/server.py` has both kinds).
- On the web there are no files or programs: desktop only. Say so in the page comment.

Tests: files under `/tmp` as `examples/foldersizes` tests do; `net.chats` (`net/scripted.blood:37`) for the socket.
Attacks: missing file, a folder, non-UTF-8, empty file (saves 0 bytes), over 64 MiB, save to a read-only folder, very
long line, window closed while the program runs, hang up before open, a second "Open" while the first read runs.

### 2.6 own_code (`examples/own_code`)

nsh: `examples/rust-exports` (module, class, component, native view, GPU view) and `examples/host-echo` (page host).
- `Ledger.format(1234.5)` = "$1,234.50", -3 = "-$3.00" (`native/src/ledger.rs:78-90`); `copy` returns the character
  count and counts copies (:36-41); `fetchRate` gives 0.05 after 300 ms (:57-60).
- Gauge: max 100, step 10 (the app passes 25); press gives value+step, or 0 if that passes max; percent clamped; full
  bar in the destructive color (`native/src/gauge.rs:33-95`).
- App: accounts "Savings" 120 and "Checking" 40 (`App.tsx:13-14`), Deposit $25, Move $30, Accrue at the fetched rate
  or 0.01 (:128-141).
- host-echo: `echo({n:1})` returns it; `post note {n:2}` comes back as event `noted`; `tick` at once and every 1000 ms
  (`host.js:6-13`).

Ours:
- A C file in the package (`ffi: Ffi { symbols: ["own_*"], common: Link { c_sources: ["own.c"] } }`, shape of
  `checks/package.blood:5-7`), `pub extern service Own { fn format(amount: f64, mut out: [u8]) -> u32 = "own_format" ... }`
  (shape of `web/checks/main.blood:145-147`), dependents need `allow_ffi`. An account is a handle from C that is freed
  (a linear struct). `on` under `desktop.run` carries no effects in its type (`desktop/run.blood:13-16`): call C from a
  job, or post and answer in an `Outside` layer (`native/post.blood:18-27`, `Cx.post` :80). A C thread posting ticks
  into the app is unverified (`desktop.Bell` is the likely door).
- Gauge and meter: an ordinary Blood component and `base.progress`.
- Own native view and GPU view: NOT possible now. `native/node.blood:6` has no kind for it; the native-element package
  did not land (`land.log:86`, conflict). State that in the example and leave it out.
- Web half: same service, JS functions given to `run()` as `imports` (`web/js/native.js:475,516-519`;
  no name may start with `bn_`, `:115`).

Tests (values from `examples/rust-exports/App.test.tsx:7-25`): "$1,234.50"; "Copied 32 characters", "Copies so far: 1";
"Rate: 5%"; "Deposited: $145.00", "Heard: 145"; "Checking: $70.00"; "Accrued: $116.15", "Savings: $116.15".
Echo: `host-echo/App.test.tsx:5-31`. Attacks: output buffer too small, empty string, NaN and huge amount, transfer
larger than the balance (nsh's answer is in `native/src/account.rs`, not read), use after close.

### 2.7 tasks_app (`examples/tasks_app`)

nsh (`examples/tasks`):
- Start: 1 "Read the coding guides" done, 2 "Write the first page" open; next id 3 (`store.ts:10-14`). Add trims; blank
  adds nothing (:23-27).
- List page "Tasks": field "New task", Return adds and clears; "Add" disabled while blank (`pages/TaskList.tsx:10-32`);
  rows about 48 high, title and "Done" / "Open", press opens the task (:34-45).
- Detail page "Task": title; switch "Done"; button "Remove" (destructive outline) asks "Remove this task?" with
  "Cancel" (cancel) and "Remove" (destructive); only "remove" goes on: first back, then delete
  (`pages/TaskDetail.tsx:11-36`).
- Header: "Back" only when there is more than one page; phones use the system's header (`components/Header.tsx:9-13`).

Ours:
- Keep `examples/tasks` as it is (it has its own tests and terminal entry). New: `tasks_app` (core, tests, desktop
  `main`), `tasks_app_term`, `tasks_app_web` (folder names are free).
- `State.nav: structure.NavStack<Route>` with `enum Route { List, Detail(u64) }`; `base.nav_stack(mut v, "nav", s.nav,
  { step => .Nav(step) }) { move route, mut v => ... }` (`base/nav_stack.blood:41-99`, `nav_page` :382; example
  `examples/gallery/nav_stack.blood`); `nav.push` / `pop` (`packages/structure/nav_stack.blood:125,141`). A detail
  whose id is gone draws an empty page, no crash.
- Dialog: `base.alert_dialog(mut v, key, open, surfaces.AlertOptions, o) { answer => .Answer(answer) }`
  (`base/alert_dialog.blood:23`). Switch `base/switch.blood:37`; list `base/list.blood:136`.
- Saved data (nsh's example has none; the package asks for it): store `{next_id, tasks}` as JSON
  (`@derive(std.Json)`); write after every change to the tasks, not to the draft.
  - Core: `on` does `cx.post("tasks.save", json)`; `main` loads before it starts and passes the `State`.
  - Desktop and terminal: an `Outside` layer around `run_in` (`desktop.run_in`, `console.run_in` at
    `console/run.blood:76`) writes with `appdata.StorageFile.open(dir)` / `set` / `save`
    (`packages/appdata/storage_file.blood:61,93`; folder from `AppDirs.of`, `packages/appdata/dirs.blood:79`). The layer
    also has to keep handing out the platform's posts as `desktop.Alone` does (`desktop/host.blood:90-95`).
    Stacking a layer this way is unverified.
  - Web: `web.saved` in `bn_start`, `web.save` where `bn_step` hands `on` its effects (`web/page.blood:54,68`;
    `examples/web/main.blood` for the two exports).
  - Damaged storage is set aside and the app starts fresh (`StorageTrouble`); show a line. A failed save must not
    lose the list in memory.

Tests (`examples/tasks/App.test.tsx`): :4-11 Add disabled; type "Ship it", Add: row appears, field empty; :13-20 open
"Write the first page", flip the switch, back: row reads "... Done"; :22-33 open "Read the coding guides", Remove,
dialog titled "Remove this task?", answer Remove: row gone, one dialog. Ours in addition: Cancel and Escape keep it;
back by Escape and Alt+Left; blank Return adds nothing; save and load round trip; corrupt and empty file; 10000 tasks;
right-to-left and very long titles (row needs `min_w(0.0)` to cut off); task removed while its page is open.

## 4. Pictures and the attack list

The tests above are per app. Pictures: one screenshot per app with `scratchpad/shot.sh APP TITLE OUT [drive]` (light,
and dark where the app sets its own colors: keys and the tray clock use fixed or theme colors, check contrast), plus a
`Driver.snapshot` for the terminal task app. nsh's keyboard page and host page are fixed light colors; with theme colors
they read in dark too.

## 5. Order of work (each step lands alone)

1. keys: no dependencies, finds what hosts send.
2. form + the local server.
3. files, reusing the server.
4. desk.
5. tray: first try hide and show on X11; if a hidden window ends the loop, that is a host bug to report.
6. own_code: desktop, then the web half.
7. tasks_app: desktop + tests, then terminal, then web (after the `base` wasm check).

Also: `base` is one flat namespace with tests, so prefix names in example packages that could collide; `State` and
posted types must be Storable, and services used by `on` under `run_working` shareable (`scratchpad/for-others.md:31,119`).
New folders need no registration: `examples/*` is already a workspace member (`workspace.blood`).

Not possible or not verifiable on this Linux machine: own native view and GPU view; macOS menu bar, app menu, traffic
lights, login item; Windows tray and snap; a real tray icon needs a StatusNotifier panel (Xvfb has none: verify the
D-Bus side as `system/checks` does with its stand-ins); key ups in a terminal without the kitty protocol; login start
after a real logout.
