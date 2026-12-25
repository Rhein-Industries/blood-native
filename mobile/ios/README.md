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

Objective-C or Swift that has to hear what iOS tells the app's delegate, such as the SDK of a service, makes a
class from `BNApp` or `BNPushApp` (`uikit_app.h`), calls `super`, and names it in `Info.plist` as `BNAppDelegate`.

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
(`uikit_controller.h`) where you want it. Your own delegates then call `bn_opened`, `bn_continues` and
`sys_notices_begin` as those in `uikit_main.m` and `uikit_app.m` do. There is one app in a library, so show one at a time.

## Asking the system for things

The package `system` works here as on a desktop: `system.ask` in `on`, `system.listen` in `draw`. The app
has it around its step, and its package depends on `system` with `allow_ffi: true`:

```blood
@export("bn_app_step")
pub fn step(app: u64, event: [u8], now: f64) -> f64 needs { mobile.Host, system.Backend } {
    provide { mobile.Alone } {
        provide { system.Phone } { mobile.step_in<State, Msg>(app, event, now, draw, on) }
    }
}
```

`services/` is an app with a button for each of these. Build it like the example.

| `system.Ask` | On iOS |
|---|---|
| `Alert` | A message box, with a line of text to fill in if it has an `input`. With `sheet` a list of actions from below, which on an iPad is a bubble that points at `at`. Give one a `cancel` button: on an iPhone there is no other way out. `CloseAlert` takes either away. |
| `Pictures` | The photo picker, which needs no permission. Upright, scaled and as JPEG unless you keep the format. |
| `Files`, `.Open` | The document picker. You get copies in a temporary folder. A folder is no copy: the app may look into it until it ends. |
| `Files`, all else | Refused. Write a file and `Share` it: “Save to Files” is among what iOS offers then. |
| `Share` | The share sheet. `ShareEnded.with` is iOS's name for the choice, such as `com.apple.UIKit.activity.Mail`. |
| `OpenUrl` | `Failed` as `.Missing` if no app takes it. |
| `Clipboard`, `CopyFiles`, `CopyData`, `PasteData` | Text with HTML, pictures, files and data. iOS may ask the user before the app reads what another one copied, and a no is `Failed` as `.Denied`. Asking what is there never asks. |
| `Notify`, `Withdraw`, `WithdrawAll`, `MayNotify`, `Badge` | Notifications, also for later with `at`. Ask for the permission first. A `sound` is the name of a file in the app's package. |
| `Push`, `PushDone`, `InFront`, `WithdrawThread` | What your server sends through Apple: see below. |
| `Media` | The player on the lock screen. iOS shows it only while the app itself plays sound. From the first `Playing` on, the app's sound silences that of others, until you ask with an empty `Media`. |
| `Handoff` | An address the user can go on with on another device. |
| `KeepAwake`, `LetSleep` | The screen stays on. |
| `Perform` | `Cut`, `Copy`, `Paste` and `SelectAll`, for whatever has the focus. |

Everything else is for desktops and is answered with `Failed` as `.Unavailable`.

What `Info.plist` has to say (`services/Info.plist` has all but the last):

- **Links of your own** (`notes://today`): `CFBundleURLTypes`. They come as `Event.Link`.
- **Links to your web site**: the capability *Associated Domains* with `applinks:example.com`, and the file
  `apple-app-site-association` on the site. They come as `Event.Link`, too. So does what the user goes on with from
  another device. For addresses that are not web pages add `$(PRODUCT_BUNDLE_IDENTIFIER).url` to `NSUserActivityTypes`.
- **Files your app opens**: `CFBundleDocumentTypes`. The app gets a copy as `Event.Open`.
- **The languages of your texts**: `CFBundleLocalizations`. The buttons that iOS adds follow the one iOS picks, and so
  do VoiceOver's words for states (checked, expanded) until the app chooses a language with `cx.language`. They are
  there in English, Chinese, Japanese and Korean, and in English for any other language.
- **Remote notifications**: the capability *Push Notifications*, and `remote-notification` among `UIBackgroundModes`
  if the server wakes the app to fetch something, or else `BNRemoteNotifications` set to true. Without either the
  app has no delegate methods for them, and `Push` is refused.

Remote notifications, and those that other code in the app shows, come as `Event.Pushed`: when they arrive while the
app is in front, when they are pressed, also if that started the app, and when they ask the app to do work, which it ends
with `PushDone` within half a minute. Those of `Notify` come as `NoticePressed` as everywhere. If other code has
made itself the delegate of the notification center before the app has started, it keeps that, and the app hears of none.

There is no camera, location or speech here yet: use posts and code of your own for them.

## Fingers, the keyboard and scrolling

All of this is written as on every other platform, and `input/` is an app that has each of it on a page and says what it
hears. Build it like the example, and try it first when something feels wrong.

- **Drags share a finger with what scrolls.** `v.on_pan("row", native.PanOptions { way: .Horizontal }) { p => … }` on a row
  of a list gets the fingers that go to the side, and the list the others. In a sheet with a list in it the list goes first
  and the sheet once that is at its top, and back again with the same finger. `v.on_pinch`, `v.on_long_press` and fingers one
  by one (`WANTS_POINTER`) work beside each other. A slider in such a row keeps its fingers.
- **A pencil** says how hard it is pressed and how it leans (`native.Pointer`), and a node that wants the pointer for itself
  hears of each place that it was at, not just of one for each frame.
- **`v.press_area`** makes what is small easier to hit.
- **A bar over the keyboard** is a row at the lower end of the page, over `env().insets.keyboard`. Everything that moves
  because of the keyboard moves along with it. Give the page `env().keyboard_transition()` if it also changes in other
  ways at that moment. A finger that takes the keyboard along (`drag_keyboard: .Follows`) takes the bar along as well.
- **Fields** say with `keyboard`, `autofill`, `on_return`, `caret`, `selection`, `hide_caret` and `select_on_focus` what
  iOS is told: the keys, what the return key says and does, codes out of messages, passwords, capitals, corrections, and
  with these quotes and dashes. iOS has one color for the caret, its handles and the selection: that of the caret, or else
  that of the selection. A code, a password and a name that iOS shall save also need the capability *Associated Domains*
  with `webcredentials:example.com`.
- **A field tells** where its caret is, what is composed, which key it gets, and what is pasted, pictures and files
  included, to whoever asks with `v.on_caret`, `v.on_composing`, `v.on_typing` and `v.on_paste`. iOS asks the user before
  an app reads what another one copied, unless they paste with the system's own menu. `v.on_selection_item` adds to that menu.
- **Shortcuts on a keyboard that is attached** go to the app first where the app asks for them, also while a field has the focus.
- **An editor that the app draws** gets what is typed and composed, the keyboard that `v.use_keyboard` asks for, and arrow
  keys while the user moves the caret by holding the space bar.
- **Scrolling** zooms with `zoom_max`, comes to rest at places with `snap`, tells with `v.on_scrolling` and
  `v.scroll_state` who moves it and how far it is pulled, and calls `v.on_pull` for a list that loads anew. Nodes with
  `sticky` stay in the same frame. Where something floats over the upper or lower edge, say with `bar_inset` how far it
  reaches: from iOS 26 on what scrolls under it fades out there.
- `v.on_drop` takes what is dragged over from another app, and `v.carry` gives files and texts to one.

Two fingers in one window that do different things have a limit: once a node has one of them for a drag, no other scroll
view starts to scroll until all fingers are up.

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
node scrolls it, unless it started on a node with `WANTS_POINTER`, which can leave some ways to it with `v.leave_ways`.

If the app fails (a trap in Blood), it goes on as it was before the event, with a new view, and hears of it
in `v.on_failure`. What it had asked iOS for, such as a dark look, still holds. The reason goes to the log. The
fourth time in a row without anything that went well, if it cannot even draw itself again, or with
`recovers: false`, the host raises `BNAppFailed` with the reason, and iOS writes a crash report.
An app that quits stays on screen, because iOS has no way to end it. It starts anew when
the user comes back to it.

## Files

| File | |
|---|---|
| `uikit_main.m` | `main`, the scene's delegate, and the state that iOS keeps |
| `uikit_controller.m` | the notch, the keyboard, dark mode, language, the status bar, turning |
| `uikit_system.m` | the user's settings, the network and the clock as the app hears of them, taps for the hand |
| `uikit.m` | the queue of events, the clock, and the changes from the app |
| `uikit_view.m`, `uikit_scroll.m` | the view of a node, easing, what stays in sight, scrolling and zooming |
| `uikit_field.m`, `uikit_typing.m` | the text in fields; the keyboard, what the system fills in, menus and pasting |
| `uikit_control.m` | buttons, switches, sliders, progress |
| `uikit_touch.m`, `uikit_keys.m` | fingers and whose they are, going back, mice, trackpads, keyboards, focus |
| `uikit_goods.m` | what is dropped, pasted and dragged out |
| `uikit_access.m` | VoiceOver |
| `uikit_app.m` | the app's delegate: why it started, links, files, remote notifications |
| `uikit_ask.m`, `uikit_alert.m`, `uikit_pick.m`, `uikit_clipboard.m` | what the package `system` asks for |
| `uikit_shared.m` | notifications, the player, Handoff and scaled pictures: `system/host/apple*.m`, which macOS has as well |
| `uikit_look.m`, `uikit_text.m`, `uikit_canvas.m` | borders, text and drawing: `desktop/host/appkit_*.m` compiled for UIKit, with the names in `uikit_names.h` and the declarations in `desktop/host/appkit_shared.h` |
| `uikit_post.m` | posts: `desktop/host/post.c` |
| `checks/` | the declarations and the imitation of UIKit for `scripts/check-uikit.sh`, and what it checks; no part of an app |
| `library.sh`, `app.sh` | build the library, and an app without Xcode's projects |

`../host/mobile_host.h` is the border between the host and the library. `../run.blood` is the other
side of it, and it is not about iOS: a host for another system can use the same functions.

## Tests

`blood test mobile` runs the library side against a host that shows nothing. `mobile/checks/run.sh`
builds the example as a static library for the machine you are on and drives it from C, as this host does.

`scripts/check-uikit.sh` runs this host on Linux with the app in `services/`, against the imitation of UIKit in
`checks/`: every request with its answers, links, remote notifications, sheets that come and go at a bad moment, and
requests of random bytes. With `--types` it only checks the types. What it shows is that the host does what it should if
UIKit behaves as the imitation does, which was written from Apple's documentation.
