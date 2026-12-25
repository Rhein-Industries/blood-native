# Command line

The tool `blood-native` makes, runs, tests, checks and packages apps. This page shows how to get it, what it does, and
how an app reads the arguments that it was started with.

## Get the tool

Nothing installs `blood-native` for you. Build it from a checkout of this repository, and put the program on your `PATH`:

```sh
git clone -b nsh-port https://github.com/Rhein-Industries/blood-native.git
cd blood-native
blood build blood_native.main -o blood-native
```

It calls the Blood compiler, which it looks for in the variable `BLOOD`, on the `PATH` and in `~/.blood/bin`.
`blood-native doctor` says what your machine lacks for building apps.

## A new app

```sh
blood-native new hello --branch nsh-port
cd hello
blood-native dev
```

`new` takes the library from the branch `main` unless you say otherwise. `main` does not have all the packages yet, so
pass `--branch nsh-port`, or `--source` with the folder of your checkout. `--source` takes its last commit.

`--template counter` (the default without a terminal) is one file. `--template app` is a task list with components,
a dialog and a theme. `--name` and `--id` set what the app is called.

An app made this way has no `main`. It is a public `State`, `Msg`, `draw` and `on` in one namespace, and the file
`app.toml`. For each platform the tool writes a small program that starts it, into `build/platforms`. Three more public
names are used if they are there:

- `start() -> State` is the state to begin with, in place of `State {}`.
- `save(s: State) -> str` and `restore(text: str) -> State` are what a phone keeps when it ends an app. Declare both or
  neither.
- `do_job` does slow work on other threads ([Background work](../background-work.md)). So far only a desktop does it,
  and only for an app inside the workspace of blood-native itself. Elsewhere such an app needs a `main` of its own and
  [the library beside it](../project-structure.md#the-library-beside-the-app).

An app with a `main` of its own works with the tool too: on a
desktop that `main` is used.

## The commands

| Command | What it does |
|---|---|
| `new FOLDER` | makes an app |
| `run [APP]` | builds and starts it |
| `dev [APP]` | the same, and again after each change; the old window stays until the new program builds |
| `build [APP]` | builds the program, optimized unless `--dev` |
| `test [PATH…]` | runs the tests; `-k TEXT`, `--only-failed`, `-x`, `--retry N`, `--junit FILE` |
| `check [APP]` | looks at the code, `app.toml`, the icon and the assets without building; `--format json` |
| `package [APP]` | makes what people install, see [Packaging](packaging.md) |
| `add`, `remove`, `update` | the packages of the app; `add` with no name lists those of blood-native |
| `doctor` | what the machine lacks |

`blood-native COMMAND --help` lists the options. What follows `--` goes to the app for `run` and `dev`, and to Blood
for `build` and `test`. `-v` shows the commands that the tool runs.

`build --target` takes `linux-x64`, `linux-arm64`, `macos-arm64`, `macos-x64`, `windows-x64`, `windows-arm64`,
`terminal`, `web`, `android`, `ios` or `ios-simulator`. `run --target terminal` runs the app in this terminal; `run` and
`dev` take no other system, as they start the app here.

`blood run` and `blood test` still work, as they do for any Blood project:

```sh
blood run counter.main          # in this repository: an example
blood run my_app.main -- notes.txt
```

## Read the arguments

This and the next two sections are for an app with a `main` of its own. `appdata.Launch.current()` gives the arguments without the program, and the folder it was started in:

```blood
pub struct State { pub files: Vec<str> = [] }

/// Call this from `main`, and start the app with the state that it returns.
pub fn start_state() -> State needs { std.sys.Env, std.sys.Fs } {
    let launch = appdata.Launch.current()
    State { files: launch.args.clone() }
}
```

A relative path is relative to `launch.folder`. Anyone can start the app with any arguments, so check them.

## One app at a time

An app started with `system.run` runs once. A second start brings the window of the first one to the front and ends.
The first one hears `system.Event.Launched` with the arguments of the second. `single: false` in `system.App` turns that
off.

<!-- blood: needs Dep { name: "system", allow_ffi: true } -->
```blood
pub enum Msg { System(system.Event) }

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .System(.Launched(launch)) => for a in launch.args { s.files.push(a.clone()) }
        .System(.Open(path)) => s.files.push(path.clone())
        .System(.Link(url)) => s.files.push(url.clone())
        .System(_) => {}
    }
}
```

`Open` is for a file of one of the kinds in `system.App.opens`, `Link` for an address with one of its `schemes`. See
[Files](files.md#files-that-open-the-app) and [The desktop around the window](../system.md#links-files-and-shared-texts).

## End with a status

`cx.quit(code)` ends the app, and `main` returns the code.

## Terminal apps

The same `draw` and `on` run in a terminal with `console.run`. `console.switches` reads the options that a user of such
a program can give, and leaves the other arguments in `rest`:

<!-- blood: new terminal -->
<!-- blood: needs Dep { name: "console", caps: [.Clock, .Env, .Fs, .Process, .Stdio], allow_ffi: true } -->
<!-- blood: needs Dep { name: "terminal", source: .Blood, caps: [.Env], allow_ffi: true } -->
```blood
pub struct State {}
pub enum Msg { Nothing }

pub fn draw(_s: State, mut v: native.View<Msg>) { v.text("hello", "Hello") }
pub fn on(mut _s: State, move _msg: Msg, mut _cx: native.Cx<Msg>) {}

pub fn main() -> u8 {
    provide { std.sys.Host, std.os.Libc, std.os.ExitCleanup, terminal.HostSys, console.ErrorPipe } {
        match (try console.switches(std.os.args())) {
            .Ok(s) => console.run<State, Msg>("Notes", State {}, draw, on, s.options)
            .Err(bad) => {
                std.sys.Stdio.eprintln(bad.reason)
                2
            }
        }
    }
}
```

| Switch | Meaning |
|---|---|
| `--points-per-cell WxH` | how many points a character cell stands for, 8x16 by default |
| `--terminal-colors` | use the colors of the terminal's theme |
| `--no-mouse` | leave the mouse to the terminal, for selecting text |
| `--log-file PATH` | where messages go |
| `--data-dir PATH` | where the app keeps its data: your app reads `s.data` and does it |
| `--trace` | write into the log how long each picture took |

`console.HELP` has this text for your own help. The environment variables `NO_COLOR`, `CONSOLE_COLORS` and
`CONSOLE_MOUSE` are read anyway. A terminal app needs `ffi: Ffi {}` in its `package.blood`, and runs no jobs.

## Platforms

The tool is checked on Linux (`scripts/check-app.sh` makes apps with it and takes them to a package). Nobody has
run it on macOS or Windows.

Terminals work on Linux. They never ran on a Mac or on Windows; under Wine a Windows program starts and takes keys.
A terminal app has no `system.run`, so each start is
an app of its own.
