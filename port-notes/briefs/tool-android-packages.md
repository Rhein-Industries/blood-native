# Building plan: tool: android packages

Goal: one command makes, installs and starts a signed Android app from `app.toml`, with no Gradle project to edit.

Path roots: `N/` = `nsh/src/crates/nsh-cli/src/`, `T/` = our tree (`scratchpad/read/`), `B/` = `scratchpad/blood-src/`.
`android.rs` without a path is `N/android.rs`. Nothing here was compiled or run. "Unverified" marks what was not checked.

## 1. What we have

Missing entirely:
- No `packages/cli` (no tool of any kind in the read copy).
- `packages/bundler` knows desktop only: `Os { Macos, Windows, Linux }` (T/packages/bundler/app.blood:9); no `[android]` table, no `android` key of `icon` (T/packages/bundler/read.blood:283-301), no mention of Android in app.blood.

There and usable:
- Host as a Gradle library (T/mobile/android/build.gradle) with Java in `java/blood/host/`, C in `host/`; empty library manifest; keep rules (T/mobile/android/proguard.pro:2-4). The activity is named only by manifests, so R8 also needs it kept (nsh relies on aapt's generated rules; unverified for ours).
- A hand-written app: T/mobile/android/example/AndroidManifest.xml:1-23 (no permissions, no icon; activity `blood.host.AppActivity`, the same `configChanges` list as nsh; meta-data `blood.host.library`), themes in `res/values{,-night}/theme.xml`, `build.gradle:7-14` (runs `blood build ... --target aarch64-unknown-linux-android28 --emit cdylib`), `:19-25` (minSdk 28, targetSdk 36, arm64-v8a).
- The app side is five `@export` functions (T/mobile/android/example/main.blood:104-125). "one app for every platform" is to generate them; do not write a second generator.
- The activity reads the library name from meta-data (T/mobile/android/java/blood/host/AppActivity.java:56-60).
- stdout/stderr reach logcat under tag `blood` (T/mobile/android/host/log.c:13; README.md:50).
- Floor: API 28, arm64 only (T/mobile/android/README.md:7-9). Nobody has run it on a device (:11).
- 16 KB pages: the compiler already links Android images with `-Wl,-z,max-page-size=16384` (B/compiler/drive_core/link_policy.blood:1356). Nothing to do for the `.so` itself; only zip alignment remains.
- App side of an outside word: `cx.post(name, bytes)` reaches a Java `PostListener` (AppView.java:143, :517) and `tell` answers (:148). The host already uses it for `blood.host.bars` (T/mobile/android/run.blood:29).
- Updater already picks `android-aarch64` and falls back to `android` (T/packages/updater/manifest.blood:171-175; tests manifest_tests.blood:188-198). No APK checking or staging exists.
- Name helpers: `App.check`, `is_app_id` (app.blood:209 on), `is_language`, `example_id`, `file_stem` (names.blood), `locales` and `names` keys (read.blood `read_key`), icon reading/scaling (`read_icon`, `icon_png`, icon.blood).
- Command values without running them: `Command {program, args}` and `Command.line` (T/packages/bundler/sign.blood:9-12). Zip writing: T/packages/bundler/archive.blood:52, :83.

Feature status (none is done as a tool):

| Feature | State |
|---|---|
| 1 build, APK/AAB, zipalign, signing, symbols | open (only the 16 KB link flag) |
| 2 permissions, queries, orientation, backup, HTTP, API levels, components, Java libraries | open |
| 3 adaptive/themed icon, launch screen, localized name | open (`names`, icon scaling exist) |
| 4 AAR with keep rules, development AAR | partial: library project and keep rules; no AAR made, no dev variant |
| 5 run/dev, logcat, restart, doctor | open (logcat tag exists) |
| 6 hand APK to installer | open (post channel and manifest key selection exist) |

## 2. How nsh behaves

### 2.1 Application id
- `derive_application_id` (android.rs:28-46): a valid id is kept; else per segment `-` becomes `_` and a segment starting with a digit gets prefix `a`. Valid = contains `.`, every segment starts with an ASCII letter and is alnum or `_` (:56-66).
- An explicit `--id` is taken verbatim but checked; a configured one is derived (package.rs `configured_id` :2256).
- Examples: `1x.my-app.20-beta.3` -> `a1x.my_app.a20_beta.a3`; invalid: empty, `app`, `.app`, `com.`, `com..app`, `com._app`, `com.-app`, `com.é`, trailing space, newline, slash (tests near package.rs:5660-5720).

### 2.2 SDK, levels, ABIs
- `MIN_SDK=26` (android.rs:70), target 36 (:74), ABIs arm64-v8a/armeabi-v7a/x86_64 (:76), default the first two (:80). For us: min 28, only arm64-v8a. `--abi` naming another ABI must say Blood has no such target.
- SDK: `ANDROID_HOME`, then `ANDROID_SDK_ROOT`, else `~/Android/Sdk` (Linux), `~/Library/Android/sdk` (mac), `%LOCALAPPDATA%/Android/Sdk` (Windows); newest build-tools (android.rs:89-120). Messages: "Android SDK not found: install it and set ANDROID_HOME", "no SDK build-tools: install them with `sdkmanager \"build-tools;35.0.1\"`".
- Platform jar `platforms/android-<level>/android.jar`, else the highest `android-<level>.<minor>` (numeric, so 37.10 beats 37.2) (:121-153, newest :293).
- NDK: `ANDROID_NDK_HOME` else newest `<sdk>/ndk`; host dir `darwin-x86_64`/`windows-x86_64`/`linux-x86_64`; strip `llvm-strip --strip-unneeded` release, `--strip-debug` dev (:228-267).
- `minSdk` below the floor is an error; `targetSdk` below it: "nsh.json android.targetSdk N is below the minimum, 26 (Android 8.0)" (package.rs:658-686).

### 2.3 Build order (android.rs:670-860)
1. Delete and recreate `<out>.apk-work` (or `.aab-work`); prepare libraries first, so a missing file stops early.
2. Compile with `aapt2 compile <file> -o <dir>`: icon, launch screen, label strings, data extraction rules, dev network config, notification sounds (`res/raw/<name>.<ext>`), then the app's `android/res/` with `compile --dir`.
3. Write the manifest. `aapt2 link -o base.apk -I android.jar --manifest --min-sdk-version --target-sdk-version --version-code --version-name`, `--debug-mode` if dev, `--proto-format` for AAB.
4. Dex (d8).
5. APK: add dex, libs, assets into `unaligned.apk`; `zipalign -P 16 -f 4`; `apksigner sign`; rename; delete work dir. AAB: write bundle, `jarsigner`, rename.
- Libs compressed: `extractNativeLibs` from config wins, else compressed only for a release APK (:872). Deflate level 9. Bundle and dev APK keep them stored.
- Output `<out>/<stem>.apk|aab` (package.rs:474). versionName default "1.0.0", versionCode = `build` default 1 (ours: `App.version`/`build`). Without a key: debug key with warning "signing with the debug key: pass --keystore for store releases".
- Symbols: release libs are stripped and the unstripped copy kept as `symbols/<abi>/libnsh.so` (website/docs/packaging.md around :1625-1650).

### 2.4 Signing (android.rs:1682-1888)
- Flags `--keystore` (requires `--key-alias`), `--key-alias`, `--keystore-password` (env `NSH_KEYSTORE_PASSWORD`, hidden in help) (N/main.rs:948-956).
- `apksigner sign --ks K --ks-key-alias A --ks-pass pass:P --key-pass pass:P file` (:1831-1840). The password is visible in the process list; use `--ks-pass env:VAR` for us (unverified flag form; `jarsigner -storepass:env` likewise).
- AAB: `jarsigner -sigalg SHA256withRSA -digestalg SHA-256 -keystore -storepass -keypass file alias`, `JAVA_HOME/bin` else PATH.
- Debug key `~/.android/debug.keystore`, alias `androiddebugkey`, password `android`; created with `keytool -genkeypair -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"`; failure says "(is a JDK installed?)" (:1859-1888).

### 2.5 Config (`nsh.json` "android", package.rs:531-625)
`targetSdk`, `minSdk`, `screenOrientation`, `usesCleartextTraffic` (default false), `allowBackup` (default true), `extractNativeLibs` (unset = format default), `libraries`, `manifestPlaceholders`, `permissions`, `queries`, `application`, `launchScreen`. Unknown keys warn and are dropped.
- Orientation values (package.rs:689-723): unspecified, behind, landscape, portrait, reverseLandscape, reversePortrait, sensorLandscape, sensorPortrait, userLandscape, userPortrait, sensor, fullSensor, nosensor, user, fullUser, locked.
- Permission entry: string or `{name, maxSdkVersion?, usesPermissionFlags?}`. Bare name -> `android.permission.X`, dotted kept; else "`x` is not a permission name" (:990). Lower case in the last part warns (:736). Flags are tokens joined by `|`. Duplicates merge; different flags = error; differing maxSdk widens, omitted wins (:627-657).
- Icon: `icon.android` alone may be adaptive: `{foreground, background: "#rrggbb"|"#rrggbbaa"|png, monochrome?}` (android.rs:505-570).
- Paths are relative to the config file. `android/res/` beside it is picked up.

### 2.6 Packages declaring needs (N/module_meta.rs:89-97, :564-640)
Dependencies may declare `permissions`, `queries` (only `intent`, `package`, `provider`), `application` (only service, receiver, provider, activity, meta-data) and `libraries`. `manifestPlaceholders` from a dependency is refused. The app's entry wins; two dependencies with different flags for one permission is an error unless the app declares it (:923). Blood packages have no metadata channel for this; see Questions.

### 2.7 Manifest (android.rs:1289-1505)
- Always `INTERNET`, `ACCESS_NETWORK_STATE`; `POST_NOTIFICATIONS`/`RECORD_AUDIO`/`CAMERA` by app flags (ours: `notifications`, `web_microphone`, `web_camera`); `REQUEST_INSTALL_PACKAGES` only for a direct APK of an app with an updater, never AAB or dev. Then the app's, then dependencies', each once. nsh's `DYNAMIC_RECEIVER_NOT_EXPORTED_PERMISSION` exists for its receivers; ours needs none (inference, check AppView's `registerReceiver` at AppView.java:968).
- `<queries>` always has the `PROCESS_TEXT` `text/plain` intent, then additions.
- `<application>`: `label`; `icon="@mipmap/ic_launcher"`, plus `roundIcon="@mipmap/ic_launcher_round"` only for adaptive, none without an icon; `usesCleartextTraffic="true"` only if asked; `allowBackup="false"` (+ `dataExtractionRules` if target >= 31); `extractNativeLibs`; `enableOnBackInvokedCallback="true"` (:1479); `supportsRtl`; theme.
- Theme: `@style/NshLaunch` with a launch screen, else `@android:style/Theme.Material[.Light].NoActionBar` by the app's dark setting (:879-896).
- Activity: exported, `launchMode="singleTask"` only with schemes, links or share types (:1368), `screenOrientation`, `windowSoftInputMode="adjustResize"`, `configChanges` (:1491, equal to ours).
- Filters: MAIN/LAUNCHER; one VIEW filter (DEFAULT, BROWSABLE) with all schemes; one `autoVerify` https filter per web link (`path`, or `pathPrefix` for trailing `*`); SEND, SEND_MULTIPLE and VIEW of `content` with the file types' MIME types. Files provider `<pkg>.files`.
- Attribute escaping: `& " ' < >` and newline/return/tab as `&#10; &#13; &#9;` (:1190-1208).
- Note: schemes, share targets and links need host Java that receives the intent; our AppActivity has no `onNewIntent` or intent reading. Emitting the filters without it gives a silent no-op. Check which package owns that.

### 2.8 Icons (android.rs:571-661)
- Densities mdpi 1, hdpi 1.5, xhdpi 2, xxhdpi 3, xxxhdpi 4; adaptive canvas 108 dp (108, 162, 216, 324, 432 px).
- Single picture: `mipmap-xxxhdpi/ic_launcher.png`, 192 px.
- Adaptive: `ic_launcher_foreground`/`_background`/`_monochrome` PNG per density; a color background goes to `values/ic_launcher_background.xml` as upper-hex `#AARRGGBB`; `mipmap-anydpi-v26/ic_launcher.xml` and `ic_launcher_round.xml`, identical `<adaptive-icon>`.

### 2.9 Launch screen (android.rs:897-1045)
- Color resource `nsh_launch_background`, lower-hex `#aarrggbb`, in `values/nsh_launch.xml` with style `NshLaunch` (`android:windowBackground`); `values-night` for dark. A fixed appearance writes one variant only.
- Target >= 31: `values-v31` style adds `windowSplashScreenBackground` and, with an image, `windowSplashScreenAnimatedIcon=@drawable/nsh_launch`. Never set `windowSplashScreenIconBackgroundColor`.
- Image must be PNG (checked even when target < 31): `drawable[-night]-nodpi/nsh_launch_image.png` plus `drawable[-night]/nsh_launch.xml`, an `<inset>` with percent `max((1 - px/3/288)/2, 0)*100`, three decimals, per axis (288 px icon area; a 288 px PNG gives 33.333%, 144x96 gives 41.667% / 44.444%).
- No color: platform background stays. `light` and `dark` must both be given.

### 2.10 Localized name (android.rs:1050-1110)
String resource `nsh_app_name`, `values/` holds the default. Directory: `xx` -> `values-xx`; `xx-RR` (2+2) -> `values-xx-rRR`; else `values-b+a+b+c`. Text escapes `& < >`, backslash-escapes `\ ' "` and a leading `@` or `?`.

### 2.11 Backup, cleartext, dev route
- Rules XML (android.rs:1115-1145): `cloud-backup` and `device-transfer` each exclude root, file, database, sharedpref, external, device_root, device_file, device_database, device_sharedpref with `path="."`.
- Dev server route (N/android/dev_route.rs:13-35): `emulator-<port>` uses `10.0.2.2`, others `adb reverse` and `127.0.0.1`; dev builds use a network security config, not blanket cleartext. Only needed if we fetch from a dev server; our restart loop rebuilds and reinstalls.

### 2.12 AAB (android.rs:1508-1680)
- Layout: `base/manifest/AndroidManifest.xml`, `base/dex/`, `base/lib/`, `base/assets/`, `base/root/`, `base/native.pb`, `BundleConfig.pb`.
- `BUNDLETOOL_VERSION "1.18.1"` (:1611). `BundleConfig{1:{2:version}, 2:{2:{}} only when libs compressed, 3:{1:glob} per stored asset}`; `native.pb {1:{1: "lib/<abi>", 2:{1:{1: alias}}}}`, arm64-v8a alias 3.
- Exact bytes are pinned by test (:4190-4215): config `0a 08 12 06 "1.18.1"`; compressed adds `12 02 12 00`; native for arm64 `0a 15 0a 0d "lib/arm64-v8a" 12 04 0a 02 08 03`.

### 2.13 Java libraries (N/android/libraries.rs, library_manifest.rs, library_resources.rs)
jar, dex, aar by extension, anything else refused naming who listed it; same content once, app before dependencies. Jars: `d8 --intermediate --min-api --lib android.jar`, cached by hash, d8 version, min API and mode, then merged (:1055-1100). Duplicate class is an error naming both. AAR adds classes.jar, jni, assets (`assets/nsh/` reserved), resources, `R.java` compiled with javac, and a bounded manifest merge. AAR is about 3000 lines in nsh: do jar/dex first.

### 2.14 Device, install, start (android.rs:1911-2350; N/run.rs:831-900)
- Device: `--device`, else `ANDROID_SERIAL` (trimmed, non-empty), else first ready. A named device that is not ready or absent is an error listing those connected; several ready = warning (texts at :2006-2062). `adb devices` parsing: skip `*` lines, split on tab (:1992). ABI list from `getprop ro.product.cpu.abilist`; a device with no arm64 is an error ("... runs none of ...").
- Install `adb -s S install -r apk`. On `INSTALL_FAILED_INSUFFICIENT_STORAGE` or `not enough space`: an app is never uninstalled; say "{serial} has no room to update {package}: free space on it, or uninstall the app first (this deletes its data): adb -s {serial} uninstall {package}". Other failures "adb install failed: ...", Java stack lines (`at `) removed (:2164-2196). Only the disposable dev host reinstalls.
- Start: `shell am start -S --activity-clear-task -n <pkg>/<activity>` (:2252).
- Screen: read `mWakefulness=Awake` (`dumpsys power`) and keyguard `showing=true` (`dumpsys window policy`); missing means awake and unlocked. Wake with `KEYCODE_WAKEUP`, `wm dismiss-keyguard`, poll 100 ms up to 2 s; still locked: "{serial}'s screen is locked: unlock it, ..." (:2283-2350).
- On exit nsh force-stops the app (run.rs:859). Env passes as `--es nsh.env.NAME value`, excluding PATH, HOME, TMPDIR, `LD_*`, `ANDROID_*`, classpaths (run.rs:2426-2480); our activity has no reader for this.
- Watch: recursive on sources, 200 ms debounce (N/dev.rs, `watch` :278); "tool: web target and dev server" should own the watcher.
- nsh has no logcat tail and no toolchain doctor (`publish doctor android` is a Play Store check, main.rs:1375). Both are our additions: logcat `adb -s S logcat -s blood` (plus `AndroidRuntime:E` for Java crashes) filtered by `--pid=$(pidof <pkg>)`; doctor reports JDK (`java`, `javac`, `keytool`, `jarsigner`), SDK root, build-tools (`aapt2 d8 zipalign apksigner`), platform jar, NDK clang, `adb`, each with path or the install command.

### 2.15 APK hand-over (nsh-updater/src/apk.rs; nsh-platform-android/java/com/longbridge/nsh/)
- `validate_apk` (:36-108): regular file, not a symlink; non-empty, >= 22 bytes, starts `PK\x03\x04`, EOCD whose comment length reaches the end, searched within 22+65535 bytes.
- `stage_apk` (:128-240): SHA-256 as 64 hex (trimmed, lowercased); copy in 64 KiB chunks to `update-<sha>.<pid>.<seq>.apk.part` (create new), check size and hash, fsync, mode 0444, atomic rename to `update-<sha>.apk`; prune other managed regular files; refuse symlinked source, staging dir, destination (:299).
- Staging dir `<cacheDir>/nsh-updater-apks`, authority `<pkg>.nsh-updater` (UpdateApkRules.java:16-17). Provider: read only, exported=false, grantUriPermissions, only names `update-<64 hex>.apk`, answers name/size/type; no writes.
- `installApk` (Updater.java:74-190): main thread; checks permission declared, provider registered, file staged, archive package name equals own. If `canRequestPackageInstalls()` launch, else open `ACTION_MANAGE_UNKNOWN_APP_SOURCES` (fallback app details), recheck on return, else status `permission-required` "install permission was not granted: allow installing apps from this source in Settings". Launch: `ACTION_VIEW`, type `application/vnd.android.package-archive`, `ClipData`, `FLAG_GRANT_READ_URI_PERMISSION`, `NEW_TASK` without an activity. Statuses `launched`, `permission-required`, `failed`.
- No install-on-quit and no binary deltas for APK; AAB builds only report a store link (website/modules/nsh-updater.md around :100-195).

## 3. Form in our library

All tool logic is pure functions in `packages/bundler` (as msix.blood and sign.blood are); only `packages/cli` touches files and processes. No wire protocol change: nothing here draws.

New `packages/bundler/android.blood` (manifest, resources, id):
```
pub struct AndroidSettings { target_sdk: u32 = 36, min_sdk: u32 = 28, orientation: str = "", cleartext: bool = false,
    backup: bool = true, extract_native_libs: Option<bool> = .None, libraries: Vec<str>, placeholders: Vec<(str,str)>,
    permissions: Vec<Permission>, queries: Vec<str>, application: Vec<str>, launch: Option<LaunchScreen> }
pub fn application_id(id: str) -> str fails { Problem }
pub fn android_manifest(app: App, s: AndroidSettings, mode: ApkMode) -> str fails { Problem }
pub fn android_resources(app: App, s: AndroidSettings, icon: Option<AndroidIcon>) -> Tree fails { Problem }
```
`ApkMode { Release, Bundle, Development }`. The resources come back as a `Tree` (T/packages/bundler/tree.blood:105), written by `Tree.write` (disk.blood:177). Add `android: AndroidSettings` to `App` (app.blood:130 area) and an `"android"` arm in `read_key` (read.blood, `_ =>` warning at its end); add `android` to `Icons` and `icon_paths` (read.blood:283-301), with a table form for adaptive. Scale with `image.resize` (B/pkg/image/resample.blood:406) through `icon.blood`. Unknown keys warn, never fail (the file's rule).

`android_bundle.blood`: `bundle_config(stored: Vec<str>, compressed: bool) -> Vec<u8>`, `native_config(abis) -> Vec<u8>` (a dozen lines of protobuf writing).

`android_tools.blood`: `aapt2_compile`, `aapt2_link`, `d8`, `zipalign`, `apksigner`, `jarsigner`, `keytool_debug`, `strip` each returning `bundler.Command` (neighbour: sign.blood:9). `sdk_layout(env values, directory listing) -> Sdk fails { Problem }` pure, including newest-version ordering.

`android_adb.blood`: `parse_devices`, `choose_device(devices, wanted) -> Chosen fails`, `preferred_abi`, `install_failure(output, pkg, serial) -> str`, `parse_screen(power, policy)`, `start_args(component)`.

`packages/cli`: runs the commands with `std.sys.command` and `std.sys.Process.run_status` (B/std/sys.blood about :308-371, :490); order as 2.3. Compiles the app with the same `blood build ... --emit cdylib` line as example/build.gradle:12-13.

Host Java (the dex): the tool needs `classes.dex` from `mobile/android/java`. Either `javac` + `d8` at package time (needs JDK and platform jar, both needed anyway) or a dex built once per release and shipped with the tool. Start with javac+d8: no binary in the tree and R8 is not needed (no shrinking, so keep rules matter only for the AAR).

Zip alignment: T's zip writer cannot pad. `Entry` has no extra field and `write_local_buf` writes only zip64 (B/pkg/zip/zip.blood:99, :527-555). So call `zipalign`; do not rewrite it. Also mind the zip reader defaults of 256 MiB archive and 64 MiB entry (zip.blood:88-89) when reading aapt2 output or adding a large `.so`: pass larger options. `resources.arsc` must stay stored (4-byte aligned) at targetSdk >= 30 (Android rule from memory, unverified): copy aapt2's entries without recompressing (`put_entry`, zip.blood:425).

Updater: new `packages/updater/apk.blood` with `check_apk(head, tail, len)`, `stage_apk(source, dir, sha, size) -> str` over `std.sys.Fs`; chmod may be missing in Fs (unverified), then skip it and say so.
Java: `mobile/android/java/blood/host/Installer.java` + `ApkProvider.java` (authority `<pkg>.blood-updater`, dir `<cacheDir>/blood-updater-apks`), reached by `cx.post("blood.host.install", path)` handled where `blood.host.bars` is (AppView `setPostListener`), result through `tell`. The app-side helper belongs next to run.blood:29. The activity needs `onActivityResult`/`onResume` to recheck the permission.

AAR: zip of `AndroidManifest.xml`, `classes.jar` (javac output), `jni/arm64-v8a/`, `proguard.txt` (our proguard.pro, plus activity and provider rules), `R.txt` (empty). The development one is the same with a dev library. What "development runtime" means for us (we have no JS host) must be decided.

## 4. Tests

From nsh (pure; port as table tests). Lines in `android.rs` unless noted:
- :2424 labels `ja, pt-BR, zh-HK, zh-Hans, zh-Hant-HK, fil, es-419` -> `values, values-b+es+419, values-b+fil, values-ja, values-pt-rBR, values-zh-rHK, values-b+zh+Hans, values-b+zh+Hant+HK`; `A & 'B' "C" \` -> `A &amp; \'B\' \"C\" \\`; `@home` -> `\@home`.
- :2817 id `com.my-app.1x` -> `com.my_app.a1x` everywhere, including `${applicationId}`.
- :2893 one PNG -> 192 px; :2908 adaptive layers per density; :2993 round icon only adaptive.
- :3037 MIME types open share and "open with"; :3149 one verified filter per web link; :3131-3148 notification and media permissions.
- :3280 release APK compresses libs; bundle and dev do not.
- :3696 permissions once, before `<application>`; :3749 attribute escaping; :3856 cleartext only when asked; :3945 orientation.
- :3974 backup off: attributes on `<application>`, nine domains in both sections, no rules at target 30.
- :4043 theme names; :4064 colors (`#ffffffff`, `#ff131312`, no splash at 30, one variant when fixed); :4123 image insets and PNG check.
- :4190 bundle metadata bytes (2.12); :4272 storage-full message, no stack lines, no uninstall for an app.
- :2652, :2680, :2699, :2722 device parsing and choice; :2762 abi.
- :3240 `android-37.10` beats `37.2`; error names both `platforms;android-36` spellings.
- apk.rs:363 corrupt/truncated APKs; :400 symlinks; :428 stage, readonly, prune; :476 wrong digest/size leaves the old stage.
- package.rs tests near :5568-5660 (min/target, orientation), :6275-6320 (permission forms).

Attacks: empty app name, names of only Arabic/Hebrew/Chinese (label escaping, output stem, id fallback); a name starting `@`/`?` or holding `]]>`, newline or `--`; 240-byte name; `version` with quotes; `build` = 0 and 4294967295 (Android's ceiling is 2100000000: refuse, from memory, unverified); icon 1x1, 8000x8000, non-square, corrupt, a JPEG as launch image; manifest fragments in `queries`/`application` with unbalanced or second root elements; placeholders naming themselves or missing; `adb` output empty, CRLF, `unauthorized`, `offline`, two devices; work dir left by a killed build; output path inside the app folder (`check_place` in pack.blood); work dir that is a symlink; APK removed or replaced between staging and install; staging dir removed while open; a hash in upper case with spaces.

Without the Android tools, test `packages/cli` with fake `aapt2`/`adb` scripts that record argv, and assert order and arguments.

## 5. Order of work

Each step lands alone.
1. `bundler`: config reading, `application_id`, permissions, manifest, backup rules, labels, launch resources. Pure, with the ported tests. Needs nothing new.
2. `bundler`: icons (single, adaptive, themed). Pure.
3. `bundler`: SDK layout, tool command builders, adb parsers, bundle protobuf. Pure.
4. `cli`: `package --target android` for an APK: compile, resources, javac+d8, zip, zipalign, sign, symbols. Needs `packages/cli` (from "one app for every platform").
5. AAB (`--format aab`, jarsigner).
6. `run`/`dev`/`logcat`/`doctor` (share run and watch with the web package).
7. Java libraries: jar and dex; AAR later.
8. AAR output of the runtime, keep rules.
9. APK hand-over: `updater/apk.blood`, then Java provider and installer. Needs step 1 for the manifest provider and permission, and the updater config from "updates, keys and signing".

Not possible or not verifiable here:
- No device and no arm64 emulator: install, start, logcat, screen wake, icon and launch screen looks, install dialog cannot be seen. Robolectric (T/mobile/android/checks) can at most check the Java provider and installer intents (unverified that it covers them).
- APK/AAB assembly needs aapt2, d8, zipalign, apksigner, a platform jar, a JDK and the NDK. Whether they can be fetched under their licence was not checked. If an `aapt2` is available, verify the manifest and resources with `aapt2 link` and `aapt2 dump`; `apksigner verify` and `zipalign -c -P 16 4` check the APK.
- AAB acceptance needs bundletool or Play. Play policy on `REQUEST_INSTALL_PACKAGES` cannot be tested.
- Windows and mac SDK paths: unit tests only.

## Questions for the builder

1. How does a Blood package declare permissions, queries, components and jars? No mechanism exists. Proposal: an `[android]` table in a file beside `package.blood`, read for each dependency; or leave dependencies out in the first landing and say so.
2. Which `app.toml` spelling: `[android]` with snake_case keys (`target_sdk`, `uses_cleartext_traffic`, `allow_backup`), matching the existing keys, rather than nsh's camelCase? Recommended: yes.
3. Who receives schemes, links and shared files on Android (no host code)? Do not emit those filters until someone does.
4. javac+d8 at package time, or a shipped dex?
5. What is the "development runtime" without a JS host, and does "restart on change" mean rebuild and reinstall (state kept through `save`)?
6. `app.toml` has no `links` or `updater` fields yet (seen in App, app.blood:130 on); they come from other packages. `REQUEST_INSTALL_PACKAGES` depends on the latter.
