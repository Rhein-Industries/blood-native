# The iOS host

`native` apps on iPhone and iPad, shown with UIKit. The app is a static library that Blood builds,
and the Objective-C in this folder is the app around it.

> **This has never run on iOS.** It was written without a Mac. The Objective-C has been compiled
> against declarations made from Apple's documentation, and has run on Linux against a small imitation
> of UIKit written for that purpose. Nothing here has met the real UIKit, and the project and the
> scripts have never been used. The library side runs in tests on Linux (see [Tests](#tests)), and
> Blood compiles the example for `ios-arm64` there, but nobody has linked the two. Expect to fix
> something on the first day, and please report what you find.

You need a Mac with Apple's chip, Xcode with the iOS 17 SDK or newer, and Blood 0.0.20.

## Try the example

With [XcodeGen](https://github.com/yonaskolb/XcodeGen) (`brew install xcodegen`):

```sh
cd mobile/ios/example
xcodegen
open Shopping.xcodeproj
```

Choose a simulator and run. For a device, choose your team under *Signing & Capabilities* first.
From a terminal the same project builds with

```sh
xcodebuild -project Shopping.xcodeproj -scheme Shopping -destination 'generic/platform=iOS Simulator' build
```

Without any project, `app.sh` calls Clang itself and starts the app in the simulator that is open:

```sh
mobile/ios/app.sh mobile/ios/example mobile/ios/example/Info.plist org.example.shopping Shopping
```

## An app of your own

1. Make a package that depends on `native` and, with `allow_ffi: true`, on `mobile`, and that allows
   the names `bn_*`. `example/package.blood` is one.
2. Write the state, `draw` and `on` as for a desktop app. Copy the four exported functions at the end
   of `example/main.blood`. They are plain functions because C cannot call generic ones.
3. Copy `example/project.yml` and `example/Info.plist`. Change the names, `BLOOD_PACKAGE`, and the
   paths to this folder.

`mobile.step` copies the state before each event, so that an app that fails can go on: see below. For a
state so large that this takes long, write `mobile.start<State, Msg>(…, recovers: false)`.

Objective-C or Swift of your own talks to the app with *posts*. `bn_post("radio", 5, bytes, size)`
from any thread reaches `v.post("radio")` in `draw`. The other way, `cx.post("radio", bytes)` goes to
the `native.Outside` that you provide around `mobile.step_in`, which takes the place of `mobile.step`
in the example. Blood code on another thread sends a message with `mobile.tell`. There is no `run_working`
yet as on the desktop: long work has to run in threads of your own, or in short steps.

An exported function can ask for no service of Blood's own, such as files. One that asks for nothing can provide
them itself, so an app whose `on` needs `std.sys.Fs` has this in place of the `step` in the example:

```blood
@export("bn_app_step")
pub fn step(app: u64, event: [u8], now: f64) -> f64 {
    provide { mobile.Host, std.sys.Host } {
        mobile.step<State, Msg>(app, event, now, draw, { mut s, move m, mut cx => on(mut s, move m, mut cx) })
    }
}
```

To show the app inside another one, leave `uikit_main.m` out and present `BNController`
(`uikit_controller.h`) where you want it. There is one app in a library, so show one at a time.

## What your app should do on a phone

- **Keep clear of the edges.** The page covers the whole screen, also under the notch. `env().insets`
  says how much to leave: `top`, `right`, `bottom`, `left`, and `keyboard` while one is on screen. Use
  the larger of `bottom` and `keyboard`, as the example does. If the text cursor still ends up behind
  the keyboard, also because it or the page has moved, the host scrolls it into view, or moves the page up.
- **Ask `env().touch` before you rely on hovering**, and make what can be pressed at least 44 points high.
- **Give back your state** in `save`. iOS ends apps that nobody looks at. When the user returns, `start`
  gets the text that `save` returned last. An app that was thrown out of the list of apps starts fresh.
- **Expect a new size at any time**, when the phone turns or the iPad window changes.
- **Say what back does.** A swipe from the edge at which texts begin goes to `v.on_back`, or closes the
  overlay that is open. `v.back_at` follows the finger. VoiceOver's gesture for back does the same.
- **Let texts grow.** They follow the size that the user chose for reading (`env().text_scale`). A row of
  a fixed height does not; `v.use_text_scale` sets a limit where there is no room.
- **Ask with commands and declarations for the rest**: `v.status_bar`, `v.orientations` (only ways that
  `Info.plist` allows), `cx.appearance`, `cx.haptic`, `cx.announce`, `cx.app_settings`.

A long press comes as `Context`, as the right mouse button does. In a node with `WANTS_TEXT` that does
not ask for it, one opens the system's edit menu: what is pasted comes as `Paste`, and Cut, Copy and
Select All come as the keys Command+X, C and A. A finger that moves in a scrolling
node scrolls it, unless it started on a node with `WANTS_POINTER`.

If the app fails (a trap in Blood), it goes on as it was before the event, with a new view, and hears of it
in `v.on_failure`. What it had asked iOS for, such as a dark look, still holds. The reason goes to the log. The
fourth time in a row without anything that went well, if it cannot even draw itself again, or with
`recovers: false`, the host raises `BNAppFailed` with the reason, and iOS writes a crash report.
An app that quits stays on screen, because iOS has no way to end it. It starts anew when
the user comes back to it.

## Files

| File | |
|---|---|
| `uikit_main.m` | `main`, the app and scene delegates, and the state that iOS keeps |
| `uikit_controller.m` | the notch, the keyboard, dark mode, language, the status bar, turning |
| `uikit_system.m` | the user's settings, the network and the clock as the app hears of them, taps for the hand |
| `uikit.m` | the queue of events, the clock, and the changes from the app |
| `uikit_view.m`, `uikit_scroll.m` | the view of a node, easing, scrolling |
| `uikit_field.m`, `uikit_control.m` | text fields, buttons, switches, sliders, progress |
| `uikit_touch.m`, `uikit_keys.m` | fingers, going back, mice, trackpads, keyboards, focus |
| `uikit_access.m` | VoiceOver |
| `uikit_look.m`, `uikit_text.m`, `uikit_canvas.m` | borders, text and drawing: `desktop/host/appkit_*.m` compiled for UIKit, with the names in `uikit_names.h` and the declarations in `desktop/host/appkit_shared.h` |
| `uikit_post.m` | posts: `desktop/host/post.c` |
| `library.sh`, `app.sh` | build the library, and an app without Xcode's projects |

`../host/mobile_host.h` is the border between the host and the library. `../run.blood` is the other
side of it, and it is not about iOS: a host for another system can use the same functions.

## Tests

`blood test mobile` runs the library side against a host that shows nothing. `mobile/checks/run.sh`
builds the example as a static library for the machine you are on and drives it from C, as this host does.
