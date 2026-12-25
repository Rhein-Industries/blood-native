# Project structure

An app made as in [Your first app](first-app.md) looks like this:

```text
my_app/
  package.blood        the app's name and the packages it uses
  workspace.blood      the compiler's version, and what fetched packages may do
  package.lock         the exact state of everything fetched; commit it
  app.toml             name, id, version, icon, window and files of the app
  main.blood           state, messages, draw and on
  main_tests.blood     tests that run without a window
  assets/              the icon
  .blood/              what Blood fetched, compiled and proved; never commit it
  build/               programs and packages; never commit it
```

There is no file list. Blood takes every `.blood` file of a package's folder, so a new file is part of the app as soon as
it exists.

## One package, several files

Blood has no imports. Files with the same `namespace` see each other's names. Split a growing app by page or topic and
keep the namespace:

```text
my_app/
  main.blood           State, Msg, draw, on: the frame of the app
  library.blood        LibraryPage, LibraryMsg, draw_library, on_library
  settings.blood       SettingsPage, SettingsMsg, draw_settings, on_settings
  settings_tests.blood
  look.blood           what the app draws everywhere: headers, rows, cards
```

[Larger apps](state.md#larger-apps) shows how `main.blood` holds such parts. Names in one namespace have to be unique, also in
tests, which is why each part carries its name.

Code that needs no window, such as the reading of a file format, is best in a package of its own, in a folder inside the app's.
Then its tests are quick, and it cannot reach the window by accident. Add its folder to `members` in `workspace.blood` and its
name to `deps`. So far this needs [the library beside the app](#the-library-beside-the-app): in an app that fetches it, `blood-native test`
reports errors from the library's packages as soon as the app has a second package.

## `package.blood`

| Field | What it is |
|---|---|
| `name` | The package's name and the start of its namespace. |
| `deps` | The packages the app uses. Each one whose name you write in the code has to be listed, also `style` and `icons`. |
| `test_deps` | Those that only tests use, such as `rig`. |

`blood-native add NAME` and `blood-native remove NAME` change `deps` for you, and with it `grants` in `workspace.blood`, which says what
fetched packages may reach for. `blood-native add` alone lists the packages of the library. `blood guide packages` explains the rest.

Two things can stop `add` at the moment, and the second one also the first build for another platform:

| It says | Do this |
|---|---|
| `build/platforms/... requires capabilities` | Delete the folder `build/` and run it again. The next build writes it anew. |
| `is pinned twice with different rev` or `hash` | The library has changed since your last command. Run `blood-native update` and try again. |

## `app.toml`

It holds what is said about the app, in one place for all platforms: `name`, `id`, `version`, `build`, `icon`, `assets`, and under
`[window]` the size of the first window. The file that `new` writes explains each of them. `blood-native check` finds mistakes in it.

## Which package has what

| Package | Use it for |
|---|---|
| `native` | The view, its widgets, events, `cx` |
| `desktop` | Running an app in a window |
| `console` | Running an app in a terminal |
| `web` | Running an app in a web page |
| `mobile`, `android` | Running an app on iOS, and on Android |
| `system` | What an app asks of the desktop: dialogs for files, notifications, a tray icon |
| `base` | Components |
| `app` | What the app knows about itself: `app.toml`, its folders, the files it ships |
| `work` | Jobs on other threads, files, programs, values that load |
| `net` | Requests, streams, WebSockets and TCP |
| `style`, `layout` | Looks, and the types behind sizes and places |
| `icons` | Lucide's icons, for `base.icon` and the `icon:` of components |
| `draw`, `charts` | Own drawings on a canvas, and charts |
| `choices`, `dates`, `tables`, `lists` | The values some components take, such as `choices.Item` |
| `keymap` | Shortcuts that people can change |
| `markup`, `richtext`, `editing` | Markdown and HTML, rich text and code as models |
| `i18n`, `texts` | Texts in the user's language, with numbers and dates as people write them there: see [Languages](languages.md) |
| `rig` | Tests without a window |

The [repository map](dev/repository-map.md) lists all of them.

## Running in a terminal

`blood-native run --target terminal` shows the app in the terminal, `blood-native build --target terminal` builds a program for it. An
app that wants to look different there asks `v.env().is_terminal()`.

A `main` of your own can do it as well: `examples/terminal_tasks` shows the task list of `examples/tasks` this way.

[Apps in a terminal](terminal.md) has the keys, the mouse, the clipboard and what a user can set.

## Pictures and other files

Name the files and folders that the app ships in `app.toml`:

```toml
assets = ["pictures"]
```

In the code, `"asset:/pictures/logo.png"` is that file, wherever the app is installed:

```blood
fn logo<Msg>(mut v: native.View<Msg>) {
    v.image("logo", native.Image { uri: "asset:/pictures/logo.png" }, style.new().size(60.0, 60.0), "Our logo")
}
```

`v.image` also takes the path of a file and a `data:` address. A relative path counts from the folder the app is started in.

## The library beside the app

[Work on other threads](background-work.md#slow-work) with the package `work` does not run in an app that fetches the library:
Blood lets a fetched package use files, programs and threads only if every package on the way to it says so, and `desktop` does
not yet. It runs when the library is part of your workspace, as a Git submodule:

```sh
blood new my_app --workspace
cd my_app
git init
git submodule add -b nsh-port https://github.com/Rhein-Industries/blood-native.git
blood new app
```

`workspace.blood` lists the packages and pins the compiler:

<!-- blood: file workspace.blood -->
```blood
Workspace {
    members: ["app", "blood-native/*", "blood-native/packages/*", "blood-native/web/*", "blood-native/examples/*"]
    toolchain: "0.0.20"
}
```

`app/package.blood` says what the app uses:

<!-- blood: file app/package.blood -->
```blood
Package {
    name: "my_app"
    version: "0.1.0"
    entry: "my_app.main"
    deps: [
        Dep { name: "native" }
        Dep { name: "desktop", allow_ffi: true }
        Dep { name: "base", caps: [.Env], allow_ffi: true }
        Dep { name: "style" }
        Dep { name: "work" }
    ]
    test_deps: [Dep { name: "rig" }]
}
```

The app has a `main` then, in `app/main.blood`:

<!-- blood: with
@derive(Copy) pub struct State {}
@derive(Copy) pub enum Msg { Start }
pub fn draw(_s: State, mut v: native.View<Msg>) { v.button("start", "Start", .Start) }
pub fn on(mut _s: State, move msg: Msg, mut _cx: native.Cx<Msg>) { match msg { .Start => {} } }
-->
```blood
pub fn main() -> u8 {
    provide { desktop.Host } { desktop.run<State, Msg>("My app", 320.0, 240.0, State {}, draw, on) }
}
```

[Background work](background-work.md#slow-work) shows the `main` of an app with work. These commands run it:

```sh
blood pkg lock               # fetches Blood's own packages that the library uses
blood run my_app.main
blood test app
```

Name the folder. Without one, `blood test` runs the tests of the whole library as well, which takes minutes and more
than 9 GB of memory.

Git does not fetch submodules by itself. Whoever clones the project says so, or its folder `blood-native/` stays empty:

```sh
git clone --recurse-submodules ADDRESS
git submodule update --init    # in a clone that was made without it
```

## Licenses

The library contains work of others, whose licenses ask that every copy of your app carries their text. `NOTICE` in a
checkout of the library names them all. `blood-native package` does not add it. Put `NOTICE` and the licenses that it names into a
folder of the app and list that under `assets`.

## A newer library

```sh
blood-native update
blood-native check && blood-native test
```

Commit `package.lock` then. With the library as a submodule it is this:

```sh
git submodule update --remote blood-native
blood pkg lock
blood check app && blood test app
```

The library is in beta and names still change. If the check finds some, the messages of the library's commits say what
became of them. If the new version pins another compiler, change `toolchain` in your `workspace.blood` as well. If Blood says that
a dependency requires a capability or needs `allow_ffi`, the library reaches for something new: add what Blood names.
