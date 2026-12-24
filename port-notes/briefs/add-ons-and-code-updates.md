# Building plan: add-ons and code updates

Paths: `nsh/` = scratchpad/nsh/src, `ours/` = scratchpad/read. Written by reading and searching only; nothing was compiled
or run. "(unverified)" = from general knowledge or inference, check before relying on it. Read PORTING.md and CORE.md first.

## 0. Before anything: the way is a decision of the user

The package goal says so. Do step 1 and 2 (section 5) before that decision; both are independent of it.

| | WebAssembly + embedded runtime | native library (dlopen) |
|---|---|---|
| Phones | yes (interpreter; no JIT on iOS, unverified) | no (store rules, unverified) |
| Isolation | yes: only the imports we give it | none: all of the process |
| Blood support | emits wasm cdylib today (ours/scripts/check-wasm.sh:7, web/build.sh) | `--emit cdylib`; no std.dyn (audit, unverified by me) |
| Permissions per add-on | enforceable | only a promise |
| Shares app state/components (nsh does, extensions.md:115-119) | no, data only | no stable Blood ABI (unverified) |

Recommendation: WebAssembly. A Blood app already runs as wasm that sends the wire buffer through imports
(ours/web/page.blood `bn_apply`; ABI below), so a runtime only has to implement those imports against a native host.
The consequence to tell the user: an nsh extension shares the app's instance, signals and components; a wasm add-on cannot.
It registers data and draws its own tree.

## 1. What exists on our side

No add-on support at all: no `addons`, no runtime, no API version, no capability list (searched; `wasm` hits are
background work and the web host). Per feature:

| Feature (package.py) | State | Where |
|---|---|---|
| 1 decision paper, trial | open; half of the pieces exist | ours/web/page.blood, web/host.blood:60-110, web/js/native.js:130-244, work/wasm, scripts/check-wasm.sh:7 |
| 2 declared, versioned interface; permissions | open; network allow list EXISTS (audit is older) | ours/net/hosts.blood:11-135 |
| 3 install/upgrade/remove, feeds, shipped, rollback | open; signing and trust exist | ours/packages/updater/{trust,trust_store,fetch,unpack}.blood |
| 4 certify, publish, host check, develop | open; library certify/seal/revoke only, no tool | ours/packages/updater/trust.blood:102, :164, :204 |
| 5 app code updates, mini apps, unlocked edition | open | - |

Done already, reuse instead of porting:
- Network limits (hosts, `*.x`, `*`, methods, schemes, port, paths, path prefixes, sockets): `net.Hosts`, `net.Rule`,
  `layer net.Only` (ours/net/hosts.blood:11, :22, :96). Refusal is `Failure { why: .NotAllowed(url) }` (:130-135). Redirects
  are re-checked per hop (doc comment :9).
- URL opening limits: `appdata.OpenUrlGrant.admit` (ours/packages/appdata/open_url.blood:23-37), never-opened schemes :5.
- Refusal names: `system.Refusal` with `.Denied` and `name()` (ours/system/event.blood:76-93).
- Outside-in bytes: `native.Post{of,bytes}`, `service Outside` (ours/native/post.blood), `web.step_with` (web/host.blood).
- Parts of an app with own messages: `View.part` / `Cx.pass` (ours/native/parts.blood:25). Compile time only.
- Keys, certificates, releases, seals, revocations, lowest-build floor: `trust.blood` (`Release` :141-150 has app, version,
  build, sha256, signed time; `Seal` :156), `TrustStore.open/update_revocations/verify/accept/accepted_build`
  (trust_store.blood:40, :53, :85, :106, :118). `Release` has `deny_unknown_fields` (trust.blood:141).
- Manifest feed, download with resume and retry (`updater.fetch`), safe unpacking (`unpack.blood`).

Not there (checked): trial files and take-back (install.blood:60 `Staged.finish` replaces at once; see the plan
briefs/updates-keys-and-signing.md section F), a live `Transport`, a CLI, any use of seals by the update check.
A Blood decoder of the wire format: none seen (native/wire.blood:663 only encodes; decoders are
desktop/host/bn_wire.h and web/js/wire.js).

## 2. How nsh behaves

### 2.1 Declaring the interface (nsh/website/docs/extensions.md)
- App config `"extensions": { api: "MAJOR.MINOR", roots: [pubkeys], source?: "runtime" }` (:28-37, table :72-76).
  `roots` at least one, may differ from the update roots. `source:"runtime"` needs `updater.publicKey`
  (crates/nsh-updater/src/lib.rs:304-320, messages "extensions.source: a runtime feed needs publicKey",
  "extensions.roots: name at least one root key").
- Read from what the app was built with, never from a downloaded package (:82-83).
- API version: same major and offered minor >= built minor (crates/nsh-package/src/package.rs:88-90). Built 1.2 runs on
  1.2, 1.3, 1.9, not 1.1, 2.0 (:78-80). Parsing is strict: rejects "", "1", "1.", ".4", "1.4.0", "a.b", "-1.2", "1.+2",
  " 1.2" (test package.rs:2026).
- Add-on config: `id, name, version, build, entry`; default export `activate(api)`; may return a cleanup function run
  before upgrade and uninstall (:96-111). No native code of its own (:112-113). Its files are namespaced `asset:/ext/<id>/`
  (:123-124). No themes, translations or app info of its own (:126).
- The app calls `Extensions.activate(api)` when its registries exist; result per add-on `{id, ok, error?}`; order by id,
  each separately, one that throws is failed and the others run (docs/dev/extensions.md:128-131). A second call reuses the
  first api (crates/nsh-js/src/extensions.rs). Operations are serialized FIFO; install/uninstall from inside activate or
  cleanup is rejected at once (docs/dev/extensions.md:167-169). Messages include "Extensions.install: call
  Extensions.activate(api) first", "extension '<id>' has no default export to activate".
- State reported: `running` (default), `trial`, `incompatible`, `failed`, with id, version, build, api
  (crates/nsh-core/src/runtime/extensions.rs). Loaded = running, trial or failed (failed = previous version runs).

### 2.2 Verifying (crates/nsh-engine/src/updates.rs:1184-1273), in this order
1. trust check (certificate by a trusted root, release key not revoked, signature, unknown critical field refuses, app id,
   certificate covers id and time, minimum runtime, payload, file table, hashes; build not below the floor).
   Runtime too old = *incompatible*, not invalid (:1213).
2. has the `extension` field, else "`X` is an app's package, not an extension".
3. id equals the folder's id ("it is X, installed as Y"); id differs from the app's ("an extension cannot have the app's id").
4. `host` equals app id ("it extends X, the app is Y").
5. API accepted, else incompatible "it needs the app's extension API X, the app offers Y".
6. host profile has what it needs, else incompatible.
7. declared capabilities within the app's declared AND the host grant, else incompatible "it declares `cap` beyond what the
   app may reach". Unknown capability names are dropped with a warning.
`invalid` = file deleted. `incompatible` = file kept, listed with the reason, a later app build may run it.

### 2.3 Package format (nsh-package/src/package.rs)
Magic "NSHP", u16 format 1|2, u16 flags (bit0 zstd), u32 header length, header JSON, payload, 64-byte Ed25519 signature
(:19-28). Header at most 16 MiB (:29), uncompressed payload at most 512 MiB (:51). Signed context "nsh-package-v1"/"v2"
(:31-34). Asset paths: not empty, no leading "/", no `\ : NUL`, no "." or ".." segment (:352-360); app id not empty, not
"."/"..", no `/ \ : NUL` (:404-410). A `critical` list names header fields an old reader must understand, `extension` is
in it (:156). Our port signs a `Release` over an archive's hash instead (keep that; see 3.2).

Host profile (crates/nsh-package/src/host.rs): requirements `minRuntime`, `requires` (name -> caret version), `parts`;
`check` lists ALL unmet items, order runtime, names sorted, parts; message "this host cannot run the package: ..."
(tests :347-533). Versions compare by numbers, missing = 0 (lib.rs test versions_compare_by_their_numbers).

### 2.4 On disk and start-up (updates.rs)
`<data>/updates/`: `next`, `current`, `trying`, `trust/`, `lock`, `packages/`; per add-on
`extensions/<id>/` with its own next/trying/current and `assets/<hash>` (:60-81, data dir :97).
Data dirs: ota-updates.md:407-413.
Choose at start, per add-on (:1332-1433):
1. `trying` present: the last start never proved healthy, delete it.
2. delete leftover part files and runtime trials `trying-<hash>`.
3. `current`: verify; incompatible keep and list; invalid delete.
4. `next`: if current build >= next build delete next; else verify, rename to `trying`, run on trial; refused: delete.
5. write assets; failure deletes `trying`; remove other asset folders.
Shipped with the app (`extensions/*` next to the config): installed as `current` WITHOUT trial when newer than installed;
a stale `next` with build <= it is removed (:1279-1328).
Only the instance holding the lock changes files; a second instance, or a launch that hands over to the first, leaves them
(tests :3664, :3720).
Limits: 1024 asset files, 64 MiB extracted (:70-72), case-collision and symlink refusal (:1509-1610, :1708-1803), writes
atomic (part, fsync, rename :770).

### 2.5 Install, upgrade, remove while running (updates.rs:2025-2195; extensions.md:196-219)
- Source: bytes (at most 64 MiB) or the id of a package already downloaded to `next`.
- All checks of 2.2 happen before disk or code is touched. Messages: "the app trusts no extension roots", "extension
  package is empty", "... is no extension id", "no staged package for extension", "build N is not newer than the installed
  build M" (M = max of installed and running).
- Then: assets first, raw package to `trying-<sha256>`; current stays. `next` is removed only if its bytes are the same.
- Upgrade: check the candidate loads before running the old cleanup; candidate fails to activate: restore the old version
  and activate it again with the same api (docs/dev/extensions.md:148-151).
- Uninstall: run cleanup (its errors are swallowed), cancel trials, delete the folder, KEEP the floor. Unknown id = Ok;
  invalid id = error. Afterwards build 3 (below floor) is refused and 4 (the floor) reinstallable (test updates.rs:3772).

### 2.6 Trial (ota-updates.md:435-449; crates/nsh-engine/src/lib.rs:485)
- TRIAL_PERIOD 10 s. App: 10 s past first frame with code and UI thread responding, or the user quits earlier. Add-on: each
  has its own 10 s from activation; clean shutdown counts too.
- Success: re-verify against the receipt (sha256, id, build), record build as accepted, rename to current.
- Failure: activation error, fatal error from its code, failed re-check, or crash: delete trying; previous version stays.
  An error later in an event handler does not end the trial. An add-on's failure never fails the app's trial; an app
  failure leaves add-on trials undecided (updates.rs:2195-2221).

### 2.7 Feeds and delivery
- Feed per add-on by default from the app's update source; runtime source names URL per check
  (`checkForExtension(id, {url?})`, `downloadExtension`, `installedExtensions()`).
- Offered only if manifest id equals the add-on's ("the manifest is X's, not the extension Y's"), build greater than
  installed, and the host profile fits (else not offered, warning "updates: not offering ..."); sha256 required
  (crates/nsh-updater/src/lib.rs, check_extension ~:606-640; test :1943).
- Download cap, resume and retry: see the updates plan (60 s stall, 5 tries without progress).

### 2.8 Capabilities (sandbox-and-capabilities.md:124-486; nsh-core/src/access.rs)
Keys: network{hosts, http[{host,methods,schemes,port,paths,pathPrefixes}], sockets}, webview{hosts,input,media,
runtimeOrigin}, statusBar, clipboard, picker, share, speech, audio, mediaLibrary, notifications, mediaSession,
application, homeDir, openUrl{schemes}, windows{kinds normal|dialog|panel|popup|overlay, levels, max, overlay}, host
(names or prefix*; 1-128 of A-Za-z0-9_.:- without ".."); plus fs roots and process (struct access.rs:718).
- App with NO capabilities section may do everything except sockets, host calls, web view input/media/runtime origin and
  overlay windows. With a section, only what is listed.
- `within(outer)` returns the first name that reaches further; deliberately exact and conservative ("*" covers all
  hosts; windows.max compared) (access.rs:1421). Strict parse rejects unknown keys, lenient one drops them per key
  (:1538, :1552).
- Request must pass the app's declaration AND the host's grant (:475-477 of the doc).
- Refusal: error code ERR_ACCESS_DENIED with `permission` and `resource` (table :390-411); logged ONCE, naming the key to
  add: `fetch GET https://evil.example.org/x is not granted: add `evil.example.org` to capabilities.network in nsh.json`
  (:435). Refused clipboard read looks empty, refused pick = no files (:429-430).
- Windows messages: "windows of the app's own are not granted by capabilities.windows", "...capabilities.windows.max
  windows are open already" (access.rs:2868).
- In nsh an add-on runs with the app's access; its declaration is only a ceiling check (docs/dev/extensions.md:184-188).
  With wasm we can enforce each add-on's own list: do so (deviation, stricter; say so).

### 2.9 Limits (only for code from others; sandbox-and-capabilities.md:37-45)
memory 256 MB (stops it); stack 4096 KB (catchable); loading 10 s (cut off); any other call 2 s (cut off, app goes on);
nodes kept 200 000 (stops it); queued changes 8 000 000 values (stops it); canvas operations per drawing 1 000 000.
The app's own code has no limits (:30-33): apply none to a code update of the app itself.

### 2.10 Code updates of the app, mini apps, editions
- Same file pipeline as 2.4 without add-on fields; a package runs only if its build > the shipped app's ("its build N is
  not newer than the app's M") (updates.rs:729); id must be equal; runs as the installed app (same storage, schemes,
  update source), capabilities at most the shipped ones (ota-updates.md:432-433).
- May change screens, logic, assets; not the runtime, native code, programs, platform-read settings, more capabilities,
  updater settings (ota-updates.md:29-37). Web: nothing (a deploy does it). iOS/Android: takes effect at next cold start.
- Start order: trying -> delete; next verified -> trying; current if it verifies and its build > app's; shipped. The app
  always starts; problems are logged (ota-updates.md:417-430).
- Mini apps: own engine each, own app id, capabilities declared and granted, host-chosen limits
  (sandbox-and-capabilities.md:479-481; native-components.md:796-839). Not an extension (docs/dev/extensions.md:186-187).
- Pro edition (nshpkg.md:67-134): public app declares extension points (registries: tabs, menu entries, header slot,
  search, hooks); one stub file is replaced by the private build; entitlement is decided on the server, the package is
  signed, not encrypted.
- Develop (extensions.md:228-239): `run <app> --extension <dir>` (repeatable), builds both; change in the app updates in
  place, change in the add-on reloads the app. Dev package version "1.0.0", build 1 (crates/nsh-cli/src/extension.rs).
- CLI (extensions.md:130-153): publish --extension --host --api --app (--id --app-version --build --source-map
  --strip-debug --min-runtime); certify --root --key --apps 'com.example.notes.*' -o; verify prints "(an extension of X,
  API 1.0)". Host errors: "an extension names its host app: --host <app id> or --app <host's directory>", "the host app X
  declares no extension API...", "--host X, but --app is the app Y", "the host app offers API X, which does not run an
  extension built for Y" (extension.rs).
- Platform differences: Android reads shipped assets from the APK, copies shipped add-ons to cache once per APK install
  (docs/dev/extensions.md:122-127). Desktop only takes the single-instance lock (updates.rs:250). Windows: case
  aliases and `:` paths matter; data dir %APPDATA%.

## 3. Our form

Folders: package.py says `addons/ (new)`; PORTING puts packages under packages/*. Recommend `packages/addons` (pure model
and disk, no FFI; picked up by the workspace) and root `addons-wasm/` (C runtime, needs a member line in
ours/workspace.blood, which is the coordinator's file; ask). Pure tests must not link the runtime.

### 3.1 Guest ABI: the web ABI, not a new one
Guest exports: `bn_start() -> u64`, `bn_step(app, event_at, len, now_ms)`, `blood_alloc(len, align)`, `blood_free`
(ours/web/js/native.js:235-243), `__wasm_call_ctors` if present. Guest imports used by web: bn_apply(at,len),
bn_measure(kind,at,len,w,h,room,out,cap), bn_settle(wait,used,frame,quit: 0|1|2=restart), bn_post(name,body),
bn_request, bn_cancel, bn_saved, bn_saved_keys, bn_save, bn_erase, bn_focus_link, bn_leave, bn_watch_selection,
bn_selection, plus `getentropy` (work/wasm/run.mjs). Event bytes are the host events `native.read_signal` reads;
message = kind 101 (ours/web/host.blood:35).
So an add-on is written exactly like a web app (`web.start` / `web.step_with`); no new guest library at first. Refuse at
load every import not on the list, by name.
- Every pointer and length from the guest is checked against guest memory in the shim. Guest wire bytes are hostile input:
  desktop/host/bn_wire.h was written for our own encoder (no limit constants seen; audit its bounds before passing guest
  bytes to it, and fuzz it).
- Wire version: the module's manifest must name native WIRE_VERSION (ours/native/wire.blood:8, = 4; CORE.md still says 3)
  and the host refuses another one as *incompatible*. A shipped add-on is therefore tied to the wire version: tell the user.

### 3.2 Manifest and signing (packages/addons)
Keep the updater's `Seal` over the archive's sha256. Put the add-on facts into `addon.json` inside the archive (covered by
the hash); do not add fields to `Release` (deny_unknown_fields, trust.blood:141).

    pub struct ApiVersion { pub major: u32, pub minor: u32 }
    pub fn ApiVersion.parse(s: str) -> Option<ApiVersion>
    pub fn ApiVersion.accepts(offered: ApiVersion, built: ApiVersion) -> bool
    pub struct Manifest { pub id: str, pub version: str, pub build: u64, pub name: str = "",
        pub host: str, pub api: str, pub wire: u32, pub module: str = "addon.wasm",
        pub may: Grant = Grant {}, pub needs_parts: Vec<str> = [] }
    pub struct Grant { pub net: net.Hosts, pub read: Vec<str>, pub write: Vec<str>, pub programs: Vec<str>,
        pub clipboard: bool = false, pub open_url: appdata.OpenUrlGrant, pub windows: u32 = 0, pub notifications: bool,
        pub pick_files: bool, pub calls: Vec<str> /* app functions, name or prefix* */ }
    pub fn Grant.within(g: Grant, outer: Grant) -> Option<str>      // first name that reaches further
    pub enum State { Running, Trial, Incompatible, Failed }
    pub struct Info { id, version, build, api, state, reason: str }
    pub struct Host { id: str, api: ApiVersion, roots: Vec<updater.PublicKey>, wire: u32, parts: Vec<str>,
        declared: Grant, granted: Option<Grant> }
    pub fn check(m: Manifest, folder_id: str, host: Host) -> Result<(), Refused>   // Invalid(why) | Incompatible(why)
    pub fn is_id(s: str) -> bool

Default deny for add-ons (an empty Grant gives nothing). The nsh rule "no section = everything" applies to apps and is not
ported: a Blood app is compiled, `needs` states its effects. `net.Only` needs `Net`, so enforcement of network is free if
add-on requests go through a provided `net.Only(grant.net)`. packages/addons then depends on net (C link flags; if that
is unwanted, keep a plain list type in addons and convert in the runtime package).

### 3.3 Disk (packages/addons/store.blood)
Port 2.4/2.5 as functions over `std.sys.Fs`, with the loader as a service so tests need no runtime:

    pub service Loader { fn start(id: str, module: [u8]) -> Result<u64, str>; fn stop(handle: u64) }
    pub struct Store { dir: str, trust: updater.TrustStore, host: Host, ... }
    pub fn Store.open(dir, host) -> Store
    pub fn Store.choose(mut s) -> Vec<Info>                          // start-up
    pub fn Store.install_shipped(mut s, folder: str)
    pub fn Store.install(mut s, archive: str, seal: Seal) -> Info fails { AddonError }
    pub fn Store.remove(mut s, id) fails { AddonError }
    pub fn Store.healthy(mut s, id) / Store.failed(mut s, id, why)

`TrustStore.accept` only in `healthy` (same receipt rule as nsh). One TrustStore for app and add-ons: the floor is per id
(`accepted_build(app)`, trust_store.blood:118), as nsh. Add-on roots may differ from update roots; `TrustStore.open(dir,
roots)` takes them, so use a separate dir `trust-addons` if they differ. Time for the 10 s trial: a work job that sleeps
and posts back (proves the UI thread answers), as the updates plan does.

### 3.4 How the app declares tools, pages, commands (data only)
No stored closures, no shared objects. The add-on posts data, the app keeps it in its state and draws it:
- guest -> app: `bn_post("register", json)` with `{kind:"tool"|"command"|"page", id, label, icon, order, shortcut}`;
  `bn_post("unregister", ...)`; `bn_post("call", {name, args, call_id})`.
- app -> guest: message events (101) `"run"` {id}, `"open"` {page}, `"answer"` {call_id, ok, data}, `"facts"` (language,
  theme, text size).
- app side: `addons.Registry { tools, commands, pages }` with `add/remove(addon_id)`; the app renders them with its own
  widgets (menus, command palette, tabs). Removing an add-on removes all its entries (that is the cleanup function; no
  guest code is needed for it).
- `calls` not in the Grant are refused and logged once per (add-on, name), text shaped like 2.8:
  "`clipboard.write` is not granted: add `clipboard` to `may` in addon.json".
- A page drawn by the add-on. Cheapest first: its own window (needs window ids from the core package) or the whole view
  (mini app). Inside the app's screen needs a "surface" node that the host fills from a second tree with its own id space:
  a change to wire and all hosts, owned by track core. Do not start it here; ask (section 6).

### 3.5 Runtime (addons-wasm/)
C shim like other host packages (ours/desktop/package.blood `ffi`, symbols `bn_*`; pick a prefix such as `bn_wasm_`):

    pub extern service Wasm { open(bytes, max_memory, stack) -> u64; call_start; call_step(h, event, now, fuel_or_ms);
                              close; last_error(mut out) }

with guest imports collected in C into a queue that Blood drains after each call (no C->Blood callbacks needed;
`bn_measure` is the exception, answer it in C through the host's `bn_measure`). Runtime candidates (all unverified: none
is on disk, versions, licences and feature support must be checked): WAMR (C, interpreter and AOT, memory cap,
instruction metering), wasm3 (small C interpreter), wasmtime (large, C API, fuel/epochs). Trial criteria: runs
`work_wasm` checks.wasm unchanged; memory cap; interrupts an endless loop; iOS-capable interpreter; size; step time of
the todo example. 2 s / 10 s need interruption by fuel or a watchdog thread: a call that cannot be cut off is a fail.
Node limit: count create/remove ops in the guest's buffer (each op is u8 code + u32 length, native/wire.blood), 200 000.

### 3.6 Code updates of the app itself
Only an app that is *built as a module inside a shell* can get new code: shell (native host + runtime, shipped by the
store) + app.wasm (shipped, later downloaded). It is Store with one entry, `Host.id == manifest.host`, no API field, no
limits, grant = shipped app's, build > shipped. An app compiled natively cannot take this path; desktop keeps whole-app
updates of the updates package. What the module loses (threads; Fs, processes, sockets on wasm32, unverified; `system`
and desktop-only calls) must be listed in the decision paper: it is the main cost.
Editions: an unlocked edition is an add-on registering into extension points; server decides entitlement.
Mini apps: same runtime, one instance each, own id, own data folder, own Grant; shown as whole window/view.

### 3.7 Core or bytes
All policy (verify, grant, registry, disk) is Blood core. Bytes to hosts: nothing new for data-only add-ons and
mini apps (the guest's buffer goes to the existing `bn_apply`). The embedding package plans a C interface
`bn_embed_*` with calls and events (briefs/core-windows-popups-embedding.md:208-217): use its names for the app/guest
channel (`call`, `answer`, `send`) so there is one vocabulary.

## 4. Tests worth having

From nsh (input -> expected):
- package.rs:2026 version strings of 2.1 -> refused; offered 1.4 accepts 1.4 and 1.0, not 1.5, 2.x.
- package.rs:1336 ids "", ".", "..", "a/b", "a\\b", "c:" -> refused.
- package.rs:1663 colliding asset paths -> refused. :1840 unknown critical field -> refused. trust.rs:451 assets stay inside.
- host.rs:347-533 runtime too old; every unmet requirement listed in order.
- updates.rs:3064 add-on needing more than listed -> not run. :3089 other host / other root -> invalid; own app id -> invalid.
- updates.rs:3209 add-on is not an app package. :3369 api 2.0 stays installed, listed incompatible; tampered deleted.
- updates.rs:3251 build 2 next->trying->healthy->current, floor 2; build 3 undecided -> next start runs 2; build 4 fails ->
  deleted; an older next deleted.
- updates.rs:3444 shipped add-ons installed and run without trial. :3664/:3720 second instance changes nothing.
- updates.rs:3772 runtime install: fresh; rejects leave current; "../x" refused; failed 2->3 leaves 2; uninstall keeps floor
  (3 refused, 4 accepted); a cancelled trial is never promoted.
- updates.rs:4029 two runtime trials independent and bound to their hashes. :4085 case aliases and symlinks refused.
  :4173 oversized and case-colliding assets refused.
- nsh-engine/tests/engine/extensions.rs:108 states "bad:failed,good:trial,late:trial" (one failing add-on fails alone).
- extensions.rs:187 list "id@1:trial" then "@2:trial"; tampered and downgrade rejected; empty after uninstall, no trying file.
- extensions.rs:443 failed upgrade leaves 1 on trial, old one activated twice, old asset restored; failed first install -> empty.
- extensions.rs:738 assets v1, v2 refresh; missing after uninstall.
- updates.rs:2635, :2769, :2877, :2894 (app package): healthy installs; crash rolls back; download during a trial waits;
  download alone accepts nothing.
- nsh-updater/src/lib.rs:1943 an add-on the host cannot run is not offered.

Attacks for ours:
- empty archive, empty module, zero-length id, 64 MiB + 1, 1025 files, header of 16 MiB of nesting.
- module that imports an unknown name; loops forever in start and in step; allocates until the cap; recurses deep; traps in
  the middle of a step (the handle is gone, web/host.blood `try_box_take` comment: restart the instance, never reuse).
- hostile wire bytes: truncated op, length past the end, id 0 or the app's root, parent that is its own child, 200 001
  nodes, NaN and huge frames, `OPEN_URL`/`PASTE`/`TITLE`/`COPY` ops without the grant (filter commands, not only calls).
- right-to-left and bidi-override characters in name and labels (show id beside name; isolate labels).
- registry: duplicate tool id from two add-ons (key by add-on id + tool id), 100 000 registrations (cap).
- removed while open: page shown and add-on removed -> page closes, focus returns, pending calls answered with failure,
  late posts from the old handle ignored; upgraded during its own trial; removed during download; app quits mid install;
  power loss between renames (simulate by leaving each intermediate state and running `choose`).
- revocation arrives while running: not loaded at next start (nsh re-checks at start and at accept; trust.rs:307).

## 5. Order of work (each lands alone)

1. `packages/addons`: ApiVersion, Manifest parse, is_id, Grant and within, check(), Registry, refusal texts. Pure, all
   of 4 that needs no disk.
2. `addons/store`: disk states, choose, install, remove, trial, shipped folder, with a fake Loader and temp folders; reuse
   updater trust_store, unpack. Most nsh tests port here.
3. Decision paper + trial: build a todo-like app with web.start for wasm32, run it under one runtime on Linux headless,
   print the decoded ops; measure size and step time; test the limits. Write the choice and get the user's answer.
4. `addons-wasm`: runtime shim, imports, limits, grant enforcement, crash = failed. Headless guest test.
5. Real host: guest view in a window (GTK); data registry in an example app with one add-on (tool, command).
6. Feed per add-on (updater Manifest per id, fetch), needs the updates package's live transport.
7. Tool: certify, publish --addon, verify; dev: `--addon dir` rebuilds and reloads (reload only that instance; better
   than nsh, which reloads the app).
8. App code update shell (desktop first, as a trial of the phone path), mini apps, edition example.

Not possible or not verifiable on Linux: iOS and Android builds and store review (Apple/Google rules on downloaded code:
unverified, the paper must say a lawyer or store review decides); interpreter speed on phones; Windows file-lock and case
behavior; macOS code signing of a shell with a runtime. nsh features that cannot be ported: shared instance, signals,
components, and calling the app's native modules directly; bytecode/source maps (no equivalent needed).

## 6. Questions for the builder to put up
1. WebAssembly or native (the user's call, package goal).
2. Must add-on pages sit inside app screens (the Pro example needs it)? That is a core wire change.
3. Folder `addons/` (package.py) or `packages/addons` (PORTING).
4. Signed format: Seal over a tar.gz (recommended) or a port of the nshpkg container. No zstd needed with the former.
5. Add-on roots separate from update roots (nsh: separate key list).

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **Signed code packages with trials and rollback** (useful, missing). No .nshpkg-like code update or add-on can be installed, tried and rolled back.
  nsh: crates/nsh-engine/src/updates.rs:1. Ours: would belong in addons/.

- **The grant of URL schemes an app may open exists as a type, but nothing applies it** (marginal, missing). nsh with `openUrl: {schemes: ["https"]}` refuses `openUrl("mailto:a@b.c")`. Ours has no way for an app to set this: `cx.open_url("mailto:a@b.c")` opens the mail program.
  nsh: crates/nsh-core/src/access.rs:3005 (allows_open_url: scheme must be granted by the app and by its embedder). Ours: packages/appdata/open_url.blood:23-39 (OpenUrlGrant.admit has no caller outside tests); native/event.blood:412-421 (Cx.open_url checks admit_open_url only).
