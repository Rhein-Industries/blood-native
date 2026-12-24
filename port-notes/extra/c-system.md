You move one finished component track of `blood-native` (a port of Native Shell, nsh, to Blood) onto the unified core and land it: port/c-system.
Read first, completely: /tmp/claude-0/s/582132403189/scratchpad/PORTING.md (rules, paths, the queue wrapper $S/bb, traps, how components, hosts and the core work) and /tmp/claude-0/s/582132403189/scratchpad/CORE.md if it exists. The trunk is the branch `nsh-port`, checked out in /home/user/blood-native; never edit or commit there. Three other machines land on the same trunk: `/tmp/claude-0/s/582132403189/scratchpad/sync.sh` brings the local one up to date; run it before you make a worktree or merge `nsh-port`. Your worktree is /tmp/claude-0/s/582132403189/scratchpad/wt/c-system on the branch port/c-system, your temporary folder /tmp/claude-0/s/582132403189/scratchpad/tmp/c-system (make it). Start every command with `cd /tmp/claude-0/s/582132403189/scratchpad/wt/c-system &&`. nsh is in /tmp/claude-0/s/582132403189/scratchpad/nsh/src, paths of nsh are relative to it.
The machine has 4 cores for eight agents: check and test only the packages you change while you work, keep commands short, run slow ones in the background with long limits. Before a picture wait 1.5 s.
LANDING: `/tmp/claude-0/s/582132403189/scratchpad/land.sh /tmp/claude-0/s/582132403189/scratchpad/wt/c-system` (in the background, up to 2 hours; it queues, lands everything that waits here together, checks and tests the whole tree and pushes; you can go on working meanwhile). Commit first. Exit 3 is a conflict: `/tmp/claude-0/s/582132403189/scratchpad/sync.sh; git merge nsh-port`, resolve so that both sides keep working, test, call it again. Exit 5 or 6: something in the whole tree breaks because of you or of the merge: find the cause, repair, call it again. Never skip or weaken a test to get through. Work that did not land does not exist for the others.
Commits end with the two attribution lines PORTING.md gives; no model names in anything you commit. Do not open pull requests, do not touch `main`. Your reply is data for the coordinator, not a message to a person.

It was NEVER REVIEWED: compare it with nsh option by option and key by key, attack it (huge and empty data, long and right-to-left text, changes while it is open, two with the same key, small windows) and repair what you find. The branch port/c-system is in this clone. Make the worktree: `git -C /home/user/blood-native worktree add /tmp/claude-0/s/582132403189/scratchpad/wt/c-system port/c-system`. Unfinished work of an earlier agent is saved as the commit refs/wip/c-system: `git merge --ff-only refs/wip/c-system` brings it into the branch; look at what it did and go on from there. The reports of the earlier agents are at the end of this file. Then:
1. `git merge nsh-port`. The unified core has already taken in what this branch added to `native/`, `desktop/`, `packages/rig` and `packages/kept`, partly under other names: take the trunk's side there and adapt the component (/tmp/claude-0/s/582132403189/scratchpad/CORE.md has a table of old and new names; /tmp/claude-0/s/582132403189/scratchpad/adapt/ may hold a ready patch). If the core truly lacks something, add it again on top, the smallest way, with a test. In model packages keep both sides' repairs.
2. Remove work-arounds that the core made needless (it mirrors rows for right-to-left text now, wraps rows, reports focus correctly, sends wheel, keys and drags to nodes that want them).
3. Run its tests and lint, build the gallery, drive its page in a real window with mouse and keyboard, light and dark, and look at the pictures. Repair what is broken.
4. Land. Return the report.

---- REPORTS ----
build system {
 "summary": "The new package system/ gives an app its file dialogs, message boxes, notifications, clipboard, links, single instance, autostart, global shortcuts, tray icon, menu bar, kept window size, recent files and sleep inhibition on Linux. An app asks from `on` with system.ask and gets each answer or later event back as a message through system.listen; this needed a small post mechanism in native/ and desktop/, committed separately as 159d80a. All 863 Blood tests pass and all 101 checks of a real app against stand-in D-Bus services pass, also under address and undefined-behaviour sanitizers; no real desktop panel, notification daemon, portal or Wayland session was available to try, and macOS and Windows only answer every request with an honest failure.",
 "components": [
  "system (public API, wire format, app start, layer between window and desktop): system/{package,app,ask,event,wire,desk,placement}.blood, tests in system/wire.blood and system/desk_tests.blood",
  "desktop entry, deep links, default app for a scheme, autostart: system/{desktop_entry,links,autostart}.blood, tests in system/desktop_entry_tests.blood and system/desk_tests.blood",
  "C interface for every platform: system/host/system_host.h; placeholder that refuses every request on macOS and Windows: system/host/none.c",
  "Linux host: system/host/linux.h, linux.c (single instance, window placement, dispatch), linux_files.c (dialogs, opening, reveal, trash, message boxes, recent files), linux_clipboard.c, linux_notices.c (notifications, badge), linux_menus.c (StatusNotifierItem tray, dbusmenu, AppMenu registrar), linux_shortcuts.c (GlobalShortcuts portal), linux_awake.c (portal, ScreenSaver, logind)",
  "End-to-end checks: system/checks/{package,main}.blood (app steered by second starts), system/checks/desktop.py (stand-in services on a private bus, xdotool, xclip), system/checks/run.sh",
  "Gallery page: examples/gallery/system.blood",
  "Core change: native/post.blood, native/post_tests.blood, desktop/host/post.c, desktop/{host,run}.blood"
 ],
 "missing": [
  "Asking the app before it quits, and session end handling: the core always quits when the window closes, so closing to the tray is not possible either (hiding through ShowWindow is); this needs a change in the core",
  "Several windows and dialogs over a certain window: the core has one window",
  "Request attention, dock menu and jump list: not part of the task and nothing equivalent was written for Linux",
  "Asking whether notifications are permitted: Linux has no such question for apps outside a sandbox",
  "SVG tray icons painted as templates: only files named *-symbolic.svg are painted in the text color, other pictures go out as they are",
  "Printing: nsh has none",
  "macOS and Windows hosts: only the C header and a file that answers Failed exist",
  "Recent files, idle inhibition and native message boxes are additions; nsh has none of them"
 ],
 "tests_passed": 863,
 "tests_failed": 0,
 "seen_in_window": [
  "Gallery page System in light and dark, looked at in pictures",
  "Mouse: Copy text, Paste text (text and HTML came back), Paste a picture, Paste files, tray icon, shortcut, keep awake, notify, recent files, autostart buttons, with their answers listed on the page (no service was running there, so tray, shortcut, awake and notify show their honest failures)",
  "Open files dialog opened by mouse and closed with Escape, answered with no files",
  "Save dialog: typed a name with the keyboard, Enter, the path came back",
  "Message box: opened by mouse, answered with Tab and Space and with Enter",
  "Not looked at, only checked by desktop.py on a real window under Xvfb: hide and show, resize kept over a restart, second start handing over its arguments, tray menu, notifications, shortcuts, menu bar and inhibition against stand-ins"
 ],
 "committed": "3a1e564",
 "core_changes": [
  "Commit 159d80a, native/: Post, service Outside, View.post, Cx.post, Input.Post, Command.Post and Signal.Post, so that code outside the window can answer the app as a message; one test in native/post_tests.blood",
  "Commit 159d80a, desktop/: host/post.c with bn_post, bn_posted and bn_read_post (any thread, all platforms, needs only bn_wake), host.blood with next_post and the layer Alone, run.blood with run_in, which takes a native.Outside; desktop.run behaves as before",
  "A host with a run loop of its own (web, Android, terminal) has to call native.Outside and hand over Signal.Post itself, else posts are dropped there; nothing else in it changes",
  "scripts/gallery.py: the generated main now starts with system.run instead of desktop.run, and examples/gallery/package.blood depends on system, menus and appdata, because desktop.run drops the requests of the System page. main.blood was restored and has to be generated again after the merge, else the page does not compile",
  "Wanted, not made: a way for the app to refuse or delay Close, for apps that live on in the tray",
  "Wanted, not made: scripts/check.sh should also call system/checks/run.sh"
 ],
 "open_issues": [
  "Tested only against stand-ins on a private bus and under Xvfb without a window manager; not with a real GNOME or KDE panel, notification daemon, xdg-desktop-portal or on Wayland",
  "The menu bar outside the window works only on X11 with com.canonical.AppMenu.Registrar and answers Failed elsewhere, also on Wayland",
  "bn_sys_start waits for the bus while it looks for an app that runs already",
  "none.c was compiled on Linux only; the package was not built for macOS or Windows",
  "blood lint exits 0 with one advice in packages/rig/rig.blood line 31, which comes from base and was left alone",
  "The gallery's sample row does not wrap when it is wider than the window (examples/gallery/parts.blood, shared); the System page uses shorter rows instead",
  "The leak check showed no leak that starts in system/host, but the binary was stripped, so this was judged by the library functions in the traces"
 ],
 "public_api": "pub struct App { id: str, name: str, width: f64 = 960.0, height: f64 = 680.0, single: bool = true, keeps_window: bool = true, schemes: Vec<str> = [], opens: Vec<appdata.FileType> = [] }\npub const LINKS: str\npub const POST: str\npub fn run<S, Msg: Storable>(app: App, move state: S, draw, on) -> u8 needs { desktop.Host, Backend, std.sys.Env, std.sys.Fs, std.sys.Process }\npub fn run_in<S, Msg: Storable>(app: App, move state: S, draw, on) -> u8 needs { desktop.Host, Backend, native.Outside, std.sys.Env, std.sys.Fs, std.sys.Process }\npub extern service Backend\npub layer Desk(app: view App, launch: view appdata.Launch, mode: WindowMode): native.Outside\npub enum WindowMode { Normal, Maximized, FullScreen }\npub enum Ask { Files, OpenUrl, Alert, Clipboard, CopyFiles, Notify, Withdraw, WithdrawAll, Badge, Tray, RemoveTray, MenuBar, Shortcut, RemoveShortcut, KeepAwake, LetSleep, Autostart, Recent, ShowWindow }\npub struct Alert { title: str, text: str = \"\", buttons: Vec<str> = [], cancel: Option<u64> = .None, preferred: Option<u64> = .None }\npub struct NoticeButton { id: str, label: str }\npub enum RecentChange { Nothing, Add(str), Forget(str), Clear }\npub fn ask<Msg>(mut cx: native.Cx<Msg>, a: Ask)\npub fn Ask.post(a: Ask) -> native.Post\npub enum Event { Done, Failed, Files, Chosen, Text, Image, Has, Autostart, Recent, ShortcutReady, NoticePressed, NoticeClosed, TrayClicked, TrayOpens, MenuChosen, ShortcutPressed, Launched, Link, Open }\npub struct RecentFile { path: str, mime_type: str = \"\", at: f64 = 0.0 }\npub fn listen<Msg>(mut v: native.View<Msg>, message: |move Event| -> Msg)\npub fn heard<Msg>(v: native.View<Msg>) -> Option<Event>\npub fn Event.of(p: native.Post) -> Option<Event>\npub fn Event.post(e: Event) -> native.Post\npub fn Event.tag(e: Event)\n// core\npub struct native.Post { of: str, bytes: Vec<u8> = [] }\npub service native.Outside { opened(); send(post: Post); next() -> Option<Post>; settled() }\npub fn native.View.post<Msg>(v: View<Msg>, of: str) -> Option<view Post>\npub fn native.Cx.post<Msg>(mut cx: Cx<Msg>, of: str, move bytes: Vec<u8>)\npub fn desktop.run_in<S, Msg: Storable>(title, width, height, move state: S, draw, on) -> u8 needs { Host, native.Outside }\npub fn desktop.next_post() -> Option<native.Post> needs { Host }\npub layer desktop.Alone: native.Outside needs { Host }",
 "pictures": [
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-system/light-end.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-system/light-save.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-system/darkp-alert.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-system/g-after.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-system/g-dialog.png"
 ]
}
running: build textview, build diff, review tree, review table, review dnd, review system, review chrome, review terminal, review plot, review editor, resume textview, resume diff
