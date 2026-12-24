# Building plan: "development session"

Paths: `r:` = the read copy (`scratchpad/read`), `n:` = nsh (`scratchpad/nsh/src`), `B:` = `scratchpad/blood-src`,
`pb:` = branch `port/bundler` of the read repository (`git -C r show port/bundler:FILE`).
"[unverified]" = not run or not opened. Nothing here was compiled or run.

## 0. Read this first

- The tool that this package extends is NOT in the trunk. `packages/cli/` (with `dev.blood`) and `packages/bundler/` are
  only on `pb:` (head 06da2c7). HEAD (29d30ff) has neither, and no `devtools/` or `testing/`. Merge or branch from `pb:` first.
- nsh keeps state over an edit only for TSX. A Rust app in nsh restarts and its state starts afresh
  (`n:website/docs/dev-server-and-debugging.md:143-151`). A Blood app is compiled, so nsh's Rust path is the parity bar.
  Keeping state (feature a) goes beyond it.
- The package's `touches` (`packages/cli/`, `devtools/`, `desktop/run.blood`) is too narrow: the prompt and overlay are
  drawn by the core (`native/`), and the channel needs a little host C. Report those as `core_changes`.

## 1. What exists on our side

| Feature | State | Where |
|---|---|---|
| Watch, build, swap, restart (always "auto reload") | on `pb:` only | `pb:packages/cli/dev.blood:50` (`dev_app`), `:93` (`Session.serve`), `:143` (`renew`) |
| Coalescing 40 ms; ignores `.git .blood node_modules` | on `pb:` | `pb:dev.blood:9`, `:83` |
| Which change counts (hidden, `build/`, nested checkout, editor temp files, test files; asset endings) | on `pb:`, tested | `pb:dev.blood:214`; `pb:packages/cli/dev_tests.blood:4,21,34,43,56` |
| Same bytes after a build leaves the app running | on `pb:` | `pb:dev.blood:157`, `:202` |
| Failed build leaves the old app running | on `pb:` | `pb:dev.blood:143-186` |
| App output in the terminal (inherited) | on `pb:` | `pb:packages/cli/tools.blood:200-204` |
| Stop: SIGTERM, 1 s, abort | on `pb:` | `pb:tools.blood:206-211` |
| `dev --target` | refused | `pb:dev.blood` `refuse_target`; options `pb:packages/cli/options.blood:83-94` |
| Channel for words between outside and app | done, unused for dev | `r:native/post.blood` (`Post`, `Outside`); `r:desktop/host/post.c:17-49` (`bn_post`, any thread) |
| Seam for a service around the app | done | `r:desktop/run.blood:156-192` drains `native.Outside.next()`, `:195-206` sends posts out; wrapper example `r:work/desk.blood:465` |
| Error in a handler does not end the app | DONE on phones only | `r:mobile/run.blood:44-48` (`recovers`), `:68-77` (`come_back`), `:105-113`; `r:mobile/android/host/jni.c:117-122`; test `r:mobile/run_tests.blood:222-242` |
| Backup/restore of a session, `Moment.Failed`, `View.on_failure` | done in core | `r:native/life.blood:280-345` |
| Same on desktop, terminal, web | open | only mobile calls `backup()`; web reports the trap and stops (`r:web/js/native.js:32-40,213`) |
| Update prompt, build errors in the window, several devices, session takeover, embedding connect, devtools, state kept | open | no code found |

## 2. How nsh behaves

### 2.1 Update prompt and auto reload
- The first build runs as it comes. Later builds are held when the host asks; a small button "Update ready · Reload" at the
  top. Click, or Cmd+R / Ctrl+R. Several saves make one prompt with the latest (`n:website/docs/...debugging.md:125-134`).
- Hold rule: apply at once if `!asks || running.is_none() || reached` (`n:crates/nsh-dev/src/client.rs:721`).
- A build error shows at once, prompt or not; the app keeps the last good build (`n:docs:131`). While a build is held, a later
  failed build re-raises the prompt for the held one (`n:crates/nsh-dev/src/client.rs:600-618`). `Building` is not shown while held.
- `--auto-reload` or `NSH_AUTO_RELOAD=1`: no prompt, a code change restarts at once; off by default (`n:docs:138-141`).
  Flag parsing is boolish (`n:crates/nsh-cli/src/main.rs:415`, test `:2091`). Test sessions always apply at once (`n:docs:134`).
- Desktop hosts ask; iOS, Android, web, terminal apply at once.
- Rust app: built while the app stays open, then the same prompt; reload starts it again (`n:docs:143-151`;
  `n:crates/nsh-cli/src/dev.rs:367` `rust_changed`: no asking client means Restart, else building, prebuild,
  restart-ready or error). Ready is sent again to hosts that connect later (`n:server.rs:443`). Test `dev.rs:1846`.

### 2.2 Linux host UI (`n:crates/nsh-platform-linux/src/dev.rs`)
- Status pill, top centre, margin-top 10, sides 16, middle ellipsis, not clickable: "Connecting to {url}…" (:107),
  "Dev server disconnected — reconnecting…" (:211), "Building…" (:240). CSS from :447: bg rgba(26,26,26,0.85), white,
  12px/600, padding 6px 14px, radius 999.
- Prompt: title :512, button :517; refresh icon 12px, gap 6, margin-top 10, tooltip "Apply the latest build (Ctrl+R)",
  accessible label = title. Light: bg #fafafa, text rgba(0,0,0,.8), border 1px rgba(0,0,0,.15), shadow 0 1px 3px
  rgba(0,0,0,.12), padding 3px 12px, 12px/600, hover #ececec, active #dedede. Dark: bg #2e2e2e, white, border
  rgba(255,255,255,.15), shadow rgba(0,0,0,.4), hover #3a3a3a, active #464646.
- Ctrl+R (:410-445): with a prompt apply it, else reload the latest (:365, :385).
- Overlay (:615-700): covers the window; bg rgba(30,31,34,.98), white; margins top 20, bottom 24, sides 16, gap 12.
  Title 14px/700 #ff6b6b ("Build failed" :247, "Uncaught error" :113, "This host cannot run the app" :251).
  "Copy" button 11px/600 rgba(255,255,255,.7), radius 4, padding 2px 6px, hover bg rgba(255,255,255,.12); becomes
  "Copied" (:647); copies "title\n\nmessage". Message monospace 11px, selectable; prose wraps, code scrolls sideways.
  Hint 11px, opacity .7: "Click to dismiss · Ctrl+R to reload" (:663). A click anywhere dismisses unless text is selected
  or the click is on Copy. Selection bg rgba(255,255,255,.35). A hidden window is shown.
- Applying a new build removes prompt and overlay (:565). Overlay also disappears on the next good reload;
  release builds never show it (`n:docs:323-345`).

### 2.3 Server, sessions, devices (network form; ours needs little of it on the desktop)
- Port 8790, paths /ws and /attach, message limit 64 MiB, protocol 2 (`n:crates/nsh-dev/src/protocol.rs:32-46`);
  hello within 5 s (`server.rs:937`). Client: poll 15 ms, log queue 1024 (drops when full), backoff 100 ms doubling to
  2 s, reset only after 5 s of progress (`client.rs:189-191,334-338`).
- Default bind is localhost; `--host 0.0.0.0` for phones; prints "dev server ws://…", "browsers: http://…",
  "devices on this network: ws://ip:port/ws" (`dev.rs:250`). LAN addresses: only en*/eth*/wl*, private IPv4 (`dev.rs:1066`).
- Terminal lines: "<device> connected, build N", "disconnected" (silent when closing), "<device> reloads the app"
  (`dev.rs:758`); "(model)" is dropped from a name unless two share the short name (`dev.rs:769`).
- Logs (`n:docs:196-244`; `n:crates/nsh-cli/src/logger.rs`): the app's own lines bare, prefixed "<device>: " only with
  several devices; "warn <device>: …", "error <device>: …"; `-v` / `NSH_VERBOSE=1` for more. While connected logs go to
  the server, else stderr as "{level:>5} {target} {message}" (`n:crates/nsh-dev/src/logging.rs`).
- Security to copy if a socket is ever opened: localhost default, Origin check (`server.rs:865`), address-only Host
  names against DNS rebinding (`server.rs:914`), attach from loopback without Origin, random token in a 0600 file.

### 2.4 Second start replaces the running one (`n:crates/nsh-cli/src/dev_port.rs`)
- Files per port in the cache dir `dev-sessions/`: `.lock`, `.takeover`, `.stop` ("stop\n"), `.app`, `.attach`.
- New session: take `.takeover` (else "another NSH session is already taking over port N" :120), write stop, print
  "replacing the NSH development session on port N" (:126), wait up to 10 s (`WAIT` :26) polling every 50 ms, else
  "timed out waiting for the NSH session on port N to finish cleanup; stop it or choose another --port" (:136).
- No PIDs, no killing: the owner polls the stop file (:30) and cleans up itself. The next owner clears a stale request.
- Without `--port`: the app's last port, then the first free of 100 (:28, :57); never stops another app.

### 2.5 Watching (for comparison; `pb:` already has its own)
- Debounce 30 ms (`dev.rs:25`), access events ignored (inotify reads), after a failed build any source or asset
  extension retries (`dev.rs:670`, `:990`). Excluded: tool folder, node_modules, nested checkout with `.git`,
  `watch.ignore` (`dev.rs:921`). `pb:` covers these except "widen after a failure", which it does not need (it watches all).

### 2.6 Embedding and web views
- Embedding API `AppView::connect_dev_server(url)`; connecting again replaces (`n:docs/dev/embedding.md` near :593;
  `n:crates/nsh-platform-linux/src/app.rs:481`). It loads script bytecode, so it has no direct Blood counterpart.
- Web view developer tools only in dev builds (`n:crates/nsh-platform-linux/src/native/web.rs:307-310`;
  macOS `setInspectable`, Windows `SetAreDevToolsEnabled`); `n:website/docs/web-view-and-video.md:561-566`.

## 3. The form in our library

### 3.1 Channel: a pipe, not a server (desktop)
- Tool to app: spawn with `stdin: std.sys.StdinMode.Pipe`, send with `IoChild.write_all`
  (`B:std/sys/process/capture.blood:515`; use of Pipe: `B:std/sys/process/io_tests.blood:1207-1215`), and set
  `BLOOD_NATIVE_DEV=1`. Today `start` inherits stdin (`pb:tools.blood:201`): add a second starter, keep `run` as it is.
  An app that reads stdin itself loses it under `dev`; say so in the docs.
  Writing to an app that just died must not kill the tool (SIGPIPE) [unverified how std handles it].
- Host: new `desktop/host/dev.c`: when the variable is set, `g_unix_fd_add(0, G_IO_IN|G_IO_HUP, …)`, split into frames
  `u32 length (LE) + bytes`, call `bn_post("blood-native.dev", …)`. Cap a frame (1 MiB is plenty; cut the build text in
  the tool). On EOF remove the watch and do nothing else. Windows/macOS hosts: same frames from a reader thread later.
  No change to the author's `main` and no layer to provide: this is why it beats an `Outside` wrapper.
- App to tool: no reverse channel. "Reload" makes the app quit with exit code 75; the tool starts the new binary if, and
  only if, one is waiting. An app that exits 75 with none waiting is reported as usual. 0 still ends the session
  (today's behaviour). Quit must pass the app's own close handlers by design choice: use `Command.Exit(75)`, not a
  close request, or an app with "are you sure" blocks the reload.
- With no variable set, nothing is watched or read: release builds behave as before.

### 3.2 Core: `native/dev.blood` (new, namespace `native`)
```
pub const DEV: str = "blood-native.dev"
@derive(Portable)  // whatever `letter` needs, see native/post.blood:42
pub enum DevWord { Building, Ready, Failed(str), Gone }
pub(..) struct DevNotice { ready: bool, building: bool, error: Option<str> }   // lives in Memory
```
- `native/app.blood` `.Post(post)` arm (:83, next to the `LETTER` case): `post.of == DEV` updates `mem.dev`, asks for a
  redraw, and never reaches the app's `on`. A frame it cannot decode is dropped.
- Draw it in `Scene.hear` right after `draw(state, mut v)` (`r:native/scene.blood:530`), inside the root, when `mem.dev`
  is set: `View.overlay`/`open_overlay` (`r:native/view.blood:912`), `View.open_press` (:801), `View.text`,
  `View.on_shortcut("mod+r", …)` (`r:native/keys.blood:319`). `mod` gives Cmd on macOS and Ctrl elsewhere.
  Trap: these take the app's `Msg`; the notice has none. Use `open_press`'s bool and set `mem` directly, and handle the
  shortcut by looking at the key event, or add a private non-`Msg` variant. The assert `v.open.len() == 1` comes right after `draw`, so close what you open.
- Ids must not collide with app keys: use a key such as "blood-native.dev". The overlay must not move focus, run the
  app's Escape handling, or be `MODAL` for the prompt. The error overlay should block input underneath.
- Colors are fixed (section 2.2), not the app's theme; light or dark by `mem.env`.
- Command out: the press produces `Command.Exit(75)` (or `.Post` with `of == DEV`, caught in `carry_out`,
  `r:desktop/run.blood:195`, if state must be saved first; see 3.4).
- Wire: nothing new. It is ordinary nodes; `Post` commands are already in `r:native/wire.blood:747`.
- Terminal host (`r:console/run.blood`) draws the same nodes; only its stdin is the terminal, so it needs another
  descriptor (inherit fd 3) or stays on auto reload. Recommend auto reload there, as nsh does.
- A click to copy the error uses the existing clipboard command.

### 3.3 Tool (`packages/cli/dev.blood`)
- New option in `DevOptions` (`pb:options.blood:83`): `auto_reload: bool` ("--auto-reload"), also
  `BLOOD_NATIVE_AUTO_RELOAD` (true for 1/true/yes/on). Default: ask (nsh desktop). This changes today's behaviour of `pb:`.
- `Session` gains `held: bool`. In `renew`: send `Building`; on failure send `Failed(text)`; on success with different
  bytes, when asking and the app runs, keep `next`, send `Ready`; else swap and restart as today. A later good build
  overwrites `next` (one prompt, latest). Back to identical bytes: drop held, send `Gone`.
- `build/dev/next/<file>` must survive until the swap; a new build writes there again, so build into it only when no
  swap is in progress (single loop: fine).
- App exit while held: start the held one. Crash with no build waiting: today's "waiting for a change".
- First build fails: no window exists, terminal only (nsh shows it in its already open host; we cannot without a
  separate shell app; leave it).

### 3.4 Keeping state (beyond nsh for Rust). Two ways; take A
A. Save and load (works with a plain restart).
- Opt-in entry, because `S: Storable` is all that `desktop.run` asks (`r:desktop/run.blood:13`):
  `desktop.run_keeping<S: Storable + bind.Pack, Msg: Storable>(…)`, or let the generated entry pick it.
- On reload: the app writes `header ++ S.pack` to the path in `BLOOD_NATIVE_DEV_STATE`, then exits 75. The new one reads
  it before `native.Session.new` (`r:desktop/run.blood:95-101`), deletes it, and falls back to the given state.
- `bind.Pack` is positional with no schema: a changed type can decode into wrong values. A check is mandatory:
  `bind.expect_header` (`B:std/bind/pack.blood:64`) plus the state ABI hash. `--state-type` writes
  `<out>.state-abi.json` (tests only cover HostExport and Dylib, `B:compiler/drive/build_tests.blood:579-597`; whether an
  executable gets it is [unverified]; `B:compiler/drive/build/targets.blood` sets it whenever not emitting IR). The tool
  compares old and new hash and passes "discard" or "keep". `--state-type` also turns off the dev image cache
  (`B:compiler/drive/build/image.blood:19`): measure the cost. Whether the hash covers nested types is [unverified]:
  test "field added in a nested struct" first. Limit 16 MiB per value; larger: say so and start afresh.
- Lost by design: scroll, focus, cursor, component state, running tasks. `on_appear` runs again.
B. Hot dylib: a host executable built with `--export-rt` keeps the window and the `std.hot` box; the app is
  `--emit dylib --state-type S` (`B:docs/guide/ffi.md:48`). `std.hot` refuses a box whose type ABI changed
  (`B:std/hot.blood:108-130`), which gives the "fallback to restart" for free. Working model with dlopen shim:
  `B:compiler/drive/build_tests.blood:521-575`. Obstacles: the dylib may not compile package C sources, so the `bn_*`
  host symbols must resolve from the executable [unverified]; `native.Session` and `Msg` live in the box, so the box ABI
  includes the core's types; old images must never be unloaded (strings may point into them, [unverified]); no iOS, no
  wasm (`B:docs/targets.md:11-30`); the flag `--export-rt` is hidden. Do a one-day spike before any of this.

### 3.5 Second start
- One session per app folder (both would write `build/dev/`; `pb:` has no lock). Files in `<app>/build/dev/`:
  `session.lock`, `session.takeover`, `session.stop`. Hold the lock with a non-blocking flock that lasts for the session
  (see `B:std/sys/fs.blood:1441` `with_lock` and `std.os.FlockMode`; a blocking wait cannot time out). Poll the stop file
  in the `serve` loop (its tick), stop the child, release. Messages and the 10 s as in 2.4, without port numbers.
  No PIDs, no killing. A dead owner's flock is free by itself; then delete its stale stop file.

### 3.6 Devices, phones, embedding, devtools
- Phones and browsers need build, serve, reload, overlay over the page, logs: that is the package
  "tool: web target and dev server" (wave 2), not yet on any branch with a `cli` folder. Do not build a second server
  here. After it lands, add: device name and level prefix on log lines (2.3), "Update ready" in pages only if asked
  (nsh applies at once on web and phones, so nothing).
- A native phone cannot load compiled code from the tool: live reload there is rebuild and reinstall. Say "not possible".
- Embedding program connecting to a session: only meaningful with B (hot dylib). Leave open, say so.
- Web view developer tools: the web view package does this ("inspector in development", wave 5). Only tell it what
  "development" means: the build the tool starts (the `BLOOD_NATIVE_DEV` variable).
- "The inspector joined": the overlay inspector belongs to "agent interface and inspector" (`devtools/`, not in the
  tree). When it exists, `dev --inspect` adds it; nothing to do before.

## 4. Tests worth having

From nsh (file:line, input, expected):
- `n:crates/nsh-dev/tests/roundtrip.rs:1605` host that asks, two builds: first runs, second held with one ready event.
- `roundtrip.rs:1672` test session: each build applies at once.
- `roundtrip.rs:1705` auto reload: each build applies without a prompt.
- `roundtrip.rs:1744` held full reload, older patches pending: they are dropped (ours: only the latest binary runs).
- `roundtrip.rs:1957` held update whose next build fails: the error shows and the good held one stays available.
- `roundtrip.rs:1880` reconnect to a new session: nothing held over (ours: restarted app has no notice).
- `n:crates/nsh-cli/src/dev.rs:1846` Rust change with an asking host: waits for reload.
- `dev.rs:1295` two changes in quick succession: neither is lost.
- `n:crates/nsh-cli/src/main.rs:2091` auto reload is off unless asked for.
- `n:crates/nsh-cli/src/dev_port.rs:392` second start while the first cleans up: waits; a third is refused.
- `dev_port.rs:422` owner never stops: timeout message, owner kept; next start clears the stale stop file.
- `dev_port.rs:437` same relative entry in two folders: two apps. `:456` different sessions run independently.

Ours:
- Core, no window needed: post `Ready` then the key `mod+r` gives `Exit(75)`; without a notice `mod+r` reaches the app.
- Core: a DEV post never reaches `on`; the app's tree and ids are unchanged apart from the added nodes.
- `Failed` with empty text; with 1 MiB and 100 000 lines (cut in the tool, overlay scrolls, frame time sane); one line of
  100 000 characters; right-to-left and mixed text in the message and under an RTL root; ANSI escapes stripped.
- Overlay while an app overlay, menu, modal, text field with IME or drag is open; `Gone` or `Ready` while the overlay is
  open; the focused field keeps focus after dismiss.
- Frames: half a frame, two in one read, garbage, a length of 4 GiB, EOF.
- Tool with `MemFs` and fake programs: failed build keeps the child; identical bytes; held then edited back; app exits
  on its own while held; app exits 75 with nothing held; SIGINT while held; stale `next/`.
- State: round trip; changed, reordered, nested-changed type discards; truncated file; missing file; oversized.
- One end-to-end run under Xvfb: edit a label, see the prompt, press Ctrl+R, see the new label.
- Desktop host change needs a real-widget check (rules in `PORTING.md`).

## 5. Order of work (each lands alone)

1. Precondition: `pb:` is in the trunk.
2. Session takeover (3.5) with the two `dev_port` tests. Tool only.
3. Channel and prompt: pipe, `dev.c`, `native/dev.blood` notice with `Ready`/`Building`, Ctrl+R, `--auto-reload`,
   docs. Changes the default to asking.
4. Error overlay: `Failed(text)`, Copy, dismiss.
5. State kept, way A, after the two spikes (sidecar for an executable; hash of nested types). If either fails, record
   it and leave state starting afresh, which equals nsh's Rust behaviour.
6. Crash recovery on desktop (optional): needs a trap caught around a turn. `@export` frames of a library return zero
   on trap (`B:docs/guide/ffi.md:25`), executables are not said to; then `Session.backup`/`restore` as mobile does.
   [unverified]; the audit says "Blood cannot catch a trap inside the program". Cheap interim: the tool restarts a
   crashed app with the last saved state and shows the terminal message.
7. Logs with device prefix and phones/browsers: after the web dev server package.
8. Spike for way B; devtools joins when `devtools/` exists.

Not possible or not verifiable on Linux: iOS and Android live reload of compiled code; Cmd+R and the macOS/Windows
hosts' pipe reading; Safari/WebView2 developer tools; a real phone on the network.
