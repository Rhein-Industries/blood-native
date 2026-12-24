# Plan: updates, keys and signing

Paths: `ours/` = .../scratchpad/read, `nsh/` = .../scratchpad/nsh/src. Line numbers were read in those copies.
"(unverified)" = not checked. Nothing was compiled or run.

## 1. What we have

None of the eight features works end to end. No `packages/cli` exists in the read copy, so there is no tool.

`ours/packages/updater` (deps semver, tar, zip; ~2700 lines of tests):
- transport.blood:12 `service Transport {open, read, close}`, `Reply`, `Unreachable{why, again}`; :71 `Feed.look`; small files max 1 MiB.
  No live layer. Scripted layer: scripted_tests.blood:86.
- url.blood:114 `may_redirect(from,to)` (https, http on loopback, or same plain origin); :58 `check_url` (priv).
- config.blood:38 `Config` (id, version, name, github, url, source, allow_http, channels, public_key; camelCase JSON);
  :68 parse, :77 validate, :117 feed, :130 channel, :140 feed_at. No `build`, no `roots`.
- manifest.blood `Manifest` (:8), `Asset{url,sha256,size,deltas}` (:37), `Delta{from,base,url,sha256,size,result}` (:54),
  :111 `Feed.check` (signature, newer semver only, rollout, localized notes). No certificates or revocations.
- fetch.blood:82 `fetch(wanted, dest, options, report)`: resume, 416/206/200 handling, retry, lock, hash. Options :16
  (attempts 5, backoff 1 s doubling to 16x, max 4 GiB). Runs on the caller's thread.
- download.blood:24 `Available.download(dir, app, options, report)` (patch first, then whole archive).
- install.blood:23 install, :34 stage, :60 `Staged.finish() -> str` (new program), :76 discard. Deletes the old version at once.
  installation.blood: `CONFIG="updater.json"` (:6), :28 current (AppImage aware), :66 can_install (false on Windows), :80 remove_leftovers.
- keys.blood:21 generate, :55 sign, :60 verify, :45 id. Signature context equals nsh's.
- patch.blood:22 make_patch, :82 apply_patch; base.blood:10 `base_archive(dir)`, :17 `app_archive(dir)` (uncompressed tar).
- trust.blood:102 certify, :164 seal, :204 revoke; trust_store.blood:53 update_revocations, :85 verify, :106 accept. Library only.
- prompt.blood: `Stage` (:11), `Prompt` (:47, :95 title, :121 buttons, :164 press), `Alert` (:218), `Preferences`
  (:264, :288 next, :295 load, :302 save to `dir/updates/prompt.json`). Texts are English literals.
- update_tests.blood:33 already updates an app end to end over a scripted transport (archive = gzip of `app_archive`).

Elsewhere:
- `ours/base/updater_prompt.blood`: own types `UpdateStage`, `UpdateAction` (:5-30), `Update`, `updater_prompt` (:57),
  `download_label` (:92). Base does not depend on updater (base/package.blood). English literals.
- `ours/native/life.blood:124` `Cx.restart()` -> `.Restart` (:209) -> `Update.restart` (:230, scene.blood:218).
  web/host.blood:84-88 honours it. desktop/run.blood:195-206 `carry_out` returns only the code: restart is ignored there.
  surroundings.blood:110 `CAN_RESTART`.
- `ours/packages/bundler`: `App` (app.blood:130) has no updater field; `read_key` (read.blood:49) warns "unknown key" (:114);
  `pack` (pack.blood:69) writes `<stem>.tar.gz/.zip/.iss/.msix/.deb/.rpm`, no version or platform in names, no macOS
  archive; msix.blood:326 `signtool`, :341 `osslsigncode` only build command lines and nobody calls them;
  inno.blood:202; sign.blood:139 `signing_steps` (mac).
- `ours/net`: `shareable service Net` (net.blood:34) is pull based: begin/next/end, and `Call` (:70) is ONE hop without
  redirects. live.blood:20 `layer System: Net` (libcurl/WinHTTP).

## 2 and 3. Open features: nsh behavior, then our form

### A. Live transport (F1)

nsh: HTTP is the platform's own stack, requests not subject to the app's network permissions (nsh/docs/dev/updater.md:64-67).
The host contract is `get(url, from)`: `Range: bytes=<from>-`, follow redirects, server ignoring the range answers from 0
(nsh/crates/nsh-core/src/runtime/updater.rs:45-55, 121-135). Retry policy :1470-1480 (5 tries without progress, 1 s
doubling, cap 16x); retryable = 5xx, 408, 429, resets, stalls, not "redirect to non-HTTPS" / "too many redirects" (:1536-1544).
The docs give a 60 s stall limit (nsh/website/modules/nsh-updater.md). We already have all of fetch's side.

Form: new `packages/updater/live.blood`:

    pub layer NetTransport: Transport needs { net.Net }

- add `Dep { name: "net" }` to updater/package.blood (net is a root folder like native). This pulls net's C link flags into
  every user of updater; if that is unwanted, make a package `updater-net` (decision).
- open: loop at most `net.MOST_REDIRECTS` (20, net/fetch.blood:150): `Net.begin(Call{ method "GET", url, headers
  [Accept-Encoding: identity, Range if offset>0, User-Agent], cookies: false, unpack: false })`, then `Net.next(id, 60000.0)`
  until `.Head`. On 301/302/303/307/308 with Location: resolve (std.url as net/fetch.blood `one_hop` does), ask
  `may_redirect(from, to)`; refused => `Unreachable{again:false}`; `Net.end(id)`. `.Failed(why)` => Unreachable,
  `.Nothing` => "no answer for a minute" (also returned when the surrounding work is cancelled, net.blood:44-46).
  206: parse `Content-Range: bytes a-b/total` into start/total; 200: total from Content-Length.
- read: next event; `.Data` -> append to `into`, return len; `.End` -> 0. Net calls `end` once per id, and `next` after the
  last event is not defined: the layer keeps which ids are over (state in a `Shared<Mutex<..>>` with `defer` release, as
  scripted_tests.blood:86-88).
- close: `Net.end(id)`.
- Note `updater.Progress` and `net.Progress` clash: import net qualified.
Test with net's `Scripted` layer (net/scripted.blood:60): redirect to http elsewhere refused, 21 hops, Range header sent,
identity header, 206 parsing. (unverified: whether curl.c sends its own Accept-Encoding when unpack=false; line 248 says no.)

"Large downloads for apps too": nsh gives apps nothing beyond the updater. Audit says ours is worth making general:
`updater.fetch(Wanted, dest, options, report)` already is general once a live Transport exists. Document it in the package
doc; do not move it. `Wanted.size` is optional, `sha256` is not: leave it so.

### B. Settings in app.toml, updater.json, archive names (F3)

nsh keys (crates/nsh-cli/src/updater.rs:24-44): github, url, source, allowHttp, channels, publicKey, packages.
`nsh package` builds the runtime file (:111) from them plus id, version (default "1.0.0"), name, build (default 1),
validates it, and adds it to the assets as `nsh-updater.json` (:182-200). Refused settings fail the build.

Form:
- bundler/app.blood: `pub struct UpdaterSettings { github, url, source_runtime: bool, allow_http: bool, channels:
  Vec<(str,str)>, public_key, roots: Vec<str> }` (empty str = unset, as `App.data_dir`) and `App.updater: Option<..>`.
- read.blood: a `"updater" => read_updater(...)` arm, TOML `[updater]` with keys `github url source allow_http channels
  public_key` (snake case as the other app.toml keys; unverified, check `read_windows`). Unknown keys warn.
- Writing: a function `updater_config(app) -> Option<str>` producing `std.json` of `updater.Config`, validated by
  `Config.validate`. Either bundler depends on updater (simplest, one source of truth) or bundler writes the JSON itself.
  Recommend the dependency. Add the file to the tree in `linux_folder` (linux.blood:20: next to program), `windows_folder`
  (windows.blood:125), `macos_app` (macos.blood:299: Contents/Resources) and add "updater.json" to each `check_shipped`
  reserved list so an asset cannot shadow it. These are the places installation.blood:41-54 reads.
- Also the program must find its own config: helper `updater.installed_config() -> Option<(Config, Installation)>`: read
  updater.json beside program or in Resources, then `Installation.current(bytes)` (exact bytes must match).

Archive names (nsh cli updater.rs:277-291): `<name>-<version>-<platform>.<ext>`, every non ASCII-alnum char of name
becomes '-'. platform = `linux-x86_64` etc (platform.blood:8). Extensions: zip, apk, else tar.gz (:302-306).
The release copy is made only when updater is configured (:301). macOS: one tar.gz per platform, a universal app is copied
under both (:327-375), built with `tar -czf` and `COPYFILE_DISABLE=1`, AFTER signing.
The client reads nothing from the name (manifest gives url); only update-manifest parses it (:391-416).

Form: in bundler, `pub fn release_name(app, platform, ext) -> str` with the nsh rule (not `file_stem`); `pack` writes the
release copy when `app.updater` is set (`pack` needs the platform: take it from the program's header as platform.blood does,
or a parameter). Archive must hold exactly one top directory (install.blood `single_entry`): Linux tar.gz has `<stem>/` ok.
macOS: after the sign steps, `updater.app_archive(bundle)` + gzip, or `/usr/bin/tar` as nsh. (unverified: app_archive keeps
symlinks and modes inside a .app; test with a framework-like link.) Windows: the zip is for hand download; can_install is
false there (installation.blood:67), self-update is package "shipping on windows".

### C. Commands (F2)

Put the logic in `packages/updater/publish.blood` (and keys/trust in their files); the CLI commands stay thin. If
`packages/cli` does not exist when you start, the "tool: web target and dev server" package creates it: check the trunk.

keygen (nsh sign.rs:41-89): a name `keys/root` (or `x.secret`/`x.pub`, extension stripped) gives `<name>.secret` and
`<name>.pub`; suffix is appended to the whole file name (`acme.ci.secret`); never overwrites either; secret created new with
mode 0600; each file is base64 plus "\n"; creates the folder; prints `key <id>: <secret path> (keep it secret), <pub path>`.
`pub fn write_keys(name: str) -> str needs { std.sys.Fs, std.sys.Random }` (`create_dir_mode`/`open_mode_os(.CreateNew,
0o600)` as install.blood does for programs).

update-manifest (main.rs:635-676 flags; cli updater.rs:676-805):
- flags: archives...; `--key file`; `--notes` repeatable (`file` = default, `tag=file`); `--link ios=URL|android=URL`;
  `--previous <old archive>` repeatable; `--base-url`; `-o dir` (default "."). Also `--package` (OTA, out of scope).
- warn when github is set and no base url: assets must point at `.../releases/download/<tag>` (:666).
- each archive: name must parse as `-<version>-<platform>.(tar.gz|zip|apk)` with the app's version (error otherwise);
  url = base_url (trailing '/' trimmed) + "/" + file, else the bare file name; sha256; size.
- links: only ios and android, error if an archive exists for that platform; link asset has no sha256.
- error "nothing to describe" with no archives, links or package.
- notes (:620-665): tags are ASCII alnum parts split by '-', duplicates case-insensitive refused, at most one untagged,
  tagged need an untagged one; tagged files are copied to `notes.<tag>.md` with their sha256 and base url.
- write notes files, then `latest.json` (pretty), then `latest.json.sig` (signature + "\n"). publicKey configured and no
  --key: error. --key without publicKey: error. Signature is verified against publicKey before writing
  ("--key is not the key of ... updater.publicKey").
- rollout: nsh has none; ours has the field: add `--rollout 0..100` (our addition).
Form: `pub struct Publish { config: Config, archives: Vec<str>, key: Option<str>, notes: Vec<str>, links: Vec<str>,
previous: Vec<str>, base_url: str, out: str }`, `pub fn publish(p: Publish) -> Vec<str> /*written*/ needs {Fs, Process?}
fails {Error, IoError}`. `std.json.encode_pretty(Manifest)`; Manifest derives it already.

patches (--previous, :404-491): previous file must parse as same name and platform (:404); version from it becomes `from`;
skipped for apk. base = hash of base_archive(unpacked old app dir); result = the tar inside the new archive (tar.gz:
gunzip; zip: app_archive of the unpacked tree); patch = make_patch(base, result). If `patch*10 > archive*9`, print
"no patch from X" and leave it out. File `<archive stem>.from-<from>.patch`, url under base_url; delta.sha256/size of the
patch file. unpack.blood gives the unpacking (check visibility). Both tars are in memory: note size limits of make_patch
(patch.blood:14-22, unverified for 100+ MB).

verify (main.rs:773, sign.rs:408): checks a signed package against `--root` (repeatable; none = signature only) and
`--revocations`. Ours: `verify <latest.json> --key pub` and `verify <archive> --seal x.json --root ... --revocations ...`.
certify (main.rs:680, sign.rs:91): `--root secret --key release.pub --apps <pattern>... --days 365 -o file`; apps required;
`days*86400` overflow checked. Our `certify` (trust.blood:102) takes times.
revoke (main.rs:785, sign.rs:467): `--root`, `--extend list`, `--sequence n`, `--key id`..., `--package sha`..., `-o`.
extend keeps all entries (old key ids lower-cased); sequence must exceed the previous (default previous+1); without extend
--sequence is required; key ids are exactly 16 hex, hashes 64 hex, stored lower case (:529). `Revocations.contents`
(trust.blood:220) gives what extend needs.

### D. One call, background, language (F4), install at close (F5)

nsh flow (crates/nsh-core/src/runtime/updater/prompt.rs:40-70, `run` from ~:150; website/modules/nsh-updater.md:36-200):
no updater configured: nothing. `quiet` = silent when up to date, on error and for a skipped version. Not quiet: alerts
"You're up to date!" / "Update Error!". Preferences: skipped version, "install automatically" (then download and install
on quit, silently). Desktop: its own prompt window; phones: an alert with Install Update / Skip This Version /
Remind Me Later, notes cut to 600 chars. One operation at a time ("an update operation is already in progress",
updater.rs:746). A failed check keeps the last finding and its download (:796-800). Rechecking the same asset keeps the
download. Leftovers are removed at every check (:829-837). canInstall needs installation writable, a data dir and a sha256.
Downloads in `<data dir>/updates/`, stale ones removed (:1061). Cancel DELETES the partial file (:1744); ours keeps it
(fetch.blood doc) - keep ours, say so.
Install and Relaunch: stage + finish now, drop any pending at-quit install, restart (:2589-2612).
Install on Quit: stage now; `finish` after the run ended, windows closed, storage written, before the restart is spawned;
a later one replaces the waiting one; crash/kill does not install; a failing finish is logged and the app quits anyway
(:2646-2680; nsh-updater.md:208-225; restart.rs:80-103).

Form. Keep updater free of UI and base free of updater; join in a small new layer:
- `updater/flow.blood`: job enum and pure model, work-job function:
  `pub enum UpdateJob { Check { quiet: bool }, Download, InstallNow, InstallOnQuit }`,
  `pub enum UpdateNews { None{quiet}, Found(Prompt), Progress(Progress), Ready, Installed(str), Failed(str) }`,
  `pub fn run_update_job(job, settings: Updates, mut t: work.Task<UpdateNews>) -> UpdateNews needs {...}` using
  `Task.latest` for progress (work/task.blood:42) and `report = { p => ...; !t.is_over() }` (:48; unverified that
  is_over means cancelled). `Updates { config, data_dir, app: Option<Installation>, locale }`. Follow
  `desktop.run_working(.., job)` (desktop/run.blood:29) for how an app provides jobs; example in examples/.
- conversion `updater.Prompt -> base` view: put it in the example/the app, or give base an optional dep on updater and
  `base.update_of(prompt) -> (Update, UpdateStage)` + `press_of(UpdateAction) -> updater.Press`. Decision; recommend a new
  tiny package `updater_ui` depending on both, so base stays clean.
- language: `pub struct PromptWords { title, subtitle, skip, later, install, cancel, on_quit, relaunch, close,
  automatic, up_to_date_title, ... }` with `Default` = present English, `Prompt.words` field; same struct for the base
  view (`UpdaterPromptOptions.words`). Placeholders: functions of (app, version, current) can't be stored, so use
  templates with `{app}`, `{version}`, `{current}` replaced by std.text.replace. Check packages/i18n for the house way
  (unverified). Right-to-left: the view uses base widgets, so direction comes from the environment (unverified).
- at-quit install without stored closures: `InstallOnQuit` writes `updates/pending.json` {archive, version, sha256};
  `pub fn finish_pending(data_dir, app) -> Option<str>` is called by the app after `desktop.run` returns (stage + finish,
  delete the file, log failures). `InstallNow` removes pending.json first. A crash leaves the file: nsh would not install
  it later, so write a run marker or verify at call time that the call follows a clean quit (the call site is after run,
  so it only runs on a clean quit). Re-check the archive's sha256 before installing (the file sat on disk).

### E. Restart (F5)

nsh/crates/nsh-core/src/restart.rs: program path remembered BEFORE the swap (:34; Linux strips " (deleted)"); the new path
may be set if the update renamed the executable (:50, set_program); AT_EXIT one slot (:80, :94); spawn (:116-154): same
args minus argv0, inherits env and cwd, stdin/out/err null, unix new process group. Unix: `/bin/sh -c 'i=0; while kill -0
"$0" 2>/dev/null && [ $i -lt 100 ]; do sleep 0.1; i=$((i+1)); done; exec "$@"' <pid> exe args` (:137-153; WAIT_LIMIT 10 s
:110). macOS executable in a .app: `/usr/bin/open -n <bundle> [--args ...]` (:166-199). Windows: start at once with env
`NSH_RESTART_AFTER=<pid>` (:105), the new process waits for it before opening a window and removes the variable.
Order: run ends, windows closed, storage written, at-exit work, then spawn.

Form: desktop/host.blood:4 `Host` service gets `fn relaunch(program: [u8]) = "bn_relaunch"` implemented in gtk.c,
appkit*.m, win32.c (argv from /proc/self/cmdline, _NSGetArgv, GetCommandLineW). This keeps `desktop.run` signatures.
In run.blood keep the flag (`Next.End` gains restart, `carry_out` :195) and call after `close` (:89 and :55/:60). Because
the shell waits for the pid, an install done by the app after `run` returns still happens before the new start.
Alternative in Blood only: `std.sys.Process.run_status` of `/bin/sh -c '( wait loop; exec "$@" ) </dev/null >/dev/null
2>&1 &'` (all three streams must be redirected or run_status waits). std has no known detached spawn (unverified);
`std.os.args()` gives user args (net/checks/main.blood:31) and needs std.sys.
Renamed executable: `cx.restart()` has no path. Add `Cx.restart(program: str = "")` stored into a new
`Update.restart_program` (core only; the wire keeps the flag). Set `CAN_RESTART` in the desktop hosts' facts
(surroundings.blood:110, :549; check which hosts send "restart").

### F. Trust in the normal check, and taking back a bad release (F6)

nsh does both only for code packages (.nshpkg), not for whole app archives. For our whole-app updates this is new design.
nsh rules to copy (nsh/crates/nsh-package/src/trust.rs:236-331, website/docs/signed-packages.md:260-340): certificate
signed by a trusted root, covers app id and signing time; release key not revoked; signature; app id; file hash; archive
not revoked; build not older than the highest accepted; a revocation list is accepted only with a higher sequence
(:236-250), and a stored list is re-checked against the roots at use. `accept` only after the release proved healthy.
Our TrustStore already does all of it (trust_store.blood:85-118).

Proposed form:
- Config: `roots: Vec<str>` (omit_empty); Manifest Asset: `seal: Option<Seal>` (omit_empty), so it is covered by the
  manifest signature and needs no extra download; `revocations.json` next to the manifest (absent = keep what is stored).
- `Feed.check` stays pure; add `pub fn Available.trust(a, store: TrustStore, app_id) -> Verified fails { Error }` used by
  Feed.look and before install (verify hash of the downloaded archive against the seal). Roots set and no seal: refuse.
- Build of the running app: `Config.build`; on first start `TrustStore.accept` it (or accept in `confirm`).
- Check that unknown JSON fields are ignored by std.Json for Manifest/Config (old apps must read new feeds; unverified).
  `Seal`/`Revocations` use deny_unknown_fields.

Trial (nsh/website/docs/ota-updates.md:435-445, nsh/crates/nsh-engine/src/updates.rs:10-15): healthy = 10 s past the first
frame with UI thread responding, or the user quits before that; crash or forced quit during the trial leaves the marker and
the next start takes it back; an unresponsive app too, once ended.
Form for whole apps (`updater/trial.blood`):
- `Staged.finish_on_trial(data_dir)`: keep the old tree (rename to `<parent>/.nsh-updater-keep-<name>`) instead of
  deleting; write `updates/trial.json` {kept, root, program, version, started_pid: null}. Note `is_abandoned`
  (installation.blood, OLD/STAGED) must not sweep the kept name.
- `pub fn boot(data_dir) -> Boot { Nothing, OnTrial, TookBack(str) }` first thing in main: marker with started_pid of a
  dead process => swap the kept tree back (swap_whole), remember the version as skipped, delete marker, relaunch.
  Marker with no pid => set own pid. Pid alive => another instance, do nothing.
- `pub fn confirm(data_dir)`: after 10 s (a work job sleeping 10 s, then news to the UI thread, which proves the UI
  answers) or on normal quit (after run returns): delete the kept tree and marker.
Limit: recovery code lives in the new version; a build that dies before `boot` is not taken back. Fix only with a launcher
(decision, section 6).

### G. Windows signing (F7)

nsh order (website/docs/packaging.md:1101-1118): sign the exe BEFORE the installer is made, then the installer; `signtool
sign /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 /n "Name" file`; `signtool verify /pa`. MSIX (cli msix.rs:635):
password env `NSH_WINDOWS_CERT_PASSWORD`; Windows: `signtool sign /fd SHA256 /f cert.pfx [/p pw] msix`; elsewhere
`osslsigncode sign -h sha256 -pkcs12 cert.pfx [-pass pw] -in x -out x.signed.msix`, rename over on success, remove on
failure; error says the certificate subject must equal windows.publisher. nsh adds no timestamp there.
Form: `windows_folder` (windows.blood:135) always calls `windows_program`, which edits resources and would break a
signature made before. So sign after the folder exists: split `pack`'s Windows arm (pack.blood ~122-135) into
`pack_windows_tree` (writes folder) and `pack_windows_archives(app, folder, ...)` which re-reads the signed exe before
zip, iss and msix. The commands are already builders (msix.blood:326, :341); add `timestamp: str = ""` to both
(`/tr url /td SHA256`; osslsigncode `-ts url`, unverified). The CLI runs them: `--sign cert.pfx`, password from
`BLOOD_NATIVE_WINDOWS_CERT_PASSWORD` (name is a suggestion; mac uses BLOOD_NATIVE_SIGN/NOTARIZE/INSTALLER_SIGN). Pass the
password with a 0600 temp file and `-readpass` (our builder has no `-pass`); signtool only takes `/p`.
Order: exe -> zip/iss/msix -> ISCC -> sign setup.exe and msix -> verify.

### H. Symbols and crash lines (F8)

nsh: `symbolicate MAP [INPUT]` maps JS positions with source maps (sign.rs:382, nsh-engine/src/symbolicate.rs); native
packages are stripped and keep nothing, except Android `symbols/<abi>/` (packaging.md:1628, 1649). Ours must be native:
- package/pack with symbols: build with `--symbols`, keep a copy as `<out>/symbols/<release name>[.debug]`, ship a stripped
  one (`strip --strip-debug`; macOS `dsymutil` then `strip -S`). Command builders in bundler like sign.blood's.
- `symbolicate <symbols file> [report]`: find hex addresses in the text, run `addr2line -Cfpe file` (macOS `atos -o file
  -l <load>`), rewrite the lines. Position independent builds need the load address in the report.
ALL unverified: what a Blood program prints when it crashes, whether `--symbols` works with `--release`, whether DWARF is
there. Spend ten minutes on a crashing hello world before designing the parser.

## 4. Tests

nsh tests worth porting (input -> expected):
- cli updater.rs:902 names -> platform in the archive name; :1690 `My App` -> `My-App-1.2.0-<platform>.zip`.
- :1100 previous_version: `My-App-1.2.0-beta.1-linux-x86_64.zip` -> `1.2.0-beta.1`; other platform or name -> none.
- :1115 two tar.gz differing in 4 bytes of a big file -> patch under a tenth, applying it rebuilds the new app.
- :1649 github without base url warns; :1659 notes (default+tagged ok; tagged alone, `zh_TW`, `en-`, `en=`, missing file,
  `en`+`EN`, two defaults -> error).
- :1703 (mac only) archive has no `._` entries.
- sign.rs:561 keygen names (dotted names, `.pub` given), :632 revoke ids any case and refuses non-matching, :698 days
  overflow refused.
- restart.rs:222 bundle found only from its main executable; :235 same args; :266 starts after old process exits; :302
  latest at-exit work runs once.
- runtime/updater.rs:2865 install on quit without download -> error; :2917 failed refresh keeps the earlier staged
  install; :3063 one operation at a time; :3308 retry gives up without progress and keeps the part; :3463 cancel stalls.
- prompt.rs:429 preferences kept; :448 quiet checks respect choices.
- nsh-updater lib.rs:1416 `http://127.0.0.1@evil` style refused; :2556 plain http feed cannot be tampered or downgraded
  (ours likely covered; check url_tests).
Ours to add:
- The package-level test the audit wants: pack an app with `[updater]`, run publish, serve the files through a scripted
  Transport, `download`, `install` over an installed copy of the previous pack, run the new program. Linux only.
- Trial: kill before confirm -> next boot restores; confirm -> kept tree gone; second instance during trial untouched.
- Attacks: empty archive / empty latest.json / empty key file; 1 MiB+1 manifest; Content-Length larger than 4 GiB;
  rollout 101; revocations with lower sequence; a seal for another app id; app name "../x" or right-to-left characters
  (release_name maps them to '-', an all non-ASCII name becomes "---": refuse or fall back to the id); app folder removed
  or renamed between stage and finish; data dir removed while the download runs; notes with 100 KB in the prompt.
- Restart: program path with spaces and quotes; args with `$`.

## 5. Order of work (each lands alone)

1. updater/live.blood + net dependency + tests with net.Scripted; one manual check against a local server is for the
   builder (loopback http is allowed).
2. bundler: `[updater]` in app.toml, updater.json in all three trees, reserved name, `release_name`, release copy.
3. updater/publish.blood (keygen, manifest, notes, links, patches, certify, revoke, verify) + pack-to-install test.
4. CLI commands in packages/cli (only if it exists; else leave a request in for-others.md).
5. Restart: host function, run.blood, `cx.restart(program)`, finish_pending.
6. flow.blood + words struct + join with the base view + an example app.
7. Trial and take-back; then seals/revocations in the check.
8. Windows signing split and flags.
9. Symbols (after the crash experiment).

Not possible or not verifiable on Linux: codesign, notarization, `.app` swap under a real Dock, `open -n` (stand-ins only);
signtool, self-update on Windows (owned by "shipping on windows"); MSIX installation; Android APK hand-over (belongs to
"tool: android packages"); iOS store links; a real timestamp server (network). Testable here: osslsigncode with a
self-signed certificate if installed (unverified that it is), updates against 127.0.0.1, restart of a plain program.

## 6. Decisions the builder must take

- "F1 for apps too": no app-facing API beyond `fetch`: enough? (recommended yes).
- Are seals and revocations in the manifest path (section F) wanted? nsh has them only for code packages.
- Take-back cannot cover a build that dies before `boot`; accept, or add a launcher script?
- Where the UI join lives (new `updater_ui` package vs base depending on updater).
- updater depending on net (links libcurl loader) vs a separate `updater-net` package.
- OTA code packages (`--package`, `--previous-package`, `publish`/resign) are not part of a compiled app; leave out.
- App extension feeds in nsh's config (`extensions`): out of scope.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **The updater has no real Transport over package net** (essential, missing). An installed app cannot fetch a manifest or download an update: only the service declaration and test doubles exist.
  nsh: crates/nsh-core/src/runtime/updater.rs:1242. Ours: packages/updater/transport.blood:12.
