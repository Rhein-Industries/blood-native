# Apps on Android

A `native` app runs on Android from the same `draw` and `on` as on a desktop. The app is a library that
an Android view calls; the view makes Android's own widgets of what the app declares. `example/` is a
whole app: a list of things to do. `services/` is another, with a button for everything below that an app can ask of
Android.

**The floor is Android 9 (API 28) on arm64.** Blood compiles for no other Android: its one target there is
`aarch64-unknown-linux-android28`. 32-bit devices cannot run it, and neither can emulators on computers with
an Intel or AMD processor; those on Macs with Apple's chips are arm64.

**Nobody has run this on a device yet.** See "What was tried" below.

## An app

Take the five exports at the end of `example/main.blood` over as they are, with your own `State`, `Msg`,
`draw` and `on`. The app's `package.blood` has to allow their names:

    deps: [Dep { name: "native" }, Dep { name: "android", allow_ffi: true }]
    ffi: Ffi { symbols: ["bn_*", "JNI_OnLoad"] }

The Java half is a Gradle module, `blood-host`. An app needs no Java of its own: its manifest names
`blood.host.AppActivity` and the library, as in `example/AndroidManifest.xml`. With the Android SDK, and
the NDK in `ANDROID_NDK_HOME`:

    gradle :example:assembleDebug

An app that is there already puts a `blood.host.AppView` into any of its layouts:

```java
AppView view = new AppView(context, NativeProgram.load(context, "example", null));
```

## Files

Android gives each app a folder for its data and one that it empties when it runs short of room. The host
puts both into the environment before the app starts, so `appdata` finds them:

    let dirs = appdata.AppDirs.of("todo", .Android)
    if dirs is .Some(d) { let kept = appdata.StorageFile.open(d.data) }

`XDG_DATA_HOME` and `HOME` name the first, `XDG_CACHE_HOME` and `TMPDIR` the second.
`NativeProgram.setFolders` puts others in their place.

Android ends an app that nobody sees without asking. The moment to save is when it goes out of sight:
`v.on_change("life", v.env().life(), .Save)`.

`on` only changes the state. What has to be written is written after `step`, with `android.tend`:
`example/main.blood` keeps its list that way. `android.save` is for something else: for what the user is in
the middle of when Android ends the app to get memory, and brings it back later. It holds up to 500,000 bytes; the log
says when an app gives more, and nothing is kept then.

## What the app prints, and bugs

    adb logcat -s blood

shows what the app prints: the standard output as information, the standard error as warnings.

A trap, such as an index that is too large, ends neither the process nor the app. The app goes on as it was
before the event that led to it, and hears of it: `v.on_failure { why => Msg.Sorry(why) }`. The message goes into
the log, and to the listener of the view for your reports (`AppView.setTrapListener`). That takes a copy of the
state for each event; for a very large state turn it off:

    android.start<State, Msg>(State {}, recovers: false)

An app that fails four times without anything going well in between is over, and so is one that does not
recover: `step` returns `android.OVER` then. Skip what you do behind it, as the example does. Its last picture stays, and `AppView.show` starts another program in its place. `AppActivity` shows the
message and a button that starts the app anew; override `onTrap` for a page of your own.

## The whole screen

An app gets the part of the screen that no bar, camera or keyboard covers, on a background in the color of
its page. To draw on all of it from the first picture on:

    android.start<State, Msg>(State {}, behind_bars: true)

`android.behind_bars(mut cx, true)` goes over to it later, for a page with a map or a picture. Then
`v.env().insets` says how much is covered on each side, and by the keyboard. In the manifest the same is
`<meta-data android:name="blood.host.behind_bars" android:value="true" />`.

## Fingers

A finger that has gone some way (Android's own distance for that) goes to the first node, from the inside
out, that can do something with that way: scroll, or take the pointer. A list on a sheet scrolls until it is
at its top, and then the finger moves the sheet; when the finger comes back, so does the list. What asks
for a gesture with `v.on_pan`, `v.on_pinch` or `v.on_long_press` leaves the finger to the others until the core
has seen that it is one: a row with `way: .Left` lets the list around it scroll up and down.

A node with `native.WANTS_POINTER` has fingers for itself. One that has nothing in it that scrolls gets them at
once: a slider, or a page to draw on. With `v.leave_ways(id, .Vertical)` it leaves those that go up or down to
what scrolls around it. A thing that is picked up after a rest, as `base.sortable` has them, leaves all ways until
then.

Of several fingers on one list the last one moves it. When that is lifted, the one before goes on.

## Keys

A field of Android's takes the keys that it edits with before the app hears of them. A box that wants some of them
first says so: `v.capture_keys(["Enter"]) { move k => Msg.Send }` in a chat sends with Enter in a field of several lines, and
Shift and Enter still break the line. That is for real keyboards; one on the screen types a line break without a
key. An input method that is composing keeps its keys, and nothing of a password comes.

`v.type_into("find")` sends letters of a real keyboard to a field from anywhere on the page.

## Languages and the time

`v.locale()` is the user's language, with what they set apart from it: `de-AT-u-hc-h12` for somebody in
Austria who wants 12 hours. `i18n.Settings.parse` and the date components of `base` read all of that.
`v.regional()` has the other languages and the time zone, such as `Europe/Vienna`. The app is drawn anew when any
of it changes. `TZ` in the environment names the zone that was set when the app started.

## Asking the system for things

The package `system` works here as on a desktop: `system.ask` in `on`, `system.listen` in `draw`. The app's package
depends on it with `allow_ffi: true`, and that is all. Android's own pages do the picking, so the app needs no permission
to read files.

| `system.Ask` | On Android |
|---|---|
| `Alert` | A message box, with a line of text to fill in if it has an `input`. With `sheet`, or more than three buttons, they stand below each other. |
| `Pictures` | Android's page for photos, or the one for files where there is none. Upright, scaled and as JPEG unless you keep the format. |
| `Files`, `.Open` | The page for files. The app gets copies, a folder with all that is in it. |
| `Files`, `.Save` | The user picks a place, and the app gets a path of its own. Each time it has written a file there, that goes on to the place, until the app's process ends. If that fails later, the app hears `Failed` with the same tag. |
| `Files`, `.OpenPath` | Opens a file of the app in another app. |
| `Share` | The share sheet. `ShareEnded.with` is the package of the app that was chosen. |
| `OpenUrl` | `Failed` as `.Missing` if no app takes it. |
| `Clipboard`, `CopyFiles`, `CopyData`, `PasteData` | Text with HTML, pictures, files and data. Only the app in front may read, and Android tells the user of it. |
| `Notify`, `Withdraw`, `WithdrawAll`, `MayNotify` | Notifications, also for later with `at`. A `sound` is a file in `res/raw`. |
| `Badge` | Android has no number on an icon. Some launchers show it with the notifications that come after. |
| `KeepAwake`, `LetSleep` | The screen stays on. |
| `ShowWindow` | Goes behind the other apps. No app can come to the front by itself. |
| `Perform` | `Cut`, `Copy`, `Paste` and `SelectAll`, for whatever has the focus. |

Everything else is answered with `Failed` as `.Unavailable`. Copies lie in the app's cache for a week, unless Android
needs the room before: move what is to stay. Only files in the app's own folders go out to other apps.

An answer also comes when Android has ended the app while the user was on another page, such as the camera's. Then the
app starts anew with what `save` gave, and hears it there.

What the manifest has to say (`services/AndroidManifest.xml` has most of it):

- **Links of your own** (`notes://today`) and **App Links** to your web site: an `intent-filter` for each. They come as
  `Event.Link`. For App Links the site has to have `/.well-known/assetlinks.json`.
- **Files that open with the app, and what others share to it**: a filter with their types. Each file comes as
  `Event.Open`, with a copy, and a text as `Event.Shared`. What the filter does not name is left out.
- `android:launchMode="singleTask"` with either of these, so that they come to the app that runs.
- **Notifications**: the permission `POST_NOTIFICATIONS`, and `RECEIVE_BOOT_COMPLETED` if those for later are to
  come after the device was off, too. They come about when they should; with `SCHEDULE_EXACT_ALARM` to the minute.
  `<meta-data android:name="blood.host.notice_icon" android:resource="@drawable/…" />` in the application names the small
  picture, of which Android shows only the shape.
- **The network** in `env().network`: the permission `ACCESS_NETWORK_STATE`.

Presses on notifications that other code has shown, such as Firebase's, come as `Event.Pushed`, with what the server
sent as JSON.

An activity of your own around an `AppView` hands over its intents: `view.receive(getIntent())` when it is made for the
first time, and each that comes to `onNewIntent`. For the rest it has nothing to do.

## What only Android has

`android.ask` and `android.listen` work in the same way, for permissions, other activities and broadcasts:

```blood
.Record => android.ask(mut cx, .Permissions { tag: "microphone", names: ["android.permission.RECORD_AUDIO"] })
.Phone(.Permissions { tag: "microphone", states }) => s.may_record = states[0] == .Granted

.Photo => android.ask(mut cx, .Start {
    tag: "photo", intent: android.Intent { action: "android.media.action.IMAGE_CAPTURE" }, writes: .Some("photo.jpg")
})
.Phone(.Returned { tag: "photo", files, .. }) => if !files.is_empty() { s.photo = files[0].clone() }

.Watch => android.ask(mut cx, .Hear { tag: "battery", actions: ["android.intent.action.BATTERY_CHANGED"] })
.Phone(.Heard { tag: "battery", intent }) => if intent.extra("level") is .Some(.Int(n)) { s.level = n }
```

Permissions need a `<uses-permission>` in the manifest, and from Android 11 on activities of other apps an entry in
`<queries>`; the camera has one already. `ask.blood` says the rest.

`android.reads(mut cx, .Rtl)` turns the whole app to read from the right, together with the fields and switches that
Android draws, for an app in Arabic on a phone whose language is English.

## Code of your own

**In C**, which calls Java by JNI. `android.java()` gives the `JNIEnv`, the application's `Context` and the activity
that shows the app, and `android.view(id)` the `View` of a node to point at. `android.listener` makes an object with
the interfaces that you name; the app hears what Java calls on it as `Event.Called`. `services/java.c` shows Android's
calendar and a menu beside a button with them. The calls go behind `android.step`, not into `on`. Copy
`host/bn_android.h` to your C if it wants to ask for these itself. Blood's own package `jni` can only be used inside of
Blood's repository so far.

From any thread, `android.tell` sends the app a message in Blood, and `bn_android_post` words in C.

**In Java**, in the Gradle project of the app: see the next section.

## Words between Java and the app

For what the host has no word for, such as a sensor. The app sends with `cx.post("weather", bytes)` and hears with
`v.post("weather")`; Java has `setPostListener("weather", …)` and `tell("weather", bytes)` on the view, the last
from any thread.

## What was tried

`checks/run.sh` runs the host against the code of Android 9 and Android 16 on a desktop computer, through
Robolectric, with real apps behind it: fingers on the scroll area, the sheet, the menus and the rich editor of
`base`, input methods, keys, files, traps, screen readers. Nothing else in this repository
starts it: whoever changes the wire format or this folder has to.

`checks/arm.sh` compiles the library for arm64 and has the runtime of Android 9 itself, out of Google's own image and on
an emulated processor, load it and run the same apps: files, traps, the log. It has no screen, so no view is made there.

`gradle :example:assembleDebug` and `assembleRelease` made packages with the NDK r27c and Android 16's SDK. Nobody has
installed one yet.

One of them asks for everything that `system` and `android` do, with an app beside it that has files, and the
answers of Android's pages, notifications, alarms and intents that Robolectric plays. The pages for photos and files, the
share sheet, a camera, real notifications, App Links and the clipboard of another app were never seen.

What such a run cannot show: the look of real fonts and shadows on a graphics chip, how fast it is on a phone,
real keyboards on the screen and TalkBack's voice.
