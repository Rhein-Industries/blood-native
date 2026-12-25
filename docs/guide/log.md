# Log and crashes

An app writes lines into its log with Blood's own `std.Log`. They go into a file that keeps itself small, and to where the platform
shows such lines. If the program crashes, the reason is in the file, and the next start knows of it.

## A first sample

An app that [`blood-native`](command-line.md) made has the log around it:

```blood
@derive(Copy) pub struct State {}

pub enum Msg { SignIn(str) }

pub fn on(mut _s: State, move msg: Msg, mut _cx: native.Cx<Msg>) needs { std.Log } {
    match move msg { .SignIn(name) => std.Log.info("signed in", [.Str("name", name)]) }
}
```

The line in the file:

```text
2026-11-12T08:30:05.123Z INFO  app: signed in name=ada
```

`start`, `draw`, `on` and [jobs](../background-work.md) may all write. `std.Log.trace`, `debug`, `info`, `warn` and `error` are the
levels. A part of the app, or a library, gives its lines a name of its own:

<!-- blood: in fn slow(ms: i64) needs { std.Log } -->
```blood
std.Log.log(.Warn, "sync", "the server is slow", [.Int("ms", ms)])
```

Spans (`std.Log.span`) run what they enclose, and are not recorded.

## Where the lines go

| Platform | File | Also |
|---|---|---|
| Linux | `app.log` in the folder of the logs | standard error |
| macOS | the same | the unified log, which Console and `log stream` show; standard error if anybody sees it |
| Windows | the same | `OutputDebugString`, which DebugView and Visual Studio show; standard error if there is one |
| Terminal | the same | the panel that Ctrl+H and then E opens |
| iOS | none | the unified log |
| Android | none | logcat: `adb logcat -s blood` |
| Web | none | the browser's console |

The folder is `logs` in the app's data folder, or `log_dir` of `app.toml`: see [Storage](storage.md#the-apps-folders). When the file
would grow past 5 MiB, it becomes `app.1.log` and a new one starts. Three old ones are kept. An app that cannot write the file goes on
without it, and tries again after half a minute.

In the unified log the subsystem is the app's id and the category the name of the line, `app` for the app's own:

```sh
log stream --predicate 'subsystem == "com.example.notes"'
```

This was run on Linux, in the terminal, in Chromium and under Wine. The parts for macOS, iOS and Android were only compiled
or read, never run on such a system.

## Which lines are kept

By default the app's own lines from `info` up, and warnings and errors of everything else. While the app runs from its sources,
the others' lines from `info` up are kept, too. The variable `BLOOD_LOG` says something else, for one run:

```sh
BLOOD_LOG=debug ./notes                  # every line from debug up
BLOOD_LOG=warn,app=debug,net=off ./notes # the app itself in detail, and nothing of net
```

`app=` stands for the app's own lines. A name counts for what is below it: `sync` for `sync` and `sync.files`. The longest one that fits
decides. The words are `trace`, `debug`, `info`, `warn`, `error` and `off`.

In a browser all lines but `trace` go to the console, which can hide them by level itself.

## Crashes

What a program prints on standard error goes into the file as well: the reason of a trap, and warnings of GTK. So the cause of a crash
is the last thing in it, also for an app that was started from the desktop, whose standard error nobody sees.

`app.About.last_crash()` tells the next start that the run before did not come to its end:

<!-- blood: new after_crash -->
```blood
@derive(Copy) pub struct State { pub asks: bool = false }

pub fn start() -> State needs { app.About } { State { asks: app.About.last_crash().is_some() } }

/// What to send along with a report, if the user agrees.
pub fn report() -> str needs { app.About } {
    let about = app.About.settings()
    let crash = app.About.last_crash() ?? app.Crash {}
    "${about.name} ${about.version} (${about.build}): ${crash.why}"
}
```

`why` is empty if the program said nothing: somebody ended it from outside, or the power went. `app.About.log_file()` gives the path of the
file, to show it with the [file manager](files.md#the-dialogs) or to send it. Both are `.None` on phones and on the web, where the
system keeps the log.

If somebody sees the standard error of an app on Linux or macOS, as in a terminal, a small second process copies it into the file. It ends
with the app. On Windows it is not copied then, and the file lacks the reason of the crash.

## Without `blood-native`

`app.Run` opens the file and `app.Logged(run)` is the `std.Log`: the head of `app/run.blood` shows the `main`. Without any of that
`std.Log` drops all lines.

In a test, provide `std.Log.Null` for an app that writes, or a layer of your own that collects the lines.

## Traps

- The file is readable text. Write no passwords and no content of the user into it.
- What a library prints on standard error has no time and no level.
- Do not log in `draw`: it runs more than once for each event.
