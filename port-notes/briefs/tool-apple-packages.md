# Building plan: tool: apple packages

Read-only study. Nothing was compiled or run. Apple's tools do not exist on this machine.
Paths: `bundler/` = read/packages/bundler/, `ios/` = read/mobile/ios/, `N/` = nsh/src/crates/nsh-cli/src/.
"(?)" marks a claim not verified.

## 0. Read this first

- `packages/cli` does NOT exist in the read copy (read/packages has no `cli`, there is no read/app). The audit cites
  `packages/cli/{options,package_app,dev}.blood` with `--sign`, `--notarize`, `--profile`: that is not in the state that
  lands now. The CLI comes with "one app for every platform" (wave 1, machine D).
- So: everything pure (plists, trees, catalogs, command values, parsers, choosers) goes into `packages/bundler` now and
  is testable on Linux. Only running commands and reading flags waits for the CLI.
- Nothing of this package crosses the host byte stream. It is all tool code. The one host change is the launch backdrop (1.3).
- Blood's iOS floor is 17.0 (blood-src/docs/targets.md:21-23; lower versions are refused, :36). nsh's is 15.0 (N/apple.rs:37).

## 1. What exists on our side

### 1.1 bundler (pure)

- App model: bundler/app.blood:9 `Os { Macos, Windows, Linux }`, :21 `Icons` (no ios field), :88 `InfoTexts`,
  :91 `Macos {assets, info, info_texts, entitlements, menu_bar_only}`, :130 `App`. No `Ios`, no launch screen, no extensions.
- app.toml reader: bundler/read.blood:35 `read_app`, :49 `read_key` (no `ios` arm, so `[ios]` gives "unknown key" :114),
  :143 `read_macos`, :286 `icon_paths` (all/macos/windows/linux), :448 `to_plist`.
- macOS plist and bundle: bundler/macos.blood:6 `MACOS_MINIMUM "14.0"`, :10 `OWN_INFO`, :56 `check_minimum` (only raises),
  :114 `info_plist` (including mic/camera texts), :152 url types, :160 document types, :177 handoff `<id>.url`,
  :190 `info_strings`, :209 `strings_file`, :244 `entitlements`, :253 `needs_profile`, :262 sounds, :283 `bundle_name`,
  :288 `macos_app(...) -> Tree`.
- Signing as command values: bundler/sign.blood:9 `Command`, :34 `codesign` (nsh's args), :50 nested, :57 verify,
  :62 productbuild, :67/:74 lipo, :82-:120 notary/ditto/staple/assess, :139 `signing_steps` (order: nested code, bundle,
  verify, pkg or zip/submit/staple/assess/zip), :173 warnings, :185 `check_mac_store`.
- Profiles: bundler/profile.blood:29 `read_profile` (CMS/BER, depth 32, :83), :17 `is_macos` (no `is_ios`),
  :20 `allows`, :64 `sign_entitlements` (macOS form only: writes `com.apple.application-identifier`).
- Plist: bundler/plist.blood:7 `Plist`, :22 `Dict`, :73 `plist_xml`, :183 `covers`, :215 `grant(granted, requested)`.
- Packing: bundler/pack.blood:69 `pack(app, os, program, folder, out, time, profile)`; `.Macos` arm refuses a non-macOS
  profile and writes `<stem>.entitlements`. bundler/tree.blood:51 `Tree` (modes 755/644, links), :115 `program`, :130 `graft`;
  bundler/disk.blood:27 `load_assets`, :177 `Tree.write`; bundler/archive.blood:52 `zip_bytes(t, top)` (Unix modes, links).
- Mach-O: bundler/macho.blood:31 `macho_archs`, :65 `universal(parts)` (own lipo, any system), :116 `nested_code` (knows
  `.appex` in the macOS `Contents/` layout, :163).
- Icons: bundler/icon.blood:13 `read_icon` (SVG or picture, squared), :87 `icon_png(icon, size)`, :104 `icns`.

### 1.2 iOS build

- ios/library.sh: `blood build <pkg> --emit staticlib --target ios-arm64|ios-sim-arm64 -o <out>`.
- ios/app.sh:17-28: simulator only, no Xcode project: library.sh, then
  `xcrun --sdk iphonesimulator clang -target arm64-apple-ios17.0-simulator -fobjc-arc -fmodules -std=gnu17 -Os -Wall -Wextra ios/*.m libapp.a`
  with frameworks UIKit QuartzCore CoreGraphics CoreText CoreImage Network UniformTypeIdentifiers; sed fills the
  `$(...)` of Info.plist; plutil adds MinimumOSVersion 17.0, CFBundleSupportedPlatforms, UIDeviceFamily [1,2];
  `codesign --force --sign -`; `simctl install booted`; `simctl launch --console-pty booted <id>`. Never run on a Mac (ios/README.md).
- ios/example/: Info.plist (scene delegate `BNScene`, `UILaunchScreen` empty at :50), project.yml (XcodeGen, iOS 17),
  main.blood (exports `bn_app_start/step/save/stop`). The C ABI is read/mobile/host/mobile_host.h.
- read/scripts/first-mac.sh compiles the AppKit host (not read in full).

### 1.3 Launch flash (host)

ios/uikit_controller.m:34 sets `UIColor.systemBackgroundColor` until the app paints. A custom launch color therefore
flashes. nsh keeps the launch color on window and root view until the app sets its own
(nsh/src/crates/nsh-platform-ios/src/app.rs ~270-330). Fix: `[UIColor colorNamed:@"LaunchBackground"] ?: systemBackgroundColor`.

### 1.4 Feature status (audit is older than the code)

| Feature | State |
|---|---|
| iOS .app / .ipa, Info.plist, catalog, launch, privacy, permission texts, entitlements, profile, order | open (reuse strings_file, grant, read_profile, zip_bytes) |
| Simulator, devicectl, restart, build-error sign | only app.sh (booted simulator, no choice, no device, no watch) |
| XCFramework | open (static libs only, library.sh) |
| macOS universal | partial: `universal` + `lipo_create` exist, no build of both |
| macOS .pkg, notarize | commands done (sign.blood:62-163); no runner, no CLI |
| unsigned package for another machine | partial: `pack` yields unsigned .app and .entitlements; no zip, no warning text |
| dev app with name, icon, identity | open |
| .appex, Icon Composer | open (only nested_code sees .appex, macOS layout) |
| Handoff keys | macOS done (macos.blood:177); iOS open |
| floor note, Catalyst, Doctor | open |

## 2. nsh behavior to copy

### 2.1 Settings (N/apple.rs)

- `ios`: infoPlist, infoPlistStrings, entitlements, launchScreen, extensions, privacyManifest (:110). `macos`: assets,
  infoPlist, infoPlistStrings, entitlements, activationPolicy regular|accessory (:314), extensions (:281).
- Keys the tool owns, refused in infoPlist: both (:365) CFBundleIdentifier, Name, DisplayName, ShortVersionString, Version,
  URLTypes, DocumentTypes, Executable, PackageType. iOS also (:390) CFBundleIcons, CFBundleIcons~ipad, CFBundleIconName,
  UIUserInterfaceStyle, UIStatusBarStyle, UIStatusBarHidden, CFBundleSupportedPlatforms, LSRequiresIPhoneOS,
  UIApplicationSceneManifest, UIApplicationSupportsMultipleScenes. macOS :405, entitlements :414 (copy those lists from the source).
- `UILaunchScreen` in infoPlist together with launchScreen is an error.
- `MinimumOSVersion` / `LSMinimumSystemVersion` may only raise the floor: string of 1-3 numbers (:1041; non-string refused).
- Language names (:891): lang 2-3 lowercase, optional Titlecase script, optional region (2 upper or 3 digits), joined by `-`.
  `zh_TW` and `zh-hans` refused. A translation of a key the plist has no string for is an error (:933). Stale
  `<lang>.lproj/InfoPlist.strings` are removed and files written only when changed (:1001).

### 2.2 iOS Info.plist (N/package.rs:4416)

- CFBundleDevelopmentRegion en; Executable, Identifier, Name, DisplayName; PackageType APPL; ShortVersionString default
  "1.0.0"; CFBundleVersion 1; CFBundleSupportedPlatforms [iPhoneOS] or [iPhoneSimulator]; device only
  UIRequiredDeviceCapabilities [arm64] (app's list replaces it, test :5163); MinimumOSVersion (ours 17.0);
  UIDeviceFamily [1,2]; LSRequiresIPhoneOS true; usage texts; CFBundleLocalizations (2.3); UILaunchScreen dict ALWAYS
  (empty without launchScreen, else iOS letterboxes); UIApplicationSupportsMultipleScenes false;
  CADisableMinimumFrameDurationOnPhone true.
- appearance light/dark sets UIUserInterfaceStyle Light|Dark. Status bar: UIStatusBarStyle
  UIStatusBarStyleDefault|LightContent|DarkContent, UIStatusBarHidden.
- Orientations iPhone [Portrait, LandscapeLeft, LandscapeRight]; `~ipad` adds PortraitUpsideDown. App's infoPlist overrides.
- Ours also needs the scene manifest of ios/example/Info.plist:29 (delegate `BNScene`) and
  UIApplicationSupportsIndirectInputEvents. Note the manifest contains the multiple-scenes key: write one dict.
- Handoff (:1374): `<id>.url` appended to NSUserActivityTypes once, after the app's own (test :6929). Ours must ALSO keep
  `<id>.state`, which state restoration uses (ios/uikit_main.m:33-37).
- URL types and document types as on macOS (:1319, :1353).
- Device builds only, toolchain keys (:4347): DTPlatformName iphoneos, DTPlatformVersion, DTPlatformBuild, DTSDKName
  `iphoneos<v>`, DTSDKBuild, DTXcode, DTXcodeBuild, DTCompiler com.apple.compilers.llvm.clang.1_0, BuildMachineOSBuild; from
  `xcrun --sdk iphoneos --show-sdk-version` / `--show-sdk-build-version`, `xcodebuild -version`, `sw_vers -buildVersion`.
  DTXcode (:4390): "{:02}{minor}{patch}": 27.2 -> 2720, 16.4.1 -> 1641, 9.3 -> 0930, 27 -> 2700; "Xcode 27.10",
  missing build line, or non-number is an error (test :5187). Without these App Store Connect refuses the upload.
- Web media usage texts (:1173): "The app's web pages use the microphone." / "... use the camera.", only if not already set.

### 2.3 Localizations (N/package.rs:2022)

Empty when the app has neither `locales` nor strings. Else `en` first, then locales, then languages that have at least one
string; no duplicates. `en` as development region has no lproj of its own unless translated.

### 2.4 Launch screen and catalog (N/package.rs)

- Config: background = color or {light,dark}; image = path or {light,dark}; an object needs both (N/apple.rs:154-168).
  Colors `#rrggbb` or `#rrggbbaa` only (:243). A bad value is dropped with a warning (tests :5041, :5102, :5138).
- Plist (:4536): UIColorName `LaunchBackground`, UIImageName `LaunchImage`.
- Sets (:4561): `info {author, version 1}`. `LaunchBackground.colorset`: entries with color-space srgb, components
  red/green/blue "0x%02X", alpha "%.3f" (0x80 -> "0.502"); the dark entry adds `appearances [{appearance: luminosity,
  value: dark}]`. `LaunchImage.imageset`: idiom universal, filename light.png / dark.png, scale "3x" (a 288x288 PNG shows
  as 96x96 points, website/docs/packaging.md:1568).
- Catalog (:4666): root Contents.json `{"info":{"author":..,"version":1}}`; `AppIcon.appiconset` with ONE image icon.png,
  `{"idiom":"universal","platform":"ios","size":"1024x1024"}`. Run
  `xcrun actool --compile <app> --platform <sdk> --minimum-deployment-target <min> [--app-icon AppIcon]
  --target-device iphone --target-device ipad --output-partial-info-plist <p> --output-format human-readable-text <catalog>`
  (macosx: `--target-device mac`). Merge the partial plist into Info.plist. actool runs only when there is an icon or a
  launch screen. Failure: "actool failed: <stdout><stderr>", also when no partial plist appears.
- Icon Composer (:4617): path ending `.icon`, any case; it is a folder passed as its own input with `--app-icon <stem>`
  (not in the catalog). Other-case extension: stage a copy with lowercase `.icon`, refuse symlinks inside (:4623). Success
  needs CFBundleIconName (mac) or CFBundleIcons (iOS), else "actool did not compile X (Icon Composer requires Xcode 26 or
  later)". A shared `icon = "X.icon"` needs per-platform overrides for Windows/Linux/Android/web (test :7276). On macOS
  actool also yields `<stem>.icns` and Assets.car (test :7800).

### 2.5 Privacy manifest (N/apple.rs)

- `PrivacyInfo.xcprivacy` at the app root, written before signing, in EVERY app (:809).
- Keys (:594): NSPrivacyTracking bool; NSPrivacyTrackingDomains strings; NSPrivacyCollectedDataTypes
  [{NSPrivacyCollectedDataType string, ...Linked bool, ...Tracking bool, ...Purposes strings}];
  NSPrivacyAccessedAPITypes [{NSPrivacyAccessedAPIType string, NSPrivacyAccessedAPITypeReasons strings}].
  Exact full key names: copy from :594-665.
- :667: unknown keys, wrong types, incomplete entries are dropped with a warning; also warn for an entry without reasons,
  tracking true without domains, domains with tracking false.
- nsh adds its own uses (:746): FileTimestamp C617.1, SystemBootTime 35F9.1. Merge (:757): one entry per category, app's
  order first, reasons deduplicated with the app's first (test :1476).
- OURS must be derived from what our host and runtime really call (?). Check ios/*.m and Blood's runtime for file
  timestamps (stat), boot time (mach_absolute_time), disk space, NSUserDefaults (CA92.1) before fixing the list. A grep of
  ios/*.m for `stat(`, mach_absolute_time, systemUptime and NSUserDefaults finds nothing; the runtime was not checked.

### 2.6 iOS assembly, order of events (N/package.rs:2406 on; iOS arm near 2640-2870)

1. Check flags. 2. Remove the old `<name>.app`. 3. Copy the executable. 4. Copy resources; notification sounds to the app
ROOT (:3441), duplicate file name warns "notification sounds {a} and {b} share the file name {n}: only the last plays".
5. Info.plist + toolchain keys (device) + URL/activity/document types. 6. actool. 7. Extensions into PlugIns. 8. lproj
strings. 9. Write Info.plist. 10. Privacy manifest. 11. Sign.

- Simulator: sign extensions ad hoc first. App entitlements are NOT passed to codesign: the plist (application-identifier
  `FAKETEAMID.<id>` N/apple.rs:1082, plus keychain-access-groups appended; a non-array there is an error, :1108) is linked
  into the Mach-O section `__TEXT,__entitlements`, then `codesign --force --sign - --timestamp=none`. Passing restricted
  keys to codesign makes Apple-silicon simulators kill the app. For us: add
  `-Wl,-sectcreate,__TEXT,__entitlements,<file>` to the clang line (?). With `--run`: choose/boot, `simctl install
  <udid> <app>`, `simctl launch --terminate-running-process <udid> <id>`; texts "installing {id} in the simulator",
  "launched {id} in the simulator".
- Device: `--run` is an error ("--run only applies to the simulator and Android"). Without BOTH --sign and --profile:
  warn "{app} is unsigned: pass --sign <identity> and --profile <file.mobileprovision> to install it on devices" and stop
  with the .app, exit ok. Else: every profile must be iOS ("the provisioning profile X is not for iOS"); sign extensions;
  choose the app's profile; warn unused profiles; copy to `embedded.mobileprovision`; requested = ios.entitlements +
  associated domains of web links; write `<executable>.entitlements`; `codesign --force --sign <id> --entitlements <f>
  <app>` (no timestamp flag for a certificate); make `<name>.ipa`.
- IPA (:4882): a `Payload/<Name>.app` tree, no resource forks; test :7993 expects the directory entries `Payload/`,
  `Payload/Demo.app/` and the files. `zip_bytes(tree grafted at "<Name>.app", "Payload")` gives that on any system. The
  signature lives in files, so zipping in Blood after signing is fine if the signed folder is read back with modes and
  links (?). Otherwise use `ditto -c -k --norsrc --keepParent Payload x.ipa`.
- Flag errors (:2429-2480): "--arch only applies to --target macos"; "--format pkg only applies to --target macos";
  "--device only applies to --target ios-simulator or android"; "--device is where --run installs the app: add --run";
  "--installer-sign signs a Mac App Store package: add --target macos --format pkg".

### 2.7 Profiles (N/provisioning.rs)

- Read :38. Fields: app_id, entitlements, store (no ProvisionedDevices and not ProvisionsAllDevices), platforms
  (`iOS`, `OSX`). Errors "cannot read provisioning profile P", "the provisioning profile P has no entitlements".
- `choose(profiles, id, extension)` :106: among covering profiles, an exact id beats a wildcard, then the longer pattern.
  Errors (tests :583-660): one profile not covering: "the provisioning profile is for A, not ID" (+ ": pass its profile
  with another --profile" for an extension); several none covering: "none of the provisioning profiles is for ID (they
  are for a, b): pass its profile with another --profile"; two equally close: "a and b are both provisioning profiles
  for ID: pass one of them".
- Unused (:250): "--profile P is for APPID, which no bundle of the package is, so nothing is signed with it".
- iOS entitlements (:178): START FROM everything the profile grants, merge requested (checked against it), set
  `application-identifier` = the profile's id, a wildcard becoming `TEAM.<id>` (:263). macOS differs (only the asked keys);
  that one we have. Errors name the config section ("ios.entitlements", "ios.extensions[0].entitlements").
- `profile_allows` :383; cases in test :546: `T.*` and `T.com.example.*` cover com.example.app; "" covers nothing.

### 2.8 Extensions (N/app_extensions.rs)

- Entry {path, simulatorPath, entitlements}; bad or unknown entries warn and drop, later ones keep their index (test :858).
- iOS embed :141: must be a `*.appex` folder ("... is not an app extension (a `.appex` directory)"); its
  CFBundleSupportedPlatforms must fit (a device build in a simulator package without simulatorPath: warn and leave out,
  test :920); CFBundleIdentifier must start `<app_id>.` ("its identifier X does not start with the app's, `ID.`");
  CFBundleExecutable must be a file; two with one id or name is an error. Copy to `PlugIns/`, overwrite its
  CFBundleShortVersionString and CFBundleVersion with the app's.
- macOS :262: `Contents/PlugIns`, plist in `Contents/`, platform `MacOSX`; simulatorPath ignored with "macOS extensions
  have no simulator build".
- Signing (:411-520): per extension, its nested code first (`Frameworks/*.framework|*.dylib`, sorted, without
  entitlements), then the appex; then the app. Simulator ad hoc. Device: own profile (`choose(.., true)`), own
  embedded.mobileprovision and entitlements. macOS writes `<ext id>.entitlements` even when unsigned.

### 2.9 Simulator and device

- `simctl list devices available --json`; keep runtimes containing `SimRuntime.iOS`, newest first. `--device` matches udid
  or name, else "no available simulator named X". No flag: a Booted one, else first iPhone whose name has "Pro", else any
  iPhone, else "no iOS simulator available: install one with `xcodebuild -downloadPlatform iOS`". `simctl boot` if not
  booted, always `simctl bootstatus <udid> -b` (else the app lands in the background) (N/run.rs:2531).
- Show the window: `open [-g] -b com.apple.iphonesimulator`, else DeviceHub.app under `xcode-select -p`/../Applications,
  else warn "no Simulator or DeviceHub app found: the simulator runs without a window".
- simctl error text: "simctl {cmd} failed: {stderr}" (N/run.rs:2332). Environment: only declared names as
  `SIMCTL_CHILD_<name>`, never HOME, CFFIXED_USER_HOME, TMPDIR, PATH, DYLD_*, SIMULATOR_* (N/run.rs:2380).
- Dev runs: terminate the old one, install, launch with `--console-pty --terminate-running-process`, terminate on Ctrl-C.
- Log: `xcrun simctl spawn booted log stream --predicate 'subsystem == "<id>"'` (website/docs/ios.md:100).
  Does Blood's app log carry that subsystem? (?) Otherwise the console-pty output is the log.
- Device choice (N/ios_device.rs:121-166): `--device` not a simulator -> `xcrun devicectl list devices --quiet
  --json-output -`; missing devicectl (Xcode < 15) = no device. Keep reality != "simulated", platform "iOS", match
  identifier, udid or name. pairingState != "paired": "{name} is not paired with this Mac: connect it, unlock it and trust
  this computer (Xcode > Window > Devices and Simulators)" (source uses a "›" sign).
  JSON fields used: identifier, deviceProperties.name, hardwareProperties.{udid,platform,reality},
  connectionProperties.pairingState (shape in the fixture above test :552).
- Errors (:167): take /error/userInfo/NSLocalizedDescription/string, else stderr: "devicectl {args} failed: {reason}".
  `--quiet --json-output -` must be inserted BEFORE `--` (:191, test :574).
- `device install app --device <id> <app>` (:201); `device process launch --device <id> --terminate-existing <bundle>
  [-- args]`, pid at /result/process/processIdentifier (:219); `device process terminate --device <id> --pid <n>` (:245);
  env `DEVICECTL_CHILD_<name>` (:263).
- Dev device build needs --sign and --profile: "a physical device runs the development host signed for it: pass --sign
  <identity> (\"Apple Development: ...\") and --profile <file.mobileprovision> (a development profile listing the
  device), as nsh package --target ios takes them" (:413). One non-covering profile with an explicit id: sign as that id
  (test :605). Re-sign only when identity, profile or content changed. For a simulator run given --sign/--profile:
  "--sign and --profile sign the host for a physical device; the simulator's is signed ad hoc".
- nsh's LAN/USB dev-server address logic (:279) serves its JS host only. We rebuild and reinstall a native binary: skip it.
- Error sign: nsh shows a status pill (13pt semibold white on rgba(.1,.1,.1,.85), top safe area, height 32) and a full
  error overlay (rgba(.118,.122,.133,.98), monospaced 12, red title (1,.42,.42), "(tap to dismiss)", Copy, unwrapped
  lines), nsh/src/crates/nsh-platform-ios/src/dev.rs:125 and ~361-470. See 3.6 for ours.

### 2.10 macOS (N/package.rs)

- package_macos :3485: icon (.icon -> actool, else icns) -> strings -> extensions -> signing -> seal -> pkg -> update
  archive (only if signed, else a note) -> `--run` uses `open <app>`.
- seal :3641. No identity: unsigned, still write entitlements files, warn "{app} is unsigned: sign it{ with the
  entitlements X} before distributing it, or pass --sign <identity> (`--sign -` signs it ad hoc)"; warn for entitlements
  that need a profile. Signed: embed the profile first; clear xattrs (whole app for the store, assets otherwise; keep
  com.apple.cs.*, never follow links, :3755, reason ITMS-91109); sign extensions, programs among assets, app; verify.
- Certificate signing adds `--options runtime --timestamp`; ad hoc `--timestamp=none` (:4807). Ours: sign.blood:34.
- Profile not for macOS refused; pkg needs a store profile (:3720). Pkg option errors (:3833): need --sign "Apple
  Distribution: ...", --profile, --installer-sign "3rd Party Mac Developer Installer: ..."; "--run launches the packaged
  directory: drop --format pkg". An icon is required; extensions are refused for pkg (:3858). Remove an old pkg first.
- Universal: `--arch arm64|x86_64|universal`, default the host; build both triples, merge with lipo (ours `universal`,
  any system); "only applies to --target macos" (tests :5241-:5343, :5488).
- Info.plist (:4219): LSMinimumSystemVersion, NSHighResolutionCapable, NSPrincipalClass, AppIcon, LSUIElement for menu bar
  apps (test :7154). Ours exists; do not redo.
- Dev app (N/run.rs:1649-1756): a throwaway `.app` with CFBundle keys (version 0.1.0 / 1), id = app id when --sign,
  else the shared dev id; icon; re-sign only on change. Dev signing has NO hardened runtime (debuggers) and no timestamp:
  `--force --sign I --identifier ID --timestamp=none` (:2281). Replace the binary by copy+rename, never in place (the
  kernel kills a running process whose code changes).

### 2.11 XCFramework (nsh/src/crates/xtask/src/ios.rs)

- Slices (:98): ios arm64; simulator arm64 (+x86_64 on request); Catalyst arm64 in the macosx SDK (versioned
  layout), unless switched off.
- Static by default: `xcrun libtool -static -no_warning_for_no_symbols -o <bin> <objects>` (:185); each slice is a
  `.framework` with Swift module (`-enable-library-evolution`, `.swiftinterface`, `-swift-version 5`), Info.plist
  (make_framework :497); then `xcodebuild -create-xcframework -framework ... -output X.xcframework`, removing the old one.
- Only the C ABI is exported; runtime symbols are made local so an app can link another library of the same runtime
  (module doc at the top of the file). `--dynamic` links with `-install_name @rpath/...`.
- Swift API (nsh-platform-ios/swift/NativeShell.swift: NshAppView etc.) has no counterpart of ours.

## 3. Form in our library

Neighbour style: values in, `Tree`/`Dict`/`Vec<Command>` out, `fails { Problem }` (macos.blood:114, sign.blood:139).
Config keys are snake_case (read.blood:49).

### 3.1 app.blood + read.blood

```
pub struct Themed { pub light: str, pub dark: str }          // dark "" = one value
pub struct LaunchScreen { pub background: Themed, pub image: Themed }
pub struct AppExtension { pub path: str, pub simulator_path: str, pub entitlements: Dict }
pub struct Ios { pub info: Dict, pub info_texts: Vec<InfoTexts>, pub entitlements: Dict,
                 pub launch_screen: Option<LaunchScreen>, pub privacy: Dict,
                 pub status_bar_style: str, pub status_bar_hidden: bool,
                 pub extensions: Vec<AppExtension> }
```
`App.ios: Ios`, `Macos.extensions`, `Icons.ios`, `"ios" => read_ios(...)`. Do NOT widen `Os` for packaging
(match arms everywhere); give iOS its own entry: `pub enum IosSdk { Device, Simulator }`.
"one app for every platform" also lists iOS, launch screen and status bar in app.toml: use its spelling if it landed first.

### 3.2 New bundler files

- `ios.blood`: `IOS_MINIMUM = "17.0"`; `info_plist_ios(app, sdk, toolchain: Dict) -> Dict`;
  `ios_app(app, sdk, program, compiled: Tree, assets) -> Tree` (flat: Info.plist, PkgInfo, executable,
  PrivacyInfo.xcprivacy, lproj/, app.json, sounds in root, PlugIns/, embedded.mobileprovision);
  `ipa_bytes(app, t) -> Vec<u8>`; `xcode_info(text) -> (str, str)`.
- `catalog.blood`: `asset_catalog(app, icon) -> Tree` (the Contents.json files), `actool(...) -> Command`.
- `privacy.blood`: `privacy_manifest(app: Dict) -> (Dict, Vec<str>)`.
- `appex.blood`: check one extension (`Tree` + its plist text) and graft it; note `parse_plist` reads XML only, built
  `.appex` plists are binary: run `plutil -convert xml1 -o -` first (CLI side), or refuse with that text.
- `profile.blood`: `is_ios`, `ios_entitlements(id, asked, section)`, `choose_profile(profiles, id, extension) -> u64`,
  `unused`. Keep `sign_entitlements` as the macOS one.
- `sign.blood`: `ios_signing_steps(app, t, folder, ...)`, `dev_codesign(path, identity, id)`.
- `simulator.blood`: parse `simctl list` JSON (std.json), `choose(devices, wanted) -> Sim`, command builders.
- `devicectl.blood`: parse, `pick`, builders (with the `--` rule).
- `ios_build.blood`: clang link line as a `Command` (today in app.sh:17-20), with the entitlements section for the simulator.
- `xcframework.blood`: libtool + `xcodebuild -create-xcframework -library lib.a -headers dir` commands, `module.modulemap`
  (`module BloodNative { header "mobile_host.h" export * }`), which Swift can `import` without any Swift source. This
  takes `-library` instead of nsh's `-framework` form. Must include the host .m objects, not only the Blood archive.

### 3.3 CLI (after it exists)

Flags as nsh: `package --target ios|ios-simulator|macos [--sign I] [--profile P]... [--installer-sign I]
[--format pkg] [--arch A] [--run] [--device D]`; `run|dev --target ios [--device D]`; `doctor`. Run commands with
`std.sys.command` (blood-src/std/sys.blood:308) and `Process.run_status` (:472). The tool must carry or locate the
host sources (ios/*.m, mobile_host.h); decide where (packages/cli installed layout).

### 3.4 Doctor (not an nsh command; from the errors above)

`xcode-select -p` (Command Line Tools only is not enough), `xcodebuild -version`, `xcrun --sdk iphonesimulator
--show-sdk-version` (>= 17.0), `xcrun simctl list devices available --json` (at least one iOS), `xcrun devicectl
--version` (?), `security find-identity -v -p codesigning`, `blood` version. One line per check with the fix.

### 3.5 Floor, Catalyst

Write into ios/README.md and the docs: iOS 17 is Blood's floor; request to the compiler: `arm64-apple-ios15.0`. Catalyst:
target `maccatalyst-arm64` exists (targets.md:23); it is cheap only if ios/*.m compiles for macabi unchanged (?). Try it
as one extra XCFramework slice, otherwise say it is not offered.

### 3.6 Restart and error sign

The watcher comes from "tool: web target and dev server": share it. On change: build; on success terminate + install +
launch; on failure keep the old app and print the compiler output in the terminal. An on-screen sign needs a channel into
the running app that does not exist. Cheapest honest form: terminal output plus, on failure, a simulator notification
(`simctl push`, needs notification permission (?)). Do not build a dev server for this; record it as a question.

## 4. Tests worth having (all pure, Linux)

nsh tests that pin behavior:
- N/package.rs:5041 no launch config -> `UILaunchScreen` = {}; `#ffffff`/`#13131280` -> blue "0x12", alpha "0.502", image 1 entry scale 3x; "white" -> dropped, one warning.
- N/package.rs:5163 device -> capabilities [arm64]; simulator -> absent; app's ["arm64","gps"] replaces.
- N/package.rs:5187 "27.2"->2720, "16.4.1"->1641, "9.3"->0930; "", "Xcode 27.2" without build, "Xcode 27.10" -> error.
- N/package.rs:6929 handoff off -> no key; own types [a.edit, a.url] + on -> unchanged, no duplicate.
- N/package.rs:7101 app raises 17.x ok; below floor or integer -> error naming section and key.
- N/package.rs:7276 shared `.icon` + Windows target -> "set a per-platform icon".
- N/package.rs:7993 ipa lists Payload/, Payload/Demo.app/, files below.
- N/apple.rs:1353/:1407/:1463/:1476 privacy: kept keys, warnings, default manifest, merge by category.
- N/apple.rs:1551/:1600 one value or light+dark; launch screen plus UILaunchScreen key -> error.
- N/apple.rs:1928/:2045/:2090 language names; translation without source key -> error; files per language.
- N/apple.rs:2255 simulator entitlements defaults and merge.
- N/provisioning.rs:583/:606/:619/:661 closest profile; leftovers; none/two errors; wildcard -> TEAM.<id> with section name.
- N/app_extensions.rs:707/:881/:920/:954/:982/:1003 refusals, version copy, other platform, identifier, not .appex, duplicates.
- N/ios_device.rs:552/:561/:568/:574/:689 pick by name/udid/id; simulators and watches ignored; unpaired; flag order; env names.

Attacks:
- simctl/devicectl JSON: empty, not JSON, no devices, huge list, duplicate names (two "iPhone 17"), device removed between list and install (error text, no retry loop).
- App names with spaces, quotes, right-to-left, emoji: file names, Info.plist escaping, strings files, argv (no shell).
- Extension path: missing, a file, symlink out of tree, id equal to the app's, `com.apple.appX` vs `com.apple.app.`, two same folder names.
- Profile: truncated, 40-level nesting, app id "", `*` without team, expired (nsh does not check (?); warning would be a plus).
- Launch image: missing file, huge, not PNG; color "#fff" (refused).
- Stale outputs: second package run leaves no old `.entitlements`, lproj, PlugIns, `.ipa`.

## 5. Order of work (each lands alone)

1. `Ios` settings + reader + `info_plist_ios` + handoff + localizations + strings. Tests only.
2. Privacy manifest; catalog tree + actool command; `ios_app` tree; `ipa_bytes`.
3. Profiles: is_ios, iOS entitlements, choose; iOS signing steps; unsigned-path warnings.
4. Extensions (both platforms) and their signing order.
5. simulator.blood + devicectl.blood + clang link line; replace app.sh's body by the tool once the CLI exists.
6. CLI verbs `package`/`run` for ios and macos (needs wave 1 CLI); universal build of both arches; dev .app on macOS.
7. Launch backdrop in uikit_controller.m; restart on change (needs the watcher).
8. XCFramework; doctor; floor note and compiler request; Catalyst trial.

Not possible on Linux: actool, codesign, simctl, devicectl, productbuild, notarytool, stapler, xcodebuild, Xcode SDK
builds (targets.md:21-23 "Cross-compile on macOS"). So no step can show that an app launches, a signature is accepted,
a launch screen does not flash or App Store Connect takes an upload. Say so in the landing note; extend
scripts/first-mac.sh with these checks.

Traps:
- ios/*.m has never run on iOS (ios/README.md): first Mac build may fail for reasons outside this package.
- macos-x64 has `exe` but no `staticlib`, cross-compile only, no CI (targets.md:12): universal is possible for the desktop
  app, not for an Intel simulator slice.
- for-others.md says the trunk AppKit host predates the unified core and may not match the wire format: check before
  promising a macOS dev app that shows anything (?).
- Two Blood static libraries in one app may collide on runtime symbols (?); nsh hides all but its ABI.
- A binary `.appex` or profile-less dev build cannot be judged by reading it on Linux.

Out of scope (not in the feature list): publish/upload to App Store Connect, UI tests, update signing keys (nsh's
sign.rs; belongs to "updates, keys and signing"), nsh's prebuilt-runner linking (runner_link.rs).
