# blood-native (beta)

Desktop apps in [Blood](https://github.com/anomalyco/blood) that use the platform's own widgets:
GTK 4 on Linux and AppKit on macOS. You describe the window from your state, and `native` changes
only the widgets that differ. The idea comes from [nsh](https://nsh.dev).

> **Beta, version 0.1.0-beta.1.** The API can still change without notice. Linux works and is tested.
> The macOS half has never run on a Mac (see [What is tested](#what-is-tested)).

![The tasks example on Linux](docs/tasks-linux.png)

## Run the examples

Install [Blood](https://github.com/anomalyco/blood#get-started) 0.0.20 first. On Debian or Ubuntu
you also need GTK's headers and Clang 16 or newer:

```sh
sudo apt install libgtk-4-dev clang
```

On macOS 15 or newer you need the Xcode Command Line Tools. Then, in this folder:

```sh
blood run counter.main
blood run tasks.main
```

If your Clang has a version in its name, set `BLOOD_CC`, for example `BLOOD_CC=clang-19`.

## Write an app

An app is a state, a `draw` function that declares the widgets for it, and an `on` function that
handles messages. This is all of `examples/counter`:

```
@derive(Copy, Eq) pub enum Msg { Add, Reset }
@derive(Copy) pub struct State { pub count: u64 = 0 }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.col("root", native.Box { pad: 24, gap: 12 }) { mut v =>
        v.label("count", "Clicked ${s.count} times")
        v.row("buttons", native.Box {}) { mut v =>
            v.button("add", "Add one", .Add)
            v.button("reset", "Reset", .Reset, enabled: s.count > 0)
        }
    }
}

pub fn on(mut s: State, move msg: Msg) {
    match msg {
        .Add => s.count += 1
        .Reset => s.count = 0
    }
}

pub fn main() -> u8 {
    provide { native.Host } { native.run<State, Msg>("Counter", 320, 140, State {}, draw, on) }
}
```

| Widget | Call |
|---|---|
| Column, row | `v.col(key, native.Box { gap, pad, grow }) { mut v => ... }`, and `v.row` |
| Label | `v.label(key, text, grow: false)` |
| Button | `v.button(key, text, msg, enabled: true)` |
| Checkbox | `v.checkbox(key, text, checked) { on => msg }` |
| Text field | `v.field(key, text, hint) { move text => msg }` |
| Slider | `v.slider(key, value, lo, hi) { x => msg }` |

- A **key** names a widget among its siblings. In a list, make it from the item's id, not its
  position, so that a row keeps its widgets when the list changes.
- The state decides what is shown. If `on` ignores an edit, the widget goes back to the old value.
- A function that calls itself can't pass a closure in Blood. Use `v.open(.Column, key, box)` and
  `v.close()` there.

To use it from another project, add it to that project's `package.blood` and run `blood pkg lock`:

```
deps: [Dep { name: "native", source: .Git { url: "https://github.com/Rhein-Industries/blood-native", rev: "<full commit id>", path: "native" }, allow_ffi: true }]
```

## Test an app without a window

`native.Scene` runs an app with no display. `scene.send(event, ...)` returns the exact changes the
platform would be asked for; `examples/tasks/tasks_tests.blood` shows how.

## How it works

1. `draw` declares a tree (`native/view.blood`). Each widget's id comes from its key path.
2. `native.diff` compares it with the last tree and returns the fewest creates, removes, moves and
   property changes (`native/diff.blood`).
3. The host applies them to real widgets: `native/host/gtk.c` or `native/host/appkit.m`, both
   behind `native/host/native_host.h`.
4. When the user does something, `draw` runs again with that event, and the matching widget turns
   it into a message for `on`. No callbacks are stored.

## What is tested

`scripts/check.sh` runs everything for the platform it is on. `scripts/check-gnustep.sh` runs the
AppKit host on Linux.

| | Linux (GTK 4.14, Ubuntu 24.04) | macOS |
|---|---|---|
| Tree, diff and event tests | pass | same code |
| 3,000 random trees and each kind of event on real widgets | pass | pass on GNUstep, an open-source AppKit, with a stand-in for `NSStackView` |
| Real mouse and keyboard | pass | not tested |
| Layout and appearance | checked in screenshots | **not tested** |
| Build for the platform | pass | the Blood half compiles for `macos-arm64`; the host only type-checks on Linux, with hand-written declarations for what GNUstep lacks |

On a Mac, start with `scripts/check.sh`, then look at the layout of `tasks`.

## Limits

- Only the seven widgets above, in one window. There is no scrolling, so a long list makes the
  window taller. There are no images, menus of your own, dialogs, styling or themes.
- Slow work goes to other threads with the package `work`: files, programs, or anything else that an
  app does in a function of its own. See `examples/foldersizes`. That has run on Linux only.
- On macOS, AppKit handles a slider drag in a loop of its own, so the app should see the new values
  only when the mouse button is released.
- Blood doesn't run `pkg-config`, so GTK's header folders are listed in `native/package.blood` for
  Debian, Ubuntu and Arch. Fedora's are under `/usr/lib64`, which Blood 0.0.20 refuses.
- Blood is an early pre-release and changes quickly. The workspace pins 0.0.20.

## License

[MIT](LICENSE)
