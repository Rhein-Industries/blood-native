# Porting Native Shell (nsh) to Blood: guide for agents

**Four packages of machine A were started early** by a second run, on 24 December at 20:05 UTC: "core: looks, texts, pictures, native elements" (core-looks-texts-pictures-native-element), "code editor: joined with its model" (code-editor-joined-with-its-model), "rich editor: commands, clipboard, suggestions" (rich-editor-commands-clipboard-suggestio), "languages in the app" (languages-in-the-app). If your task is to BUILD one of them and does not say that it was started early, somebody does it already: do not touch its worktree. Run `$S/landed.sh --wait w-<slug>` (the slug is in brackets; it blocks for nine minutes; repeat it up to 30 times). Once it has landed and `$S/early/<slug>.json` exists, that file is its builder's report: `$S/sync.sh`, then go through the list of your task against the trunk, build what is missing in the same worktree, land that, and return one report for the whole package. If the report exists and nothing is missing, return it as yours. Only if the branch has not landed after all tries and nothing in its worktree changed for an hour, take the work over from there. Reviews of these packages go as usual.

**Two packages of machine A are built by machine B** since 25 December, 03:55 UTC: "core: motion" (core-motion) and "pictures" (pictures). If you work on machine A and your task is to BUILD one of them, do not start it and make no worktree. Run `$S/landed.sh --wait w-<slug>` (it blocks for nine minutes; repeat it up to 30 times). Once it has landed, read its commits, compare them with the features you were given, write into your report what is done and what is not, and return it. If 30 times were not enough, say so in the report and return. If your task is to REVIEW one of them, do it as usual.

**Building plans.** For most open packages a reader wrote a plan from nsh's sources: `/tmp/claude-0/s/582132403189/scratchpad/briefs/<slug>.md` (what exists, how nsh behaves with its constants and edge cases, a form for our library, tests worth having, an order of work). Read yours first if it exists; on machines B, C and D run `/tmp/claude-0/s/582132403189/scratchpad/briefs.sh` before to fetch the newest. It is a start, not the truth: the reader did not compile anything, and its view of our tree is of 24 December 22:05 UTC. Findings of the parity audit that belong to your package stand at the end of its plan: repair them with it. What no package covered is being repaired in groups since 22:55 UTC (`port-notes/repairs/<group>.json`, branches `port/r-<group>`): small, local changes in base/, native/ and packages/, so merge the trunk often. Reviewers find all findings in `/tmp/claude-0/s/582132403189/scratchpad/audit/<area>.json`: repair those that belong to your package.

**Before you start, and again after each merge of the trunk:** read the parts of `/tmp/claude-0/s/582132403189/scratchpad/for-others.md` that concern your folders. Finished packages say there what they need from hosts, components and tools. In short, since 24 December 14:31 UTC: the wire is at version 4 (each operation carries its length; the list for hosts is at the end of `desktop/host/bn_wire.h`), hosts send the new facts, exit codes and access actions, call `bn_turn` inside the system's own loops, and take messages from outside as posts.

We are porting nsh (Rust, native-UI framework) to **Blood** as the public beta repository
`blood-native`. You own ONE package. Work from nsh's real source, not from memory of similar tools.

## Places (S = /tmp/claude-0/s/582132403189/scratchpad)
- nsh source: `$S/nsh/src/crates/<crate>/src/...` (Apache-2.0, Copyright 2026 Longbridge). Read-only.
  Docs: `$S/nsh/src/docs/dev/*.md`, `$S/nsh/src/website`. Saved web docs: `$S/web/`.
- Blood itself: `$S/blood-src`. READ FIRST: `skills/blood/SKILL.md`, then
  `skills/blood/references/{language,traps,errors}.md`. Guides: `docs/guide/*.md`
  (`packages.md`, `testing.md`, `effects.md`, `ownership.md`, `ffi.md`). Real code to imitate: `pkg/*`.
- Your worktree: given in your task. It is a git worktree on your own branch. Write ONLY inside your
  package's folder there. Never touch another package, the main checkout `/home/user/blood-native`,
  `nsh/`, or `blood-src/`.

## Running things
- ALWAYS run the toolchain through the queue: `$S/bb blood test packages/<you>` (also `check`, `lint`,
  `fmt` if it exists, `build`). Never call `blood` directly: 16 agents share 4 cores.
- `blood check` and `blood test` with no path cover the whole worktree.
- Shell state does not persist between commands and the working directory may reset: start each
  command with `cd <your worktree> &&`. Keep temporary files in `$S/tmp/<you>/`.
- Anything that should take seconds gets a `timeout`. No command over two minutes in the foreground.
- GUI programs, if you ever need one: `$S/bb xvfb-run -a ./app`, always with `timeout`.

## The architecture you fit into
Blood closures cannot be stored in structs or locals, so nsh's signals and run-once components do not
carry over. An app is `state`, `draw(state, view)` and `on(state, msg)`; the tree is rebuilt on each
update and diffed. Everything stateful in a component is therefore a plain struct that the UI layer
keeps and passes to your functions: **you write models and pure functions**, no global state, no
callbacks, no I/O unless your task says so.
Shared packages, whose public types you may use (do not edit them):
- `packages/layout`: `layout.Rect/Size/Point/Edges/Style/...` (points, f64)
- `packages/style`: `style.Color`, `style.Look`, `style.TextStyle`, `style.Style` with chained builders
- `packages/draw`: `draw.Drawing`/`draw.Op`, canvas operations that every platform replays
Your UI view on top (nodes, events, focus) is a LATER step. Expose what it will need: state struct,
`key`/`press`/`drag`-like functions that take plain data and return what changed, and geometry.

## Package rules
- `packages/<name>/package.blood` with a `///` summary line; `Package { name: "<name>", version:
  "0.1.0-beta.1", deps: [Dep { name: "layout" }, ...] }`. Blood's own packages:
  `Dep { name: "fuzzy", source: .Blood }`. The namespace is the package name. The workspace picks up
  `packages/*` by itself; do not edit `workspace.blood`.
- Several files per package are good; split by topic, tests in `<topic>_tests.blood`.
- Any file with code or behavior taken from nsh starts with:
  `// Ported from nsh crates/<path> (Apache-2.0, Copyright 2026 Longbridge), changed.`
  Port tables, constants, algorithms, edge cases and the TESTS (rewrite them in Blood). Do not copy
  prose comments word for word; write short ones of your own that say what a reader needs.
- Public names: clear and short, Blood style (`docs/guide/naming.md`). Document each public item with
  `///` where the name does not already say it. Behavior and defaults follow nsh; where Blood forces a
  difference, say so in the doc comment.
- Parity matters more than size, and correct matters more than both. Work through the nsh module's
  public API and its tests as a checklist. If you leave something out, say so in your report: never
  leave a stub that pretends to work.
- No model names, no session links, no "generated by" in code or comments.

## Blood traps we already hit
- `let` is mutable. Parameters borrow unless `mut` or `move`; pass `mut x` at the call for `mut`.
- No `import`: write full paths. Tests: `test "name" { assert a == b }` (`assert expr`, no parens).
- Closures are second-class: not in fields, locals or recursive functions. Use services/layers for
  injected behavior (`service`, `layer`, `provide`, `needs`), enums for variants.
- Leading-dot values (`.Some(x)`) need an expected type: annotate the local or write `Option.Some(x)`.
- Array literals passed as `Vec` need the type: `let xs: Vec<T> = [...]`.
- `@derive(Clone)` is refused (it is automatic); `@derive(Copy, Eq, Show)` where all fields allow it.
- Integer overflow traps: `@overflow(wrap)` on hash functions; check subtraction on `u64`.
- A type is non-Copy unless derived; use `.clone()` or `move`. Two `mut` borrows of one struct in one
  call are refused: take a value out with `std.mem.take(mut x.f)` or pass indexes.

## Finish
1. `$S/bb blood check`, `$S/bb blood lint` (0 findings in your package) and
   `$S/bb blood test packages/<you>` all pass. Look at the counts: refused or skipped tests are failures.
2. Commit to your branch in your worktree only: `git add packages/<you> && git commit`. No push, no
   other branch. The commit message is one plain sentence and ends with exactly these two lines after
   a blank line:
   `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`
   `Claude-Session: https://claude.ai/code/session_01KbH56zYQ5onMdxPAvJf6UH`
3. Report honestly: what is ported, what is not and why, exact test counts, known weaknesses.

# Part two: platform hosts (read this too if your task is a host, the core or testing)
Branches of this part start from `nsh-port`, where the rebuilt core lives in `native/`. Read it all first
(about 2,000 lines): `node, event, memory, view, diff, wire, signal, scene, app` and `core_tests.blood`.
`native` is pure Blood; `desktop/` runs apps in a window through the C hosts in `desktop/host/`.
- The core lays out, diffs and encodes ONE byte buffer per update. `native/wire.blood` writes it,
  `desktop/host/bn_wire.h` is the shared C decoder and lists every op, kind, bit and event.
  `desktop/host/native_host.h` is the C interface every C host implements. The GTK host
  (`desktop/host/gtk*.{c,h}`, called from `desktop/host.blood`) is the reference: same behavior, same events, in the same order.
- `native/app.blood`: `Session` is an app between two events; `desktop/run.blood` joins it to a
  blocking host.
- `checks/main.blood` drives real widgets through `Probe` and compares the platform's own geometry
  with the core's. Your host passes the same checks (or the closest equivalent) before it is done.
- The wire format and the core belong to the track `core`. Do NOT change them in another track: write
  the change you need into `core_changes` of your report, with the exact reason, and work without it.
- Real programs under Xvfb: `$S/shot.sh APP TITLE OUT [DRIVE]` runs one, sources the file DRIVE (it may
  use `click X Y`, `key NAME`, `shot N` and `xdotool`), and writes `OUT-N.png`. LOOK at the pictures
  with the Read tool. Run it as `$S/bb xvfb-run -a -s "-screen 0 1000x800x24" $S/shot.sh ...`.
- Never run two `blood` commands at once in one worktree: they cancel each other.
- You may install Ubuntu packages with apt-get (this is a throwaway container) and fetch public,
  openly licensed files. No proprietary SDKs from unofficial mirrors. Stop only processes you started.
- What cannot be run here must be type-checked as far as possible, and the report must say plainly
  what has only been compiled and what has only been read.

---

# Part three: components

Part one's rules on places, running things, licences and Blood still hold. This part says how a
component of `base/` is written. Your worktree starts from the branch `base`. Read before you write:
`base/select.blood` + `base/select_tests.blood` (THE pattern: kept model, popup, keys, scrolling),
`base/button.blood`, `base/dialog.blood`, `base/look.blood`, `base/popup.blood`, `native/view.blood`,
`native/event.blood`, `native/node.blood`, `packages/rig/rig.blood`, `examples/gallery/{parts,select}.blood`.

## What you deliver
1. `base/<component>.blood`: the component. A group of small ones may share a file.
2. `base/<component>_tests.blood`: tests with `rig` that act as a user (press, keys, text, focus, wait).
3. `examples/gallery/<component>.blood`: a page that shows every option and state. `scripts/gallery.py`
   writes `main.blood` from the pages (it documents what a page must declare). Run it to try yours,
   but restore `examples/gallery/main.blood` with `git checkout` before you commit.
4. Pictures of your page from a real window, which you have LOOKED at, driven with real mouse and
   keyboard: `$S/bb blood build gallery.main -o $S/tmp/<you>/gallery`, then
   `timeout 50 xvfb-run -a -s "-screen 0 1100x800x24" $S/shot.sh "$S/tmp/<you>/gallery <page>" Gallery $S/tmp/<you>/<name> $S/tmp/<you>/drive.sh`.
   A drive script has lines like `click 330 80`, `key Down`, `xdotool type --delay 30 "abc"`, `shot open`.
   Dark theme: `GTK_THEME` does NOT work, the host reads GtkSettings. Write `[Settings]` and
   `gtk-application-prefer-dark-theme=1` to `$S/tmp/<you>/dark/gtk-4.0/settings.ini` and start with
   `XDG_CONFIG_HOME=$S/tmp/<you>/dark`. (Task texts that name GTK_THEME are wrong about it.)
   The machine is loaded: wait 1.5 s after an input before you take a picture. A test that passes is not proof that it looks right.

## Form of a component
- A function on the view: `base.thing(mut v, "key", …data…, …value…, variant: .Outline) { x => Msg.Thing(x.clone()) }`.
  Required things are parameters, the rest is an options struct `ThingOptions` with defaults, passed
  last before the closure `send`, so that callers write its fields as labels. Lists are taken as
  slices (`[choices.Item]`). Every one has `enabled`, `label` (what a screen reader says) and
  `style: style.Style`, merged over the default look with `look.with(own)`.
- The app owns what matters to it: the value goes in, the new one comes back through `send`, and a
  value the app does not change stays. Everything else (open, highlighted, half typed) the component
  keeps itself: take the model with `v.model(id)`, `update` it with the options, feed it the event on
  its way, put it back with `v.keep(id, .Model(...))`. Add your model as a variant of `kept.Model`
  and its package to `packages/kept/package.blood`, one line each. Big ones whose state the app wants
  to read (editor, dock, data table, tree) take `mut`-free state from the app and send events instead;
  see how nsh does it for each.
- `draw` runs TWICE for an event: once with the event on its way, once to render. Handle the event
  where you declare the node (`v.take(id)`, `v.key_at(id)`), change the model, and declare from the
  model. Nothing may depend on running exactly once.
- Use `v.open(...)`/`v.close()`, `v.open_press` and `v.open_overlay`/`v.close_overlay` in components.
  Closures that capture your locals inside other closures are refused by the borrow checker.
- Colors come from `v.colors()` only, never literals: both themes have to work. Sizes: `Size`,
  `control_height`. Focus ring: `ring`. Disabled: `dimmed`. Icons: `icon(mut v, "k", icons.CHECK)`; to
  add one, see `scripts/icons.py` (files in `$S/refs/lucide/package/icons`).
- Motion: `style.transition` is run by the host. For anything else ask for frames
  (`v.mem.wants_frame`) or a time (`v.mem.wake_at`), and stand still if `env.reduced_motion`.
- Times are `v.env().now`, in milliseconds. Never read a clock.

## Behavior that counts as part of the job
- Keyboard: everything that the pointer can do, with the keys nsh and the ARIA patterns give it.
  `WANTS_KEYS` on a node makes Enter and Space come as keys. Enter in a one-line field comes to
  `key_at` as `Enter`, too. Mirror left and right when `env.rtl`.
- Focus: overlays take flags in `wants`: `MODAL` (Tab stays inside, focus moves in and back),
  `TAKES_FOCUS` (focus moves in and back), `PASSIVE` (tooltips, toasts: nobody can dismiss it, presses
  outside pass), `PRESS_THROUGH`, `NO_POINTER`. `v.ask(.Focus(id))`, `.Reveal(id)`, `.Copy(text)` ask the
  platform from inside a component.
- Accessibility: a role, a name and the state (`checked`, `selected`, `expanded`, `value`, `level`)
  for every part a screen reader should meet; hide decoration.
- Touch: `env.touch` means fingers: targets of 44 points, no hover, lists and menus as sheets.
- Long data: draw only the rows in view (`lists` has the windowing model); 100,000 rows must not be slow.
- Everything in nsh's page for it (`$S/nsh/src/website/elements/<name>.md`) and its source in
  `$S/nsh/src/crates/nsh-base/src/`. Go through both as a checklist and report what is missing.

## Changing shared code
- The model packages in `packages/` are being reviewed by others at this moment. If one needed for
  yours is not in `packages/` yet, merge its branch: `git merge port/<track>`. Do not edit a model
  package except for a bug that stops you; put that in a commit of its own and report it.
- `native/`: components may need more from it. Make the smallest addition that serves every
  component, never something special to yours, in a commit of its own, with a test, and report it
  under `core_changes`. Do not touch `desktop/host/*` unless your task says so.
- `base/look.blood`, `base/popup.blood`: add, do not change what others rely on.

---

# For host agents: what the core gained after your branch started

The branch `base` (also `nsh-port`) has additions every host has to follow. If you review a host or
start its second stage, run `git merge base` first (keep your host's code, take the core's), then do these:
- `BN_EV_ENV` also carries the system (`code`: `BN_OS_*`), `BN_ENV_TOUCH`, `BN_ENV_APPLE` and, as text, the
  safe area; `BN_EV_LOCALE` (24) carries the user's language once at the start and when it changes.
- `BN_EV_DISMISS`: `a = 1` for a press outside, then `text` is the id of the node that was pressed, in decimal.
- Overlay flags in `wants`: `BN_MODAL` (while one is open the host does NOT move the focus on Tab, the core
  does, and screen readers see only it), `BN_PASSIVE` (never dismissed, never swallows a press, skipped when
  looking for the top overlay), `BN_PRESS_THROUGH`, `BN_NO_POINTER`.
- A node that wants presses AND keys (`BN_WANTS_KEYS`) gets Enter and Space as keys, not as a press.
- Enter in a one-line field comes only as `BN_EV_SUBMIT`.
See `desktop/host/gtk.c` and the end of `desktop/host/bn_wire.h` on `base`.

## Requests that several component agents found on their own (for whoever works on the core or the GTK host)

If your task is the core or the GTK host ("GTK host, completion" and its review), these come FIRST. Each
needs a check on real widgets. Other hosts: make sure that yours does not have the same fault.
1. A stale focus ring: `BN_EV_FOCUS` carries `gtk_window_get_focus_visible()` from before GTK updated it, so
   the ring comes one key late after a mouse click and stays after a click that follows the keyboard. Send the
   focus again when `notify::focus-visible` changes the answer.
2. The GtkScrolledWindow around a focused `WANTS_KEYS` node takes Home, End, Page Up, Page Down (and arrows)
   before the node hears them. Catch them for such nodes in the capture phase; scroll only if nobody took them.
3. A node with both `WANTS_PRESS` and `WANTS_POINTER` gets no drag: its press gesture claims the sequence.
4. A wheel wanted on a scrolling node itself does not arrive.
5. A value text that becomes empty is not passed on to accessibility (progress that turns unknown).
6. `native.Access`: numbers for value, minimum and maximum, orientation, invalid, described-by, a pressed state
   for toggle buttons, `Role.Meter`; a screen reader's increase and decrease as ArrowUp and ArrowDown.
7. Right to left: `port/layout` has the full solver with wrap and `Style.rtl`. Merge it once its review is in
   (`git log port/layout`), and let the core set `rtl` from `env.rtl` on every node, with a way for a node to
   say otherwise. Then `RowReverse` work-arounds (base/choice.blood) have to go, or rows turn twice.
8. The answer of an update should say whether the event was used, so that the web host can leave unused keys to
   the browser; `Input.Drop` should carry the position.
9. The branches `port/c-slider` (View.numbers, View.key_up_at) and `port/c-tabs` (bounds_of asks for one more
   frame after a move, Scene.stops passes over hidden nodes) made small additions to native/. Take them with
   `git cherry-pick` (24e9cff, ef8844f) rather than writing them again.

---

# Part four: one core for everybody (read this if you change or review anything that touches native/)

Two dozen branches added to `native/` on their own, and `port/h-core` rewrote much of it. The branch `core`
(worktree `$S/wt/core`) is where all of that becomes ONE core. One agent works there; nobody else commits to it.
`git log core -1 --format=%s` starts with "Unify the core" once it is ready to be merged into other branches.

- You review or finish a component and `core` is NOT ready: carry on, keep your additions to native/ small and
  each in a commit of its own, and say in `core_changes` exactly what they are.
- `core` IS ready: before your last test run do `git merge core`. In `native/`, `desktop/`, `packages/rig` and
  `packages/kept` take the core's side of every conflict (`git checkout --theirs <file>`), then make your component
  use its names. What yours needs and the core lacks: add it again on top, smallest way, own commit, with a test.
- GTK host, completion: work in `desktop/host/` first, and in `native/` only once `core` is ready and merged.
- A host's review: merge `core` too when it is ready, and follow its `bn_wire.h` exactly.

Disk is scarce: delete your own big temporary folders (workspaces, targets, prefixes, SDK copies) when you are done
with them, and `rm -rf .blood` in your worktree as the very last step before you report.

- `package.lock` (needed as soon as a package has `source: .Blood`) is written by `blood pkg lock`. Commit it. If a
  merge conflicts in it, take any side and run the command again.
- The queue `$S/bb` is long now, and `timeout N $S/bb ...` counts the waiting. Give long limits in the background,
  and check or test only the packages you changed (`$S/bb blood check <pkg>`, `$S/bb blood test <pkg> -- <name>`).

---

# Part five: work packages and landing

- The audit against nsh is in `$S/audit/audit.json`; `python3 $S/gap.py "<package>"` prints the gaps of a work package.
- Waiting for a landing can take longer than the two hours a background command may run. After 115 minutes land.sh ends with exit 75: your branch keeps its place, just call it again with the same worktree. Do not poll it with other commands. Stopping the call yourself takes the branch out of the queue.
- The trunk is `nsh-port`. A branch gets there only through `$S/land.sh <worktree>` (see its head for the exit codes;
  `$S/land.log` lists what landed). Nobody commits in /home/user/blood-native.
- `core` lands there too. From then on `git merge nsh-port` is what part four calls `git merge core`.
- Public names stay as they are once they landed, unless they are wrong. If you change one, change all its uses.
- `examples/gallery/main.blood` and `package.lock` are written by land.sh; do not merge them by hand.

## Several machines, one trunk (since Dec 24, 13:30 UTC)
- Four cloud machines build the port and land on the same `nsh-port` on GitHub. `$S/sync.sh` brings your local trunk up
  to date; `$S/landed.sh w-<package>` says whether a branch has arrived. Anything not landed cannot be seen by others.
- `$S/land.sh WORKTREE` lands your last commit. All branches that wait on your machine go together, in one permanent
  folder (`$S/landing`, never work there) that remembers what was compiled and proved. If the group fails, the branch whose files
  the errors name is tried alone. The machines take turns: the list is
  `port-notes/landing-order.json` on the branch `nsh-port-unfinished`, kept by land.sh alone. A conflict with the trunk is
  told at once, whoever's turn it is. On a machine with a file `$S/rehearse` the time until the turn is used: what waits is
  checked and tested once already, so a failure can come long before the turn; repair, commit and call land.sh again, and
  you are still in time for it. There `$S/steward.py` works through the queue for all calls. Exit code 143 means that the landing was stopped from outside: call it again. You can go on working
  while it runs. Afterwards: `git merge nsh-port` before you go on in your worktree.
- All tests in one run take more than 9 GB and get killed (exit 137). `$S/bb blood test` with nothing after it therefore runs
  them in parts (`parts.sh`), one full run at a time per machine. Do not run all tests yourself before landing, `land.sh` does
  exactly that. Test what you touched: `$S/bb blood test packages/x base`. "Killed" means memory, not your code.
- Stop only processes you started, by their process id. Never `pkill` or `killall` with a pattern: `pkill -f "blood test"` has
  already ended the landing of somebody else.
- Do not wait for a landing with long sleeps while anything useful is left to do.
- Outside your folders others are at work, on other machines too. Keep changes there small and in commits of their own.
