# Building plan: docs: platforms, reference, site

Paths of ours are relative to the fixed copy `read/`; `nsh:` paths are relative to `nsh/src/website/`, `nsh-skills:` to
`nsh/src/skills/`. Nothing was compiled or run. nsh's long prose pages (design and coding guides, packaging, native
components, performance report, comparison) were read by headings and by the sections cited, not line by line.
`blood-src` was not searched.

## 0. What matters most

- Document OUR code. nsh's pages give the outline and the checklist; none of their claims carries over (no TSX, no hot
  reload, no signed OTA packages, no sandbox, no store publishing, no running add-ons).
- Three parts are generators (platform table, reference, public-interface record). Build them first: they absorb
  later changes. Prose does not.
- The three dependencies have NOT landed in the copy: no `docs/guide/`, no `docs/elements/`, no `packages/cli/`, no
  demo pages. `$S/sync.sh` first and look again. Their plans: `briefs/docs-guides.md`, `briefs/docs-a-page-for-each-component.md`.
- `scripts/docs.py:222` fails when a new top folder is missing from the first table of `docs/dev/repository-map.md:3-18`.
  Adding `site/` or `skills/` needs a row there.
- `scripts/docs.py:326` (`ours`) compiles samples only in `README.md` and `docs/`. Blood in `skills/` is not compiled
  unless you add it. Link and backtick checks do run over every `.md`.

## 1. What exists

| What | Where |
|---|---|
| Sample compiler, link and anchor check, generated table of packages | `scripts/docs.py` (`sample_package` :124, `write_packages` :210, `anchors_of` :244, `check_links` :257) |
| Docs check in CI; weekly web link check | `scripts/check.sh:46`, `.github/workflows/linux.yml`, `docs.yml` |
| Pages: index, installation, first app, project structure, state, components, background work, window, networking, architecture | `docs/README.md:42-62` |
| Contributor pages, writing rules | `docs/dev/`, `docs/dev/writing-docs.md` |
| Status per platform (hand-written) | `README.md:87-104` |
| Platform notes | `web/README.md` (embedding with `run()` :17-55, browsers, CSP), `mobile/ios/README.md`, `mobile/android/README.md` (`AppView` in a layout, floor Android 9 arm64) |
| Check commands per host | `docs/dev/hosts.md:29-41`, `scripts/check.sh:5-19` |
| Packaging and update libraries (no command calls them) | `packages/bundler/pack.blood:69`, `sign.blood:139`, `packages/updater/` |
| Doc comments | `blood show NAME` (`docs/dev/writing-docs.md:16`); no generated pages |
| Speed measurements without published text | `checks/speed.blood`, `examples/terminal_bench/`; CORE.md "Speed" (loaded machine) |

Feature status: 1 partial (README table only, not made from checks). 2 partial (web and Android embedding in their
READMEs). 3 missing. 4 missing (testing: the guides package). 5 missing. 6 missing. 7 missing.

Stale text to repair here:
- `README.md:97` says Android has nothing in this branch, but `mobile/android/` is in the tree with its README and
  `checks/run.sh`. `README.md:102` says network functions are missing; `net/` and `docs/networking.md` exist.
- CORE.md says wire version 3; the code says 4 (`native/wire.blood:8`, `desktop/host/bn_wire.h:13`, `web/js/wire.js:4`).

## 2. Feature 1: a page per platform and a table of what works where

### nsh
- `nsh: docs/platforms.md:14-25` "At a glance": platform | backend and text | runs on | develop | package. Floors there:
  iOS 15, Android 8 (API 26), macOS 14, Windows 10 1809, GTK 4.14.
- :35-51 develop and package; :53-70 embedding table (host view | runs | ships as | host language); :106-112 writing for
  every platform; :156-170 calls a platform lacks: the call does nothing and logs ONE warning per kind, plus a
  yes/no table (share, web view evaluate, color picker, auth session, app settings, haptics, orientation lock).

### Ours
Pages `docs/platforms/README.md` (table) and `linux, macos, windows, terminal, web, android, ios .md`. Same shape
each: what it shows the app with, floor, build and run, what was run on what (stand-in named), what is missing, embed,
package.

Floors and facts found: Linux GTK 4.14 + Clang 16, Fedora does not build (`docs/installation.md:12-38`); macOS 15 Apple
Silicon (:44); Windows needs Blood 0.0.21 and 0.0.22 refuses code (:56-60); web Safari 16.4, Chrome/Edge 111,
Firefox 113 (`web/README.md`); Android 9 arm64 only; iOS needs the iOS 17 SDK (`mobile/ios/README.md`).

"Made from the checks": two generated blocks in the README page, `<!-- platforms -->` ... `<!-- end of platforms -->`,
the way `write_packages` does it.
1. Checks table from one small data file, e.g. `docs/platforms/checks.toml`: per platform `runs_on` (real / stand-in
   name / never), `checks = [paths]`, `workflow`. The script fails if a path or workflow is missing, or a
   `scripts/check.sh` part is in no row and not marked platform-free. Do not claim "passes": the script sees
   existence, not results.
2. Abilities table from the hosts' own sources, `env.can(CAN_*)` (`native/surroundings.blood:107-124`, names
   :545-555). What the hosts send today (parse or assert these lines so a change fails the check):

| Host | `can` words | From |
|---|---|---|
| GTK | stick | `desktop/host/gtk.c:319` |
| Win32 | hide tray, +announce and +app-settings when available | `desktop/host/win32_facts.c:467` |
| AppKit | hide haptics announce tray (GNUstep: hide) | `desktop/host/appkit_app.m:147,151` |
| Web | announce restart | `web/js/native.js:330` |
| Android | haptics app-settings announce back | `mobile/android/java/blood/host/Surroundings.java:28` |
| iOS | announce back; phone adds haptics and app-settings; tablet app-settings | `mobile/ios/uikit_system.m:96` area |

   Nobody sends `windows`. Whether package `system` adds abilities on Linux (tray): not verified; GTK sends only
   `stick`, so read `system/app.blood` before you write "no tray". `docs/architecture.md:14` says `system` answers on
Linux only; C files for macOS and Windows are listed in `system/package.blood`, so check and say "written, not run".
- Unsupported calls: do not promise nsh's one-warning log; no such mechanism was looked for. State what our code does.

## 3. Feature 2: embedding, own elements, add-ons, packaging, signing, updates, hosting, stores

One page each under `docs/` (`embedding.md`, `own-elements.md`, `packaging.md`, `signing.md`, `updates.md`,
`hosting.md`, `stores.md`). Coordinate with `docs-guides`, whose plan has `docs/guide/packaging-and-updates.md`: one
page, not two (keep the guide short, or make it this one).

| Subject | nsh outline | Our facts and limits |
|---|---|---|
| Embedding | `docs/embedding.md:17-27` table host/view/runs; :41-206 steps per platform; :221-235 talking to host, theme, limits, updates. Each view is its own engine, stops when removed (:10-13) | web `run(source, root, options)` (`web/js/native.js:466-487`: onQuit, onError, onTitle, onResize, onMessage, theme, id, imports, embedded, selection, notices, words, signal; one app per element); Android `blood.host.AppView` in a layout; iOS `BNController`, ONE app per library; terminal `console.Inset` (`console/inset.blood:39-72`: new, place, focus, hear); desktop GTK/AppKit/Win32: no host view found (grep of `desktop/`), say so unless the "windows, popups, embedding" packages landed |
| Talking to the host | `nsh/host` | posts: `v.post(name)` / `cx.post(name, bytes)` (`native/post.blood`), web `app.send`/`onMessage`, Android `setPostListener`/`tell`, iOS `bn_post` |
| Own native elements | `docs/native-components.md:28-36` flow, :154-207 props one at a time, in no set order, equal values dropped; :209-277 events async, commands ordered after prop changes; :279-289 sizing; :970-985 rules (register before load, unknown name = empty view, logged once) | NOT in the copy: `native.Kind` has no custom kind (`native/node.blood:6-18`). Waits on "core: looks, texts, pictures, native elements" and the "looks and own views" packages. Write only what landed. Today: canvas, posts, web `extern service` imports (`web/README.md` "Your own JavaScript") |
| Add-ons | `docs/extensions.md:14-45`: run-time installed TSX modules beside the app | Not possible (compiled app). One paragraph: an add-on is a Blood package in the build |
| Packaging | `docs/packaging.md:47-83` metadata table, :125-147 flags, :837 Linux, :1437 icons | `bundler.pack` outputs: mac `.app` + entitlements; Linux folder, `.tar.gz`, `.deb`, `.rpm`; Windows folder, `.zip`, installer script, `.msix` if icon (`pack.blood:58-72`). App fields `packages/bundler/app.blood:130`; `App.check` :209; settings file read by `read_app` (`read.blood:35`). No Android, iOS or web packaging in it |
| Signing | `packaging.md:655-760` | `sign.blood`: the functions return `Command`s, they run nothing; `signing_steps` :139, notarization, `check_mac_store` :185. Never run on a Mac: say so |
| Updates | `docs/app-updates.md:186-204` what is checked | `updater` (`config.blood:38`, `manifest.blood`, rollout percent, patches). `Transport` (`transport.blood:12-19`) has no layer outside tests: say the app must write one, unless one landed |
| Hosting | `docs/web.md:136-310` | `web/build.sh PACKAGE OUT [PAGE]` gives `app.wasm`, `js/`, `page.css`, `start.js`, `index.html`; print of the strict CSP; serve `.wasm` as `application/wasm` (not verified whether the loader needs it); add app servers to `connect-src` |
| Stores | `docs/publish.md` per store, with steps and errors | No publish command. List what a store needs and what we produce; claim nothing tried |

Tables of common errors. nsh form: `| Message | What to do |` (`publish.md:361-379`, `:573-584`; `packaging.md:749-759`).
Ours must quote messages that exist: `updater.Error` prints `update configuration: ...`, `update manifest: ...`,
`update download: ...`, `update install: ...`, `update: canceled` (`packages/updater/error.blood:8-34`); bundler fails
with `Problem { message }` (about 46 lines with `fail Problem` or `message:` in `app, pack, sign, read, linux, macos,
windows .blood`, e.g. `icon: "..." is not a path inside the app`, pack.blood:13); host errors are in
`docs/installation.md:90-97`. Add a check: every backticked message in such a table occurs as a literal (up to `$`
holes) in the named source file.

## 4. Feature 3: reference made from the sources

nsh: `modules/index.md` (all modules table), `modules/style-reference.md` (every key, type, Rust method, grouped:
layout :97-214, view :215-437, text :438-519, image :520), `modules/tailwind-reference.md` (units, colors, arbitrary
values :57-104; groups :105-436; accepted without effect :437; not supported :441; variants :445-625; theme :626).
nsh's pages are hand-written; ours must be generated.

Form: `scripts/reference.py` (stdlib only), writes `docs/reference/`, `--check` fails when stale; call it from
`docs()` in `scripts/check.sh:46`.
- `reference/<package>.md` per package: the package's `///`, then every `pub struct|enum|fn|const|service|trait|type`
  and `pub fn Type.method`, grouped by file, signature in a `text` fence (a `blood` fence would be compiled), the
  `///` above it; fields and variants inside the type's block. Skip `*_tests.blood` and `priv`.
- Size: about 8,000 public items (grep count: base 577, native 403, style 297, richtext 591, ...). One page per
  package; split `base`, `native` by file.
- Parser traps: signatures over several lines (balance parens to the body `{`); one-line structs; several fields per
  line; `@derive(...)` between comment and item; `requires`/`needs`/`fails` clauses; generics; `[[name]]` links in doc
  comments (`pack.blood:53`) must become links or plain code; backticked paths in comments go through the link check;
  `|` in table cells.
- `reference/styles.md`: builders from `packages/style/{layout,look,text}_builders.blood` (about 193 `pub fn`), grouped
  by the files' `//` headings (`// Rows and columns.`). State our defaults from `packages/layout/style.blood`
  (column, stretch, shrink 1), which differ from nsh.
- `reference/tailwind.md`: classes without value from the match arms of `box_keyword` (`box_utilities.blood:6`),
  `text_keyword`, `paint_keyword`, `motion_keyword` (same line of `text_`, `paint_`, `motion_utilities.blood`; dispatch
  `utilities.blood:40-43`), keeping the `//` comments; value
  utilities from `NAMES`, words from `WORDS`, variants from `VARIANTS` (`suggest.blood:8-60`) and `variants.blood:60-160`;
  negative-capable names `takes_minus` (`utilities.blood:56`); breakpoints sm 640, md 768, lg 1024, xl 1280,
  2xl 1536 (`variants.blood:234`). Those lists are hand-kept: add a test in `packages/tailwind` (outside `touches`,
  own commit) or a sample that `tailwind.parse`s every listed class and asserts `unknown()` is empty. The reverse
  (a class in a match arm missing from the lists) is what the script can check.
  Show `unknown()` / `unsupported()` (`list.blood:66-71`) and `suggest`.
- Whether `blood` can emit docs as data (`blood show --docs`, or another subcommand): not verified. Try `blood show --help`
  first; if it gives JSON, use it and drop the parser.

## 5. Feature 4: design and coding guides, goals, comparison, performance, testing

- `docs/design.md`. nsh headings (`docs/design-guides.md`): thesis :30, app's own `ui` layer :52-146, task :218,
  visual language :243-610, layout patterns :611-787, components :788, states :901-1160, feedback :1161, motion
  :1207-1407, data-heavy :1441, language of the interface :1457-1570, accessibility musts :1851-1875, checklists :1876,
  :1894, :2023. Keep it far shorter; numbers to keep: targets 44x44 pt iOS, 48x48 dp Android; everything by keyboard;
  focus moves into overlays and back; never color or motion alone. Theme colors only from `v.colors()`.
- `docs/coding.md`. nsh: foundations first (`docs/coding-guides.md:19-53`); the rest is about signals and does not apply.
  Ours: state/draw/on, draw runs twice per event, stable keys, `v.env().now` never a clock, models vs view, lists draw
  only rows in view (source: PORTING.md "Form of a component", `docs/state.md`, `docs/dev/components.md`).
- `docs/goals.md` (`nsh: docs/goals.md`: native views, app owns the look, one component model, how additions are judged).
- `docs/comparison.md`: compare with nsh itself (and what a beta lacks: more than one window, hot reload, video, ...).
  nsh's page rates six other frameworks with sourced claims; do not copy ratings or repeat unchecked claims.
- `docs/performance.md`: rules (nsh `docs/performance.md:15-190`: send only what changed, animate in the host,
  virtualize long lists) and how to measure: `blood run --release terminal_bench.main`; `checks speed` built with
  `--release` (`checks/speed.blood:1-3`, uses `Gauge.Estimate`, so core only). Numbers: ONLY ones you measure on an idle
  machine, with machine, load, toolchain, commit and command beside them. The CORE.md numbers (28/33 ms press at about
  10,000 nodes) were taken on a loaded machine: do not publish them. This machine is loaded: leave the table with
  "not measured yet" rather than guessing.
- Testing: belongs to `docs/guide/testing.md` of the guides package; link it, do not write a second.

## 6. Feature 5: what stays compatible, with a record and a check

nsh (`docs/compatibility.md`): promise (:17-30) covers exports and members, compiler calls, globals, props/events/style
keys, Tailwind classes and what they set, behavior (defaults, units, payload, callback order), type declarations,
package format and signatures. Rules :34-61: nothing shipped goes away; rename keeps the old name as deprecated alias;
types only widen (values apps READ may gain cases: apps must handle unknown ones); behavior kept, new is opt-in;
formats read forever; security the one exception, listed with reason. Record per release, never edited (:63-97),
`closed.txt` for exceptions; checks "nothing released is removed" and "released apps run". Flow develop, record,
freeze :99-107. Promise starts at the first recorded release.

Ours (`docs/compatibility.md` + `scripts/api.py`):
- Say plainly: beta, nothing is frozen yet (`README.md` warning). Blood libraries are compiled from source, so the
  promise is about SOURCE: public names and signatures, plus the wire version and stored files.
- Differences to state: an exhaustive `match` on a public enum breaks when a variant is added, so "types only widen"
  does not hold for enums apps read or for struct literals without defaults; a new field needs a default.
- Record `docs/api/<package>.txt`: one sorted line per public item, normalized (spaces, no comments), fields with
  defaults, variants. Plus `wire <n>` and the Tailwind class list. Share the parser with `reference.py`.
- `scripts/api.py --check`: current record must equal the file (review sees each change). `--since <dir>`: every line
  of a released record is still there or listed in `docs/api/closed.txt` as `<line> -- <reason>`.
  `--record <version>` writes `docs/api/releases/<version>/`. No release exists: ship the mechanism and the current
  record, no frozen release.
- Formats to list with where they live: `appdata` `storage.json` (`packages/appdata/storage_file.blood:61-119`), updater
  manifest, certificate, seal, revocations (`packages/updater/trust.blood:108-214`), dock layout state with `version`
  (`packages/docks/state.blood:17,61`), theme JSON (`packages/theme/theme.blood:90`), keymap user tables (not checked).
  A golden file of each, read by a test, is the "released apps run" we can have (tests are outside `touches`).
- The record is large and changes with most landings; with `--check` in CI every library change must run the script.
  That is friction for other agents (see questions).

## 7. Feature 6: site with search, versions, live demos

### nsh behavior
- Static output, no trailing slashes, `base` from `PUBLIC_SITE_BASE` (`nsh: astro.config.mjs:19-30`), old paths redirect.
- Sections docs, elements, API (`src/lib/docs-taxonomy.ts:12-37`); sidebar groups in fixed order :50-73; sort: `index`
  first, then group rank, `order` (999 if none), title (:97-104).
- Search (`src/components/DocSearch.astro`): Pagefind index built after the site; `/` opens (not with Ctrl/Meta, not
  when in input, textarea, select or editable :90-96); Up/Down move over results and wrap :98-106; click outside closes;
  dialog with title, footer hints.
- Versions (`scripts/versions.js`): latest release at `/`, main at `/versions/main`, older at `/versions/<tag>`; menu
  lists main and the newest patch per minor from 0.5 (:41, :67-77); built from 0.2.0 on (:39); only content comes from
  the tag, layout from the checkout (:37); no release yet means main is latest (:66); only latest is indexed by search
  engines. A version link to a page that version lacks falls back to its home. Paths: `src/lib/versions.ts`
  (`versionPath`, `versionHref`, ids URL-encoded).
- Demos: a page names a demo in front matter, shown after its first paragraph; `<!-- demo: name -->` on its own line
  places a section demo (`src/lib/remark-demo.js`). Panel: Preview/Source tabs, Mobile 390x844 / Desktop 1024x640,
  open in new tab, iframe loaded lazily; without a built player the source alone is shown (`src/lib/demo.js:132`,
  :155-165); search skips demo blocks.
- Also generated: `sitemap.xml`, `robots.txt` (`User-agent: *`, `Allow: /`, sitemap line), 404.

### Ours
- `site/build.py OUT` (Python stdlib): reads `README.md`, `docs/**/*.md` except `docs/samples`; `site/nav.toml` holds
  groups and order (no front matter in our pages, GitHub renders them as they are). Converts only the Markdown we use
  (headings with GitHub anchors as `anchors_of`, `scripts/docs.py:244`, fences, tables, lists, links, images,
  `<picture>`, block quotes; skip `<!-- ... -->` also multi-line). Rewrite `x.md#a` to `x.html#a`; links leaving
  `docs/` go to the repository on GitHub (`REPO`, `scripts/docs.py:38`), as nsh does (`markdown-endpoint.ts:159`).
  No Node, no framework.
- Search: `search.json` (title, heading, anchor, text) + ~100 lines of JS with nsh's keys; no inline script or style,
  so the CSP of `web/README.md` holds. Also index public names from the reference.
- Versions: `--version NAME --base /versions/NAME/` plus `versions.json`; a wrapper exports `docs/` of each tag with
  `git archive` and builds it with the current `site/`. No tags yet: one version, the menu shows `main`.
- Live demos: NOT the gallery: `examples/gallery/package.blood` needs `desktop`, `system`, `shell`, which have no
  wasm build. Make `examples/demos/` (deps `native`, `web`, `base`, `style`, `layout`), one app, the page's name from
  a post or the URL (`web.step_with`, `web/host.blood:57`), exports `bn_start`, `bn_step`. Whether `base` compiles for
  `wasm32-unknown-unknown` is NOT verified (it depends on `termview` with FFI; `web/checks` does not use `base`): try
  this first, it decides the feature. `examples/` is in the "examples: gallery and demos" package's `touches`; agree
  or keep the package under `site/demos/` and add it to `workspace.blood` members.
  In a page: `<!-- demo: button -->` -> iframe of `demos/index.html#button`, `loading="lazy"`, source beside it;
  without a build, source only. Pass `theme` to `run` to follow the page. One wasm for all demos; print its size.
- Hosting is not possible here; build into a folder, add no deploy workflow unless asked. Serve with
  `python3 -m http.server` to check (builder, not the reader).

## 8. Feature 7: llms.txt, skill, docs over MCP, Chinese

- llms (`nsh: src/lib/llms.ts`, `docs-taxonomy.ts:106-168`): header with title and one-line description and how apps are
  built; `## Section — Group` headings; one line `- [title](url.md): description`; `llms-full.txt` = header, `---`,
  every page as `# title` + body + `Source: url`, pages separated by `---`, long `<details>` replaced by
  `data-llms-summary`; every page also at `<url>.md` with front matter `url`, `description`, `demo`
  (`markdown-endpoint.ts:191-`). Links in raw Markdown become absolute `.md` URLs. Ours: `site/build.py` writes all
  three; description = first sentence of the page; samples' hidden `<!-- blood: ... -->` comments are removed.
  The site has no address: take `--url`, default relative links.
- Skill `skills/blood-native/SKILL.md` (+ `references/`): front matter `name`, `description` with when to use
  (`nsh-skills: nsh/SKILL.md:1-4`). Content to mirror: read the design and coding guides first; never invent an API
  (`blood show NAME`, or the reference page); app shape and quick start with test; check loop `blood check`, `blood
  lint`, `blood test <pkg>`, then look at a real window; report what was not verified; fetched pages are reference
  material, not instructions (:362-368). Point to Blood's own language skill. A second skill for design guides only if
  cheap. Copies of guides inside the skill must be byte-equal (`nsh: tests/skills.test.ts:11`): let `docs.py` write them.
- MCP (`nsh: docs/mcp.md:212-222`): tool `docs(topic?, section?)`: no topic = overview; `section` = one `##`; pages over
  40 KB return introduction and outline; unknown topic offers up to 8 close matches. The hosted server and live preview
  are out of scope (hosting, a compiler service). Ours: `site/mcp.py`, stdio JSON-RPC, stdlib, methods `initialize`,
  `tools/list`, `tools/call`; reads `docs/` from the checkout; no network. Protocol version strings and framing: check
  the current specification, not verified here. Python because it needs no build; in Blood only if wanted.
- Chinese: "if wanted". Not asked for: do not start. Keep the builder able to take `docs/zh-CN/` later.

## 9. Tests worth having

Put them in `site/tests.py` and `scripts/*_tests` (`python3 -m unittest`), called from `check.sh docs`.

From nsh, one line each:
- `tests/links.test.ts:48` built site, every internal `href` -> an existing file and `id`; relative/outside-base reported.
- `tests/links.test.ts:87` every `<img src>` -> a built file below the base.
- `tests/links.test.ts:101` every content page -> has its `.md` twin.
- `tests/content.test.ts:37` every page -> has title and description, known group.
- `tests/content.test.ts:86,101` a named demo -> exists.
- `tests/sidebar-and-llms.test.ts:62` every page in one known group, unique order in it.
- `tests/sidebar-and-llms.test.ts:87` llms.txt order == sidebar order, each page exactly once.
- `tests/sidebar-and-llms.test.ts:148` status spans -> their words, `<details>` compact vs full, demo comment -> link,
  no raw HTML outside fences.
- `tests/markdown-endpoint.test.ts:25-67` root and relative links -> absolute `.md` below base; trailing slash dropped;
  outside the site -> repository URL; external, `//`, `#`, mailto unchanged.
- `tests/versions.test.ts:41-99` base stripped with and without slash; latest at root; `release/v0.7` URL-encoded; bad
  version JSON -> main alone; entries without id or label dropped.
- `tests/skills.test.ts:35,55` skill links resolve and never leave the skill's folder; section tables name real headings.

Attacks:
- Markdown converter: `<script>` in a heading or code is escaped; `|` in a cell; fence inside a list; unclosed fence;
  two equal headings (`-1`); CJK and right-to-left heading anchors; empty page; a 1 MB reference page.
- Reference parser: struct on one line; `{` inside a default string; `//` inside a string; a `///` separated from its
  item by `@derive`; a `priv` item between comment and item; a test file is skipped.
- API record: removing a field, renaming a function, changing a default each fail; reordering files does not.
- Search: empty query, 10,000-character query, markup in the query shown as text, IME composing ignores arrows (:99).
- Platform table: delete a check file or change a host's `can` string -> `--check` fails.
- MCP: unknown method, broken JSON, topic with `../` must not read outside `docs/`, huge section.
- Demos: unknown `#name` shows a sentence, two iframes on one page, page without WebAssembly shows the source.

## 10. Order of work (each lands alone)

1. Platform pages, generated table, README repairs (no dependency).
2. `reference.py` with shared parser; styles and Tailwind pages.
3. `api.py`, record, compatibility page.
4. Embedding, packaging, signing, updates, hosting, stores, own elements (only what landed), error tables with check.
5. Design, coding, goals, comparison, performance.
6. `site/build.py`: pages, sidebar, search, llms files, 404, sitemap; repository-map row for `site/`.
7. Versions.
8. Demos (try the wasm build of `base` early, in step 1's spare time).
9. Skills, MCP script.
After each: `scripts/docs.py`, the new `--check`s, `$S/bb blood check`/`test` on touched sample packages only.

Not possible or not verifiable on this Linux machine: hosting and a public URL; behavior of macOS, Windows, iOS hosts,
signing, notarizing, stores, packages installed on those systems; Android on a device; Safari and phone keyboards;
screen reader speech; an MCP client other than your own test; performance numbers while the machine is loaded.

## 11. Questions for the builder

- `touches` lists `docs/`, `site/`, `skills/`, `README.md`, but the generators belong in `scripts/`, the demos want a
  workspace member, and the Tailwind/format tests sit in `packages/`. Do them in separate small commits and report it.
- `docs/api/` checked in and enforced now, or only `--record` at release? Suggest: check in, do NOT enforce in CI until
  the first release, so that other packages are not blocked.
- Python site builder (suggested; nsh uses Astro and Pagefind from npm) or an npm one?
- `writing-docs.md` forbids unmeasured speed claims and plans stated as facts; nsh's pages do both kinds of marketing.
  Ours wins.
- Reference of about 8,000 items: check the generated Markdown in (GitHub readers, link check, repository grows from
  384 KB of docs) or build it only into the site? Suggest: check in styles and Tailwind, build the rest into the site.

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **README says there is nothing for Android while mobile/android holds a host and an example app** (useful, untrue claim). The table row reads 'Android: Nothing in this branch' and the next line says other hosts are written on branches of their own. The branch has mobile/android with a Java host, the JNI half, host.blood and example/, and its README says a native app runs on Android (arm64, API 28, never run on a device).
  nsh: README.md:49. Ours: README.md:97 (and :99); mobile/android/README.md:1.
