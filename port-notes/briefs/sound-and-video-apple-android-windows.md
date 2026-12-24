# Building plan: sound and video, Apple, Android, Windows

Slug `sound-and-video-apple-android-windows`, wave 6, touches `media/`. Paths: `nsh:` is under `scratchpad/nsh/src/crates`;
other paths are our tree (`scratchpad/read`). `E:` is the worktree `scratchpad/wt/w-core-looks-texts-pictures-native-element`
(HEAD 193304c plus uncommitted work), not in the trunk. Nothing was compiled or run. "(unverified)" marks what I did not check.
Read `briefs/sound-and-video-linux-and-web.md` first: it has the shared rules (props, events, limits, states, sniffing, the
model). They are not repeated here.

Short names: AA = nsh:nsh-platform-apple/src/audio.rs, AM = same crate/media_session.rs, IV = nsh:nsh-platform-ios/src/video.rs,
WA = nsh:nsh-platform-windows/src/audio.rs, WM = same crate/media_session.rs, WV = same crate/native/video.rs,
J/ = nsh:nsh-platform-android/java/com/longbridge/nsh/.

## 0. Before any code

`landed.sh --wait w-sound-and-video-linux-and-web` (names as in landed.sh:2). In the read copy there is no `media/`, no video
kind and no audio package. Also needed: native elements (core) and element hosting in AppKit, UIKit, Android and Win32 (the
four "looks and own ..." packages). Sounds and players need none of that (posts only), so steps 1-6 below can start as soon
as `media` itself exists. Re-read `media/`'s final names and wire; everything in section 3 is a proposal built on the brief.

## 1. What exists on our side

Media session is partly done, against what the gap audit says:
- Model: `packages/appdata/media_session.blood` (metadata title/artist/album, playback stopped/playing/paused, actions
  play/pause/stop with `toggle`, `MediaSession.commands(is_available)`, `.pressed`). Ported from nsh, toggle rule matches.
- Desktop request and event: `system/ask.blood:105-107`, `system/event.blood:53-55`, `system/wire.blood:38,72`.
- Hosts: `system/host/linux_media.c` (MPRIS), `system/host/macos_media.m:45-73` (MPNowPlayingInfoCenter and remote
  commands; the `#else` at :71-73 is only the GNUstep build), `system/host/windows_media.c:49-82` (SMTC via interop).
  So **macOS and Windows need nothing for feature 4** (I did not compare them line by line with AM/WM).
- Missing: iOS and Android. `system` has no phone build (`system/package.blood` has Link sections for linux, macos,
  windows only). Web also has none, but web is not this package.

Building blocks:
- `native/post.blood`: `Post {of, bytes}`, `Cx.post`, `View.post(of)`, service `Outside`.
- `desktop/host/post.c:17` `bn_post(of, of_len, bytes, len)`, any thread, calls `bn_wake`. iOS compiles the same file
  (`mobile/ios/uikit_post.m`, `bn_wake` at uikit.m:82).
- iOS: an app can answer its own posts with a Blood layer: `mobile/run.blood:90-95` `step_in ... needs {Host, native.Outside}`.
- Android: posts go to Java. `mobile/android/run.blood:156` -> `AppView.post` (AppView.java:517-521) ->
  `PostListener.onPost(bytes)`; answer with `AppView.tell(of, bytes)` (:148, any thread). `setPostListener` :143.
- Gradle module builds `java/` only (`mobile/android/build.gradle`, minSdk 28, host manifest is empty). Robolectric checks:
  `mobile/android/checks/run.sh`, pom.xml:28-48.
- iOS sources are compiled from a list: `mobile/ios/app.sh:16-18` (`"$here"/*.m` and `-framework` flags) and
  `mobile/ios/example/project.yml:14-47`. There is no ffi Link key for phones in our packages.
- Apple on Linux: `scripts/check-gnustep.sh --types` type-checks `desktop/host/appkit*.m` and `system/host/macos*.m` only
  (:66-72) with `scripts/apple_declarations.h`. New media `.m` files must be added there; AVFoundation declarations are absent.
- Element C interface, E: `desktop/host/bn_element.h` (BnElementClass make/set/command/placed/focus/end, `bn_element_tell`,
  `bn_add_element`; "what begins with `bn/` is for this library"). Make returns GtkWidget, NSView/UIView, or a child HWND.

## 2. How nsh behaves

### 2.1 Sounds, Apple (macOS and iOS, one code)
- No AVFoundation: Load/Open fail unavailable "AVFoundation is not available" (AA:186). LoadUrl: not-supported "sounds are
  loaded from their bytes here" (AA:202).
- Decode: bytes to a temp file `nsh-sound-{pid}-{n}.{ext}` (AA:275; ext from the hint, AA:249: mp3; m4a for aac/mp4/x-m4a;
  aiff; caf; flac; else wav), AVAudioFile into a PCM buffer of at most `ceil(max_duration*rate)` frames; truncated if the
  file is longer; bytes = frames*channels*4; empty: "the sound is empty" (AA:306); failures are decode.
- Loads run on a global user-initiated queue; play/stop/unload on serial queue "nsh.audio.sounds" (AA:79). Unload during a
  decode drops the result.
- Voices: one AVAudioPlayerNode + AVAudioUnitVarispeed each (rate changes pitch). Reuse a free one, else new up to 32, else
  stop the oldest (AA:474); the stopped voice's late completion is ignored (test AA:1282).
- When a voice's format changes, call `disconnectNodeOutput:` on the varispeed first, else exception -10868 ends the app
  (AA:636-641). If the engine stopped by itself, stop all voices and start it again.
- Engine made with the first decode; stopped 2 s after the last voice (AA:65, :562).
- iOS session: set Ambient once, only if the category is SoloAmbient (AA:651-679). Never change another category.

### 2.2 Players, Apple
- AVPlayer made at first preload/resume (AA:793). Volume set, automaticallyWaitsToMinimizeStalling; end notification and a
  periodic observer every 250 ms (CMTime scale 600, AA:706).
- Load: poll each 100 ms, 600 attempts, then network "the audio did not load within a minute" (AA:1097-1100). Item failed:
  network if scheme starts "http", else decode, message of the error or "the audio failed to load" (AA:884).
- Ready: Load{duration or none}, then start if play is wanted.
- Start uses `playImmediatelyAtRate` (AA:961) and reports Playing at once. Pause reports Paused only if it was playing.
- The system pauses by itself (headphones pulled, a call): `follow` (AA:910-960) sees timeControlStatus 0 and rate 0 while
  playing and not at the end: report Paused and remember it; if the system resumes, set the asked rate and report Playing.
  Buffering = timeControlStatus 1.
- End: looped (AA:971) seeks 0 and starts (so Playing is reported again); else Progress{duration} then Ended.
- Resume after a failure retries from nothing; at the end it seeks 0. Seek is exact (tolerance zero) and reports Progress
  clamped to the duration. Set: volume always, rate only while playing. A failure is reported once (AA:783).
- Source (AA:1115): `asset:/` against the asset base; contains "://" -> URL; else file path; unresolved: not-supported
  "{src}: cannot resolve the source" (AA:773).
- Background: nsh:../docs/dev/audio-design.md:304 says a player pauses on `UIApplication.didEnterBackground`. AA has no such
  observer (grep). Under Ambient the system silences the app anyway and `follow` reports it (unverified on a device).

### 2.3 Video, iOS (IV) and macOS (nsh:nsh-platform-macos/src/native.rs)
- AVPlayerLayer without controls; with `controls` an AVPlayerViewController as child controller (iOS, IV:563) or
  AVPlayerView with inline controls (macOS). Switching `controls` moves the same player. macOS without controls: the view's
  hitTest returns nil, so presses reach the node; with controls it takes the mouse (module doc, native.rs:1-30).
- AVFoundation and AVKit are loaded at first use (IV:70-85). macOS makes the player one frame later and queues props and
  commands meanwhile (native.rs ~444-515, unverified lines).
- Order on a new source (IV:451-540): close; empty: nothing; unresolved: error "{source}: cannot resolve the video's
  location" (IV:464); else LoadStart, end observer, poll every 100 ms up to 300 times (30 s, IV:716-718).
- Ready: Load{duration, width, height = presentationSize}; failed: error = localizedDescription or "the video failed to
  load". Buffer = timeControlStatus 1 and not failed; also true on the stalled notification.
- Progress {currentTime >= 0, duration}; duration is NaN for live on iOS and 0 on Windows. Use 0 in our port.
- `paused` acts only when it changed or the source was reopened; rate is set when toggled, or when rate changed while the
  player rate is not 0 (IV:364-371). paused false after the end seeks 0 (IV:334).
- End: event; with repeat seek 0 and play (End each loop). Seek: exact; if ended and not paused, play (IV:677-685).
- Fit: cover AspectFill, stretch Resize, everything else (contain, center, scale-down) ResizeAspect (IV:375-379).
- Poster: layer under the video, removed when loaded (IV:413-450). Volume, muted, default rate where the selector exists.
- Removal: keep the last frame for the removal animation (macOS; iOS unverified).

### 2.4 Phone session, iOS
- Categories (IV:95-110): Default: none. Playback: category Playback, mode SpokenAudio, options 0. MixWithOthers: same with
  option 1 (mix).
- Counted per playing video (IV:128-182): any Playback wins, else Mix. When the first starts, remember category/mode/options,
  set them, setActive YES. When none plays, restore and setActive NO with option 1 (notify others).
- "Playing" = not paused, not ended, rate != 0 (IV:386-398). A video paused by the system controls releases it.
- Background: AVPlayer `audiovisualBackgroundPlaybackPolicy` 1 (automatic) for Default, 3 (continues) for Playback and Mix,
  applied on every configure (IV:340-350). The app must also declare `UIBackgroundModes` `audio` in Info.plist.
- Headphones pulled: AVPlayer pauses itself; no route observer in nsh (grep). Screen stays on: nsh sets nothing on iOS
  (no idleTimer use); AVPlayer's own default does it for video (platform fact, unverified).

### 2.5 Android sounds and players (J/Audio.java)
- SoundPool: usage MEDIA, content SONIFICATION, 32 streams (:46, :220). Files in `cacheDir/nsh-audio`, one worker thread
  (:62, :298). Duration and format from MediaExtractor (defaults 44100 Hz, 2 channels); bytes = ms*rate/1000*channels*2.
  Too long: report loaded+truncated and do not load it. Errors: "not audio the platform decodes: {hint}" (:256), "the sound
  did not load" (:338), "the sound did not decode ({status})" (:417). `pool.play(id, v, v, priority 1, loop 0, rate)` :429,
  rate clamped 0.5-2, keep at most 32 stream ids.
- loadUrl accepts only `content://media/` (:67, :350-390): quota-exceeded "`url` is more than N bytes: a sound is at most N"
  (:369), SecurityException not-allowed.
- Player: MediaPlayer, usage MEDIA, content MUSIC. Prepared: apply volume/loop, Load (no duration if live), pending seek,
  start if wanted. Completion (not when looped): Progress at duration, Ended, abandon focus. Seek SEEK_CLOSEST (:708);
  seek-complete reports Progress. Error "media error w (e)" (:605): network for http(s), else decode, once.
- Rate only while playing (`setPlaybackParams` starts a stopped player, :628-632). Start at the end seeks 0; asks focus;
  reports Playing. Pause reports Paused if playing or play was wanted. Progress every 250 ms (:48).
- Focus (:745-780): AUDIOFOCUS_GAIN, will-pause-when-ducked. GAIN: restart if focus paused it. LOSS: pause. Transient:
  pause, keep the request, restart on gain.
- Headphones: J/NoisyAudio.java:37-42 registers ACTION_AUDIO_BECOMING_NOISY only while something is heard (player playing and
  volume > 0); RECEIVER_NOT_EXPORTED on SDK >= 33; application context; a late broadcast is ignored. It pauses.
- No pause on background in Audio.java or NshView.java:1721-1735: the design doc's "pauses in background" is not in the code.
- `release()` (:163) when the engine goes.

### 2.6 Android video (J/VideoBox.java)
- TextureView + poster ImageView; `controls` adds a MediaController (:109; tap shows/hides). Its start/pause changes
  playback without telling the app.
- LoadStart before setDataSource; prepareAsync (:124-190). Prepared: if paused `seekTo(0)` so the first frame shows (:137);
  Load{duration s, width, height}, then apply. Error: release, "media error {what} ({extra})" (:181). Buffer from
  MEDIA_INFO_BUFFERING_START/END (:166).
- Completion (:148-163): without repeat: ended, last progress at duration, End. With repeat: seekTo 0 and start, End each loop.
- apply (:201): volume = muted ? 0 : clamped; speed only while playing; progress each interval (at least 16 ms) while not
  paused and not ended. seek (:243): SEEK_CLOSEST; if ended and not paused, start.
- fit (:248): cover, contain, stretch by a TextureView matrix; center and scale-down as contain. Poster until the first frame
  (`onSurfaceTextureUpdated` :489). Surface destroyed: `setSurface(null)` (:479).
- Screen on: `setKeepScreenOn(window visible && prepared && videoWidth > 0 && isPlaying)` (:352-372).
- Headphones: pauses while heard (playing, not muted, volume > 0); stays paused until the `paused` prop changes.
- Focus only for session Playback while playing (:378-420): AUDIOFOCUS_GAIN_TRANSIENT, speech content (:347),
  will-pause-when-ducked. GAIN: resume if the app's paused is false. LOSS: pause and count as paused. Transient: pause.
  Changing the session reopens the source and drops focus.
- A node deleted but still animating out: `silence()` (:436) pauses, mutes, sends no more events; `destroy()` (:454) releases.
- Sources: non `asset:/` -> `setDataSource(context, Uri)`; assets from dev server, folder, or APK `openFd`; compressed APK
  assets are copied to `cacheDir/nsh-media/` (NshView.java ~1916-1960, unverified lines).

### 2.7 Lock screen on phones
iOS (AM, shared with macOS; ours already has the macOS half in macos_media.m: reuse its logic):
- Active = metadata or playback != stopped or any action. Commands play, pause, stop, togglePlayPause; toggle enabled when
  play or pause. Info: title, artist, album, rate 1.0 playing else 0.0.
- iOS only (AM:420-501): when state is Playing: if category is SoloAmbient or Ambient set Playback, setActive YES;
  beginReceivingRemoteControlEvents. When inactive: endReceiving; if we set it and it is still Playback: setActive NO option 1
  and set Ambient.
Android (J/MediaSessions.java, J/MediaSessionModel.java):
- MediaSession tag "nsh", callbacks play/pause/stop, sessionActivity = launch intent (:164). Actions PLAY, PAUSE, STOP, plus
  PLAY_PAUSE if both (:131). State speed 1.0 playing else 0, position unknown.
- Notification when title != null or state != stopped: channel "com.longbridge.nsh.media" (:39) name "Playback",
  IMPORTANCE_LOW (:179), no badge/sound/vibration; id 2 (:41); MediaStyle with compact actions (0) or (0,1); public,
  CATEGORY_TRANSPORT, ongoing while playing; title falls back to the app label, then "Playback"; subtitle "artist · album"
  (U+00B7). Buttons: playing: pause (else play); otherwise play (else pause); then stop.
- Icons 24 dp white drawn in code: play (8,5)(8,19)(19,12); pause rects (6,5,10,19) (14,5,18,19); stop rect (6,6,18,18).
- Button broadcasts go to a receiver registered RECEIVER_NOT_EXPORTED (:249). No foreground service, so nothing keeps the
  process alive. POST_NOTIFICATIONS on 33+ is not asked by this class (media notifications are exempt, unverified).

### 2.8 Windows sounds and players (WA)
- One XAudio2 engine per window, made at first play, category GameEffects (WA:515), max frequency ratio 4 (WA:90). A source
  voice per format: idle of same format, else remake an idle one, else new up to 32 (WA:609), else halt the oldest. Idle =
  BuffersQueued == 0 (WA:210). An output failure shuts the engine down; the next play makes a new one. Failure = silence.
- Decode on one thread "nsh-audio-decode" (WA:316), COM multithreaded: SHCreateMemStream (WA:392) + IMFSourceReader, stream
  attribute origin name "sound.{ext}" (WA:400), float32, at most 2 channels; "the sound is empty" (WA:474); decode errors
  "the sound cannot be decoded". Without Media Foundation: "Media Foundation is not available" (WA:386).
- Players: IMFMediaEngine with AUDIOONLY (WA:1084). Its events are posted to the UI thread with a serial number so a closed
  player's events are dropped. Progress every 250 ms. SetLoop for looped. Errors (WA:1046-1051): 1 "Loading was aborted.",
  2 "A network error stopped the download.", 3 "The audio cannot be decoded.", 4 "The source cannot be played (unsupported
  format, or not found).", 5 "The audio is encrypted.", else "The audio cannot be played.", plus " (0x%08X)" of the HRESULT.
  http source -> network, else decode. Ended when looped: seek 0 and play (WA:885). Resume at end seeks 0.
- A build without the media feature answers not-supported (nsh audio_off.rs).

### 2.9 Windows video (WV)
- Frame-server mode: DXGI device manager; engine attributes manager, callback, output BGRA (WV:1349-1380). At each display
  frame `OnVideoStreamTick` (WV:512), then `TransferVideoFrame` (WV:584) into a texture that Direct2D draws, so clipping,
  corners, opacity, transforms and views on top work. Keeps asking frames 3 s after a change (WV:109).
- open (WV:282-335): no asset folder: "{source}: no asset directory to resolve it from"; engine failure: "cannot play videos:
  {message}". close (WV:336-350): take the engine out of the cell BEFORE `Shutdown`, which pumps messages (nsh issue 3758).
  Close keeps the last frame (removal animation), a new open clears it.
- fit (WV:1161): stretch, cover, contain, center (no scaling), scale-down (at most 1); natural 0 -> the box.
- rate: not finite or <= 0 -> 1.0 with one warning; set only when changed or reopened (WV:1214-1237).
- seek ignores non-finite, clamps at 0; if ended and playing, play. Progress at max(16 ms, interval) from the frame tick
  (WV:526-532). Load duration finite else 0.
- Own control bar (`controls`, WV:94-106, :676-830, :1016-1052): height 40; buttons 40; scrubber gaps 8 left, 10 right; time gap
  4; minimum scrubber 16; hit padding 8. Background black alpha 140; white glyphs; track 4 pt, radius 2, white alpha 90; knob
  radius 6, 7 while dragged. Pause = two 3.5x14 bars at dx -5 and +2; play triangle (-5,-8)(8,0)(-5,8). Speaker polygon
  (-7.5,-2.5)(-4,-2.5)(0,-6)(0,6)(-4,2.5)(-7.5,2.5); muted: X from (2.5,-3) to (7.5,3), width 1.6; else two arcs
  (2.5,±2.8,r3.5) and (5,±5.2,r6.5), width 1.5. Time "m:ss / m:ss" or "h:mm:ss", Segoe UI 12, slot sized by "88:88 / 88:88".
- Bar shown if controls and w >= 64 and h >= 40. Play (0..40); mute (w-40..w) if w >= 80; time if it fits; scrubber from 48.
  Width 200 with time 104: scrubber 48..152, mute 160..200. Width 100: play and mute. 64: play only.
- Only the bar takes presses; elsewhere they reach the view. Hand cursor on buttons and scrubber. Play on an ended video
  seeks 0. Press or drag on the scrubber seeks. The mute button's choice survives other prop changes; reset by a new source
  or a changed `muted`; ignored after failure. The bar is not mirrored for right-to-left.

## 3. Form in our library

Follow the linux/web brief: package `media` is pure (types, `Audio` model, wire); audio goes over `Post.of == "media"`; video
is element `bn/video` with ONE attribute "video" (a `Fields` of all props), command "seek" {seconds}, tells loadstart, load,
progress, end, buffer, error. Nothing here needs a core or bn_wire change. Do not change shared names; add only.

Packages under `media/`:
- `media/host/media_wire.h` (ask the linux builder to make it, else move it there): one C reader/writer of the media posts for
  linux, apple and windows.
- `media/apple/` (package `media.apple`): `media.blood` with `pub layer Desk needs {native.Outside, ...}` as `media.linux`
  has, passing other posts on; `sound.m`, `player.m`, `video.m` (`BnElementClass{.name = "bn/video"}` with `#if
  TARGET_OS_IPHONE` for UIView vs NSView), `session.m` (iOS lock screen). ffi macos: c_flags `-fobjc-arc`, frameworks
  AVFoundation, AVKit, CoreMedia, QuartzCore, AppKit. On macOS stack it as the linux layer: `provide {desktop.Alone,
  media.apple.Desk}`, also under `system.run_in`. On iOS: `provide {media.apple.Desk} { mobile.step_in(..) }` in the app's
  `bn_app_step` export; its `next` must give `mobile.next_post()` as `mobile.Alone` does (mobile/host.blood:48-63). Add the `.m` files and frameworks to app.sh and project.yml.
- `media/windows/` (package `media.windows`): same layer; `sound.c`, `player.c`, `video.c`; link ole32, mfplat, mfreadwrite,
  mfuuid, d3d11; XAudio2 by `LoadLibrary("xaudio2_9.dll")` then `xaudio2_8` (mingw ships only libxaudio2_8.a). Copy c_flags of
  `desktop/package.blood`. `mfmediaengine.h` is not in this mingw: declare IMFMediaEngine, its class factory, notify and GUIDs
  by hand, as `windows_media.c:49-55` does for WinRT. C COM with `COBJMACROS`.
- `media/android/java/blood/media/`: `Media implements blood.host.PostListener` (decodes `media` posts, answers
  `view.tell("media", bytes)`), `Sounds`, `Players`, `VideoElement`, `Noisy`, `Lock`; a `public static void
  install(AppView)` that calls `setPostListener("media", ..)` and registers `bn/video` with the element API of "android:
  looks and own views" (its brief suggests `AppView.register(name, Component.Factory)`, unconfirmed). Gradle source dir
  like blood-host.

Lock screen on phones (desktop keeps `system.ask(.Media{..})`; do not duplicate it): add to the media wire a command
`Session {metadata: Option<appdata.MediaMetadata>, playback: appdata.Playback, actions: appdata.MediaActions}` and an event
`Pressed(appdata.MediaAction)`, and in `media` a helper that sends what `appdata.MediaSession.commands(true)` yields. The
`media` package then depends on `appdata`. Byte codes for playback and action: as `system/wire.blood` and macos_media.m
(0 play, 1 pause, 2 stop; playback 1 playing, 2 paused).

Where rules live: ids, limits, clamping and player state stay in the Blood model. Hosts only decode, play, report. A host
must report facts (loaded with bytes and truncated) and let the model refuse, not refuse itself, except LoadUrl's byte cap.

Choices to take over from nsh, in our terms: Default session on phones changes nothing for video; Ambient-if-SoloAmbient for
sounds on iOS; Playback/Mix as in 2.4; Android focus and noisy rules as 2.5/2.6 (they differ between player and video on
purpose); live duration 0 for video, none for players.

Screen reader and keyboard: give `bn/video` a `label`. Android MediaController and AVKit bring their own controls; the
Windows bar is drawn and nsh gives it no keyboard or accessibility (unverified): state that, or add Space on focus.

## 4. Tests worth having

nsh's own (input -> expected):
- AA:1160 extension by media type and name. AA:1170 only SoloAmbient is changed. AA:1242 idle stop waits for the last voice,
  a new play cancels it. AA:1282 stolen voice's completion ignored. AA:1307 system pause reported. AA:1432 one voice, other channel count.
- AM:540 toggle by state and handlers. AM:572 macOS state map. AM:592 info dictionary 3 keys, rate 1.0.
- WA:1149 250 ms mono 8 kHz float WAV decodes, duration within 20 ms (may skip when MF is missing). WA:1181 click.MP3 -> mp3,
  x.m4a?v=2 -> m4a, data:audio/mpeg, data:audio/wav, "click" -> none.
- WV:1497 clock 0 -> "0:00", 5.9 -> "0:05", 75 -> "1:15", 3725 -> "1:02:05", NaN -> "0:00". WV:1507 1920x1080 contain in
  320x320 -> h 180 y 70; 100x50 center in 400x200 -> (150,75,100,50); 800x400 center -> (-200,-100,800,400).
  WV:1561 error words. WV:1601 bar layout widths. WV:1718 hit and cursor. WV:1747 mute survives. WV:1861 open clears frame,
  close keeps. WV:1897 bar pause survives an unrelated update. WV:1925/1938 rate. WV:2082 seek non-finite ignored.
- IV:815 (ignored by default) a video out of data reports buffering.
- WM:216 status map. WM:250 update and reset on clear.
- nsh:nsh-platform-android/tests/java/com/longbridge/nsh/MediaSessionModelTest.java (81 lines): idle at start; repeated set is
  no change; handlers without metadata: active, no notification; unknown action refused; paused shows play+stop; playing
  pause+stop; playing with only play keeps play; subtitle "John Coltrane · Blue Train (Remastered)"; artist only; clearing
  metadata while playing stays active.
- nsh:nsh-platform-macos/tests/host/Video.test.tsx:23 seek(0) and unpause in one turn plays the whole clip (our order:
  attributes before command).

Ours: Robolectric drives `Media.onPost` with bytes made by the Blood writer and reads the `tell` bytes (shadows for
MediaPlayer, SoundPool, AudioManager focus, the noisy broadcast, notification manager); WV's pure functions as C checks;
apple sources through check-gnustep --types.

Attacks: empty source, 0 bytes, WAV without samples, 8 MiB+1, 65th sound, 10000 plays in one `on`, seek NaN/-1/1e300,
interval 0; close or remove while loading, decoding, playing, focus pending, controls shown, inside the element's own event
(WV's Shutdown re-entry); app stopped with sounds playing and the Activity recreated on rotation (players and receiver must
be released, no leaked MediaSession notification); two videos with different sessions ending in either order (session
restored to the first value); window of 0x0; right-to-left app with Windows controls (not mirrored) and RTL or non-ASCII
file names with spaces, `#`, `?` (Windows wide paths, `NSURL` file path, Uri).

## 5. Order of work (each lands alone)

1. Android sounds and players: `media/android` Java, Robolectric tests. Most checkable.
2. Android focus, noisy, and the lock screen (`Session`/`Pressed` in the wire, MediaSession, notification).
3. Windows sounds: XAudio2 + SourceReader, check under Wine (`scripts/win32-check` needs mingw and wine).
4. Windows players (hand-declared IMFMediaEngine). Wine support unverified.
5. Apple sounds and players (`media.apple`), macOS and iOS; type-check only.
6. iOS lock screen and session.
7. Android `bn/video` (after the Android element host).
8. Apple `bn/video` (after both element hosts), with iOS session/background.
9. Windows `bn/video` (after the Win32 element host); hardest: pure functions and bar first, frame server last.

Not verifiable on Linux: anything Apple at run time (AVFoundation is absent even in GNUstep; `#ifndef GNUSTEP` code is only
type-checked, so write the declarations carefully and list it for scripts/first-mac.sh); real audio output; Android on a
device or emulator (Robolectric checks calls, not playback); Windows video (DXGI manager + IMFMediaEngine under Wine,
unverified, expect none); SMTC; lock screens. Say this in the report.

## 6. Decisions and contradictions

1. Android registration: our README says an app needs no Java of its own (mobile/android/README.md:21); `setPostListener`
   needs a Java call. Either the app adds `Media.install(view)`, or blood-host gets a hook that finds it (outside `media/`).
2. Windows video: the landed element host may offer only child HWNDs (E:bn_element.h). Frame-server drawing needs a drawn
   element (the windows looks brief, section 3.7, proposes one). With a child HWND, corners, opacity and views on top fail,
   which the package text lists as shared behaviour. Settle with that builder before step 9; `bn_element_parent` is all you
   get today.
3. Pause in the background: design doc says yes on phones, code does it on neither (2.2, 2.5). Suggest follow code.
4. End with repeat: iOS and Android send End each loop, Linux and web never (linux/web brief, decision 3). Pick one for all
   in the model; suggest never, and then drop the loop End here.
5. Fit center/scale-down: Apple and Android draw contain; Windows honors them. Suggest honor where cheap (Android matrix),
   document Apple.
6. iOS lock screen and video sessions both write AVAudioSession; nsh leaves them independent (AM restores only if the
   category is still Playback). Keep that guard.
7. Android has no foreground service, so "background sound when declared" means: not paused by us; the system may stop the
   process. nsh declares nothing for Android video in the background (unverified for VideoBox on window hidden).
