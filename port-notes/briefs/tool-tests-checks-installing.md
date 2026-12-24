# Building plan: tool: tests, checks, installing (slug tool-tests-checks-installing)

Nothing here was compiled or run. "(unverified)" marks what was not checked.

Path prefixes:
- `n:` nsh, under `scratchpad/nsh/src`. `nc:` = `n:crates/nsh-cli/src`.
- `r:` our tree, `scratchpad/read`.
- `b:` branch `port/bundler` (last commit 06da2c7), read with `git show port/bundler:<path>`. Lines may move when it lands.
- `h:` branch `port/h-testing` (8c198b9), same way.
- `bl:` Blood reference, `scratchpad/blood-src`.

## 0. Read this first

- **`packages/cli` is not in `r:`.** The tool is `b:packages/cli/` (name `blood-native`, version 0.1.0-beta.1). Package "one app for every platform" (wave 1, merges port/bundler) has to land it. Do not start a second CLI.
- There is no `app/` and no `testing/` in `r:` either. `testing/` is on `h:`.
- Nothing of this package crosses the host byte stream. It is tool code, plus pure functions in `packages/bundler`, plus a few host start switches (2.3).
- Much of the audit is done on `b:` already. See 1.1 before writing anything.

## 1. What exists

### 1.1 The tool on `b:` (files in `packages/cli/`)

| What | Where |
|---|---|
| Commands new run dev build test check package doctor add remove update; `--verbose`, `BLOOD_NATIVE_VERBOSE`; `--` args only for run/dev/build/test | `b:main.blood:49`, `is_on` :44, `VERSION` :6 |
| Option records (derive cli.Command) | `b:options.blood` Run :74, Dev :85, Build :98, Test :120, Check :154, Package :163, Add :224 |
| Project (app.toml, root, output `build/`), running blood, build | `b:project.blood` `Project` :6, `find_project` :21; `TARGETS` :218 |
| test: paths, `-k`, `--only-failed`, `-x` (bool), `--retry`, `--release`, `--list`, `--reporter json`, `--junit` | `b:test.blood` `test_app` :44, retry :66, `test_arguments` :159 (bail :164), `junit` :242 |
| check with JSON findings `{version,ok,root,errors,warnings,diagnostics:[{code,severity,source,file,line,column,message}]}` | `b:check.blood` `Finding` :7, `check_app` :33, `read_diagnostics` :103, `findings_json` :154 |
| check of app files: `app-key`, `app-missing`, `app-invalid`, `app-id`, `app-file` | `b:check.blood` `check_files` :80 |
| build, run; advises `xvfb-run -a` when there is no display | `b:build.blood:13,35`, :49 |
| External platforms `blood-native-platform-NAME` on PATH for run/dev/test/package | `b:platforms.blood` |
| package: folder, tar.gz, deb, rpm, zip, msix, iss, setup, AppImage, Flatpak, app, pkg; `--run`; tool presence checks | `b:package_app.blood` `package_app` :22, `formats_of` :92, `check_tools`, `make_appimage`, `make_flatpak`, `check_run` :258 |
| add/remove/update (component, Blood package, git, workspace member; `--path` = folder inside a repository; grants with `--trust`) | `b:packages.blood:27,82,99` |
| doctor (Linux desktop: cc, git, GTK >= 4.14, Clang >= 16) | `b:doctor.blood:48-63` |
| `cli/*_tests.blood` beside every file | `b:packages/cli/` |

### 1.2 In `r:`

| What | Where |
|---|---|
| Terminal switches `--points-per-cell WxH`, `--terminal-colors`, `--no-mouse`, `--log-file`, `--data-dir`, `--trace` | `r:console/switches.blood` `Options` :13, `HELP` :37, `switches` :53 |
| Cell 8x16 | `r:console/geometry.blood:7-8`, `cell_of_points` :26 |
| Log file for stderr, log panel Ctrl+H then E (Escape/q/Ctrl+G) | `r:console/errors.blood`, `r:console/log.blood` |
| In-memory terminal for tests | `r:console/headless.blood` `Headless.new` :18 |
| Host can start with its window hidden | `r:desktop/host/post.c:53` `bn_start_hidden`, used at `r:desktop/host/gtk.c:652` |
| Missing keys and `%{name}` problems | `r:packages/i18n/check.blood` `placeholders` :18, `check` :45, `missing_keys` :79 |
| Which files are translations; load one | `r:packages/i18n/files.blood:30,40` |
| Unknown classes of one class string | `r:packages/tailwind/list.blood:67` `ClassList.unknown`; `cache.blood:53` `take_unknown`; `suggest.blood:52` `suggest(theme, class)` |
| Desktop entry, AppStream, Flathub gaps | `r:packages/bundler/desktop.blood:56,110,183`; `Terminal=false` fixed at :79 |
| Bundler types | `r:packages/bundler/app.blood` `Os` :9, `App` :130, `App.check` :209 |
| App folders with a data override | `r:packages/appdata/dirs.blood:79` |
| All checks of this repo, own Xvfb (`shown()`); CI workflows docs/linux/macos/windows | `r:scripts/check.sh`, `r:.github/workflows/` |

Absent in `r:`: `scripts/install.sh`, any release workflow.

### 1.3 Audit items already done
`--retry`; check JSON with code/file/line; external platform targets; `-x` fail fast (boolean only); points per cell, log panel, log file (in `console`). Everything else in section 2 is open.

## 2. Features

### 2.1 test

nsh flags: `n:website/docs/cli.md:141-175`, parsed at `nc:main.rs:195-345`.

| nsh | Behaviour and constants | Ours |
|---|---|---|
| `[PATH]` | default `.`; a directory skips hidden, `node_modules`, `target`, git-ignored, unless PATH is that directory | `b:test.blood:124` skips hidden, build, node_modules, nested `.git`; git-ignore not read |
| `--filter` | repeatable, literal substring of the name | done (`-k`) |
| `--bail[=N]` | N >= 1, bare flag = 1; notes "stopped early after N failure(s) (--bail N)" (`nc:test.rs:440`); counter shared by parallel files (:506); a file that fails to load counts 1 | open: bool only |
| `--retry N` | default 0; a later pass counts as passed and flaky | done |
| `--changed[=BASE]` | below | open |
| `--only-failed` | `.nsh/test/last-failed.json` `{version:1,failures:[{file,test?}]}`, no `test` = whole file (`nc:test/failed.rs`). Nothing recorded: note "no failed tests recorded from the previous run", exit success (`nc:test.rs:274`). No match: "no previously failed tests matched the given paths" (:298) | done differently (blood `--failed`) |
| `--trace` | per step `── press(Add): 7 items`, every mount batch and time of every commit; conflicts with json; jobs = 1 | open |
| `--coverage` | LCOV at `.nsh/coverage/lcov.info`; prints percentage and at most 20 files `path  18/24 lines  missed 31-35,48  uncalled f`; headless without `--release/--target/--attach` (`n:website/docs/cli.md:177-185`) | not possible: `bl:docs/guide/testing.md:35-41` lists no coverage flag and none found in `bl:compiler/drive/cli_parse.blood` |
| `--junit FILE` | see below | partly |
| `--reporter json` | `{version:1,ok,summary{total,passed,failed,skipped,todo,flaky,elapsed_ms},files[{file,error?,tests[{name,status,elapsed_ms,attempts,flaky,failure{message,location{file,line,column},code,matcher,expected,actual,path,stack,screen}}]}]}` (`nc:test/reporter.rs:10,98`) | blood's JSON passed through; leave it, document it |
| `-j N` | default cores; 1 with `--target`/`--trace`; results shown in file order | blood schedules itself; no option |
| `--target` | macos linux windows gpui tui web ios android: same steps on a real host | open, needs "the same tests in real windows" |
| `--headless`, `--foreground`, `--display N`, `--attach[=PORT]`, `--device`, `--browser` | meaningful only with `--target`; `--headless` conflicts with foreground/attach | with `--target` |
| stdin steps (`nsh test App.tsx`) | opens the app on network, waits 1200 ms (`nc:test.rs:65`), takes steps from stdin | no equivalent without a script language: propose "not ported" |

Summary line: `N tests: P passed (F flaky), X failed, S skipped, T todo (duration)` (`nc:test.rs` near :449, unverified exact line). No test files is an error: "no test files in {listed}: tests are ..." (:162). A run that ran no file leaves last-failed untouched.

**Tags, skips, time limits.** Blood has `@skip`, `@timeout`, `@tag`, `@target` on test/prop (`bl:compiler/def.blood:486`) and `--tag` (repeat = AND, commas = OR), `--skip-tag`, `--timeout SEC|TEST=SEC` (`bl:compiler/drive/cli_parse.blood:78`, :1722-1724). Tool work: add `--tag`, `--skip-tag`, `--timeout`, `--slowest` to `TestOptions` and pass through; name skipped tests with their reason in `report_cases`. nsh's default limit is 30 s per test and hook (`n:website/docs/testing-and-trace.md:119,165`); ours: keep blood's default.
nsh also has `test.only`, `test.todo` (:161-163), `beforeEach/afterEach/beforeAll/afterAll` (:159-160), `test.fails`. Blood has no only/todo/expected-failure; hooks are replaced by `provide` and helper functions. Say so in docs; do not emulate.

**--changed** (header of `nc:test/changed.rs`):
- change set = `git diff --name-status -z BASE` plus `git ls-files --others --exclude-standard -z`; a rename = delete old + modify new.
- BASE omitted: HEAD; if the tree is clean, merge-base with the first of origin/main, main, origin/master, master.
- unknown rev: error "--changed: unknown git revision `X`". Not a repository: full run, "not a git repository". No commits: "repository has no commits yet".
- messages "no files changed since {base}; skipping N test file(s)", "running all N test files: {reason}", "running {count} of {total} test files affected since {base}".
- full run on: shared config (nsh.json, lock, manifests, .gitignore, toolchain files), native sources, theme/locales, or a deleted non-test file.
- Blood form: full run on any of `package.blood`, `package.lock`, `workspace.blood`, `app.toml`, `.gitignore`, `locales/**`, `*.c`, `*.h`, any asset, a deleted non-test file. Otherwise pass the changed `.blood` files as targets: `blood test FILE...` runs sibling `_tests` plus 1-hop callers, `--all-reaching` widens (`bl:docs/guide/testing.md:34`). Use `--all-reaching` to match nsh's transitive selection (unverified that it combines with many targets; `bl:compiler/drive/cli_parse.blood:2138`).

**--junit** (`nc:test.rs:735`): `testsuites name="nsh test"` with tests, failures, errors, skipped, time (seconds, 3 decimals, total elapsed); one `testsuite` per file (time = sum of its results); `testcase classname=file name time`; attempts > 1 gives `attempts="N"`, plus `flaky="true"` if it passed; todo is `<skipped message="todo"/>`; failure `message` = first line, body = message + stack + "on screen: ..." cut to a limit; a file that fails to load is a testcase with `<error>`. `xml()` (:828) keeps tab and CR, drops other chars < 0x20.
Ours (`b:test.blood:242`): one suite for the app, total time only. Change: `Case` gets `file`, `ms: Option<u64>`; one suite per file. Times: `--slowest 100000` prints per-test elapsed_ms (`bl:compiler/drive/scalpel_cli.blood:579`), but that is the human document; no `elapsed_ms` JSON key was found in `bl:compiler`. Check first what `blood --json test --slowest N` emits. If no times, leave per-test `time` out; do not invent zeros.

### 2.2 check

nsh: `nsh check [ENTRY] [--tsc] [--format human|json]` (`n:website/docs/cli.md:187-246`, codes :223-237). Diagnostic fields: code, severity, source, file?, path?, line?, column?, message (`nc:check.rs:450`). `finish` (:575) writes version 1, ok, root, errors, warnings, diagnostics; uncoded messages are `nsh-warning`/`nsh-error`. `build` and `package` run the check as advice and never fail on it (`advise`, :236).

| Code | When | Ours |
|---|---|---|
| `nsh-locale` (:277) | missing keys, or `%{name}` sets differ | open: `app-locale` from `i18n.check` |
| `nsh-unknown-class` (:295) | "unknown class `x`" at file:line:col | open |
| `nsh-invalid-shader` (:295) | shader does not parse | open, see below |
| `nsh-fs-root` (:373) | a capability root that exists on one platform only | no equivalent (no fs capability list in app.toml) |
| `nsh-tsconfig` (:136), nshm API (:338) | TS specific | drop |

Translation rules (`n:crates/nsh-bundler/src/types.rs:156-245`): nothing with fewer than 2 languages; reference = `en` else first; message `` locales: `de` key "k" has placeholders A (expected B from `en`) ``; missing: skipped for a tag whose shorter tag exists, lists at most 5 keys then "(and N more)": `` locales: `de` is missing 3 keys: "a", "b", "c" ``. `i18n.check` already follows the reference and parent rules and additionally folds plural forms. Implementation: add dep `i18n` to cli; walk `<app>/locales` in name order, `is_locale_file`, `add_file`; a `FileError` is a warning with that file; format `Problem` like nsh, cap at 5.

Unknown classes: classes are strings in Blood code and nothing puts them on nodes from views yet, so a static scan cannot tell a class string from any string (same finding in the theme-classes brief). Recommended: during `blood test`, the classes component/package records `take_unknown`; in `check`, only scan calls of the form `tailwind.parse(theme, "literal")`/`styled(...)` and run `ClassList.unknown` with the default theme. The second part is partial; say so in the message docs. Decision for the builder.
"Theme mistakes": no theme step was found in `nc:check.rs`; themes here are Blood values, so `blood check` covers them.
Shaders: `packages/shader` is not on this package's path; check only what has a validator entry point (unverified which exists). Otherwise report as not done.
"What a package needs": see 2.5; the finding is a warning when a dependency's needs are not met by `app.toml`.

Findings keep the existing shape; new codes keep the `app-` prefix of `b:check.blood` (nsh's `nsh-` names would be wrong here).

### 2.3 run

nsh table `n:website/docs/cli.md:97-114`, `nc:main.rs:424-534`, validation `nc:run.rs:173-197`, pass-through :209-217.

| Flag | nsh | Ours to do |
|---|---|---|
| `--window-size WxH` | points; positive finite, else left to the host; overrides `window.defaultSize` (`nc:package.rs:1236-1258`); hosts get `--window-size WxH` | env `BLOOD_NATIVE_WINDOW_SIZE`, read by the host in `bn_open` (`r:desktop/host/gtk.c:289`, size clamped 1..30000) |
| `--name` | macOS only: app name of the dev app | skip or macOS builds only |
| `--display N` | macOS, 1 = primary, >= 1 | macOS host only; not verifiable here |
| `--background` | window shows, app never active | GTK cannot keep a window inactive for certain (unverified); macOS host only |
| `--headless` | own X server, below | do in the tool |
| `--trace` | "Log per-commit timings" (`nc:main.rs:448-450`) | env var; terminal has `--trace` already. Desktop needs a host line per commit |
| `--device`, `--target` | simulators, adb | from apple/android packages |
| `--points-per-cell` | 8x16; message "points per Cell must be WIDTHxHEIGHT with finite, positive dimensions" (`nc:run.rs:930`) | done in `console.switches` |
| `--data-dir`, `--schemes` | host switches | `console.switches` has data; desktop: see `appdata` |

Headless on Linux (`nc:headless.rs`): spawn `Xvfb -displayfd 1 -screen 0 2560x1600x24 -nolisten tcp -noreset -auth <cookie>` (:829-830); wait for the number at most 30 s (:818); missing: "--headless needs Xvfb: install `xvfb` (Debian, Ubuntu), `xorg-x11-server-Xvfb` (Fedora) or `xorg-server-xvfb` (Arch)" (:845). Child env: DISPLAY, XAUTHORITY, `GDK_BACKEND=x11`, `GTK_IM_MODULE=gtk-im-context-simple` (:879), remove WAYLAND_DISPLAY and WAYLAND_SOCKET. On end SIGTERM, kill after 5 s; PR_SET_PDEATHSIG SIGTERM (:947) so a killed tool leaves no server. Never `pkill`. A shorter first version: run through `xvfb-run -a -s "-screen 0 2560x1600x24"` with the same env (neighbour `r:scripts/check.sh` `shown()`).
Settings through the environment: nsh reads `NSH_VERBOSE`, `NO_COLOR` and others (`n:website/docs/cli.md:627-638`, unverified line range). Ours has NO_COLOR, TERM=dumb, BLOOD_NATIVE_VERBOSE/SIGN/NOTARIZE/INSTALLER_SIGN, BLOOD. Add offline, window size, trace.

### 2.4 package

- **AppImage, Flatpak, Inno "for real".** Code is there (`b:package_app.blood`, commands from bundler). Never run. Work: a check script that runs each when the tool exists (`appimagetool`, `flatpak-builder` + `flatpak`, `ISCC.exe`) and says what it left out, as `r:scripts/check.sh` does. Verifiable here only if those tools are installed (unverified; do not install). ISCC is Windows only.
- **Terminal apps.** nsh `--target tui`: folder `<Name>/` with the executable plus `<Name>.tar.gz`, this machine only (`n:website/docs/cli.md:279`). Ours: `bundler.App` gets `terminal: bool` (from app.toml); `desktop_entry` writes `Terminal=true` and no `StartupWMClass` (`r:packages/bundler/desktop.blood:79`); no GTK dependency in deb/rpm/flatpak for such an app (find where `depends` is set in bundler `deb`/`rpm`, unverified); formats folder, tar.gz, deb, rpm; refuse AppImage/Flatpak or keep them with Terminal=true. `--run` starts it in this terminal.
- **Smaller programs.** nsh's release profile is fat LTO, one codegen unit, stripped (`n:website/docs/packaging.md:1649`). Blood: `blood build --release --lto full --opt z|s`, `--symbols` is opt-in (`bl:compiler/drive/cli_parse.blood:81`; hidden `--strip-blame`). `b:project.blood` build passes none. Add `--lto full` for package; measure size and speed before choosing `--opt`. Whether plain release keeps a symbol table is unverified.
- **App as a library with header.** nsh ships embedding SDKs for iOS/Android and `n:docs/dev/embedding.md`. Blood: `blood build ENTRY --emit cdylib|staticlib --emit-header PATH [--rt-prefix NAME]` (`bl:compiler/drive/cli_parse.blood:81`). Form: `blood-native build --lib [--static] -o DIR` writes `lib<name>.so|.a` and `<name>.h`; the exported functions are what `r:mobile/` already exports for phones (the "app without a window driven from C" of check part `mobile`). The builder decides the entry module. Verifiable on Linux with a C caller.

### 2.5 Packages bring what they need

nsh: `package.metadata.nsh` in a module's Cargo.toml (`n:website/docs/nshm.md:936-991`): Info.plist keys and strings, entitlements, linker args, Android permissions/queries/application/libraries. The app's nsh.json wins; arrays are joined; two modules setting one key differently is an error naming both, ending "set it in the app's nsh.json `{kind}` to choose" (`nc:module_meta.rs:171`; merge tests from :1224, `crates_merge_and_clash` :1274, `the_app_wins` :2126). NSH carries no `.so/.dll/framework` for modules (`n:website/docs/nshm.md:1016-1044`). Parts per system: `dependencies.*.targets` (`nc:nshm/dep.rs` `Dep.targets`).

Ours: `package.blood` has no free metadata field (`bl:docs/guide/packages.md:31` lists the fields). Propose a file `native.toml` beside a package's `package.blood`:
```toml
[linux]   depends = []   files = [{from="fonts/X.ttf", to="assets/fonts/X.ttf"}]   libraries = []
[macos]   plist = {}     entitlements = {}   frameworks = []
[windows] libraries = []
[android] permissions = []
```
In bundler (pure, neighbour `b:packages/cli/manifest.blood` for reading app.toml): `pub struct Needs {...}`, `pub fn read_needs(name: str, text: str) -> Needs fails { Problem }`, `pub fn merge_needs(app: App, needs: Vec<(str, Needs)>) -> App fails { Problem }` with nsh's clash rules. The tool finds dependency folders from `blood --json pkg info` or the lock and `BLOOD_PKG_CACHE` (`bl:docs/guide/packages.md:82`; how to get the folder of each dependency is unverified). Refuse `..`, absolute `from`/`to`, symlinks out of the package.
C code itself travels through blood's `ffi`; system libraries are link flags of that package (unverified).

**add from a folder.** nsh `nsh add --path DIR` (`n:website/docs/cli.md:338-358`). Ours `--path` means "folder in the repository", keep it; accept a PACKAGE argument that is an existing directory: write `.Path { path }` (workspace members only per `bl:docs/guide/packages.md:26`; a folder outside the workspace is unverified, probably refused; then say how to add it to `members`).
**Version rule over tags.** nsh: a Git dependency without ref takes the newest version tag the requirement accepts, else the default branch (`nc:nshm/dep.rs:24`), semver as Cargo, tags `v1.4.0` or `1.4.0`. Blood deps name a tag, branch or rev only. Possible in the tool: `add url@^1.2` runs `git ls-remote --tags`, picks with the `semver` package (already a dep of cli), writes that tag; `update` repeats only if app.toml remembers the rule. No registry: not possible.
**Vendor and --offline.** nsh `vendor` copies crates to `.nsh/vendor`; `--offline` then works anywhere (`n:website/docs/cli.md:378-387`, `nc:main.rs:141-144,582`). Blood: `--offline` on pkg add/lock/fetch/update, cache in `BLOOD_PKG_CACHE`, `BLOOD_OFFLINE=1` (`bl:docs/guide/packages.md:47-57,74,82`); no vendor verb. Form: `blood-native vendor` = run `blood pkg fetch` with `BLOOD_PKG_CACHE=<app>/build-vendor` (not inside `build/` if clean removes it); `--offline` sets that variable and `BLOOD_OFFLINE=1`. Check that fetch fills a fresh cache and that `blood build` reads it offline, including `.Blood` packages.

### 2.6 Installing the tool

nsh (`n:website/docs/installation.md`): dir `~/.nsh`, link `~/.local/bin/nsh` (:46), `NSH_VERSION`, `NSH_INSTALL_DIR`; versionless archives per host each with `.sha256` (:48); needs glibc 2.39, GTK 4.14+ (:51).
`install.sh` (`n:website/public/install.sh`): `set -eu`; args none, `--source`, `--nightly`, `--help`; spinner only on a tty; traps INT 130, TERM 143 (:50-52); Rosetta gives arm64 (:162-163); latest tag from the redirect of `releases/latest` (:182); verify with `shasum -a 256 -c` or `sha256sum -c` (:215-218); `place()` moves the old dir to `.old`, moves the new one in, keeps `nshms builds source`, links (:231-241); PATH hint; GTK note. PowerShell twin: `%LOCALAPPDATA%\nsh`, adds `bin` to user PATH.
Self-update (`nc:self_update.rs`): timeouts connect 30 s, response 60 s, download 30 min (:41-43); refuses under `/Cellar/` "run `brew upgrade nsh`", `/scoop/apps/` "`scoop update nsh`", `/mise/installs/` "`mise upgrade`" (:209-217); not a distribution: "is not an installed distribution (built from source?)" (:231); "cannot write next to X; update it as the user who installed it" (:117); "nsh V is the latest on the C channel" (:135); download hashes and fails "the download of {url} does not match its SHA-256" (:500); old install set aside, restored if the new one fails, new binary run with `--version`; nightly info file capped at 64 KiB.

Ours, in order of what needs no public repository:
1. Version with revision: `-V` prints `0.1.0-beta.1 (abc1234)`. Blood has no build-time env read that was found (unverified); generate a `revision.blood` in the release script.
2. `scripts/install.sh --source` form: clone or use this checkout, `blood build` cli, link into `~/.local/bin`. Testable offline with `--dir` pointing at a local clone.
3. Archive layout `blood-native/bin/blood-native` plus the sources the templates and `add` need (check how `b:project.blood` finds them); a script that makes the archive and `.sha256`.
4. install.sh download path; test against `file://` or a local directory via `BLOOD_NATIVE_RELEASES`.
5. `upgrade` command with the refusals above. The download needs HTTPS: use Blood's `http` package (caps Net; grants) or call `curl`, as install.sh does. Prefer `curl`: the tool already runs programs.
6. Homebrew formula, Scoop manifest, mise, GitHub Action (inputs version, cache, token; outputs version, tag, cache-hit; `n:website/docs/installation.md:177-193`): files can be written, none can be verified without releases.
nsh's real release pipeline is not in its sources (`n:.github/workflows/release.yml` only dispatches to another repository).
The tool needs Blood and Clang to be useful; installer and `doctor` must say so.

### 2.7 doctor

`b:doctor.blood:63` covers the Linux desktop. Add rows that only report (never fail the run for a platform the user does not target): web (node or a browser for tests, wasm check of `r:scripts/check-wasm.sh`), Android (`ANDROID_HOME`/`ANDROID_SDK_ROOT`, `adb`, `aapt2`, NDK, JDK), iOS (macOS only: `xcrun`, simulator). Take the exact tool lists from the android and web-target packages once landed. nsh's own doctor was not read (unverified).

### 2.8 Other items in the gap list
- Web links (`links` key: host, paths ending `*`; only iOS and Android packages claim them, `n:website/docs/project-structure.md:154`). Ours has `WebLink.new` (`r:packages/appdata/links.blood:37`). Carrying the key from `app.toml` into packages belongs with the apple and android packages.
- Translations built into the program: `Translations.to_json`/`from_json` (`r:packages/i18n/files.blood:63,74`) are made for a build step. How an app on `b:` gets its `locales/` into a package was not checked (unverified).
- "compat" record/check (`nc:compat.rs`): marginal, not read (unverified). Leave out of the first pass.

## 3. Form in our library

- `packages/cli`: extend option records; one new file per topic with its `_tests.blood` (neighbour layout `b:packages/cli/`): `changed.blood` (pure: `fn select(changes: Vec<Change>, tests: Vec<str>) -> Selection`), `headless.blood`, `locales_check.blood`, `needs.blood`, `upgrade.blood`, `vendor.blood`.
- Keep decisions pure and test them without processes, as `check.blood`/`doctor.blood` do (`Machine` record then advice). Running programs goes through `tools.blood` `Voice.run_step`/`must_run` under `Steps`; errors are `fails { Problem }` with `code`.
- `TestOptions` additions: `bail: Option<u64>` (bare `-x` stays; add `--bail=N`, implemented by counting in the tool only if blood cannot: `--fail-fast` stops at 1, so N > 1 is not possible without per-file runs; say so), `changed: Option<str>`, `tag`, `skip_tag`, `timeout`, `slowest`, `trace: Option<str>` (one test; map to `blood test --trace NAME`, which is a VM frame trace, `bl:docs/guide/testing.md:40`, not nsh's per-commit trace).
- nsh's per-commit trace exists as `h:testing/trace.blood` (keeps 500 steps). Expose it as `BLOOD_NATIVE_TRACE=1` honoured by `testing.open`, set by `test --trace`. That is a change in `testing/`: coordinate with the test-driver package.
- Host switches (window size, trace): environment variables read in the C host / Blood run loop, not new wire records.
- Terminal flag and needs: fields in `bundler.App` / `bundler.Needs`; bundler stays pure.

## 4. Tests worth having

nsh tests that pin behaviour (input, expected):
- `nc:test.rs:1901` files in app folders: found, and each knows its app.
- `nc:test.rs:1943` a git-ignored folder: its test files are not picked up.
- `nc:test.rs:2012` JUnit: one suite per file, each test says how it ended.
- `nc:test.rs:2071` huge screen text in a failure: report under 10,000 chars, says "more characters".
- `nc:test.rs:2218` pass on attempt 2: `attempts` and `flaky="true"`.
- `nc:test.rs:2300` only-failed over several paths end to end.
- `nc:test.rs:2438` bail counts across parallel workers.
- `nc:test.rs:2493` json reporter + trace: rejected.
- `nc:test.rs:2611` filter `a.b(` matches literally.
- `nc:test.rs:2666` renamed tests are pruned from last-failed, but not by filtered or bailed runs.
- `nc:test/reporter.rs:202` JSON report has version, counts, attempts, structured failure.
- `nc:test/changed.rs:593` edited test is selected; source selects the tests that reach it.
- `nc:test/changed.rs:675` shared config, native source, deleted file: full run.
- `nc:test/changed.rs:791` real git repo: modified, untracked, deleted; clean tree falls back.
- `nc:self_update.rs:601` `.../releases/tag/v0.4.0` gives v0.4.0; `/releases` and empty tag give none.
- `:614` a checkout build is refused; a Cellar path says `brew upgrade`.
- `:648` upgrade keeps `nshms builds source`; `:691` a set-aside folder left by an interrupted upgrade comes back.
- `n:crates/nsh-bundler/src/types.rs:405` one language or consistent: no warnings.

Attacks:
- locales: empty folder, empty file, 10,000 missing keys (still 5 listed), `%{` without `}`, right-to-left and combining keys, YAML alias bomb (limit 1,000,000 nodes), a file removed between list and read.
- `--changed`: paths with spaces, newlines, non-ASCII (`-z`), a changed file outside the app root, BASE starting with `-` (pass as `--end-of-options`).
- needs: `from = "../../x"`, absolute paths, two packages with one key, a huge file, a dependency folder missing.
- install/upgrade: wrong checksum, truncated archive, archive with `../`, `HOME` unset, spaces in the path, Ctrl-C between the two moves, a read-only install dir.
- headless: Xvfb absent, never prints a number, app killed, tool killed (server must die).
- JUnit/JSON: control chars and `]]>` in messages; a test name with quotes.

## 5. Order of work (each lands alone)

1. test: `--tag`, `--skip-tag`, `--timeout`, `--slowest`, skip reasons, JUnit per file (+ times if blood gives them).
2. check: locale findings (`i18n`).
3. test `--changed`.
4. package: `terminal`, `--lto full`, size measurement.
5. run/dev `--headless`, `--window-size`, offline and trace variables.
6. Real AppImage/Flatpak script; fix what it finds.
7. `build --lib` with header and a C caller check.
8. Needs file, merge, check finding; add from a folder; version rule; vendor/--offline.
9. Revision in `-V`, install.sh (source, then archive), upgrade, CI workflow text for users (`blood-native test --junit`), then brew/scoop/mise/Action files.
10. doctor rows, after the platform packages.
11. test `--target` and `--trace`, after "the same tests in real windows" and the test driver.

Not possible or not verifiable on Linux:
- coverage (compiler has none found); `test.only/todo`; registry versions.
- macOS: `--display`, `--background`, `--name`, signing, Homebrew on macOS. Windows: ISCC run, install.ps1, Scoop.
- releases, download install, upgrade from a real release, Homebrew, Action: need the public repository.
- phone `--device`, simulators.
