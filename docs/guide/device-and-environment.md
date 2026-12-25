# Device and environment

`native.Env` is what surrounds the app now: the window, the system's settings, the device, the network, the time. Read
it in `draw` as `v.env()` and in `on` as the field `env` of its `native.Cx`. The app is drawn anew when something in it
changes.

## A first sample

```blood
pub struct State { pub seen_online: bool = true }

pub enum Msg { Network(bool) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let env = v.env()
    let pad = if env.is_compact() { 12.0 } else { 24.0 }
    v.view("page", style.new().fill().pad(pad).gap(8.0)) { mut v =>
        v.text("size", "${env.width} by ${env.height} points")
        if env.dark { v.text("dark", "Dark appearance") }
        if !s.seen_online { v.text("offline", "No connection") }
        v.on_change("network", env.network.is_online(), .Network(env.network.is_online()))
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg { .Network(online) => s.seen_online = online }
}
```

`v.on_change` says nothing the first time; `v.on_appear` is for what has to happen once at the start.
`v.on_env_change(send)` sends the whole `Env` when anything but the time changes.

## What is in it

| Field or call | What it tells |
|---|---|
| `width`, `height`, `scale` | the window, in points, and pixels to a point |
| `width_class()`, `height_class()`, `is_compact()` | `.Compact` below 600 points, else `.Regular` |
| `os`, `version`, `device` | `.Linux`, `.MacOs` and so on; `.Desktop`, `.Phone`, `.Tablet`, `.Tv`, `.Terminal` |
| `dark`, `high_contrast`, `reduced_motion`, `accent` | how the system looks |
| `rtl` | text runs from right to left |
| `text_scale`, `system_text_scale`, `zoom` | see below |
| `touch`, `apple`, `last_input` | what the user points and types with |
| `insets`, `frame` | what the system covers at the edges; the window's frame |
| `active`, `background`, `life()`, `wakes` | whether the user is in the app |
| `network` | `kind`, `is_online()`, `expensive`, `constrained` |
| `screen_reader` | a screen reader is on |
| `now`, `unix`, `utc_offset`, `local_time()` | time in milliseconds; never read a clock in `draw` |
| `can(flags)` | what the platform can do: `native.CAN_ANNOUNCE`, `CAN_HAPTICS`, `CAN_BACK` and others |

`v.regional()` has the user's languages, time zone, clock, first weekday and units: see [Languages](languages.md).
`v.reserved()` has the areas that a device keeps inside the window, such as a fold.

## What each host reports

What a host does not report keeps the start value: 800 by 600, `.Desktop`, `.Unknown` network, `text_scale` 1.0,
`screen_reader` false, `unix` 0. This is read from the host code.

| | Linux (GTK) | macOS | Windows | Terminal | Web | Android | iOS |
|---|---|---|---|---|---|---|---|
| size, dark | yes | yes | yes | yes | yes | yes | yes |
| reduced motion, high contrast | yes | yes | yes | no | yes | yes | yes |
| `touch` | no | no | yes | no | yes | yes | yes |
| `text_scale` | yes | no | yes | no | yes | yes | yes |
| `screen_reader` | yes | yes | yes | no | no | yes | yes |
| `network` | no | yes | yes | no | yes | no | yes |
| languages | yes | yes | yes | from `LANG` and the like | yes | yes | yes |
| time of day (`unix`) | yes | yes | yes | yes | yes | yes | yes |

A GTK app learns that a finger was used last from `env.last_input`, not from `env.touch`. In a browser the network's
`kind` is known only where the browser says it; else the app hears only whether it is online.

Only Linux has been run on a real system. The macOS host was run against GNUstep, the Windows host under Wine, the
web host in Playwright's browsers, and Android against its own code on a desktop computer. The iOS host was never run
on iOS. See [What works where](../../README.md#what-works-where).

## Keeping clear of edges

`base.safe_area` pads its content by what really covers it:

```blood
pub fn page(mut v: native.View<Msg>) {
    base.safe_area(mut v, "safe", edges: base.SafeEdges { keyboard: true }) { mut v => v.text("title", "Inbox") }
}
```

## Text size and zoom

`text_scale` is how much larger texts are than the app declared. Texts and fields grow by themselves; a row of a fixed
height does not. `v.use_text_scale(.UpTo(1.3))` limits it where there is no room, and `.Fixed` stops it. An app can
offer its own setting:

```blood
pub enum SizeMsg { Larger, Smaller, Normal }

pub fn sizes(mut v: native.View<SizeMsg>) {
    v.on_shortcut("mod+=", .Larger)
    v.on_shortcut("mod+-", .Smaller)
    v.on_shortcut("mod+0", .Normal)
}

pub fn set_size(msg: SizeMsg, mut cx: native.Cx<SizeMsg>) {
    match msg {
        .Larger => cx.zoom(cx.env.zoom * 1.1)
        .Smaller => cx.zoom(cx.env.zoom / 1.1)
        .Normal => cx.zoom(1.0)
    }
}
```

`cx.zoom` scales the whole interface from 0.5 to 3 times. `cx.text_scale(.Some(1.2))` scales texts alone.
`cx.appearance(.Dark)` sets light or dark for this app. Save such settings yourself and set them again at the start.

## The app itself

`app.About.settings()` has what `app.toml` says: `name`, `version`, `build`, `id` and more, so that an About window or a report needs no
second copy in the code. `folders()` tells where the app keeps its files:

<!-- blood: new about -->
```blood
pub fn about_text() -> str needs { app.About } {
    let s = app.About.settings()
    "${s.name} ${s.version} (${s.build})"
}
```

`app.About.asset("asset:/...")` finds a file that the app ships, see [Files](files.md#files-that-ship-with-the-app). For the log and how the last
run ended see [Log and crashes](log.md).

## Keeping things

`app.Storage` keeps settings on every platform: see [Storage](storage.md). On Android and iOS the host also asks for state to give back
after the system ended the app; see [their notes](../../mobile/android/README.md) and [iOS](../../mobile/ios/README.md).

## Asking the system

`cx.haptic(.Success)`, `cx.app_settings()`, `v.status_bar(hidden: .Some(true))` and
`v.orientations(native.LANDSCAPE)` are for phones; a platform without them does nothing. `cx.copy_text(text)` and
`cx.open_url(url)` work from `on`. For file dialogs, notifications and the tray see the package `system`; for programs
and files in the background, [Background work](../background-work.md); for requests, [Networking](../networking.md).

## Errors the user should hear of

`v.on_failure(send)` tells the app that a mistake in its code ended a step and the host brought it back as it was
before. Only the Android and iOS hosts do that; the others, desktop and web, end with the mistake.

## Traps

- Ask `env.touch`, not `env.os`, before relying on hover.
- `width` is the window's. For the size of one box, use `v.size_of`.
- `active` is false while the window is not in front; the app may still be seen.
