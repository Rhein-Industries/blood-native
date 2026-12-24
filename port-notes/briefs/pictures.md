# Building plan: package "pictures"

Paths: `ours:` is relative to /tmp/claude-0/s/582132403189/scratchpad/read, `nsh:` to .../scratchpad/nsh/src.
Nothing was compiled or run. "(unverified)" marks what I did not open or could not check.

## 0. The one-paragraph picture

The rules are written and tested in `packages/images` (loader queue, caches, HTTP policy, decode sizes, view state,
SVG, animation timing). Nothing connects them: no thread reads, no socket, no disk store, no component. Hosts take
only a file path or a `data:` URL, and GTK decodes it at full size on the main thread. The package is mostly glue:
a loader behind `native.Outside`, a disk store, `base.picture`, and host work for decode-at-size and animation.

## 1. What we have

packages/images (deps layout, style, draw only):
- source.blood: `Source{uri,size,scales}` :103, `uri_for` :125, `Scales.pick` :91, `density` :18, `decode_data_uri` :162,
  `Memory` :245 (`add` :251, `add_rgba` :259, `keep` :286), `data_key` :296, `resolve` :330, `asset_files` :352, `redirect` :457 (no https->http).
- loader.blood: `Priority{Prefetch,Normal,Visible}`, `READS={6, per_host 4, queued 512}`, MAX_FILE 64 MiB, TIMEOUT 60 s,
  20 redirects, failure kept 30 s, progress 100 ms; `Loader.ask` :314, `start` :331, `progress` :336, `finish` :346, `fail_read` :360, `cancel` :373.
- decoded.blood: `Images<V>` :72 (`new` :102) with `load`, `start_read`, `finish_read`, `start_decode`, `finish_decode`,
  `take_ended`; `Decode` :39 carries the longest side to decode at; `Stop{Read,Decode}`.
- cache.blood: `Cache<V>` :13 with leases (:8, :59, :108), `default_budget` :35, encoded-bytes LRU.
- http.blood: `CacheHeaders.policy` :86, `verdict` :225, `Stored.request_headers` :190, `keeps_response` :80, `trimmed_size` :83.
  There is NO disk format and no file code.
- fit.blood: `wanted` :206, `bucket` :223 (powers of sqrt 2), EXACT_SIDE 64, `Want.longest` (below them).
- view.blood: `Look{source,fit=.Cover,at,placeholder,fade_ms}` :8, `Event` (:36 area), `View.set` :78, `requests` :115,
  `needs_reload` :144, `waiting` :147, `progress` :154, `loaded` :162, `fail_load` :191, `retry` :208, `tick` :221,
  `layers` :257, `place` :268, `stage` :290, `take_released/stopped` :297, `close` :303. Used by nobody.
- animation.blood: reads GIF/WebP/APNG frame delays (`frames(bytes)`), `Timeline`. No pixels.
- header.blood `sniff` :34, `upright_size` :71; natural.blood `natural` :11; pixels.blood `png_file` :45, tint, premultiply.
- svg.blood: `vector(bytes)` :286, `Vector.draw(size, text_color)` :238, `is_svg` :67, `raster_size` :45.

Core, hosts, neighbours:
- native/node.blood:58-73 `Image{uri (path or data:), fit=.Contain, tint, density, at, hard_pixels, blur}`; view.blood:731 `View.image`;
  wire.blood:437-443 encodes it. There is no way to give a host bytes or pixels.
- `View.ask(Command)` native/view.blood:361 lets a component post from `draw`; `v.post(of)` native/post.blood:69 reads the answer.
  Neighbour: `system.Ask.post` system/ask.blood:240, layer system/desk.blood:22.
- `native.Outside` (post.blood): opened/send/next/settled/`shown(scene)`/patience. `work.Posts` work/desk.blood:465-475 is the
  model for a layer with threads; the wake-up is `desk.toll(|| Bell.wake())`, desktop/run.blood:47; loop calls `shown` at :204.
- net: shareable service `Net` net.blood:34 (begin/next/write/finish/end), `fetch_with`/`stream` in fetch.blood, `Redirects.ByHand`,
  `scripted.blood` `layer Scripted`. work/files.blood `read`:18, `write` (atomic temp+rename), list, remove, rename.
  packages/appdata/dirs.blood:39 `cache_dir`, `AppDirs.of` (none on the web).
- GTK: desktop/host/gtk_text.c:806-858 `bn_texture`: table of 64 idle textures, key path+mtime+size, synchronous, full size;
  gtk_content.c:479 sends `BN_EV_LOADED` (a = 1/0). No blur of pictures (bn_wire.h:1036-1038).
- web/js/view.js:370-397 `<img>` or CSS mask for tint; web/js/wire.js:136 reads only fit, tint, density, uri (at/hard/blur ignored).
- console: console/image.blood decodes with Blood's `image` package (`probe` :80-92, `decode` :43); reads files and data: only.
- base/avatar.blood `show_avatar`, `watched_avatar` :39; base/text_blocks.blood:259-345 `picture_file` + size probe;
  base/rich_editor.blood:479-497 `rich_picture`; gallery examples/gallery/image.blood.

Audit status (gap.py lines older than the code):
- DONE: `Input.Loaded` + `WANTS_LOAD` sent by GTK (gtk_content.c:479), Android (NodeView.java:234,403), iOS (uikit.m:528),
  web (view.js tellLoaded), and per for-others.md the other hosts (AppKit appkit.m:501, Win32 win32_view.c:142; console stage.blood:385).
  So the for-others.md line about event 27 is stale, and avatar's loaded/failed status works (without "loading" events from a fetch).
- DONE (rules only): loader limits and priorities, HTTP cache policy, memory cache with leases, decode sizes, view state, SVG to drawing,
  @2x picking, animation timing, data:/file in hosts.
- OPEN: every part that does IO, the component, the events beyond loaded/failed, decode off thread at size, moving frames, SVG gaps.

## 2. How nsh behaves

### F1 loader and sources
- Sources: http(s), `asset:/`, `file:`/path, `data:` (base64 or percent), `blob:`, raw bytes. website/elements/image.md;
  core/src/image.rs test :554.
- Data/bytes are decoded once and keyed short: `data:<mime>;nsh-key=<hex>` (image.rs tests :613, :769). Ours writes `key=` (source.blood:296).
- Reads: 6 at once, 4 per host, 512 queued, 64 MiB, 60 s, lazy threads (image/loader.rs). A full queue drops a lower priority one
  (`make_room`, loader.rs:687). Same key: one read, many waiters; priority can be raised; a dropped Ticket cancels (loader.rs:442-495, :703).
- Progress at most every 100 ms, only for listeners. A failure is remembered 30 s and answered at once.
- Redirects: the transport never follows; each hop is checked, https->http refused, 20 at most (loader.rs:71, :226-231, agent ~:1118).
- Loopback addresses skip the proxy (loader.rs ~:1115). Root certificates of the system. No cookie jar is configured (ureq's
  `cookies` feature is not on, Cargo.toml:165). Ours sends cookies by default: set `cookies: false`.
- Sent headers: only the conditional ones of revalidation. Non 2xx without a disk cache: error `HTTP <status>` (loader.rs `fetch` :1027).
- Access: nsh checks capability scopes and errors with code `ERR_ACCESS_DENIED` (runtime/image.rs:4). We have `net.Only(hosts)` (net/hosts.blood:96).
- `asset:/` base: http (dev), one directory, or several (first that has the file); `..` and symlinks must not leave the base (loader.rs).

### F2 cache and decode
- Disk: `<cache>/<app id>/images`, 256 MiB, on by default, only http(s), never asset:. Options location System|Dir|Off and
  size Default|Max|Off; size 0 = none (nsh-engine/src/cache.rs, with its test on app ids like `a/b`).
- Format (image/cache.rs): one file per digest of the URL, magic `NSHIMG2`, header at most 64 KiB, body, CRC32; written to a temp file and renamed;
  temp files older than 1 h removed. LRU by mtime, touched at most every 10 min, trimmed to 3/4 of the limit. One entry at most 1/8 of the limit.
- HTTP: RFC 9111; heuristic freshness at most 7 days; 304 renews; redirects are stored and checked again on reuse. Ours matches: http.blood.
- Memory budget: min(physical/16, 256 MiB), phones min(/8, 128 MiB) (memory.rs:90-98); unknown memory counts as the cap. Leased entries never leave;
  an entry over budget goes with its last lease. Encoded bytes 32 MiB (phone 16). Linux cost counts pixels twice (platform-linux image.rs:185).
- Decoders: min(cores-1, 4), at least 1. One decode per key (source, bucket, frames) at a time.
- Size: `wanted` px by fit, times screen scale; bucket = power of sqrt 2 up to natural (4000: 100->128, 129->181; memory.rs:604, :746).
  Exact size for boxes <= 64 px when natural <= 1024 (decoded.rs:40-60). Unknown box: natural. During a move animation size for the end frame;
  while animating out, nothing (image.rs:1013, test :1734).
- Reload when shown size `< longest` or `> longest*1.5` (image.rs:1092); silent (no events), failures ignored, animation continues at its frame.
  A scale change does the same.

### F3 SVG
- nsh draws SVG pictures with resvg 0.48 as bitmaps (svg/mod.rs); this is where text (system fonts, svg/mod.rs ~:215-280), masks, patterns and filters work.
  nsh's vector path (svg/drawing.rs:14-20) leaves the same things out that ours does. So "as far as nsh's resvg draws them" means a rasterizer.
- Limits: file 16 MiB, text 64 Ki chars, depth 1024, raster side 8192, 16 Mi pixels, layer pixels 4x, a million node visits; only inline data: images,
  no external references. A .svgz is inflated to sniff (4096 bytes).
- Linux rasterizes at the size bucket (platform-linux image.rs ~:261). Size in points = width/height/viewBox (test :1940).
- Tint: the alpha is a mask over the color (test :1971). `SvgCurrentColor`: `currentColor` takes the node's text color and follows changes
  (core/tests/images.rs:1320).

### F4 animation (image/animation.rs)
- GIF, WebP, APNG. At most 600 frames; 48 MiB kept decoded; over that stream (2 frames ahead, at most 4 streams sharing 128 MiB, idle 2 s) or decode smaller
  by sqrt(max/total); side at most 8192. Delay under 20 ms counts as 100 ms. A damaged frame ends it: what decoded plays.
- GIF loop count n = n+1 plays; WebP n = n plays; 0 = forever. After the last play it stays on the last frame. One frame never plays.
- Timeline: first step starts the clock; late steps skip frames; more than 1 s behind: carry on from now (test image.rs:1813). Ours does the same (animation.blood).
- Pauses while unmapped or hidden. Web stills and animation are the browser's.

### F5 view states and events (platform-linux image.rs)
- Same source and placeholder: only redraw/resize. New source: drop image, lease, load, fade, playback (:798).
- A new view waits for its first frame before it loads (idle callback, :861), then `start` (:878).
- `LoadStart` only if the load did not end synchronously (:940). `Progress{loaded,total}` total 0 = unknown, at most 100 ms apart.
- Placeholder is requested after the source, only while there is no image; its failure is only logged; it stays under a fading image.
  A failed source keeps the placeholder.
- `Load{width,height}` in source pixels (SVG: points; divided by the variant's scale, runtime/image.rs) or `Error{message}`, then `LoadEnd` (:1175-1193).
- Fade only if the load had to wait and `fadeDuration > 0`; linear 0->1 from the first frame tick. Default 0 (Android 300).
- Draw: fit and position (center), snapped to the device pixel grid; `blurRadius` (points) applies to picture and placeholder, clipped to the box by
  enlarging 2*radius (:1357-1408). `imageRendering: pixelated`. Default fit is cover; ours `native.Image` says Contain, `images.Look` says Cover.
- "Retry": I found no retry prop in nsh; a failed source loads again after 30 s when set again or re-created (unverified). Ours: `View.retry`.

### F6 variants, sizes, prefetch
- `scales: [1,2,3]` with files `name@2x.png`; pick the smallest >= screen ratio, else the largest; `asset:/` only, not with `?` or `#`
  (ops.rs:1789-1822, core/tests/images.rs:1062-1184). Our `SCALES` also has 1.5 and 4. Size in points stays the 1x size. A ratio change loads the variant with full events.
- An imported asset knows its size at build time; data: images lay out at the size in their header at once (core/tests/images.rs:1374); 1 px = 1 pt.
- `getSize(uri)`: header if it tells, else a First-frame decode; priority Prefetch; SVG answers points (platform-linux image.rs:524-580).
  `prefetch` resolves once the bytes are in memory/disk. Blob size comes from its header.

### F7 users
- Avatar (website/elements/avatar.md:70-90): src may be URL, asset, data, blob; `fallbackDelay` 0 ms, Infinity allowed; status idle|loading|loaded|error.
- Text view and rich editor: pictures from the app's list, data:, local files. Keep `picture_files: false` meaning; decide whether http pictures
  in text from strangers load at all (a tracking pixel). nsh's text view behaviour for this was not read.

## 3. Form in our library

### 3.1 New folder `pictures/` (add to ours: workspace.blood members)
Deps: native, layout, draw, images, net, work (files), appdata, desktop (Bell). Shape as system/: an app-facing post protocol plus a layer.

```
pub const POST: str = "pictures"
pub enum Ask  { Load { key: str, source: images.Source, side: u32, keep: images.Keep, priority: images.Priority }
                Drop { key: str }  Size { tag: str, uri: str }  Prefetch { tag: str, uri: str }  Clear }
pub enum News { Waiting{key}  Progress{key,loaded,total}  Ready{key, uri, natural, side, frames}  Failed{key, message}
                Size{tag, width, height}  Done{tag}  }
pub fn Ask.post(a) -> native.Post;  pub fn Ask.of(p) -> Option<Ask>;  pub fn News.of(p) -> Option<News>
pub struct Options { cache: Where = .System|.Dir(str)|.Off, disk: u64 = images.DISK_CACHE, memory: Option<u64>, assets: images.AssetBase, hosts: Option<Vec<str>> }
pub layer Posts(loader: view Loader): native.Outside needs { native.Outside, std.sys.Clock }
pub fn run(app: appdata..., title, width, height, state, options, draw, on) -> u8      // like system.run, system/app.blood:48-100
```
- Keep the engine (`Loader`: `images.Images<Ready>` + table of keys) pure and shareable as `work.Desk` is (table behind `with`), so that it can be
  driven in a test by hand with `net.Scripted`, without threads. `send` = heed, `next` = News posts then pass on, `patience` = retry/progress times,
  `shown(scene)` = drop keys whose node left the scene (as `Desk.look`, work/desk.blood:453).
- Threads: up to 6 readers, min(cores-1,4) makers, plus `toll` to ring the Bell. Compose as `provide { pictures.Posts(l) } { desktop.run_working_in(..) }`
  so apps with `work` still work. Check that two Outside layers nest (work.Posts already sits over Alone, so it should).
- What stays in the core: nothing new in step 1. The loader hands the host a PATH:
  - local file / `asset:` -> that path; `data:` -> as is; bytes/rgba -> `images.Memory`, written out (`pixels.png_file` for rgba);
  - http(s) -> the body written to the cache dir; the cache entry format can keep nsh's (header, body, CRC) only if the body also lands in a plain file
    the host can open. Simplest: two files per digest (`<d>` body, `<d>.meta` headers + CRC), both temp+rename, evicted together. Deviation from nsh: say so.
    Name files by digest only, never by URL text. GTK's key includes mtime and size, so the 10 min "touch" re-reads the texture: touch the `.meta` only.
- Web (`env.os == .Web`) and tests: no layer; `base.picture` passes http and data URLs straight to the node and listens to `Loaded`.
  On the web there is no progress and no natural size except by probe layout. `work` on wasm runs jobs synchronously, so do not build the web path on it.

### 3.2 `base/picture.blood`
```
pub struct PictureOptions { fit: native.Fit = .Cover, at: style.Spot, placeholder: Option<images.Source>, blur: f64 = 0.0, fade: f64 = 0.0,
    tint: style.Color, svg_current_color: bool = false, hard_pixels: bool = false, label: str = "", style: style.Style, words... }
pub fn picture<Msg>(mut v, key: str, source: images.Source, move o: PictureOptions = PictureOptions {})
pub fn watched_picture<Msg>(mut v, key, source, move o, send: (images.Event) -> Msg)        // as watched_avatar, avatar.blood:39
pub fn picture_retry(..)  // or a `retry: u64` option: a new number calls View.retry
```
- State: add `Picture(images.View)` to `kept.Model` (packages/kept/kept.blood:6) and `images` to kept's and base's deps. Pattern as avatar.blood:64-70:
  `v.model(id)`, `set`, `requests(size, scale)`, `v.ask(.Post(Ask.Load..post()))`, read `v.post("pictures")`, `v.keep`.
  Size from `v.size_of(id)` (needs one pass; text_blocks.blood:285-305 shows the probe). Scale = `v.env().scale`. `v.env().now` is f64 ms, `images.View` wants i64.
- Do not `v.stop()` on a News post if two views may share a key; better make the key unique per view (node id) and share reads in the loader.
- Lease problem: `images.View` wants `Picture{lease: Lease}` and only a `Cache` makes a Lease (cache.blood:8, serial private), which cannot travel in a post.
  Change packages/images: make the lease optional or give a `Lease.none(key)`; the loader holds the real leases per view key and releases on `Drop`.
  A view that leaves the tree cannot run code: the layer's `shown(scene)` must release.
- Layers: a box with `clip`, placeholder `.Image` under, picture `.Image` over, alpha as `style.opacity` + `v.animate()` while `View.tick` gives `next`.
  Reduced motion: no fade. Access on the outer box: role Image, `label`, busy while loading; inner nodes hidden.
- SVG: if `sniff` says SVG, either give the host the file (GTK/pixbuf, librsvg) or draw `images.vector(..).draw(size, color)` with `v.canvas`
  (view.blood:737; `rev` must change with size and color). The canvas route is what gives currentColor; the loader must then send the SVG text in News.
- Events: exactly `images.Event` (LoadStart, Progress, Load(Pixels), Error, LoadEnd); order as F5.

### 3.3 Users
- avatar: keep `WANTS_LOAD`; for http source on a native host draw through `picture`, map events to `numbers.Avatar.report` (.Loading/.Loaded/.Failed).
- text_blocks `picture_file` :259: return the source also for http when the app allows (new option, default off); rich_editor `rich_picture` :481: same, note :484 refuses `://`.
- console: run the same loader layer in console/run.blood (it has the Outside loop, :166-177); `Gallery.add(uri, bytes)` console/image.blood:42 then reads the cache path as a file. Terminal then gets http for free; SVG there needs a rasterizer.

### 3.4 Host work (needs C, separate steps)
- GTK decode at size off the main thread: needs a target size in the wire (new optional field after blur, old hosts skip it; wire.blood:437) or decode
  from the node's own allocation in the host (no wire change, preferred). Use gdk-pixbuf at-scale in a GTask, then `gdk_memory_texture_new`;
  cache by (file key, bucket); replace the 64 count by a byte budget. `gtk_text.c:621-631` needs the natural size synchronously for layout: read only the header
  (`gdk_pixbuf_get_file_info`), and keep canvas images (gtk_canvas.c:347) and measure working while the texture is pending; `BN_EV_LOADED` then fires at decode end.
- GTK animation: `GdkPixbufAnimation` plays GIF; APNG and animated WebP depend on installed pixbuf loaders (unverified). Alternative: decode frames in Blood;
  what Blood's `image` package decodes (GIF? WebP? frames?) is unverified: check `blood doc` first. GTK blur: `gtk_snapshot_push_blur` around the append, as nsh.

## 4. Tests

nsh tests that pin behavior (input -> expected):
- memory.rs:746 bucket(4000,100/128/129/300/3000) -> 128/128/181/362/4000.
- memory.rs:762 wanted() per resize mode; :646-685 eviction oldest first, leased stay, oversize goes with last lease; :834 clear gives back.
- decoded.rs:509 NaN/negative declared size -> ignored; :533 box <= 64 px decodes exactly, larger buckets; :615 growth reloads bounded; :722 failed decode leaves nothing.
- image.rs:554 base64 and percent data URIs; :574 `@2x` density only as strict positive decimal; :613/:769 data decoded once, gone with its sources; :756 rgba -> PNG round trip.
- animation.rs:611-701 frame timing, sniffing, small keeps frames, large streams, decode smaller without streaming, streams share memory.
- platform-linux image.rs:1532 src changed while 0x0 -> latest loads; late/failed placeholder clears its load.
- platform-linux :1734 sized for where a move ends; :1813 timeline 100/50/200 ms, late and far-behind; :1828 finite plays stop on last frame.
- platform-linux :1899 SVG raster at bucket; :1925 bitmap shrunk to bucket; :1940 SVG size in points; :1971 tint through alpha; :2009 reload larger or much smaller.
- core/tests/images.rs:58 natural size and aspect; :139 invalid declared size = none; :187 object position; :1062 scale pick; :1094-1184 variants keep 1x size, leave remote/file/query alone, drop invalid;
  :1251 variant mounted for the ratio; :1320 SVG carries text color and follows it; :1374 data image lays out at header size (60x30; width 120 -> 120x60).
- image/loader/tests.rs: :101 one read per source; :165 highest priority first; :201 read nobody waits for is cancelled; :249 failures remembered a while;
  :273 full queue turns away lowest; :318 per-host limit; :439 refused redirect not answered from disk; :475 no https->http; :519 encoded LRU;
  :573 first asset directory that has the file; :727 asset paths confined; :839 one decode per (view bucket); :876/:940/:983 cancelled decodes free queue and bytes;
  :1066 a running decode finishes; :1084 loopback skips proxy.
- image/cache/tests.rs: :60 serves fresh; :97 open entry survives replacement; :122 touch only past interval; :162 no cache with 0 bytes; :167 freshness from headers;
  :231 no-store; :275 revalidate stale; :351 stale when offline; :417/:736/:791 redirect refused or no longer granted drops/blocks the copy; :457 corrupt entries dropped;
  :535 LRU eviction; :609 leftovers of dead writers trimmed; :629 shared directory safe; :697 header case; :857/:894 entries without their redirects not served/stored.
- svg/tests.rs: :45-291 raster sizing (sniff by bytes, one side in units, percentages, pixel budget, oversample, svgz, invalid = error); :481 external `use`
  resolves nothing; :550 huge filters/patterns refused; :599-829 text bounds (reference fan-out, cycles).
Already ported as rules in packages/images/*_tests.blood (source 23, loader 18, view 18, svg 44, animation 16, http 12): add only the glue tests.

F8 test server: for component tests use `net.Scripted` (scripted.blood: answers with status/headers/body, breaks, streams; `asked()`); it has no delay: in a
test you drive the loader by hand, so "delay" = not pumping it. For the real transport, extend net/server_tests.blood (`with_server` :16, `doze` :35) with paths
for `Cache-Control`, ETag/304, redirect https->http (string level only, the server is plain http), slow body for progress and cancel.

Attacks worth writing:
- empty body, `data:,`, zero-size SVG, 1x1, 100000x1 header (refuse by pixel count before decode), truncated PNG/GIF, lying Content-Length, body over 64 MiB, endless stream.
- 1000 pictures in a list: queue 512 full, priorities, visible first; scroll away: reads cancelled, leases released, no threads stuck.
- source changes while loading; node removed while loading/fading/playing; same URL in many views = one request; answer arrives after the app closed.
- retry within and after 30 s; disk cache file cut off, bad CRC, not writable, full disk, two app instances at once; URL with `..` as file name.
- redirect to `file:` or `data:`, to a host outside `hosts`; `no-store` leaves no file; RTL container: `at` and the placeholder do not mirror (check nsh; unverified).

## 5. Order of work (each lands alone)

1. packages/images: the Lease change; a disk store format as pure encode/decode/trim plan with tests (no IO).
2. `pictures/` engine + posts + `net.Scripted` tests (no threads): load, dedupe, redirects by hand, verdicts, failures 30 s, drop on scene change.
3. `base.picture` with placeholder, fade, events, retry, local/data sources; gallery page (extend examples/gallery/image.blood), rig tests.
4. The layer's threads + disk IO + `pictures.run`; real-server test; GTK manual check is for whoever may open windows.
5. Variants, `Size`/`Prefetch` asks, data: layout size.
6. Avatar, text view, rich editor, console.
7. SVG: currentColor via canvas, then decide the rasterizer for text/mask/pattern/filter.
8. GTK host: decode at size off thread, byte budget, blur.
9. Animation (host player or Blood decoder), then other hosts through the same loader.

Not possible or not verifiable here: AppKit, UIKit, Win32 and Android behaviour (no SDKs; Win32 opens files only, so a path from the loader helps it);
whether this machine's gdk-pixbuf has WebP, APNG or SVG loaders (not checked); GTK frame timing and blur look without a display; https redirect rules against a real TLS server;
browser cache and decode behaviour (the browser owns it).

## Open decisions

- SVG text/masks/patterns/filters: bind resvg/librsvg (librsvg through GTK's pixbuf loader is free on Linux only), write a rasterizer (large), or leave them and say so.
- Linux SVG size: docs/dev/images.md and platform-linux image.rs say the size bucket; website/docs/images-and-assets.md:109 says once at 4 px/pt up to 2048. Ours has
  OVERSAMPLE 4 in svg.blood. Follow the code (bucket).
- Terminal getSize: website/modules/nsh-image.md says it rejects, docs/dev/images.md says it answers as Linux. Recommend answering.
- Default fit for `base.picture`: Cover (nsh) although `native.Image` defaults to Contain. Recommend Cover, state it.
- Should http URLs given to plain `v.image` load too (the layer could rewrite nothing, it only sees posts)? Recommend: no, only through `base.picture`.
- Remote pictures in text views from strangers: off by default?

## Checked findings that belong to this package

Two readers saw each of these in the code (state of 24 December 22:05 UTC); nobody ran them. Repair them with this package, or say why not.

- **SVG text, images, masks, filters and patterns are not drawn** (useful, missing). An image node cannot show an SVG, and these parts of one are left out.
  nsh: crates/nsh-core/src/svg/mod.rs:1. Ours: packages/images/svg.blood:5.

- **Android does not load pictures from http or https addresses** (essential, missing). An image with source https://.../a.png shows in nsh; ours reads only file paths, data: and asset: addresses.
  nsh: crates/nsh-platform-android/java/com/longbridge/nsh (Images loads network sources; not opened line by line). Ours: mobile/android/java/blood/host/Pictures.java:96-97.

- **A picture whose box is 0 by 0 never loads, so it never gets its natural size** (useful, behaves differently). View.set with a web or file source that declares no size, in a row with items(.Start) and no width or height, so its box is 0 by 0. nsh starts the load after layout, decodes at natural size and the view takes the picture's size. Ours: View.requests returns [] when both sides are 0, Source.natural_size knows nothing for a URL or file, so nothing is ever loaded, no LoadStart or Error is sent and the picture stays invisible. Want.longest already treats an empty box as 'natural size', so only the early return stops it. Shows once the pictures package drives View.
  nsh: crates/nsh-platform-linux/src/image.rs:841-868 (the deferred start runs whatever the frame is; an empty box then decodes at the natural size). Ours: packages/images/view.blood:117.

- **A 304 keeps the old Age and Date of the stored response, so a revalidated copy is stale again far too soon** (useful, defect). 200 from a CDN with Cache-Control: max-age=86400 and Age: 86000, so fresh for 400 s. At +500 s the server answers 304 with a current Date and no Age. nsh: the stored entry has no Age, the copy is fresh for 86400 s. Ours: the old Age 86000 is carried over, fresh for only 400 s, and this repeats after every revalidation. A 304 without Date likewise inherits the old Date and counts its whole age.
  nsh: crates/nsh-core/src/image/cache.rs:882-887 (only cache-control, expires, etag, last-modified, vary, pragma are stored) and :486. Ours: packages/images/http.blood:42-52 (updated keeps age and date), :232 (Stored keeps all headers), :109.

- **data: URLs with URL-safe base64 decode to garbage on GTK, Apple and Android** (marginal, behaves differently). v.image with data:image/png;base64,... whose payload uses '-' and '_' instead of '+' and '/'. nsh shows it. Ours: g_base64_decode, IgnoreUnknownCharacters and Base64.DEFAULT skip those two characters, the bytes are wrong and the picture is missing or damaged (Loaded(false)). Windows (win32_gfx.c:1068) and the terminal (images.decode_data_uri) show it.
  nsh: crates/nsh-core/src/image.rs:390 ('-' and '_' are 62 and 63; the core decodes before any backend sees it). Ours: desktop/host/gtk_text.c:823; desktop/host/appkit_canvas.m:26; mobile/android/java/blood/host/Pictures.java:106.

- **macOS does not load a file: URL** (marginal, behaves differently). Image{uri: "file:///Users/a/p.png"}: nsh, GTK and Windows show the file. The AppKit host passes the whole string to attributesOfItemAtPath, gets no date and returns NULL: no picture, Loaded(false). The terminal (console/image.blood:103) also reads it as a path and shows only the label.
  nsh: crates/nsh-core/src/image/loader.rs:799 area, resolve(): uri.starts_with("file:") becomes a file. Ours: desktop/host/appkit_canvas.m:37 and :43.

- **An animation that streams freezes for good once decoding one frame takes longer than the frame shows** (marginal, defect). A large GIF over 48 MiB at 20 ms a frame, with 30 ms to decode a frame. When the ready frames run out, next() is the wanted frame; by the time it is decoded want() has moved on, so decoded() hands it back unused and next() names the newer frame, again and again. Result in both: the picture stays on one frame while the decoder runs without pause. A decoded frame that is newer than the one shown should be shown.
  nsh: crates/nsh-core/src/image/animation.rs:366 and :495 (same rule). Ours: packages/images/animation.blood:244-255.

- **Pixel buffers of two Memory values get the same keys** (marginal, behaves differently). Two windows, each with its own Memory, sharing one Images cache: the first add_rgba of each returns data:image/png;key=rgba-1. While window A's picture is leased, window B's load of its own buffer hits the cache and shows A's pixels. In nsh every buffer has a key of its own.
  nsh: crates/nsh-core/src/image.rs:297-308 (process-wide counter and random seed). Ours: packages/images/source.blood:262-263.

- **The terminal ignores Image.at** (marginal, defect). A wide picture with fit .Cover and at: share 0.0 (show its left end) in a small box: GTK shows the left end, the terminal shows the middle. After the app changes only at, the terminal also keeps the old pixels.
  nsh: crates/nsh-core/src/image/memory.rs wanted()/ResizeMode::fit is position-free; place is an image option in nsh, honoured by its hosts (no terminal counterpart checked). Ours: console/image.blood:210-211 (always centered), :134 (at is not compared either).

- **The terminal never tries a picture again that once failed to read** (marginal, behaves differently). v.image of a file the app is still writing: the failed read is stored as an art without pixels, and knows() skips the path from then on, so the label stays after the file is complete. A file that changes under the same path is never re-read either. nsh forgets a failure after 30 s.
  nsh: crates/nsh-core/src/image/loader.rs FAILURE_TTL (30 s), failed(). Ours: console/image.blood:39 and :99-104.

- **No host fetches web pictures, uses the loader, disk cache or memory budget, or plays animations; packages/images is used by no host or component** (essential, missing). An http address in v.image shows nothing on GTK.
  nsh: crates/nsh-core/src/image/loader.rs, decoded.rs, cache.rs. Ours: packages/images (only console uses decode_data_uri).

- **Pictures from web addresses do not load** (essential, missing). `![a](https://a.b/c.png)` shows its alt text unless the app maps it to a file.
  nsh: crates/nsh-base/src/text_view/view.rs:3034. Ours: base/text_blocks.blood:260-270.
