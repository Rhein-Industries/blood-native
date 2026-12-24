# Building plan: shipping on windows

Paths: ours are relative to the read copy (`scratchpad/read`); `N:` is relative to `scratchpad/nsh/src`.
The read copy is older than the trunk (see `scratchpad/land.log`), so check the trunk first for what the two packages before this one added.
Nothing here was compiled or run. "(unverified)" marks what was not checked.

## 0. Before starting

- "updates, keys and signing" (`briefs/updates-keys-and-signing.md`) owns: `[updater]` in app.toml and `updater.json` in the Windows tree, the check/download flow, restart (its step 5: host `relaunch`, `desktop/run.blood`, `cx.restart(program)`), install-on-quit (`pending.json`), and Windows signing (its step 8). Do not build these twice. Its brief leaves Windows self-update to you.
- "tool: web target and dev server" creates `packages/cli` (that brief :112). The read copy has no CLI, so nothing calls `pack`, ISCC or signtool.
- "windows: services and surroundings" is in the tree (`system/host/windows*.c`).

## 1. What we have

| Feature | State | Where |
|---|---|---|
| No console window | missing. No subsystem setting anywhere | `packages/bundler/windows.blood:100` edits resources only |
| Installer script, ISCC command | script done; nothing runs ISCC; never tried under Wine | `bundler/inno.blood:49,202`; `bundler/pack.blood:122-135` writes folder, zip, iss, msix |
| Schemes, file types, folder verb registered by the program | DONE (needs package `system`) | `system/desk.blood:35`, `:717-723`; `system/host/windows.c:423`; `system/host/windows_links.c:171` |
| Take-back by `--nsh-unregister` | DONE | `system/host/windows.c:380-383`; `windows_links.c:268-283`; `scripts/win32-check/steered.sh:98` |
| Installer registers schemes and types | missing; see 2.2 | `inno.blood` has no `[Registry]` |
| Uninstall removes them | missing: Setup never runs `--nsh-unregister` | `inno.blood:137` `uninstall_code` removes only AppUserModelId, CLSID, login item |
| MSIX protocols and associations | exists (`bundler/msix.blood:126` manifest); not re-audited | |
| Self-update in place | missing: `can_install` returns false on Windows | `packages/updater/installation.blood:66-67` |
| Restart | core only; the desktop loop drops it | `native/life.blood:124`; `desktop/run.blood:196-206` returns only the code; `CAN_RESTART` `native/surroundings.blood:110` |
| `icon.ico` read | DONE | `desktop/host/win32.c:482-501` (beside the exe, when the exe has no icon resource 1) |
| `app.json` read | written, never read | `bundler/app.blood:245` |
| Assets found beside the program | missing (no resolver found) | `desktop/host/win32_gfx.c:1106` opens the path as given |
| PE version, manifest, icon | DONE | `bundler/windows.blood:100-116`; `bundler/pe.blood:155` |
| Debugger output, log file | missing (no hit for OutputDebugString or a rolling file) | |
| MSVC-target IR, MinGW link | DONE | `scripts/win32-check/run.sh:79-94` |
| Signing command lines | builders only, no caller | `bundler/msix.blood:326,341` |
| First-run list | missing | |

## 2. How nsh behaves, per open feature

### 2.1 No console window

- `#![windows_subsystem = "windows"]` (N:`crates/nsh-windows-app/src/main.rs:11`): a GUI-subsystem exe.
- A GUI process has no console, so log lines also go to the debugger (N:`nsh-windows-app/src/lib.rs:165-191`); under `nsh run` also to stderr.
- A fatal error is logged, then shown in a message box titled "nsh", `MB_OK|MB_ICONERROR`; no box when headless (N:`crates/nsh-platform-windows/src/app.rs:1083-1097`).
- Child processes are started with `CREATE_NO_WINDOW` (N:`crates/nsh-core/src/runtime/process.rs:849-850`), otherwise a console flashes from a GUI parent.

### 2.2 Installer, registration, uninstall

nsh's installer (N:`crates/nsh-cli/src/windows.rs:329-385`):
- Writes `<stem>.iss` always. `find_iscc` (:389): `ISCC.exe`, `iscc.exe`, `iscc` on PATH, then `Inno Setup 6` or `Programs\Inno Setup 6` under `%ProgramFiles(x86)%`, `%ProgramFiles%`, `%LOCALAPPDATA%`.
- Not found: warning "wrote X but not the installer: install Inno Setup 6 (...) or run ISCC.exe on it", success.
- Found: `ISCC /Q /O<out> <script>`, stdin null; failure prints ISCC's stdout and stderr and fails the build.
- The script has no `[Registry]` section and no scheme or file-type removal (no hit in windows.rs). Schemes and types are written by the app at start: HKCU `Software\Classes\<scheme>` with default `URL:<name>`, `URL Protocol`="", `DefaultIcon` `<exe>,0`, `shell\open\command` `"<exe>" "%1"`, only when the command differs (N:`crates/nsh-platform-windows/src/linking.rs:437-455`); ProgIDs listed in `.<ext>\OpenWithProgids` (:459-490); folder verb `Directory\shell\<id>` (:493-520). Development builds register nothing (unverified line).
- The uninstaller removes the login item (only if it starts this installation) and the notification registration (N:`website/docs/windows.md:101-104`). `--nsh-unregister` anywhere in the arguments (exactly; `--nsh-unregister=1` does not count) removes the same registration and exits without a window (`app.rs:689-692,735-737`, test :1413).
- So "installer registers, uninstall removes schemes and types" goes beyond nsh. Ours already removes links through `forget_app`.
- `removeOnUninstall` paths: N:`windows.rs:420-485`; ported (`inno.blood:49`).

### 2.3 Self-update in place (N:`crates/nsh-updater/src/install.rs`)

Names (:47-52): `.nsh-updater-old-`, `.nsh-updater-evacuated-`, `.nsh-updater-leftovers`, `.nsh-updater-staged-` (`<pid>.<seq>-<app dir name>`, legacy `<pid>-`). Ours use the constants of `installation.blood`; keep ours.

Installation (:145): the root is the exe's directory; it must hold `resources/assets/updater.json` equal to the built-in config and an `app.json` with this id (ours: `updater.json` beside the exe, `installation.blood:41-52`). `can_install` (:175): a probe directory can be made in the root's PARENT.

Process liveness on Windows (:92-125): `OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION=0x1000)`; null handle means exited only if the error is 87 (`ERROR_INVALID_PARAMETER`); access denied means alive; else `GetExitCodeProcess != STILL_ACTIVE (259)`; pid 0 is never "exited".

Order of events (N:`crates/nsh-core/src/runtime/updater.rs:2585-2680`):
1. `remember_program()` BEFORE the swap (N:`restart.rs:34`), because the running exe gets renamed.
2. Install and Relaunch: stage and finish now, drop any pending at-quit install, delete the archive, `set_program(new)`, restart.
3. Install on Quit: stage now; the at-exit work does `remember_program`, `finish`, `set_program`; a failure is logged and the app quits unchanged. A later one replaces the waiting one. A crash installs nothing.
4. Every check calls `remove_leftovers` (:831), also with no newer version.

Which exe the new version has (:380-430): the installed relative path if it exists; else the single file with extension `exe` (case-insensitive) in that directory; else "the archive has no single app executable in ...". The archive must hold exactly one directory (:545).

`swap_entries` / `swap_into` (:583-727) on Windows:
- The install root itself is never renamed. Entries are renamed one by one to `root/.nsh-updater-old-<pid>-<name>`; a running exe may be renamed, not deleted.
- Skipped at the top: old backups, evacuated markers, the leftovers index.
- Top-level installer files are kept when the new tree lacks them: `unins` + 3 digits, `.exe|.dat|.msg`, case-insensitive (:996-1005).
- Matching an old and a new name: exact first, then case-insensitive (:727).
- A directory on the executable's path that exists in both is entered, not renamed.
- Rename of a real directory fails with PermissionDenied (a file inside is open): new has the same dir, descend and swap inside; new lacks it, "evacuate" (move its contents out one by one, :754); new has a FILE there, error.
- Then new entries are moved in, then the recursion. Any error undoes all renames in reverse.
- After success: delete the `.old` entries; what cannot be deleted has its directory (relative) recorded in `root/.nsh-updater-leftovers`, sorted, one per line, merged with what is there (:870). Evacuated directories are removed, or marked with `.nsh-updater-evacuated-<pid>` and recorded.

`remove_leftovers` (:197-247): dead stages of THIS app beside it (never its own, never "Other<name>" or "x-<name>"); then old entries in each directory along the executable's path; then the recorded directories, deepest first, keeping the parents of pending children; index removed when empty. A key is refused when empty, has newlines or a non-normal component such as `..` (:827); symlinked dirs are not followed (:845). A name is an old backup only as `OLD<digits>-<non-empty>` (:789), so `logo.nsh-updater-old-preview.png` stays.

### 2.4 Restart (N:`crates/nsh-core/src/restart.rs`; built by the updates package, checked here)

`WAIT_FOR_ENV = "NSH_RESTART_AFTER"` (:105), `WAIT_LIMIT` 10 s (:110). Same arguments, inherited env and cwd, std streams null (:116-137). On Windows the new process starts at once with the old pid in the variable; before opening a window it does `OpenProcess(SYNCHRONIZE)` + `WaitForSingleObject(10 s)` and removes the variable so its children do not wait (N:`app.rs:791-800`). Order: windows closed, storage written, at-exit work, spawn (`app.rs:~944-953`). A development host only quits.

The wait matters twice for us: `start_once` (`system/host/windows.c:384`) would hand a too-early second instance over to the dying one and exit.

### 2.5 Files beside the program, app.json

N:`nsh-windows-app/src/lib.rs:81-160`: directory `<exe dir>\nsh` (ours is the exe dir itself); `assets` below it; `icon.ico` if it is a file. `app.json` keys: `id` (app id), `dataDir` and `logDir` (absolute or `${homeDir}...`, else ignored; N:`crates/nsh-engine/src/storage.rs:109`), `name` (title), `schemes`, `fileTypes`, `singleInstance`, `appearance` (`light`|`dark`). A missing or unparsable file means defaults, no error. `NSH_APP_DIR` override only in debug builds (:63-75).

### 2.6 Debugger output and log (N:`crates/nsh-engine/src/logging.rs`, `lib.rs:165-191`)

- Debugger line: `"{LEVEL} {target}: {message}\n"` via `OutputDebugStringW`.
- File line: `"{UTC RFC3339 with ms} {LEVEL padded to 5} {target}: {message}\n"`.
- File: `app.log` in `logDir`, else `<dataDir>/logs`, else `%APPDATA%\<id>\logs`.
- 5*1024*1024 bytes, rolled BEFORE the write that would pass it (never when empty); 3 older files `app.1.log`..`app.3.log`; the oldest is removed first because Windows rename does not replace.
- After a write failure: closed, retried after 30 s. The directory is made on demand.
- Default filter: warnings and errors, plus the script's own info lines; all info under `nsh run`. `RUST_LOG` overrides; a bad value falls back and says why.
- Panics are written as `ERROR panic:` whatever the filter.

### 2.7 MSVC path, first run

nsh only requires Windows 10 1809+ (N:`website/docs/windows.md:19`; MSIX MinVersion `10.0.17763.0`, N:`msix.rs:56`). Its manifest equals our `WINDOWS_MANIFEST`. Signing is the updates package's (N:`msix.rs:635`).

## 3. The form in our library

### 3.1 Subsystem (`packages/bundler`)

- PE optional header field `Subsystem`: u16 at `optional + 68` for both PE32 and PE32+ (2 GUI, 3 console; from the PE format, confirm against a built exe). `pe_headers` (`pe.blood:27`) gives `optional`.
- Add `pub fn set_subsystem(program: [u8], gui: bool) -> Vec<u8> fails { Problem }`, or patch inside `windows_program` BEFORE `set_resources`, which recomputes the checksum last (`pe.blood:242-244`). The latter is the least code.
- Add `console: bool = false` to `pub struct Windows` (`app.blood:117`, read in `read.blood:187`) for programs that print.
- It must happen before signing (`set_resources` refuses a signed program).
- The `blood run` build stays console; only the packaged copy changes.
- First check under Wine that a patched exe survives a write to stderr: `system/desk.blood:80` calls `Stdio.eprintln`, and a GUI process has no stderr handle. If std traps on that, fix it before shipping the patch.
- Grep std and our hosts for process starts; add `CREATE_NO_WINDOW` where a console program is spawned (the Blood std's `command` is unverified).

### 3.2 Uninstall and registration (`bundler/inno.blood`)

Recommended: do it in `[Code]`, next to `uninstall_code` (:137), from the bundler's own `app.schemes`, `app.file_types`, `app.id`:
- scheme: delete `Software\Classes\<s>` only if `shell\open\command` starts `{app}\<exe>` (`ProgramOf` already does this comparison);
- kinds: delete `Software\Classes\<id>.<n>` and its `OpenWithProgids` values; delete `Software\Classes\Directory\shell\<id>`; delete the app's own key `Software\Classes\<id>`, where the host notes what it wrote (`windows_links.c:6-12,145`; a scheme key also carries `BloodApp` = id); set `ChangesAssociations=yes` in `[Setup]`.
- This works for apps without `system`. Do NOT simply add `[UninstallRun] ... --nsh-unregister`: only `bn_sys_start` knows that argument, so another app would open a window and the uninstaller would wait. If you want both (it also removes toasts the script misses), gate it on an app.toml flag.
- Registering at install time (`[Registry]`, `Flags: uninsdeletekey`) makes a link work before the first start. Optional: write exactly the values of `windows_links.c`, so the first start finds them equal. Beware a system.App that differs from app.toml: the program's list wins at start (`drop_missing`).

### 3.3 ISCC

`inno_setup` (:202) returns the command. The CLI (when it exists) finds ISCC as nsh does (2.2), on non-Windows also `wine <path>`, warns and succeeds without it. If no CLI exists, leave a line in for-others.md and add `pub fn find_iscc(env...) -> Option<str>` beside `inno_setup`. ISCC under Wine: nothing is installed for it; do not install; record "not verified".

### 3.4 Self-update (`packages/updater`)

Changes, in this order:
1. Separators. `installation.blood:42,112,117` use `rfind("/")`; `Installation.directory` needs `"$root/"`. `self_path` on Windows gives backslashes (unverified, check). Normalise to `/` at entry, or use `std.path` with the Windows flavor as `appdata/dirs.blood:79-93` does. Also strip a `\\?\` prefix.
2. Liveness. `is_gone` (`installation.blood:105-108`) uses `kill(pid,0)`/ESRCH. Find what std's `kill` does on Windows (unverified); "cannot tell" must stay "alive". If std lacks it, add a host symbol with the rule of 2.3, and put it where the host C lives (desktop or system, not a new C host in updater unless unavoidable).
3. Executable test. `is_executable` (`install.blood:163-166`) wants mode `0o111`; a Windows zip and NTFS give none. On a Windows install take "file with extension exe" (case-insensitive) in `new_executable` (:135) and `only_executable` (:145). Pass the platform as a value (`std.os.Os`) so Linux tests can run the Windows rules.
4. A new `priv fn swap_in_place(root, new, executable, platform)` for the Windows case, leaving `swap_entries` (:209) for macOS. It needs: installer-file keep list, case-insensitive match, descend, evacuate, undo log, leftovers index. `finish` (:60) picks it when `.Windows`.
5. `remove_leftovers` (:80): after the parent stages, clean OLD entries in the root and along the executable path, then the index. Today it does so only for bundles (:86-90).
6. `can_install` (:66): drop the Windows return last, when 1-5 have tests. Keep `can_make_in(parent_of(app))`: under `Program Files` it is false and the user gets the download link.
7. Error text for a swap that cannot be undone, as `install.blood` already has: name where the file is.

Testability: nsh's in-use tests hold a handle with `FILE_SHARE_READ|DELETE`. Linux renames always succeed, so give the swap a seam: a `rename` passed through an effect (or a test layer over `std.sys.Fs`, if a layer can override one op; unverified) that answers PermissionDenied for chosen paths. Real in-use behaviour can also be tried under Wine with a small check program in `checks/`; Wine's sharing rules may differ from NTFS.

Restart with a renamed exe: the updates brief proposes `cx.restart(program)`; `finish` already returns the new path.

The zip from `pack` goes through `unpack` (`updater/unpack.blood:14`); it rejects backslash names, which our `zip_bytes` does not write (`bundler/archive.blood:52`). Mode 0 entries become plain files, hence step 3.

### 3.5 Beside the program, app.json

- Where: a small function in `packages/appdata` (neighbour `dirs.blood`, `launch.blood`): `pub fn program_folder() -> Option<str>` from `std.sys.Process.self_path` (strip ` (deleted)` as `updater/platform.blood:23-25` does), and `pub fn asset_path(name: str) -> Option<str>` refusing absolute names and `..`.
- Installed layout: `windows_folder` puts assets at the folder's root beside `app.json` and `icon.ico` (`windows.blood:121-135`, `t.graft("", assets)`), not under `nsh/assets`.
- Under `blood run` the program is in a build cache: the app needs a fallback (argument or relative to cwd). Say which in the doc line.
- `app.json`: our settings come from `system.App` in code. Either (a) leave the file as information and say so in the docs, or (b) add `pub fn read_app_json(text: str) -> Option<...>` beside `launch.blood` and let `system.run` fill only the fields the code left empty. Recommend (b) for `id`, `dataDir`, `logDir` only; a bad or missing file changes nothing.

### 3.6 Debugger output and log

No log exists. First check whether the running-app/files-storage-log work landed in the trunk. If not:
- `packages/appdata/logfile.blood`: pure `pub struct RollingLog { dir: str, size: u64, retry_at: f64 }` with `pub fn roll_plan(size, line_len) -> bool`, and a function that writes using `std.sys.Fs`; constants 5242880, 3, 30 s; names `app.log`, `app.<n>.log`; dir `AppDirs.logs` (`dirs.blood:91`; `logDir` overrides).
- Debugger: one C symbol `bn_debug_output(text)` in a Windows host that every windowed app already links (`desktop/host/win32.c`), no-op elsewhere. Core sends no new wire message if it is a plain `Host` extern (`desktop/host.blood`).
- Who calls it: the existing "system: `tag` failed" line (`desk.blood:80`) and panics. Whether Blood can hook a panic is unverified.

### 3.7 First run on Windows 10 and 11

Add to `docs/installation.md` (Windows section) or a new `docs/dev/windows-first-run.md`:
build with the MSVC linker; no console; SmartScreen on unsigned setup and exe; install without elevation to `%LOCALAPPDATA%\Programs`; scheme link and "Open with" before and after first start; update while running (exe locked, asset open, folder window open, antivirus holding a file); restart keeps arguments with spaces and quotes; uninstall leaves no keys (`reg query HKCU\Software\Classes`); toasts, login item; 150% scaling; path with non-ASCII and over 260 characters; ARM64.

## 4. Tests worth having

nsh tests that pin behaviour (lines of `fn`, in N:`nsh-updater/src/install.rs`; input, expected):
- :1148 config with other id or config: not an installation.
- :1321 new tree has another directory name and id: installs into the old root.
- :1378 new exe renamed: it is found and returned.
- :1392 two exes or none: error, old app byte-equal.
- :1430 garbage archive: error, nothing changes.
- :1453 stage only: app unchanged until `finish`.
- :1495 app moved between stage and finish: error, nothing changes.
- :1526 leftovers: dead pid's stage of this app goes; own, live, other app's stay.
- :1607 a failing rename: all entries back as before.
- :1631 exe in a subdirectory: that directory is swapped inside.
- :1654 `UNINS001.MSG` survives; `unins.exe`, `uninstall.exe` do not.
- :1718 read-only parent: `can_install` false.
- :1861 asset dir held open: update succeeds by descending.
- :1894 removed dir with an open file: evacuated.
- :1919 descend then "dir became a file": error, fully rolled back.
- :1952 `Fonts` becomes `fonts` while in use: descends.
- :1986 nested `.old` files: removed.
- :2013 `logo.nsh-updater-old-preview.png`, `...old-notpid-file.ttf`: kept.
- :2052 marked empty dir pruned; legitimately empty dir kept.
- :2080 index lines `../outside`, `missing/dir`: outside untouched.
- :2131 repopulated evacuated dir kept.
- :2176 a second swap keeps earlier index lines.
- :2197 a locked file stays recorded and goes on a later start.

Elsewhere:
- N:`nsh-cli/src/windows.rs:1364` removeOnUninstall paths; :1426 notification keys removed; :1454 login item only of this installation; :1633 zip holds the folder under its name (ours likely has these).
- N:`nsh-platform-windows/src/app.rs:1413` `--nsh-unregister` anywhere counts.
- N:`nsh-engine/src/logging.rs` tests module: rolls and keeps the newest; a file that cannot be written is retried later; panics reach the file under any filter.
- Ours: keep `bundler/windows_tests.blood:86` (ISCC line) and `rig/life_tests.blood` restarts green.

New and attacks:
- Subsystem: patched exe reads 2 at `optional+68`, checksum right, resources intact; `console=true` leaves 3; a 32-bit PE; a truncated PE.
- Inno: an app with no schemes adds nothing; a scheme with `'` or `{` is escaped in Pascal and Inno; uninstall leaves a scheme another program took over.
- Update: empty archive; archive with only directories; a huge tree (10 000 files); names differing only in case; right-to-left and non-ASCII folder names; a root with spaces; a new tree containing `.nsh-updater-old-1-x` or a `.nsh-updater-leftovers`; `unins000.exe` in the NEW tree; app folder removed while staged; leftovers index of 1 MB or with CR LF; a junction inside the app (never followed when deleting).
- Log: a line larger than 5 MB; log dir is a file; log dir removed while open.
- Assets: `..`, `C:\x`, `\\server\share` refused; empty name.
- app.json: empty, huge, not an object, wrong types, BOM.

## 5. Order of work (each lands alone)

1. Subsystem GUI plus `console` option, after the stderr check under Wine. Smallest, visible.
2. Inno uninstall of schemes, types, folder verb; optional `[Registry]`. Verify under Wine by hand-made registry entries and the Pascal reviewed (no ISCC).
3. `program_folder`/`asset_path`, then `app.json`.
4. Log file and debugger output.
5. Updater paths, liveness and exe test (3.4 items 1-3), with Linux tests under `.Windows` rules.
6. The in-place swap, index and leftovers, with the fault seam.
7. Enable `can_install`; a Wine check: install, run, update itself, restart, next start removes the old exe. Needs the updates package's restart.
8. find_iscc and CLI wiring if `packages/cli` exists; first-run list; docs (`docs/installation.md` Windows section, the updater's doc).

Not possible or not verifiable on Linux: MSVC link (IR and MinGW only), ISCC output (unless someone installs Inno Setup under Wine), signtool, SmartScreen, antivirus locks, real NTFS sharing rules, MSIX install, Windows 10/11 shell behaviour (Open with, default apps), DebugView.
