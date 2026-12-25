# blood-native

Write an app once in [Blood](https://github.com/anomalyco/blood) and have the platform show it with its own views, text and
input. You describe the window for a state; the library changes only the native views that differ.

It is a port of [Native Shell](https://github.com/longbridge/nsh), a UI framework for Rust and TypeScript.

> [!WARNING]
> **This is a beta, and only Linux and browsers are known to work.** Names and behavior still change without notice.
> Blood itself is an early pre-release. Do not ship anything with it that people rely on.

![The gallery's page for data tables, in the dark appearance](docs/gallery-linux.png)

## An app

An app is a state, a function that draws it and a function that handles messages:

```blood
@derive(Copy) pub struct State { pub count: i64 = 0 }
@derive(Copy) pub enum Msg { Add, Reset }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().center().gap(16.0)) { mut v =>
        v.text("count", "${s.count}", style.new().font_size(48.0).weight(700))
        v.row("buttons", style.new().gap(8.0)) { mut v =>
            base.button(mut v, "add", "Add one", .Add)
            base.button(mut v, "reset", "Reset", .Reset, variant: .Outline, enabled: s.count != 0)
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Add => s.count += 1
        .Reset => s.count = 0
    }
}

pub fn main() -> u8 {
    provide { desktop.Host } { desktop.run<State, Msg>("Counter", 320.0, 240.0, State {}, draw, on) }
}
```

There are no signals, no callbacks to store and no global state. The same three pieces run without a window in a test.

## Try it

You need Linux, GTK 4.14, Clang 16 and Blood. On Ubuntu 24.04:

```sh
sudo apt install libgtk-4-dev clang git
curl -fsSLO https://github.com/anomalyco/blood/raw/HEAD/tools/install/install.sh && sh install.sh
export PATH="$HOME/.blood/bin:$PATH"

git clone -b nsh-port https://github.com/Rhein-Industries/blood-native.git
cd blood-native
blood run counter.main   # the smallest app
blood run tasks.main     # a task list
blood run gallery.main   # every component
blood run foldersizes.main -- /usr   # work in the background
blood run languages.main             # an app in five languages
blood run webreader.main   # loads an address
blood run terminal_tasks.main        # the task list in this terminal
```

The tool `blood-native` makes an app of your own: [Installation](docs/installation.md) shows how to get it, and
[Your first app](docs/first-app.md) takes you from an empty folder to a package that people can install.

## What is in it

- **Views:** boxes, text in several styles, pictures, scrolling, a canvas, and the platform's own text fields, buttons,
  checkboxes, switches and sliders
- **Layout:** flexbox, grid and block layout, right to left as well
- **Looks:** typed styles, shadows, gradients, transforms, transitions, a light and a dark theme
- **Components:** more than fifty pages of them in the gallery, from buttons, menus and dialogs to date pickers, data tables,
  docks and a rich text editor
- **Input:** pointer, wheel, keyboard shortcuts with contexts, input methods, drop
- **Accessibility:** roles, names and states for screen readers, focus order, reduced motion
- **Languages:** translations that the compiler checks, plurals, dates, numbers and prices as people write them in 19 languages, a
  language chosen while the app runs, time zones
- **App life:** start, changes, closing with a question, timers, parts with state and messages of their own
- **Background work:** jobs on other threads with progress and a typed result, files, programs, and values that load
- **Network:** requests, streams, WebSockets and TCP, with the package `net`
- **The desktop around the window**, with the package `system`: file dialogs, message boxes, notifications, a tray icon, the
  clipboard, shortcuts that work everywhere, links that open the app, starting at login, the window's place and mode,
  the displays, media keys, a color from the screen. It works on Linux; for macOS and Windows it is written and only ran on
  stand-ins for them.
- **Models without a window:** Markdown, code editing, charts, a terminal and more in
  `packages/`
- **Tests** that press, type and wait without a display
- **The tool `blood-native`:** makes an app, starts it again after each change, tests it, builds it for the desktop, the terminal
  and the web, and makes packages of it

## What works where

| Platform | State on this branch |
|---|---|
| **Linux**, GTK 4 | Works. All tests, the checks on real widgets, and use with mouse, keyboard and a screen reader's interface run on Ubuntu 24.04 with GTK 4.14 under X11. On Wayland the window was checked (size, title bar, moving and sizing, the last selection), and fingers and the gestures of a touchpad, which were made up as there is no touchscreen: under labwc, without a screen. Nobody has tried it on real hardware yet. |
| **macOS**, AppKit | Written, but never run on a Mac. Its checks run on Linux against GNUstep, an open-source stand-in for AppKit, and pass. What GNUstep lacks, such as notifications, tray icons and the Dock, was only checked against declarations written by hand. If you have a Mac, `scripts/first-mac.sh` tries everything and says what to look at. |
| **Terminals** | Works on Linux: the same `draw` and `on`, drawn in character cells by the package `console`. Never run on a Mac or on Windows; under Wine a program for Windows starts, takes letters, Tab, Enter and Escape, and ends well. |
| **Windows**, Win32 and Direct2D | Written, but never run on Windows. Its checks pass on Linux under Wine. |
| **iOS**, UIKit | Written, but never compiled with Apple's tools or run on a phone: see [its notes](mobile/ios/README.md). |
| **Web**, HTML elements | Works in Playwright's Chromium, Firefox and WebKit, where its checks ran. Safari itself, the keyboards of phones and screen readers are untried: see [its notes](web/README.md). |
| **Android** 9 and later, arm64 | Never run on a phone or an emulator with a screen. Its checks pass on Linux against Android's own code, with Robolectric, and its library runs in Android 9's own runtime: see [its notes](mobile/android/README.md). |

A row changes when its checks pass on the real system.

Missing on all of them: more than one window, sound and video, and changes to the code of an app while it runs.

## Documentation

[Start here](docs/README.md): installation, your first app, state and messages, and guides for layout, lists, files, packaging and
more. Each component has [a page of its own](docs/elements/README.md).

## Contributing

Bug reports and small repairs help most at this stage. [CONTRIBUTING](CONTRIBUTING.md) says how to set up and check a change.

## License

[MIT](LICENSE). Parts are ported from Native Shell and stay under the [Apache License 2.0](LICENSE-APACHE), the icons are
Lucide's, and tables of languages and characters come from [Unicode](LICENSE-UNICODE): [NOTICE](NOTICE) has the details.
