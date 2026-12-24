# Building plan: sound and video, Linux and web

Paths: `nsh:` is under `scratchpad/nsh/src`; other paths are our tree (`scratchpad/read`, HEAD 29d30ff). `E:` means branch
`port/w-core-looks-texts-pictures-native-element` (head 193304c), read with `git show <branch>:<path>`; it is not in the trunk.
Nothing here was compiled or run. "(unverified)" marks what I did not check.

Short names used below: AU = nsh:crates/nsh-core/src/audio.rs, EA = nsh:crates/nsh-core/src/element/audio.rs,
SND = nsh:crates/nsh-platform-linux/src/sound.rs, PL = nsh:crates/nsh-platform-linux/src/audio.rs,
NAT = nsh:crates/nsh-platform-linux/src/native.rs, JS = nsh:crates/nsh-platform-web/web/nsh.js.

## 1. What exists on our side

Nothing of the package is done. There is no `media/`, no video or audio code, no sound post.

- `native/node.blood:6-21`: node kinds View, Text, Image, Scroll, Input, Canvas, Control. No video.
- `native/post.blood`: `Post { of, bytes }`, `Cx.post(of, bytes)` (:80), `View.post(of)` (:69), service `Outside`.
  This is the whole path needed for sounds and players. No change to the core or `wire.blood` for them.
- Desktop: `desktop/host.blood:28` `Bell.post`, `:90-93` `layer Alone: native.Outside`; `desktop/host/post.c:18`
  `bn_post(of, of_len, bytes, len)`, safe from any thread. `desktop/run.blood:195-204` hands `.Post` commands to `Outside.send`.
- Web: `web/host.blood:101` hands posts to `Page.post`; `web/js/page.js:102-105` calls `options.onMessage(name, text, bytes)`
  in a microtask; `web/js/native.js:351` `app.send(name, data)` brings bytes back; `web/host.blood:73-77` turns that into
  `.Post(native.Post { of: name, .. })`, so `v.post("media")` receives it. `imports` of `run()` must not start with `bn_`
  (`web/js/native.js:112-116`).
- Media session (not part of this package, only its neighbour): model `packages/appdata/media_session.blood:87`, MPRIS
  `system/host/linux_media.c`. I found no `mediaSession` in `web/` (grep of page.blood and page.js).
- Asset lookup: `packages/images/source.blood:310` `AssetBase`, `:330` `resolve(uri, base)`, `:352` `asset_files`, `..`
  refused. No desktop host uses it: `desktop/host/gtk_content.c:835-857` `bn_texture` takes `data:`, `file:` or a plain path.
  So `asset:/` and relative names are not resolved on the desktop today.
- Element mechanism (E, needed for video): `E:native/element.blood` `element(name)` (:84), `.number/.text/.flag` (:90-96),
  `.with(name, Value)` (:88), `View.element(key, e, style, label:, focusable:) -> u64` (:108), `View.told_by(id, name)` (:117),
  `Cx.tell(path, name, data)` (:126). C side `E:desktop/host/bn_element.h` (class: make, set, command, placed, focus, end;
  `bn_add_element`, `bn_element_tell`, `bn_element_size`; names `bn/...` are this library's) and `E:desktop/host/element.c`.
  Test stand-ins `E:packages/rig/elements.blood`: `Rig.knows(ElementKind{..})`, `Rig.element(path)`, `Rig.element_tells`.
  **The GTK host and the web host do not implement it on that branch** (no BN_OP_ATTRS in gtk*.c, no registry in web/js).
  GTK hosting is "linux: looks and own widgets"; the DOM registry is "web: looks and own elements".

Toolchain facts on this machine: GStreamer 1.24.2, GTK 4.14.5 with `libmedia-gstreamer.so`. No GStreamer headers
(declare and `dlopen`, as nsh:crates/nsh-platform-linux/src/gst.rs does). Installed decoders include wavparse, flac, mpg123,
ogg, vorbis, opus, vpx, theora, matroska, isomp4, soup, pulse, autodetect. **No gstreamer1.0-libav**, so H.264 and AAC do not
decode here; nsh's `clip.mp4` is avc1. `ffmpeg` is there to make WebM/VP8 fixtures (encoders unverified).

## 2. How nsh behaves

### 2.1 Video props and events

Defaults (nsh:crates/nsh-core/src/mount.rs:153-205): source none, poster none, audio_session Default, paused false, muted
false, volume 1, rate 1, repeat false, fit Contain, controls false, progress interval 250 ms. Clamp of the interval:
`max(16)` ms (NAT:1261; nsh:crates/nsh-core/src/core/helpers.rs:126). Builders: nsh:crates/nsh-core/src/element/host.rs:2048-2150.
The only method is seek(seconds) (element_ref.rs:769-772).

Events: LoadStart; Load {duration s, width, height in video pixels}; Progress {currentTime, duration} in seconds; End;
Buffer(bool); Error(message). nsh reports no buffered range. Video has no natural size in layout; the app gives a size, or
uses the size from Load (nsh:website/elements/video.md).

Fit: contain (default), cover, stretch = fill, center, scale-down, none. Linux draws center and scale-down as scale-down
(NAT:881-891). Apple and Android draw those as contain. Web passes the CSS `object-fit` value (JS:11409).

### 2.2 Video on Linux (NAT:1040-1360)

- Widget: `gtk::Video(autoplay false)` when controls, else `gtk::Picture(can_shrink, can_target false)`, inside a
  `gtk::Overlay` that also holds the poster picture (NAT:1178, :1208). Changing `controls` rebuilds it around the same stream.
- Source change: close, reset status, open (NAT:1104). Empty source: nothing. Unresolvable: one Error
  `"{source}: no asset directory to resolve it from"`. Order: `MediaFile::for_file`, emit LoadStart, connect
  `prepared`, `invalidate-size`, `ended`, `error`.
- `paused` is acted on only when it changed or the source was reopened. Buffer(true) is sent while
  `!paused && !loaded && !failed`. Each Buffer value is sent only when it changes.
- Loaded (NAT:1313): once; needs prepared, has_video or has_audio, and width > 0 if video. Then hide the poster, start if
  playing is wanted, Buffer(false), then Load. A stream without its plug-in can be "prepared" with no streams: it never loads.
- Poster: shown until loaded; loaded again when source or poster changes; skipped if already loaded.
- muted; volume clamped 0..1; loop = repeat. A looping stream never ends, so **no End with repeat**.
- rate: ignored, warned once `"Video `rate` is not supported on Linux: it plays at 1×"` (NAT:1068).
- Progress: a timer at the interval, emits only while playing and prepared. Re-made when the interval changes.
- Seek (NAT:1278): only if seekable; `max(0,s)*1e6` microseconds; if the app wants playing and the stream stopped (it had
  ended) and did not fail, start it.
- Unpausing an ended video plays from the start (nsh:website/docs/web-view-and-video.md, "## Video", :591 on; GTK does this).
- Error: only the first; stop playing, Buffer(false), Error. Message: first line, without "Error from element X: "; if it
  contains "missing a plug-in" or "No suitable plugins", append "No installed GStreamer plug-in can play this format (H.264 /
  AAC need gst-libav or gst-plugins-ugly / -bad)." (NAT:1352-1365).
- Removal: stop timer; keep the last frame as a still; close the stream. On Wayland with GTK < 4.24.2, dropping a stream
  kills later drawing (GTK issue 8456): nsh pauses and leaks it instead (NAT:1011, :1170). Our GTK here is 4.14.5, so this applies.
- `audioSession` does nothing on desktop or web.

### 2.3 Video on the web (JS:11361-11480, :11623-11632, :4192-4199, :4279-4287, :4432-4439)

- A div wrapping `<video playsInline>` filling it; no user text selection (JS:620).
- Poster only until the first frame (`loadeddata`), not until play. Set it when poster or url changed and either url changed
  or `readyState < 2`.
- play()/pause() only when `paused` or the source changed (so a volume change does not restart an ended video or resume one the
  controls paused). Empty source: clear progress timer, remove `src`, `load()`.
- volume clamped; `playbackRate` in try, warn once if refused.
- `play()` rejected with NotAllowedError: warn once "the browser did not let the video play before a user gesture (muted
  videos can)", forget the applied `paused` so the next update tries again.
- Events: loadstart -> LoadStart only if a src; loadedmetadata -> Load (duration 0 if not finite); loadeddata removes poster;
  playing -> Buffer(false), start progress timer only if someone listens; pause -> stop timer, send one last progress;
  waiting -> Buffer(true); canplay -> Buffer(false); ended -> stop, progress, End; error -> message or "media error N".
- Seek: if it was ended, not app-paused and not loop, play again.
- Removed from the page the browser pauses it; if the app had not paused it, play again when it is put back. Removal of the
  node stops the media.

### 2.4 Short sounds (AU, EA)

Constants (AU:38-60): 8 MiB encoded, 5 s, 64 sounds, 16 MiB decoded, 32 voices, progress 250 ms, volume 0..=1, rate 0.5..=2.
Range errors (AU:466-482): "`volume` must be from 0 to 1, not {x}", "`rate` must be from 0.5 to 2, not {x}" (NaN refused
there; `Sound::play` instead turns NaN into 1.0 and clamps, EA:645-663).

Error words (AU:302): not-allowed, network, decode, not-supported, quota-exceeded, unavailable, failed.

Sources (EA:160, :399): a URL or bytes. No scheme and no leading "/" means `asset:/` + path without "./". Bytes are named by
sniffed type and digest, so equal bytes load once. Sniff (AU:67-99): RIFF..WAVE audio/wav; FORM..AIFF|AIFC audio/aiff; caff
audio/x-caf; fLaC audio/flac; OggS audio/ogg; "ftyp" at 4 audio/mp4; ID3 audio/mpeg; 0xFF then (b&0xF6)==0xF0 audio/aac;
0xFF then (b&0xE0)==0xE0 audio/mpeg; else application/octet-stream.

Load order (EA:222-560): permission; platform can play (else unavailable "nothing plays sound here", before anything is read);
size; share an equal source, loaded or pending; 64 already -> quota "an app loads at most 64 sounds at once"; load. Result
truncated or over 5 s -> unload, quota "`src` is longer than 5 s: play it with an AudioPlayer"; decoded total over 16 MiB ->
unload, quota; decode failure -> unload. A cancelled load: "the load was cancelled" (EA:327-345). Dropping the last handle
unloads and returns the budget (EA:129). duration is 0 once freed (JS face, nsh:crates/nsh-runtime/src/audio.rs).

Play: over the running ones; over 32 voices the oldest stops; never fails for a muted or missing device (silence). stop()
stops all voices of that sound.

### 2.5 Sounds on Linux (SND, gst.rs)

- `dlopen("libgstreamer-1.0.so.0", "libgstapp-1.0.so.0")` at first load. Error: "GStreamer is not installed: {soname} could
  not be loaded (..); install GStreamer and its base plug-ins to play sounds". Missing plug-in = stream error quark code 6 or
  core error quark code 12. The function list is the `api!` macro in gst.rs:60-160.
- Decoded to F32LE interleaved, 48000 Hz, stereo (SND:45-49). Decode timeout 10 s (:53), stuck thread 2 s (:56).
- PCM WAV is read without GStreamer: (format, bits) (1,8)(1,16)(1,24)(1,32)(3,32), 0xFFFE extensible, first two channels, mono
  doubled, linear resample, even padding. Empty: "the sound has no samples" (:160).
- Other formats: `appsrc ! decodebin ! audioconvert ! audioresample ! appsink sync=false`. Stop at the limit and say truncated.
- Unsupported: "no installed GStreamer plug-in decodes {format}: FLAC and MP3 need gst-plugins-good, AAC and most others
  gst-libav" (SND:135-140).
- rate is applied once per play by linear resample: frames = floor(n / rate).
- Output, made at first play: `audiotestsrc(wave=sine, freq=0, is-live, samplesperbuffer=480) ! capsfilter ! audiomixer !
  audioconvert ! audioresample ! sink`. Use sine at 0 Hz, not wave=silence: gap buffers cut the start of the next play. Sink =
  first that works of autoaudiosink, pulsesink, pipewiresink, alsasink (:66).
- Voice: appsrc (format=time, is-live, min-latency 0) on a requested mixer pad `sink_%u` with its volume; pad offset = running
  time now (:570-627). Ended voices are swept at the next play. Output failure means silence; a new mixer at the next play.
- Calls never block the caller (their own thread, SND:440-470).

### 2.6 Long audio: the player (AU, EA:678-815, PL)

Settings: volume 1, rate 1, loop false. State: idle (initial), loading, playing, paused, ended. Events: Load{duration or none
for live}, Playing, Paused, Progress{position, duration}, Buffer{buffering}, Ended (never when looped), Failed{error, message}.
No events after close (AU:535). Commands: Open{id, src, settings}, Preload, Resume, Pause, Seek{id, position}, Set{id,
settings}, Close. ids from one process-wide counter from 1. set_settings: NaN -> 1, clamp, nothing sent if unchanged.
Dropping the player closes it. Nothing is loaded before preload or play (or a seek).

State rules of the script face (nsh:crates/nsh-runtime/src/audio.rs, the behaviour to copy): play() -> loading unless already
playing; resolves on Playing, fails on Failed or close ("the player was closed"). Buffer true: playing -> loading; Buffer
false: loading -> playing if it was playing. Ended sets position = duration. Failed -> idle. Progress keeps a known duration.
duration unknown = NaN, live = infinity. seek refuses negative, non-finite or huge times and sets position at once.

Linux (PL): one `gtk::MediaFile` per player, made at first preload/resume/seek. Load timeout 10 s times 6 (PL:37, :358-366):
network "the audio did not load within a minute". 250 ms timer, Progress only while playing and loaded. Rate ignored, warned
once "an AudioPlayer's `rate` is not supported on Linux: it plays at 1×" (:132). Buffer only means "waiting for the load after
resume". Load is sent only if there is audio. A seek before load is kept and applied when prepared; seek clamps to duration;
unseekable reports the current position. Order after load: Buffer false, Load, the kept seek, start (Playing). End: ignored if
looped or not playing; Progress(duration) then Ended. Resume after a failure makes a new stream; resume when ended seeks 0.
Pause reports Paused only if it was playing. Errors: http(s) source (or asset served over http) -> network, else decode;
reported once; "Error from element X: " removed (:538). Unload of a sound still decoding drops the late result. Source:
`asset:/` against the asset base, a "://" URI, else a path; empty -> not-supported "cannot resolve the source" (:270, :515).

Web (JS:11916-12248): one AudioContext; unlock listeners pointerdown, keydown, touchend, click (capture, passive),
re-added when the context stops running. Fetch errors: network; "HTTP n"; content-length or body over max -> quota.
`decodeAudioData` failure -> decode; truncate to max duration; bytes = frames*channels*4. Play is silent unless the context
runs; 32 voices; BufferSource + Gain, playbackRate (:12046). Players: `new Audio()`, preload auto, defaultPlaybackRate and
playbackRate (rate works); loadedmetadata -> Load; `playing` -> Buffer false, start 250 ms timer, send Playing if it was stopped
(so that the browser's media keys are heard); waiting/canplay -> Buffer; pause -> Progress and Paused unless ended; ended ->
Progress, Ended; error -> network for http(s), else decode. Resume: reload after a failure, currentTime 0 if ended, play();
AbortError ignored, NotAllowedError -> not-allowed, NotSupportedError -> not-supported. Seek makes the element, clamps, sends
Progress. Close removes `src` and `load()`s; dispose closes the context. Difference from Linux: web says Paused also on pause
of a player that was not playing.

### 2.7 Session, "available", app-supplied engine

AudioSession: Default, Playback, MixWithOthers (mount.rs:138-151). No duck or stop-others exists. Desktop and web ignore it.
available(): Linux true if GStreamer loads (unverified which check), web `typeof AudioContext === "function"` (JS:3718).
AudioBackend (AU:444): `available() -> true` by default, `command(AudioCommand, &AudioSink)`; an app or test replaces it.
Where the sound feature is off, load fails as unsupported (nsh:crates/nsh-platform-linux/src/sound_off.rs).

## 3. Form in our library

### 3.1 Packages

- `media/` (package `media`, pure Blood, deps native, style, layout; images only if you reuse `resolve`/the digest): builds on
  wasm with no C. Add to `workspace.blood` members, one per line.
- `media/linux/` (package `media.linux`, like the member `system/checks` -> "system.checks"): the C host and a `layer`;
  deps media, native, desktop allow_ffi; ffi block as in `desktop/package.blood:7-39` (libs gtk-4, gobject-2.0, glib-2.0, dl,
  pthread; GStreamer is dlopened, not linked).
- `media/web/media.js`: the web side.

### 3.2 Blood names (suggested)

```
pub const NAME: str = "media"                       // Post.of, both ways
pub enum Fit { Contain, Cover, Stretch, Center, ScaleDown, None }
pub enum AudioSession { Default, Playback, MixWithOthers }
pub struct Video { source: str = "", poster: str = "", paused: bool = false, muted: bool = false, volume: f64 = 1.0,
    rate: f64 = 1.0, repeat: bool = false, fit: Fit = .Contain, controls: bool = false, progress_ms: f64 = 250.0,
    session: AudioSession = .Default }
pub fn video<Msg>(mut v: native.View<Msg>, key: str, move it: Video, move s: style.Style, label: str = "") -> u64
pub enum VideoEvent { LoadStart, Load { duration, width, height }, Progress { position, duration }, End,
    Buffer(bool), Error(str) }
pub fn video_event<Msg>(mut v: native.View<Msg>, id: u64) -> Option<VideoEvent>   // over told_by
pub fn seek<Msg>(mut cx: native.Cx<Msg>, path: [str], seconds: f64)               // over cx.tell
```

Component functions over `View<Msg>` are how the built-ins look (`native/view.blood:731-737`); `seek` is `Cx.tell` (E).

Audio has no node. Keep one model in the app's state, as `appdata.MediaSession` is kept (media_session.blood:87-101):

```
pub enum Source { Url(str), Bytes(Vec<u8>) }
pub enum AudioError { NotAllowed, Network, Decode, NotSupported, QuotaExceeded, Unavailable, Failed }  // .name()
pub struct Audio { priv sounds, priv players, next_id }        // Storable
pub fn Audio.load<Msg>(mut a, mut cx: Cx<Msg>, move src: Source) -> SoundId
pub fn Audio.play<Msg>(mut a, mut cx, id: SoundId, volume: f64 = 1.0, rate: f64 = 1.0)
pub fn Audio.stop / .free                                      // free = nsh's drop: Unload and budget back
pub fn Audio.open<Msg>(mut a, mut cx, src: str, settings: Settings = Settings {}) -> PlayerId
pub fn Audio.preload / .resume / .pause / .seek / .set / .close
pub fn Audio.player(a, id) -> Option<PlayerView { state, position, duration, settings }>
pub fn Audio.hear(mut a, bytes: [u8]) -> Vec<AudioEvent>       // updates the model, drops unknown and closed ids
```

Wiring in an app: draw `if v.post(media.NAME) is .Some(p) { v.send(.Media(p.bytes)); v.stop() }`, `on` calls `audio.hear`.
`available` arrives as an event from the host when asked (there is no synchronous answer through posts).
Drop does not exist as a hook here: document that the app calls `free`/`close`; a component that owns a player cannot
release it by unmounting.

Core (pure) does: ids, dedup, count/decoded-budget limits, range checks and clamping, pending loads, player state, "nothing
after close". Host does: reading/fetching with the 8 MiB cap, sniffing for messages, decoding with the 5 s cut, voices, output.
That split lets one set of rules serve Linux, web and the later platforms.

### 3.3 The byte stream

- Audio commands and events: your own small writer/reader in `media/wire.blood`, as `system/wire.blood` does it (version byte
  first, little-endian, strings with length). A `Load` with `Source.Bytes` carries the bytes (up to 8 MiB) once.
  A source longer than the limit: check length in Blood before posting.
- Video: an element `bn/video`. **Send all props as ONE attribute** (`.with("video", .Fields(data()...))`). E's `set` is
  called "in no order among several" and has no end-of-batch call, so separate attributes cannot tell "new source and paused"
  apart from two changes. With one attribute the host compares with the previous struct and follows nsh's order.
  Command `"seek"` with fields `seconds`; it comes after the attributes of the same update, which nsh needs for
  "seek(0) + unpause in one turn".
- Events: `bn_element_tell` with names loadstart, load, progress, end, buffer, error. Check that two tells in one host turn
  (Buffer false then Load) both reach `draw` (they are separate events; unverified). Never call `bn_element_size`.

### 3.4 Linux host

`media/linux/media.blood`: `pub layer Desk(..): native.Outside needs { native.Outside, Backend }`, the pattern of
`work/desk.blood:465-474`: `send` takes `of == media.NAME` and passes others on; `opened` calls `bn_media_start()`
(registers `bn/video` with `bn_add_element`, before the first change buffer); `next` stays with `desktop.Alone`, which
already reads `bn_post`. Use: `provide { desktop.Alone, media.linux.Desk } { desktop.run_in(..) }`, and it stacks under
`system.run_in` the same way. The asset base is a field of the layer (there is none in the desktop package).

C files: `video.c` (the element class: GtkOverlay, Picture/Video, poster, MediaFile, timer), `sound.c` (dlopen, decode on a
worker thread, mixer), `player.c` (MediaFile per player), `gst.h` (hand-written declarations). Answers go to
`bn_post("media", 5, bytes, len)` from any thread; elements only on the main thread.
For tests read a sink name from an environment variable (for example `BN_AUDIO_SINK=fakesink sync=true`).

### 3.5 Web host

`media/web/media.js`: (a) `export function onMessage(app, name, text, bytes)` that decodes `media` posts and answers with
`app.send("media", bytes)`; the app passes it in `run()` options (get `app` from the `imports` function or the return of
`run`; check native.js:471-520). (b) the `bn/video` element class for the registry of "web: looks and own elements". Its
shape is not known yet; it needs: make, set(attr), command, removed, and "put back into the page" (to resume), tell.
Port JS:11361-11480, :11944-12248 almost line by line. `web/build.sh` copies only `web/js/*.js` (web/build.sh, `cp` line):
ship media.js yourself or ask for a hook. The strict policy printed there lacks `media-src`, so `default-src 'self'` governs
media: a `blob:`/`data:` source or another server needs `media-src` (and `connect-src` for fetched sounds).

## 4. Tests worth having

From nsh (file:line, input -> expected). CT = nsh:crates/nsh-core/src/core/tests/audio.rs; names verified, lines from grep.

- CT:277 load one source, play (.5,1), (1,2), (1,.5 from out-of-range 3.0/0.1), stop, drop -> log load, 3 plays, stop, unload.
- CT:297 equal bytes twice -> one load, named by format. CT:325 too long -> quota, then load + unload.
- CT:336 decoded budget of 16 MiB -> quota. CT:417 no engine -> unavailable. CT:423 event for a foreign id -> dropped.
- CT:493 open, resume, seek 3, drop -> log open,resume,seek,close; Load 10 s, Playing, Progress 3 s.
- CT:347, :514, :534 are permission tests (no counterpart found in our tree).
- AU:498 sniff table; AU:524 ranges, NaN refused; AU:535 nothing after close.
- SND:861 200 ms 44.1 kHz float stereo WAV without GStreamer -> 9600 frames. SND:874 cut at 250 ms. SND:885 not audio -> error.
- SND:891 unknown codec -> not-supported. SND:941 compressed decode. SND:956 rate 2 halves, 0.5 doubles.
- SND:969 overlap and end. SND:991 silence between plays is not a gap. SND:1000 MAX_VOICES+3 -> 32. SND:1014, :1047 never block.
- PL:559 element path stripped. NAT:1416 region: missing plug-in message gets the hint.
- nsh:examples/gallery/tests/audio.test.tsx:9 load .25 s, play .5; volume 2 -> RangeError. :20 equal bytes once; stop.
  :33 6 s -> quota (open, load, unload). :39 open at .8, "playing 60", seek(30), seek(1e30) refused, "ended at 60".
- nsh:crates/nsh-platform-web/tests/video/App.test.tsx:19 other prop change leaves an ended video at its end; :28 seek unpaused
  plays on; :35 seek paused does not; :43 taken out and put back plays on. (clip.mp4 is H.264: make a WebM.)
- nsh:crates/nsh-platform-macos/tests/host/Video.test.tsx:23 seek 0 and unpause in one turn plays the whole clip.
- nsh:crates/nsh-engine/tests/engine/rust_media.rs:235 load 5 s 1280x720, progress 1.5/5, buffering true, seek 0.

Where: the model with `test` blocks and fake events; video with `rig.knows(ElementKind { name: "bn/video", .. })`; C and JS in
a real run (Xvfb with fakesink; `web/checks` style in Chromium).

Attacks:
- Empty: source "", 0-byte sound, WAV with no samples, poster missing, `bn/video` without a registered class (empty box, one line).
- Huge: 8 MiB + 1; 65th sound; 17 MiB decoded; 10000 plays in one `on`; seek 1e300, NaN, -1; progress_ms 0 and negative;
  volume/rate NaN; a WAV header that lies about sizes (C parser: bound every read).
- Removed while open: video removed while loading, playing, in fullscreen controls; free while decoding; close while the 60 s
  timer runs; window closed with sounds playing; `end` then a late GStreamer callback (disconnect signals, weak refs).
- Change while open: new source every frame; source A, B, A; controls toggled while playing; pause before load.
- Right-to-left: a video with controls in an RTL app (GtkVideo's bar follows the widget direction, unverified); picture itself
  never mirrored; file names with RTL or non-ASCII characters and spaces or `#`, `?` as paths.

## 5. Order of work (each lands alone)

1. `media` package: types, `Audio` model, wire, limits, state machine, fake host in tests. No dependency. Includes sniff.
2. `media.linux` sounds: layer, dlopen, WAV reader, decode, mixer, fakesink tests. Depends on 1 only.
3. `media.js` sounds and players (Web Audio, `<audio>`). Depends on 1; web check with a generated WAV.
4. Linux players. Depends on 1-2.
5. Video model: `Video`, `video()`, events, seek, rig tests. Needs the E branch merged.
6. GTK `bn/video`. Needs element hosting in the GTK host.
7. Web `bn/video`. Needs the DOM registry.
8. A gallery page and docs; `asset:/` resolution if nobody has landed it.

Not possible or not verifiable here: hearing anything; real output devices, autoplay policy in a real browser with a person;
H.264/AAC (no gst-libav; a Playwright Chromium usually lacks them too, unverified); video rate and player rate on GTK
(nsh does not do them); Wayland leak workaround (needs a Wayland session, `checks/wayland.sh` may serve, unverified);
https with ranges (GTK/GStreamer does it through souphttpsrc, installed; no test server was tried); macOS/Windows/phones.

## Decisions for the builder

1. Package text says "mix, duck, stop others"; nsh has Default, Playback, MixWithOthers and ignores them here. Port nsh's three.
2. "Joined with the media session": the nsh files named show no automatic join; the app sets `MediaSession` itself. The only
   link is that web players report Playing/Paused caused by media keys. I suggest the same, with an example.
3. nsh:website/elements/video.md says End fires at each loop with repeat; the Linux and web code never fire it. Follow code.
4. Rate on Linux: parity (ignore and warn) or better (playbin with a rate seek). Parity first.
5. Players on GtkMediaFile (nsh) cannot be pointed at a null sink; `playbin` can, and could do rate. Try GtkMediaFile under
   Xvfb first; if it cannot run without a device, use playbin.
6. Paused on a player that was not playing: web sends it, Linux does not. Pick Linux's in the model (ignore it there).
7. nsh checks `audio`, `network` and file capabilities; decide whether our hosts check anything (I found no such check).
8. Where `asset:/` points on the desktop and web (nsh's web side maps it; ours passes the string to the page).
