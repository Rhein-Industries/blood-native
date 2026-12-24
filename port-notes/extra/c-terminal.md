You move one finished component track of `blood-native` (a port of Native Shell, nsh, to Blood) onto the unified core and land it: port/c-terminal.
Read first, completely: /tmp/claude-0/s/582132403189/scratchpad/PORTING.md (rules, paths, the queue wrapper $S/bb, traps, how components, hosts and the core work) and /tmp/claude-0/s/582132403189/scratchpad/CORE.md if it exists. The trunk is the branch `nsh-port`, checked out in /home/user/blood-native; never edit or commit there. Three other machines land on the same trunk: `/tmp/claude-0/s/582132403189/scratchpad/sync.sh` brings the local one up to date; run it before you make a worktree or merge `nsh-port`. Your worktree is /tmp/claude-0/s/582132403189/scratchpad/wt/c-terminal on the branch port/c-terminal, your temporary folder /tmp/claude-0/s/582132403189/scratchpad/tmp/c-terminal (make it). Start every command with `cd /tmp/claude-0/s/582132403189/scratchpad/wt/c-terminal &&`. nsh is in /tmp/claude-0/s/582132403189/scratchpad/nsh/src, paths of nsh are relative to it.
The machine has 4 cores for eight agents: check and test only the packages you change while you work, keep commands short, run slow ones in the background with long limits. Before a picture wait 1.5 s.
LANDING: `/tmp/claude-0/s/582132403189/scratchpad/land.sh /tmp/claude-0/s/582132403189/scratchpad/wt/c-terminal` (in the background, up to 2 hours; it queues, lands everything that waits here together, checks and tests the whole tree and pushes; you can go on working meanwhile). Commit first. Exit 3 is a conflict: `/tmp/claude-0/s/582132403189/scratchpad/sync.sh; git merge nsh-port`, resolve so that both sides keep working, test, call it again. Exit 5 or 6: something in the whole tree breaks because of you or of the merge: find the cause, repair, call it again. Never skip or weaken a test to get through. Work that did not land does not exist for the others.
Commits end with the two attribution lines PORTING.md gives; no model names in anything you commit. Do not open pull requests, do not touch `main`. Your reply is data for the coordinator, not a message to a person.

It was NEVER REVIEWED: compare it with nsh option by option and key by key, attack it (huge and empty data, long and right-to-left text, changes while it is open, two with the same key, small windows) and repair what you find. The branch port/c-terminal is in this clone. Make the worktree: `git -C /home/user/blood-native worktree add /tmp/claude-0/s/582132403189/scratchpad/wt/c-terminal port/c-terminal`. Unfinished work of an earlier agent is saved as the commit refs/wip/c-terminal: `git merge --ff-only refs/wip/c-terminal` brings it into the branch; look at what it did and go on from there. The reports of the earlier agents are at the end of this file. Then:
1. `git merge nsh-port`. The unified core has already taken in what this branch added to `native/`, `desktop/`, `packages/rig` and `packages/kept`, partly under other names: take the trunk's side there and adapt the component (/tmp/claude-0/s/582132403189/scratchpad/CORE.md has a table of old and new names; /tmp/claude-0/s/582132403189/scratchpad/adapt/ may hold a ready patch). If the core truly lacks something, add it again on top, the smallest way, with a test. In model packages keep both sides' repairs.
2. Remove work-arounds that the core made needless (it mirrors rows for right-to-left text now, wraps rows, reports focus correctly, sends wheel, keys and drags to nodes that want them).
3. Run its tests and lint, build the gallery, drive its page in a real window with mouse and keyboard, light and dark, and look at the pictures. Repair what is broken.
4. Land. Return the report.

---- REPORTS ----
build terminal {
 "summary": "The terminal view is finished and committed on port/c-terminal, together with a new package `shell` that runs real programs on pseudo-terminals, and the gallery page runs the user's own shell in it. All 853 tests of the repository passed with a freshly generated gallery main.blood, 30 of them mine (16 terminal, 4 box drawing, 10 shell), and I drove the page in a real GTK window with mouse and keyboard in light and dark. Two limits matter most: the pictures were taken with a small local fix to desktop/host/gtk_canvas.c that is NOT in the commit (the branch `core` already has it right), and the macOS code of `shell` has never been compiled or run.",
 "components": [
  "Terminal view: base/terminal.blood (drawing and input), base/terminal_state.blood (state, messages, events, search), base/terminal_boxes.blood (draws U+2500 to U+259F as shapes so that frames have no gaps), base/terminal_tests.blood (16 tests), base/terminal_boxes_tests.blood (4 tests), base/package.blood",
  "Pseudo-terminal package: packages/shell/shell.blood, packages/shell/watch.c (one thread that polls all descriptors and calls bn_wake), packages/shell/shell_tests.blood (10 tests), packages/shell/package.blood, package.lock",
  "Gallery page: examples/gallery/terminal.blood (real shell, sample of colors, lines, wide characters and links, read-only log, own colors, disabled), examples/gallery/package.blood, scripts/gallery.py (pages can now need services and report outside news)"
 ],
 "missing": [
  "Replaceable emulator (nsh's TerminalEmulatorFactory): the view always uses termview and vt, no second emulator exists",
  "cursorClass and cursorStyle: only the cursor's shape, color and blinking can be set",
  "Theme token font-mono: the font is the option `font`, by default \"monospace\"",
  "Middle-click paste and the primary selection: neither host reports the middle button as a pointer event",
  "A terminal role for screen readers: native has no such role, so only a label is set",
  "A sound for the bell: it flashes and tells the app, native has no sound"
 ],
 "tests_passed": 853,
 "tests_failed": 0,
 "seen_in_window": [
  "Typing commands, `ls --color`, vim with syntax colors, typing and mouse clicks, top, less with the wheel (light)",
  "tmux with three panes: click into the vim pane and type, click into the lower pane and run a command (light and dark)",
  "`seq 1 1000000` in 1.6 s, and `yes` stopped with Ctrl+C",
  "Drag selection, double click for a word, triple click for a line, Ctrl+Shift+C checked with xclip, Ctrl+Shift+V as a bracketed paste, the dialog for a risky paste",
  "Search: Ctrl+Shift+F, typing, up button, match case, closing gives the focus back (light and dark)",
  "Scrollback with the wheel, Shift+Home and Shift+End, and the scroll bar",
  "Link underlined under the pointer; the click that opens a link is covered by tests only",
  "Dead key composition at the cursor",
  "Bell flash and count",
  "Resize by the font size button and by the window, checked with `stty size`",
  "Shell ending with 0, with 3 and by hang up, and starting again",
  "Cursor as block, bar and underline, blinking, and as an outline without the focus",
  "Sample of all underline kinds, bold, dim, italic, inverse, struck, 256 and true colors, CJK, emoji, box lines; read-only, own colors and disabled (light and dark)"
 ],
 "committed": "abd8ca58ca94afe114d455b71396427b93ed7aeb",
 "core_changes": [
  "2c4dcf2 (taken from the editor branches): a node can take typed text, compose with input methods, paste and measure text; changes native/ and the GTK host. The terminal cannot take input without it",
  "e47cacb: same content as the editor branch's d8b42a1; GTK keeps what a node cuts off away from the pointer, and the tests of typed text compile again",
  "a60a4c7 (cherry-picked): View.key_up_at and View.numbers, needed for key releases and for kept numbers",
  "b7b57b4: new `desktop.run_with`, which is `run` with a function that is asked each round for news from outside the window. `run` now calls it. It has no test of its own, because an extern service cannot be replaced in a test; it was exercised only through the gallery",
  "NEEDED, not committed: desktop/host/gtk_canvas.c on this branch reads the wire twice in MAX(bn_f32(in), 0) at line 284 and CLAMP(bn_f32(in), 0, 1) at line 289, so everything drawn after the first dashed line or alpha is lost. `core` and port/h-core no longer do this. My pictures used a local fix, which I reverted",
  "NEEDED: a host rebuilt on port/h-core or AppKit must support typed text (WANTS_TEXT, Compose, Paste, TypeAt), or the terminal takes no input there"
 ],
 "open_issues": [
  "With the restored examples/gallery/main.blood, as PORTING.md asks, `blood check` refuses the gallery package on this branch (no variant `Terminal`) until scripts/gallery.py writes main.blood again, which land.sh does. The 853 passes and the clean check were with the generated file",
  "`core` was not ready (its head did not begin with \"Unify the core\"), so I did not merge it. A trial merge conflicts in desktop/host/bn_wire.h, desktop/host/gtk.c and native/app, core_tests, memory, scene and signal",
  "Until the gtk_canvas.c fault is gone, the committed branch itself loses what is drawn after a dashed underline in a real window",
  "macOS: packages/shell is written for it but was never compiled or run there. Windows: starting a program fails with an error",
  "On this GTK host PageDown and some other keys also scroll the page around the terminal; port/h-core handles this",
  "packages/layout on this branch ignores wrap(), so the row of buttons on the page is cut off in a narrow window",
  "Every package that depends on `base` now needs `caps: [.Env], allow_ffi: true` on that Dep if it provides the shell, and `caps: [.Env]` otherwise",
  "tmux takes an Escape directly followed by a mouse click as plain text. The bytes looked right in the pictures, but my recording of them was empty, so this is concluded from the pictures",
  "Lint reports nothing in my files; the five remaining findings are in menus, rig and the vt dependency"
 ],
 "public_api": "// base\npub fn terminal<Msg>(mut v: native.View<Msg>, key: str, s: TerminalState, move o: TerminalOptions = .., send: (move TerminalMsg) -> Msg)\npub struct TerminalOptions { label, read_only, enabled, scrollback, font, font_size, line_height, ansi, cursor, cursor_color, cursor_blink, flashes, own_links, guards_paste, send_composing, word_characters, style }\npub enum TerminalCursor { Program, Block, Bar, Underline }\npub enum TerminalEvent { Data(Vec<u8>), Resize { cols, rows }, Title(str), Bell, Directory(str), Open(str), Risky { text, lines, controls }, Focus(bool) }\npub fn TerminalState.new() -> TerminalState\npub fn TerminalState.update<Msg>(mut s, move msg: TerminalMsg, mut cx: native.Cx<Msg>) -> Vec<TerminalEvent>\npub fn TerminalState.write<Msg>(mut s, bytes: [u8], mut cx: native.Cx<Msg>) -> Vec<TerminalEvent>  // also write_str, reset\npub fn TerminalState.paste<Msg>(mut s, text: str, mut cx: native.Cx<Msg>) -> Vec<TerminalEvent>  // also paste_clipboard\npub fn TerminalState.copy_selection<Msg>(s, mut cx: native.Cx<Msg>) -> bool\npub fn TerminalState.selected_text(s) -> str  // also select_all, clear_selection\npub fn TerminalState.text(s) -> str  // also title\npub fn TerminalState.size(s) -> (u64, u64)\npub fn TerminalState.focus(mut s)  // also is_focused, clear_input, clear_scrollback\npub fn TerminalState.scroll_by(mut s, rows: i64)  // also scroll_to_end, scroll_to_top\npub fn TerminalState.scroll_to_prompt(mut s, back: bool) -> bool\npub fn TerminalState.open_search(mut s)  // also close_search\npub fn TerminalState.find(mut s, query: str, match_case: bool = false) -> u64\npub fn TerminalState.find_next(mut s, back: bool = false)\n// shell\npub struct Command { program: str, args: Vec<str>, directory: str, env: Vec<(str, str)> }\npub fn login() -> Command needs { std.sys.Env }\npub enum What { Output(Vec<u8>), Ended(pty.ExitStatus) }\npub struct News { program: Program, what: What }\npub service Programs { start(command, cols, rows) -> Program fails { std.sys.IoError }, write(program, bytes), resize(program, cols, rows), signal(program, signal), close(program), news() -> Vec<News> }\npub layer Live = { Programs.Live, pty.PtySys, std.os.Libc, Watch }\n// desktop\npub fn run_with<S, Msg: Storable>(title, width, height, move state: S, draw, on, news: () -> Vec<Msg>) -> u8 needs { Host }",
 "pictures": [
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-terminal/tmux-light-1.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-terminal/tmux-dark-1.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-terminal/final-light-2.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-terminal/final-dark-2.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-terminal/final-light-4.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-terminal/final-dark-4.png",
  "/tmp/claude-0/s/582132403189/scra
running: build textview, build diff, review tree, review table, review dnd, review system, review chrome, review terminal, review plot, review editor, resume textview, resume diff
