# Command line

How to start an app with arguments, and what it gets from them. There is no command line tool of this library: no
project file, no templates and no command that makes an app. You use the `blood` tool.

## Build and run

```sh
blood run counter.main          # in this repository: an example
blood build counter.main -o counter
blood test examples/counter
```

[Your first app](../first-app.md) shows an app of your own. What comes after `--` goes to the program:

```sh
blood run my_app.main -- notes.txt
```

## Read the arguments

`appdata.Launch.current()` gives the arguments without the program, and the folder it was started in:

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
[Files](files.md#files-that-open-the-app).

## End with a status

`cx.quit(code)` ends the app, and `main` returns the code.

## Terminal apps

The same `draw` and `on` run in a terminal with `console.run`. `console.switches` reads the options that a user of such
a program can give, and leaves the other arguments in `rest`:

<!-- blood: new terminal -->
<!-- blood: needs Dep { name: "console", caps: [.Clock, .Env, .Fs, .Process], allow_ffi: true } -->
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

Terminals work on Linux. They never ran on a Mac or on Windows; under Wine a Windows program starts and takes keys.
A terminal app has no `system.run`, so each start is
an app of its own.
