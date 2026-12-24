# Project structure

An app made as in [Your first app](first-app.md) looks like this:

```text
my_app/
  workspace.blood      the packages that belong together, and the compiler's version
  package.lock         the exact version of everything fetched; commit it
  app/
    package.blood      the app's name, entry and dependencies
    main.blood         state, messages, draw, on and main
    main_tests.blood   tests that run without a window
  blood-native/        the library, a Git submodule
  .blood/              what Blood compiled and proved; never commit it
```

Git does not fetch submodules by itself. Whoever clones the project says so, or its folder `blood-native/` stays empty:

```sh
git clone --recurse-submodules ADDRESS
git submodule update --init    # in a clone that was made without it
```

There is no file list. Blood takes every `.blood` file of a package's folder, so a new file is part of the app as soon as
it exists.

## One package, several files

Blood has no imports. Files with the same `namespace` see each other's names. Split a growing app by page or topic and
keep the namespace:

```text
app/
  main.blood           State, Msg, draw, on: the frame of the app
  library.blood        LibraryPage, LibraryMsg, draw_library, on_library
  settings.blood       SettingsPage, SettingsMsg, draw_settings, on_settings
  settings_tests.blood
  look.blood           what the app draws everywhere: headers, rows, cards
```

[Larger apps](state.md#larger-apps) shows how `main.blood` holds such parts. Names in one namespace have to be unique, also in
tests, which is why each part carries its name.

Code that needs no window, such as the reading of a file format, is best in a package of its own beside `app/`. Then
its tests are quick, and it cannot reach the window by accident. Add its folder to `workspace.blood` and its name to
`deps`.

## `package.blood`

| Field | What it is |
|---|---|
| `name` | The package's name and the start of its namespace. |
| `entry` | The function that `blood run` starts: `my_app.main`. |
| `deps` | The packages the app uses. Each one whose name you write in the code has to be listed, also `style` and `icons`. |
| `test_deps` | Those that only tests use, such as `rig`. |

`desktop` needs `allow_ffi: true`, because it links C code and GTK. `blood guide packages` explains the rest.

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
| `work` | Jobs on other threads, files, programs, values that load |
| `net` | Requests, streams, WebSockets and TCP |
| `style`, `layout` | Looks, and the types behind sizes and places |
| `icons` | Lucide's icons, for `base.icon` and the `icon:` of components |
| `draw`, `charts` | Own drawings on a canvas, and charts |
| `choices`, `dates`, `tables`, `lists` | The values some components take, such as `choices.Item` |
| `keymap` | Shortcuts that people can change |
| `markup`, `richtext`, `editing` | Markdown and HTML, rich text and code as models |
| `i18n` | Translations, plurals, and numbers and dates in the user's language |
| `rig` | Tests without a window |

The [repository map](dev/repository-map.md) lists all of them.

## Running in a terminal

State, messages, `draw` and `on` do not know where they run. Put them into a package of their own, and give each place a
small package with a `main`. `examples/terminal_tasks` shows the task list of `examples/tasks` in a terminal this way:

<!-- blood: needs Dep { name: "terminal", source: .Blood, caps: [.Env], allow_ffi: true } -->
<!-- blood: needs Dep { name: "console", caps: [.Clock, .Env, .Fs, .Process], allow_ffi: true } -->
<!-- blood: needs Dep { name: "tasks", caps: [.Env], allow_ffi: true } -->
<!-- blood: in pub fn main() -> u8 -->
```blood
provide { std.sys.Host, std.os.Libc, std.os.ExitCleanup, terminal.HostSys, console.ErrorPipe } {
    console.run<tasks.State, tasks.Msg>("Tasks", tasks.State {}, tasks.draw, tasks.on)
}
```

Its `package.blood` lists what a terminal needs. An app that wants to look different there asks `v.env().is_terminal()`.

## Pictures and other files

`v.image` takes the path of a file or a `data:` address. A relative path counts from the folder the app is started
in, so an app that is started from elsewhere has to name its files in full. There is no way yet to bundle files
into the app.

## Licenses

The library contains work of others, whose licenses ask that every copy of your app carries their text. `NOTICE` in the
library's folder names them all. Ship it with the licenses beside it, or let the package `bundler` make one text of them,
`load_notices("blood-native")`, for the files of your app.

## A newer library

```sh
git submodule update --remote blood-native
blood pkg lock
blood check app && blood test app
git add blood-native package.lock
git commit -m "Update blood-native"
```

The library is in beta and names still change. If `blood check` finds some, the messages of the commits say what
became of them: `git -C blood-native log --oneline`. If the new version pins another compiler, change `toolchain` in your
`workspace.blood` as well. If Blood says that a dependency requires a capability or needs `allow_ffi`, the library reaches for
something new: take the line of that package from [Your first app](first-app.md#make-a-project), or add what Blood names.
