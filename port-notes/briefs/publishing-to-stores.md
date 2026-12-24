# Building plan: publishing to stores (`packages/publish/`)

Read-only study: nothing was compiled or run. "UNVERIFIED" marks what I did not check.
Path roots: `N/` = `scratchpad/nsh/src/crates/nsh-cli/src/`, `D/` = `scratchpad/nsh/src/website/docs/`,
`O/` = `scratchpad/read/`, `B/` = `scratchpad/blood-src/`.

## 1. What exists, and what is done

Done (check again only if the trunk moved):
- Flatpak manifest and in-place release update: `O/packages/bundler/flatpak.blood:52` `flatpak_manifest(app, folder, source)`,
  `:116` `update_flatpak(manifest, Release{url,sha256,arch}) -> Option<str>`. Marker is `# bundler: release archive`
  (nsh: `# nsh: release archive`). Ours inserts a missing sha256 after the marked url; nsh takes the first `url: ` of the
  whole file (`N/linux_store.rs:573`, a bug; keep ours). Tests in `flatpak_tests.blood`.
- AppStream metainfo `desktop.blood:110`, Flathub id rule `:162`, listing gaps `:183` `flathub_gaps(app)` (no caller).
- Listing for Linux only, one language: `app.blood:68` `Listing`, read from `[listing]` (`read.blood:125`).
- MSIX with store identity `msix.blood:20,126`; version form `msix.blood:61`. ZIP writer `archive.blood:52` `zip_bytes`.
  XML plist reader `profile.blood:163` `parse_plist`. ELF arch `elf.blood:7`. Linux folder `linux.blood:13`, `tar_gz`.
- HTTP with scripted test layer: `O/net/` (landed). `net.post(url).with_header/.with_bearer/.with_json/.with_bytes/.with_file`
  (`request.blood:84-149`), `Request.fetch` (`fetch.blood:26`, an error status is an answer), `net.Scripted`,
  `net.answers_with`, `net.Script.asked()` (`scripted.blood`).

Open (all six features of the package):
- doctor: nothing (only `flathub_gaps`). `store/` with locales, release notes, screenshots: nothing.
- App Store Connect, Google Play, Microsoft Store: nothing. Flathub: functions exist; no publish/status/doctor.
- Status: nothing. CI example: nothing (`O/.github/workflows/` holds only our own CI). Scripted-server tests: nothing.
- `packages/publish/` does not exist, and this tree has no command line tool at all (no `packages/cli`; the audit cites one
  from an unlanded branch). See question Q1.
- No `.ipa`, `.aab` or Android support in the tree (`app.blood` knows `Os {Macos, Windows, Linux}`). Uploads take a file
  the user made elsewhere, so they do not wait for those packagers.

## 2. How nsh behaves

### 2.1 Commands (`N/main.rs:812-900`, dispatch from `:1352`)
`publish ios|macos|android|linux|windows`, `publish status <store>`, `publish doctor <store>`. All take `--entry DIR` (`.`).

### 2.2 Listing (`N/store.rs`)
- Sources: `nsh.json` `store` (`:36`) plus `store/` beside it (or `--store DIR`, Play only). The inline value wins per field
  (`:317-362`). Unknown keys ignored. Missing `store/` is fine.
- Text files `store/<locale>/<field>.txt`, fields (`:207`): name, subtitle, short_description, description, keywords,
  promotional_text, release_notes, support_url, marketing_url, privacy_policy_url. `release_notes` also reads
  `whats_new.txt` (release_notes.txt first). Trimmed; a blank file counts as absent (but it does stop the fallback:
  `find_map` takes the first file that reads, so a blank release_notes.txt hides whats_new.txt).
- Inline: `whatsNew` = `releaseNotes`; keywords a string or a list joined with `,` (no spaces) (`:167`); `appId` string or number (`:181`).
- Screenshots `store/<locale>/screenshots/<class>/*`; Play's own `store/<locale>/android/<imageType>/*` (`:135`). Only
  png/jpg/jpeg, extension case-insensitive (`:390`), other files skipped in dirs; sorted by path (bytewise: `10.png`
  before `2.png`). Empty dirs ignored. A class given inline is not merged with the dir.
- Inline screenshot paths are relative to the config dir; each must exist and be png/jpg, else error (`:245-290`).
- Locale tag (`:398`): first part 2-3 ASCII letters, later parts 2-8 alphanumerics. `english` is an error. Directory names
  are checked too. No other aliasing (`en_US` fails).
- Iteration order everywhere: sorted by tag (BTreeMap).
- Per store settings: `ios`/`macos` = appId, usesNonExemptEncryption (bool, optional), betaGroups[], release
  manual|auto|phased (`:140-200`); `windows.productId` (alias storeId); `linux` = license, developer, homepage (default the
  listing's marketingUrl), categories (default Utility), screenshots (URLs), archiveUrl with `{version}`.

### 2.3 Status codes (differ per store)
- Apple `StoreState` (`store.rs:410-430`): live 0, pending 10, draft 11, action-needed 12.
- Windows: published 0, failed 1, in progress 2 (`N/publish_windows.rs:478-512`). Linux: 0 if Flathub's version equals
  ours, else 1 (`N/linux_store.rs:845`). Android: always 0 on success.

### 2.4 Google Play (`N/play.rs`)
- Credentials: service account JSON `client_email`, `private_key` (PKCS#8 PEM), `token_uri` (default
  `https://oauth2.googleapis.com/token`). From `--credentials` or `NSH_PLAY_CREDENTIALS`.
- JWT (`:68`): header `{"alg":"RS256","typ":"JWT"}`; claims iss=email, scope
  `https://www.googleapis.com/auth/androidpublisher`, aud=token_uri, iat=now, exp=now+3600. base64url without padding.
- Token (`:542`): POST token_uri, `application/x-www-form-urlencoded`,
  `grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Ajwt-bearer&assertion=<jwt>`; read `access_token`.
- Base `https://androidpublisher.googleapis.com/androidpublisher/v3/applications`, uploads
  `.../upload/androidpublisher/v3/applications`. All later calls Bearer.
- One edit (`:448-497`): POST `{pkg}/edits` body `{}` -> `id`; work; POST `{pkg}/edits/{id}:commit`. Any failure (commit
  too) -> DELETE `{pkg}/edits/{id}`, delete errors ignored, original error returned.
- Upload (`:250-330`): the bundle file is read BEFORE sign-in. POST `{upload}/{pkg}/edits/{id}/bundles?uploadType=media`,
  `application/octet-stream`; `versionCode` (integer) required. Then PUT `{pkg}/edits/{id}/tracks/{track}` body
  `{"track":t,"releases":[{"versionCodes":["42"],"status":s, "userFraction":f?, "releaseNotes":[{"language":tag,"text":..}]?}]}`
  (versionCodes are strings; releaseNotes only locales that have some, omitted when none).
- Promote `--from T`: GET `tracks/T`; newest release = the one with the highest version code (`:339`, codes may be string or
  number); all its codes; none -> "the T track has no release to promote".
- Status values: draft, inProgress, halted, completed. Rules (`:220-245`): rollout must be 0<f<1; default status
  completed, or inProgress with a rollout; inProgress/halted need rollout; draft/completed refuse one. `--draft` = status
  draft and conflicts with `--status`. Track default `internal` (`:39`). `--from` == `--track` refused. Bundle and
  `--from` exclusive, one required. File must end `.aab` (checked first, before credentials).
- Listing (`--listing`, `:352-418`), after the track call, per locale: PATCH `listings/{tag}` with `language` plus
  `title`(name), `shortDescription`, `fullDescription` (only if one of the three is set). Then per image type:
  refuse unknown types; DELETE `listings/{tag}/{type}`; POST each file to `{upload}/.../listings/{tag}/{type}?uploadType=media`
  as image/png or image/jpeg (nsh compares the extension case-sensitively to `png`, so `.PNG` is sent as jpeg: fix).
  Types: phoneScreenshots, sevenInchScreenshots, tenInchScreenshots, tvScreenshots, wearScreenshots, icon,
  featureGraphic, tvBanner.
- Errors (`:595`): non-2xx -> `HTTP <code>: <msg>` from `error.message`, else `error_description`, else `error`, else
  body; prefixed per step ("Google Play refused the bundle", "could not open an edit on Google Play", ...). Empty body is null.
- Package name (`:668`): `--package` (validated) else derived from the app id (`N/android.rs:28`): valid = contains a dot,
  each segment starts with an ASCII letter, then letters/digits/_. Derivation: prefix `a` to a digit-first segment, `-`->`_`.
- Status (`:510`): open edit, GET `edits/{id}/tracks`, DELETE edit (never commit). Row: track, name?, status,
  version_codes, userFraction?. Text `{track:<12} {status:<11} {codes} (NN% of users)  name`; none -> "has no releases".
  `--json`: `{"package":..,"releases":[..]}`.
- Doctor (`:808-912`), in order: service account key, package name, store listing (unknown image type fails; none is ok),
  then only if key and name are good: sign in, app access (open+delete an edit; hint to create the app and first
  release and grant access). Prints `ok    x: ..` / `error x: ..`; fails if any failed.
- Until one release was made by hand in Play Console only `--draft` is accepted (`D/publish.md`).

### 2.5 App Store Connect (`N/publish_ios.rs`)
- Settings, flag > env > config: app id `NSH_APP_STORE_APP_ID` (digits only, `:501`), issuer `..._ISSUER_ID`, key id
  `..._KEY_ID`, key file `..._PRIVATE_KEY`; default `AuthKey_<id>.p8` in `./private_keys`, `~/.appstoreconnect/private_keys`,
  `~/.private_keys`, `~/private_keys` (`:550`, this order).
- Token (`:66`): `{"alg":"ES256","kid":..,"typ":"JWT"}`, claims iss, iat, exp=now+120, aud `appstoreconnect-v1`; signature
  raw r||s 64 bytes. A new token for every API call. Errors never echo key text (`:43`).
- API `https://api.appstoreconnect.apple.com/v1`. Errors (`:365`): `App Store Connect <METHOD> <path without query> HTTP <n>:
  CODE: detail|title; ...`.
- Paging (`list_all` `:431`): adds `limit=200`; follows `links.next` only under the API base, else error; same page twice error.
- Resource ids must be `[A-Za-z0-9-]+` before going into a path (`:459`).
- IPA (`:143`): exactly one `Payload/*.app/Info.plist` (three path parts), at most 1 MiB, XML or BINARY plist; needs
  CFBundleIdentifier, ShortVersionString, Version (non-empty), CFBundleSupportedPlatforms containing `iPhoneOS`.
- Mac pkg (`:196`, `N/xar.rs`): file `Distribution`, `<bundle>` elements inside `<bundle-version>`, exactly one; attrs id,
  CFBundleShortVersionString, CFBundleVersion all non-empty.
- publish (`:1246`): nsh refuses off macOS. Order: app id, credentials, store (with `--testflight-only` and `--beta-group`
  a bad store is tolerated), read package, warn if config version differs, GET `apps/{id}` and require equal bundleId,
  MD5 of the file (SHA-256 is rejected with 409), POST `buildUploads`
  `{data:{type:"buildUploads",attributes:{cfBundleShortVersionString,cfBundleVersion,platform:"IOS"|"MAC_OS"},relationships:{app:{data:{type:"apps",id}}}}}`,
  print upload id.
- upload_file (`:1486`): POST `buildUploadFiles` attributes `assetType:"ASSET", fileName, fileSize, uti` (`com.apple.ipa` |
  `com.apple.pkg`), relationship buildUpload. Reads `data.attributes.uploadOperations[{method,url,offset,length,
  requestHeaders[{name,value}]}]`. Validate (`:288`): https with host, PUT only, length>0, sorted ranges cover the file
  exactly without gap/overlap, no overflow, size>0. Send each part with ONLY Apple's headers plus Content-Length (a given
  one must equal the length, `:323`), never the token, no redirects, 1800 s limit; errors must not show the URL. A part
  shorter than declared -> "changed or was truncated". Then PATCH `buildUploadFiles/{id}`
  `attributes:{uploaded:true,sourceFileChecksums:{file:{algorithm:"MD5",hash}}}`; `assetDeliveryState.state=="FAILED"` is an error.
  Any failure says "upload <id> did not finish; check App Store Connect before retrying". No retries.
- `--no-wait` stops here (conflicts with `--submit`; `--testflight-only` conflicts with `--submit`).
- Wait (`:585`): GET `builds?filter[app]=A&filter[version]=BUILD&filter[preReleaseVersion.version]=V&filter[preReleaseVersion.platform]=P&limit=1`
  every 30 s until `processingState` VALID; INVALID/FAILED error; `--timeout` 60 min (counted as sum of sleeps). Query
  values percent-encoded keeping `-_.~` (`store.rs:433`).
- deliver (`:621-680`): if `usesNonExemptEncryption` is null: PATCH `builds/{id}` when configured, else warn. Per beta
  group: GET `betaGroups?filter[app]=A&filter[name]=N`, exact name match required, POST
  `builds/{b}/relationships/betaGroups` `{data:[{type:"betaGroups",id}]}`. Stop if testflight-only.
- prepare_version (`:712`): releaseType MANUAL, or AFTER_APPROVAL for auto and phased. `list_all`
  `apps/A/appStoreVersions?filter[platform]=P`. Pick same versionString, else any editable one. State =
  `appVersionState` else `appStoreState`. EDITABLE (`:683`): PREPARE_FOR_SUBMISSION, DEVELOPER_REJECTED, REJECTED,
  METADATA_REJECTED, INVALID_BINARY, READY_FOR_REVIEW. RELEASED (`:693`): READY_FOR_SALE, READY_FOR_DISTRIBUTION,
  REPLACED_WITH_NEW_VERSION, DEVELOPER_REMOVED_FROM_SALE, REMOVED_FROM_SALE. released_before = some other version released.
  Found: must be editable ("raise `version`"); PATCH `appStoreVersions/{id}` releaseType (+versionString if differs), then
  PATCH `.../relationships/build`. Else POST `appStoreVersions` with platform, versionString, releaseType, app and build.
  Phased: GET `appStoreVersions/{id}/appStoreVersionPhasedRelease` (any error = none); phased and none -> POST
  `appStoreVersionPhasedReleases` state INACTIVE; manual/auto and one exists -> DELETE it.
- write_listing (`:816`): nothing if no locales. GET version localizations, `apps/A/appInfos`, their
  `appInfoLocalizations`. Per locale, version attrs description, keywords, promotionalText, whatsNew (ONLY if
  released_before; note it once otherwise), supportUrl, marketingUrl -> upsert (`:927`: match `attributes.locale`; PATCH if
  attrs non-empty; else POST with locale). Info attrs name, subtitle, privacyPolicyUrl; app_info (`:963`) takes the
  first editable info (attributes `state`|`appStoreState`), else the first, locked: then warn about fields that differ and
  go on. Name etc. set but no info at all -> error.
- Screenshots: class -> display type (`:114`): iOS phone=APP_IPHONE_67, tablet=APP_IPAD_PRO_3GEN_129, other `APP_*`
  except APP_DESKTOP as is; macOS only desktop|APP_DESKTOP=APP_DESKTOP; others skipped. `:982`: GET
  `appStoreVersionLocalizations/{l}/appScreenshotSets?filter[screenshotDisplayType]=D` (create if none), list
  `appScreenshotSets/{s}/appScreenshots`; same count and same MD5 (`sourceFileChecksum`) in order -> keep; else DELETE all,
  then per file POST `appScreenshots` {fileName,fileSize}, validate and PUT the parts (content type of the image, no
  token), PATCH `{uploaded:true,sourceFileChecksum:md5}`.
- submit (`:1069`): GET `reviewSubmissions?filter[app]=A&filter[platform]=P&filter[state]=READY_FOR_REVIEW`, reuse first
  else POST (platform, app); POST `reviewSubmissionItems` (reviewSubmission, appStoreVersion); PATCH
  `reviewSubmissions/{id}` `{submitted:true}`.
- Status (`:1142`): newest version (`limit=1`) and newest build (`sort=-uploadedDate&limit=1`). build PROCESSING -> pending;
  INVALID/FAILED -> action; else classify version (`:1120`): live = READY_FOR_SALE, READY_FOR_DISTRIBUTION,
  PENDING_DEVELOPER_RELEASE, PROCESSING_FOR_DISTRIBUTION, PROCESSING_FOR_APP_STORE, ACCEPTED, REPLACED_WITH_NEW_VERSION;
  pending = WAITING_FOR_REVIEW, IN_REVIEW, WAITING_FOR_EXPORT_COMPLIANCE, PENDING_APPLE_RELEASE; draft =
  PREPARE_FOR_SUBMISSION, READY_FOR_REVIEW, DEVELOPER_REMOVED_FROM_SALE, REMOVED_FROM_SALE; other = action. No version but
  a build = draft; neither = action. Fields: state, version, app_store_state, release_type, build, build_state.
- Doctor (`:1393`, `--offline` = no requests): app ID, API key ("ES256 key reads"), config (id and version), listing
  ("N locales, M App Store screenshots"), export compliance unset is a FAIL, macOS package rules (sandbox, category),
  then GET app and bundle id equality. Lines `ok    x[: d]` / `FAIL  x: e` (`store.rs:456`), "some checks failed".

### 2.6 Microsoft Store (`N/publish_windows.rs`)
- Env only: NSH_MS_TENANT_ID, NSH_MS_CLIENT_ID, NSH_MS_CLIENT_SECRET; missing ones are all named; empty = missing.
- Token (`:168`): POST `https://login.microsoftonline.com/{tenant}/oauth2/token`, form grant_type=client_credentials,
  client_id, client_secret, resource=`https://manage.devcenter.microsoft.com`. Success only status 200 with access_token.
- API `https://manage.devcenter.microsoft.com/v1.0/my/applications`.
- submit (`:213-319`): GET `{app}`; `pendingApplicationSubmission.id` -> refuse (never touch a person's draft). POST
  `{app}/submissions` (copy of the last published); needs `id`, `fileUploadUrl`. Edit (`:274`): every
  `applicationPackages[i].fileStatus="PendingDelete"`, append `{fileName, fileStatus:"PendingUpload",
  minimumDirectXVersion:"None", minimumSystemRam:"None"}`; notes: all listings' `baseListing.releaseNotes`, or one
  language matched case-insensitively (missing -> "the app has no `x` listing"). PUT the WHOLE document back to
  `{app}/submissions/{id}` (keep unknown fields). PUT ZIP (one deflated entry named like the file) to fileUploadUrl with
  `x-ms-blob-type: BlockBlob`, `Content-Type: application/zip`, no token. POST `.../{id}/commit`. Any failure after
  creation -> DELETE the submission. Errors drop the query of URLs (the blob URL is a secret, `:106`). 30 min limit.
- Notes (`:375`): `--notes FILE` (all) or `lang=FILE` (the left side must have no `/ \ .`), trimmed; else each locale's
  release_notes under the lower-cased tag.
- `.msix` only. `--wait` (`:455`): GET `.../{id}/status` each 60 s, print changes, NO time limit. Published|Release = done;
  `*Failed` or `Canceled` = fail with `statusDetails.errors`; anything else = in progress.
- status: `--submission`, else pending id, else `lastPublishedApplicationSubmission.id`. JSON {app,submission,status,details}.
- doctor (`:515`): identityName, publisher, icon, Store ID, credentials/token, then GET app (`primaryName`); counts problems.
  `store id`: `--product-id` (alias `--store-id`) else config.

### 2.7 Flathub (`N/linux_store.rs`)
- publish (`:734`): url = `--url` else archiveUrl with `{version}` (version default `1.0.0`), must start `https://`;
  SHA-256 of the local archive; arch from the ELF header of the tar.gz member whose FILE NAME equals the executable
  (`:531`, regular files only; executable = ASCII alphanumerics of the name, else `App`, `N/package.rs:393`); out default
  `.nsh/out/flathub/<id>/<id>.yml`; existing with marker is updated, without marker warned and rewritten. Prints sha prefix
  (12) and "commit it to flathub/<id> and open a pull request".
- status (`:822-875`): GET `https://flathub.org/api/v2/appstream/{id}`; 404 = not on Flathub; else `releases[0].version`.
  JSON {id,version,flathub,upToDate}; exit 1 unless equal.
- doctor (`:918`): id rule; version unset warns; summary missing fails, >35 chars warns (the docs' "no trailing period" is
  not coded); description, license missing fail; developer, homepage, screenshots warn; icon none or not square fails,
  <256 warns; then writes metainfo and .desktop to a temp dir and runs `appstreamcli validate --no-net --explain` and
  `desktop-file-validate` (fail on non-zero or `error:` in output), warns when not installed.
- Listing used: `en-US`, else the first by tag (`:53`).

## 3. Form in our library

Nothing touches the wire, `native/` or any host. It is a plain library with effects `net.Net`, `std.sys.Fs`,
`std.sys.Env`, `std.sys.Clock`; no UI. Deps: `bundler`, `net`, Blood's `tls`, `zip`, `tar`, `xml`, `image` (all `.Blood`;
then `blood pkg lock`). `net` depends on `native` and `work`, so this package is native-only.
UNVERIFIED that a non-`packages/*` member like `net` resolves as `Dep { name: "net" }` from `packages/` (net itself does so for native).

Files: `store.blood` (listing), `check.blood` (report), `sign.blood` (JWTs), `http.blood` (shared call/errors),
`play.blood`, `apple.blood`, `xar.blood`, `windows.blood`, `flathub.blood`, `command.blood` (args -> exit code), tests.

```blood
namespace publish
pub struct Problem { pub message: str }              // or reuse bundler.Problem (names.blood:7): prefer reuse
pub struct Listing { name, subtitle, short_description, description, keywords, promotional_text,
                     release_notes, support_url, marketing_url, privacy_policy_url: str = "",
                     screenshots: Vec<Shots>, images: Vec<Shots> }     // Shots { kind: str, files: Vec<str> }
pub struct Locale { pub tag: str, pub listing: Listing }
pub struct Store { pub locales: Vec<Locale>, pub ios: Apple, pub macos: Apple, pub windows_id: str, pub archive_url: str }
pub fn read_store(folder: str, dir: str, app: bundler.App, toml_text: str) -> Store needs { std.sys.Fs } fails { bundler.Problem }
pub enum Mark { Ok, Warn, Fail }
pub struct Check { pub name: str, pub mark: Mark, pub detail: str }     // every doctor returns Vec<Check>
pub enum State { Live, Pending, Draft, ActionNeeded }  pub fn State.exit_code(s: State) -> u8   // 0, 10, 11, 12
pub fn play_upload(o: Release, now: i64) -> Uploaded needs { net.Net, std.sys.Fs } fails { bundler.Problem }
pub fn play_status(..) -> Vec<TrackRelease>;  pub fn play_doctor(..) -> Vec<Check>
pub fn apple_publish(..), apple_status(..), windows_submit(..), windows_status(..), flathub_publish(..), flathub_status(..)
pub fn run(args: [str]) -> u8    // the tool calls this; prints; no state of its own
```
- Outcomes are values; only `command.blood` prints (tests read values).
- Do NOT port nsh's `Transport` trait: `net.Net` is the seam, `net.Scripted` the fake server. Waiting uses
  `std.sys.Clock.sleep`; time is `std.sys.Clock.wall().ns / 1e9`; tests provide `std.sys.Clock.Test`
  (as `O/packages/updater/fetch_tests.blood:44`).
- Requests: set `cookies: false`; raise `answer_limit` for upload and commit (default 60 s, `request.blood`), set `limit`
  to 30 min for parts; `redirects: .Refuse` for signed URLs; `most` for large answers. `Body.File(path)` streams the
  bundle. libcurl unpacks and sends no Content-Type unless given (`net/host/curl.c:248-258`): always set one with bytes.
  `net.Failure` text names the host only, but `.Redirected(url)`/`.Wrong(..)` can carry an address: never print the raw
  Why of a signed URL.
- Config: `[store]` in `app.toml` (snake_case like the rest): `[store.ios] app_id, uses_non_exempt_encryption,
  beta_groups, release`; `[store.macos]`; `[store.windows] product_id`; `[store.linux] archive_url`;
  `[store.locales.en-US] ...`, plus `store/<locale>/`. `[listing]` already holds Flathub's license, developer, homepage,
  categories, keywords (a list), screenshots (URLs): use it as the fallback (summary -> en-US subtitle, description,
  keywords joined). `read_app` warns "unknown key `store`" (`read.blood:114`): needs a one-line `"store" => {},` there,
  in its own commit, outside the package's folder.
- JSON: `std.json.decode<std.json.Value>` / `std.json.encode`; Value keeps member order and number text
  (`B/std/json/dom.blood:126`). The MS submission must be edited in that form (rebuild objects through keys/values);
  write `get`/`set` helpers once. Whether in-place mutation of the `buf`s works is UNVERIFIED.
- Secrets: a key struct with no `Show`; never put key text, tokens or signed URLs into messages.

### 3.1 Signing (the part most likely to eat time)
- ES256: exists. `tls.ServerKey.from_pem(pem)` (`B/pkg/tls/server_config.blood:386`) reads PKCS#8 P-256;
  require `kind` P256; `key.sign(msg)` (`types.blood:704`) hashes SHA-256 and returns a DER ECDSA signature. Convert
  DER `SEQ{INTEGER r, INTEGER s}` to 64 raw bytes (strip the sign byte, left-pad each to 32).
- RS256: NOT available. The tls package signs RSA only as PSS; `rsa_modpow` (`rsa.blood:202`) takes public exponents
  only; no PKCS#1 v1.5 signing. Write it in `sign.blood`: PEM -> `std.enc.base64_decode_vec(.., .Standard)`; walk
  `tls.DerReader` (`der.blood:79-225`: `expect`, `enter`, `der_uint`) through PKCS#8 -> OCTET STRING -> RSAPrivateKey
  (0, n, e, d, p, q, ...); EM = `00 01 FF.. 00 | 30 31 30 0d 06 09 60 86 48 01 65 03 04 02 01 05 00 04 20 | sha256`;
  s = EM^d mod n with `std.bigint` (`mul`, `rem`, `shr` in `bigint/arith.blood:272,530,631`; no from/to bytes: go through
  hex with `parse_radix`/`to_str_radix` and left-pad to the modulus length). Then check with `tls.rsa_pkcs1_verify`
  (`rsa.blood:216`) and fail if it does not verify. Not constant time: acceptable for a local command, say so in the doc
  comment. UNVERIFIED that DerReader and its tag constants are visible from another package.
- base64url: `std.enc.base64_str(bytes, .UrlNoPad)` (`std/enc.blood:9`). Hashes: `std.crypto.sha256`, `Sha256`
  (incremental), `std.crypto.md5` (one shot only, `std/crypto/md5.blood:155`: the IPA is read whole).

### 3.2 Other missing pieces
- Binary plist (IPA Info.plist from Xcode is usually binary): ours reads XML only. Write a small `bplist00` reader
  (trailer 32 bytes, offset table, dict 0xD, strings 0x5/0x6 UTF-16BE, array 0xA; bound depth and counts) for the
  four keys, try XML otherwise.
- ZIP: `zip.Archive.from_bytes` / `.bytes(path, opts)` (`B/pkg/zip/zip.blood:171,369`); writing the Store ZIP:
  `bundler.zip_bytes(tree, "")` (check it gives one entry at the root; UNVERIFIED) or `zip.Archive.put` + `to_bytes`.
- xar: 28-byte header `xar!`, header size u16 BE, compressed and plain TOC length u64 BE at 8 and 16; TOC is zlib XML;
  only `xar/toc/file/name` + its own `data/{offset,length,size,encoding style}` (not `ea`); heap starts at header+TOC;
  encodings none|octet-stream (raw), x-gzip (zlib); TOC and file <= 16 MiB (`N/xar.rs:59-180`).
- tar.gz reading: `std.compress.gzip.Decoder` + `tar.Reader` as `O/packages/updater/unpack.blood:91-115`.
- Flathub publish: `flatpak_manifest` wants a `bundler.Tree` folder. Build one from the archive holding the program
  under `app.program_name()` (its bytes) and `<id>.png` if present; names per `linux.blood:13`. Note our executable name
  rule (`app.blood:196`) differs from nsh's for names in other scripts: use ours.
- Image checks: `image.probe(bytes, image.Caps.default()) -> Option<Header{format,w,h,..}>` (`B/pkg/image/probe.blood:46`).

## 4. Tests

nsh's (file:line: input -> expected; all portable to `net.Scripted`, one `Given` with `times: 1` per response):
- store.rs:485: inline whatsNew beats release_notes.txt; keywords list -> "a,b"; 01 before 02, notes.md skipped;
  zh-Hans from whats_new.txt; appId number -> text; missing screenshot path errors; locale `english` errors; unknown key ok.
- store.rs:539: blank whats_new -> None; short_description.txt; android/phoneScreenshots sorted; ios gets no android images.
- store.rs:593: `QA & Beta` -> `QA%20%26%20Beta`.
- play.rs:973: assertion at 1000 -> header, claims with exp 4600, signature verifies. 1006: non-PKCS#8 key -> error names
  private_key. 1014: upload -> token, edits, bundles, tracks/internal, :commit; only first call lacks a token; body
  `{"versionCodes":["42"],"status":"completed"}`. 1082: draft. 1105: 403 on bundle -> Google's message, DELETE edit,
  4 requests. 1137: refused sign-in -> 1 request, message names the account. 1185: rollout 0.1 -> userFraction and notes
  only for en-US. 1228: promote beta [7],[12,11] -> ["12","11"]. 1260: empty track -> DELETE. 1279: listing order PATCH,
  DELETE type, POST image, commit. 1332: unknown type -> DELETE edit. 1358: status/rollout table (0.0, 1.0 refused).
  1390: status never commits. 1427: doctor 5 checks, 3 without credentials. 1467: `.apk` refused before credentials.
  1497: `com.acme.notes-app.2x` -> `com.acme.notes_app.a2x`; `com..notes` refused; bad `--package` refused.
  Key fixture for RS256: copy `nsh/src/crates/nsh-cli/tests/fixtures/play-test-key.pem` (test-only key).
- publish_ios.rs:1555 app id flag > config, non-digits refused. 1685 full run, 26 calls in exact order (copy the list,
  test lines 1685-1823). 1826 new app's "1.0" is renamed, first version has no whatsNew. 1910 locked app info still
  submits. 1975 display types. 2011 Distribution parse; bundle without ShortVersion errors. 2034 same MD5 screenshots
  kept, phased deleted on manual, no review calls. 2092 READY_FOR_SALE not changed (2 requests); INVALID stops; timeout
  60 s with 30 s poll = 3 requests. 2146 state table and exit codes. 2192 next page inside API only. 2234 error text
  without query. 2254 ES256 claims, 64-byte signature verifies. 2289 bad key not echoed. 2306 upload request bodies.
  2341 ranges (gap, overlap, over, zero, u64 max, http, GET refused). 2363 Content-Length mismatch refused, no
  Authorization. 2386 id `../apps` refused. 2396 binary plist; simulator and two apps refused.
- publish_windows.rs:621 submission: 5 calls, packages PendingDelete+new, notes for all and `zh-CN` -> `zh-cn`,
  blob header, zip entry name. 693 blob 403 -> DELETE. 728 pending -> 1 request. 752 state words.
- linux_store.rs:1064 store mapping (keywords "count, tally," -> 2). 1150 update in place keeps a user's edits, adds sha.
  1188 arch from the right member; script refused. 1236 id rules. (metainfo/manifest cases exist in bundler tests.)
- xar.rs:239-361: reads top-level file; wrong magic/absent file; unrelated bad entries ignored; bad encoding or missing
  number on the wanted file errors; nested file does not match.

Attacks to add: empty `store/`, empty locale dir, 0-byte image, 0-byte bundle/IPA (`validate_operations` size 0);
huge: 4 GB length in bplist/xar/zip headers, `links.next` cycle of two pages (nsh only catches the same page: bound pages),
endless `processingState`, `--timeout` 0; right-to-left and CJK texts (locale `ar-SA`, limits counted in characters, not
bytes; description with `\r\n`); UTF-8 BOM in a .txt (nsh keeps it: strip); non-UTF-8 .txt (nsh silently skips: report);
a symlink in store/ pointing outside; file removed between validation and upload; answer is HTML not JSON; 200 without
`id`; track or locale with `/`, `?`, space (encode or refuse: nsh puts the track into the path unescaped); tenant with `/`;
secrets never appear in any message (scan all output of every failing test for key, token, `sig=`).

Text and picture limits for doctor: the package asks for them; nsh checks none except Flathub's 35 and unknown Play types.
The usual store limits (Apple name/subtitle 30, keywords 100, promo 170, description and notes 4000; Play title 30, short
80, full 4000, notes 500; MS notes 1500; screenshot pixel sizes) are from general knowledge, UNVERIFIED: put them in one
table, report them as Warn, not Fail. Only "short description 80" is written in nsh (`store.rs:98`, doc comment).

## 5. Order of work (each lands alone)

1. `store.blood` + `check.blood` + bundler's `"store" => {}`; store tests. No network.
2. `flathub.blood`: publish (archive -> sha, arch -> manifest), status, doctor (with `flathub_gaps`, icon squareness,
   external validators through `std.sys.Process` when present). `command.blood` with `publish linux|status|doctor`.
3. `sign.blood` (ES256, RS256 with fixtures and self-verify) + `http.blood`.
4. `play.blood` with all play tests. 5. `windows.blood`. 6. `xar.blood`, bplist, IPA/pkg reading.
7. `apple.blood` (upload, then deliver, status, doctor: two commits if wanted).
8. CI example (`docs/` page, not `.github/`): adapt `D/publish.md:162-198`; it must build the tool from source until a
   prebuilt tool exists (package "tool: tests, checks, installing"). Never write secrets into the file. Plus a docs page
   (credentials table `D/publish.md:66-80`, first-release steps, common errors).

"Scripted servers from the public API descriptions": nsh's own fakes are canned answers. Do the same with `net.Scripted`;
do not fetch Apple's OpenAPI file or Google's discovery document without being asked (Q5).

Not verifiable here: any real upload or sign-in (all four stores need accounts); that the APIs still look as nsh assumed;
IPA/pkg/AAB from real toolchains (no Xcode, no Android packager); Flathub review; `appstreamcli`,
`desktop-file-validate`, `flatpak-builder` unless installed; a real TLS run of `net.Live` against these hosts; that
net's URL normalizer leaves `[ ]` in Apple's query filters as they are (WHATWG keeps them; assert it in a test).

## Questions for the builder
- Q1 No tool exists yet. Proposal: library plus `publish.run(args)`, and a tiny `main` (inside the package or
  `examples/publish`) until `packages/cli` lands. Do not create `packages/cli`.
- Q2 `[store]` in app.toml versus extending `[listing]`: plan says `[store]`, `[listing]` as fallback; inline beats files.
- Q3 Env names: nsh's `NSH_*`. Ours elsewhere are `BLOOD_NATIVE_*`: use `BLOOD_NATIVE_APP_STORE_APP_ID`, `_ISSUER_ID`,
  `_KEY_ID`, `_PRIVATE_KEY`, `BLOOD_NATIVE_PLAY_CREDENTIALS`, `BLOOD_NATIVE_MS_TENANT_ID`, `_CLIENT_ID`, `_CLIENT_SECRET`.
- Q4 Status exit codes differ per store in nsh (2.3). Keep nsh's (scripts may rely) or unify on 0/10/11/12? Plan: nsh's.
- Q5 See above on API descriptions.
- Q6 nsh runs `publish ios` only on macOS although nothing in the code needs it: drop the restriction and say so.
- Q7 nsh's `--wait` for Windows never gives up: add a limit (e.g. option, default none) or keep.
