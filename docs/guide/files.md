# Files

An app reads and writes files with the package `work`, in a job, so that the window goes on drawing. It asks the person
for a file or a folder with the file dialogs of the package `system`.

For values that the app keeps for itself, such as settings, see [Storage](storage.md). For jobs in general see
[Background work](../background-work.md).

## Read a file, on every platform

`app.read_file` reads one file and tells the app when it has it. The same call reads a file that the user picked, dropped or pasted, and
one that the app ships, on a computer, in the terminal, in a browser and on a phone:

<!-- blood: new reading -->
```blood
pub struct State { pub text: str = "", pub problem: str = "" }

pub enum Msg { Help, Dropped(native.Goods), Read(Result<str, appdata.FileProblem>) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    app.on_file(mut v, "text") { move r => Msg.Read(app.text_of_file(r)) }
    v.view("page", style.new().fill().pad(16.0).gap(12.0)) { mut v =>
        v.button("help", "Help", .Help)
        if !s.problem.is_empty() { v.text("problem", s.problem) }
        v.text("text", s.text)
    }
    v.on_drop("page") { move goods => Msg.Dropped(move goods) }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) needs { app.About } {
    match move msg {
        .Help => app.read_file(mut cx, "text", "asset:/help.md")
        .Dropped(goods) => if !goods.files.is_empty() { app.read_file(mut cx, "text", app.address_of(goods.files[0])) }
        .Read(.Ok(text)) => s.text = text.clone()
        .Read(.Err(e)) => s.problem = "$e"
    }
}
```

`app.on_file` gives the bytes, and `app.text_of_file` turns them into text. The name, `"text"` here, says which question the answer is for.
A file of more than 64 MiB is not read, unless you give another limit after the address.

| Platform | What an address is | Where it is read |
|---|---|---|
| Linux, Windows, macOS, terminal | a path | by a thread of its own, one file after the other |
| Web | what the browser gives for a file, or an address on the page's server | by the browser |
| Android | a path, `content:` of another app | by a thread of its own |
| iOS | a path | by the app itself, which stands still meanwhile |

This needs an app made by [`blood-native`](command-line.md), or `app.Beside` around the window: see the head of `app/run.blood`. It was
run on Linux, in the terminal, in Chromium, and on Android's classes on a desktop computer, never on a phone.

## Files that ship with the app

`assets` in `app.toml` names files and folders that the packages carry. `asset:/sounds/bell.wav` is the address of one, wherever the app
is installed: `v.image` and `app.read_file` take it. `app.About.asset(address)` gives its place for everything else, which is a
path on a computer. So an app starts a program that it ships:

<!-- blood: new helper -->
```blood
/// The body of a job.
pub fn convert<Msg>(file: str, t: work.Task<Msg>) -> str needs { app.About, std.sys.Process } fails { work.Failure } {
    let program = app.About.asset("asset:/bin/convert") ?? ""
    work.run(work.Program { name: program, args: [file.clone()] }, t)?.text()
}
```

The packages keep the right to run it. On phones and on the web an app cannot start programs.

While the app runs from its sources, a file that `assets` does not name is missing as well, so you notice it before the package does.

## Open a file

This app asks for a text file and shows what is in it:

```blood
pub struct State { pub path: str = "", pub text: str = "", pub problem: str = "" }

pub enum Msg { Choose, System(system.Event), Loaded(Result<str, work.Failure>) }

pub enum Job { Load(str) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    system.listen(mut v) { move e => Msg.System(e) }
    v.view("page", style.new().fill().pad(16.0).gap(12.0)) { mut v =>
        base.button(mut v, "choose", "Open…", .Choose)
        if !s.problem.is_empty() { v.text("problem", s.problem) }
        v.scroll("content", style.new().grow(1.0).min_h(0.0)) { mut v => v.text("text", s.text) }
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Choose => {
            let dialog = appdata.FileDialog { filters: [appdata.FileFilter.new("Text", ["txt", "md"])] }
            system.ask(mut cx, .Files { tag: "open", request: dialog.open(.Files, false) })
        }
        .System(.Files { tag: "open", paths }) => if !paths.is_empty() {
            s.path = paths[0].clone()
            work.start(mut cx, "load", Job.Load(s.path.clone()))
        }
        .System(.Failed { why, .. }) => s.problem = why.clone()
        .System(_) => {}
        .Loaded(.Ok(text)) => {
            s.text = text.clone()
            s.problem = ""
        }
        .Loaded(.Err(e)) => s.problem = "$e"
    }
}

pub fn do_job(move job: Job, mut _t: work.Task<Msg>) -> Msg needs { std.sys.Fs } {
    match move job { .Load(path) => .Loaded(try work.read_text(path)) }
}
```

`main` starts it with `system.run_working`, which answers the requests to the desktop and runs the jobs:

<!-- blood: needs Dep { name: "system", allow_ffi: true } -->
```blood
pub fn main() -> u8 {
    provide { desktop.Host, desktop.Bell, system.Backend, std.sys.Host, std.tasks.PoolTasks } {
        system.run_working<State, Msg, Job>(system.App { id: "com.example.Viewer", name: "Viewer" }, State {}, draw, on, do_job)
    }
}
```

In `package.blood` the app depends on `native`, `base`, `style`, `work`, `appdata`, `desktop` and `system`. `desktop` and
`system` need `allow_ffi: true`, `base` needs `caps: [.Env], allow_ffi: true`.

An app that was started with `desktop.run` gets no answer to `system.ask`.

## Read, write and list

All of these are in `work`. They fail with a `work.Failure`, which reads as a sentence: `notes.txt: No such file or
directory`. Call them in a job, not in `draw` or `on`: a network drive can take minutes.

| Function | What it does |
|---|---|
| `work.read(path)`, `work.read_text(path)` | the whole file, up to 64 MiB; `most:` sets another limit |
| `work.write(path, bytes)` | replaces the file; a `str` can stand for its bytes |
| `work.list(folder)` | the entries, sorted by name, up to 10 000; `most:` sets another limit |
| `work.stat(path)`, `work.stat_link(path)` | kind, size and time of change, of what a link leads to or of the link |
| `work.exists(path)` | whether anything is there |
| `work.make_folder(path)` | the folder and the ones above it |
| `work.rename(from, to)` | another name or place on the same drive; a file at `to` goes |
| `work.remove(path)` | a file, a link or an empty folder |
| `work.remove_all(path)` | a folder with all that is in it; nothing brings it back |
| `work.link(to, path)`, `work.read_link(path)` | symbolic links |

What to know:

- `write` puts the whole new content in place. A reader sees the old content or the new content, never a part. The
  permissions of the file stay. It makes a new file, so the user needs the right to change the folder as well.
- `read` refuses pipes and devices. `read_text` fails with `.NotText` if the file is not UTF-8.
- A file name that is not UTF-8 is listed with `\u{fffd}` in place of the bytes. You can show such a file, but not
  open it.
- An app that saves as the window closes starts the job with `lasts: true`. All other work is cancelled then.

## The dialogs

[The desktop around the window](../system.md) has all that `system` can be asked for. This section is about files.

An `appdata.FileDialog` has these fields. All are optional:

| Field | What it is |
|---|---|
| `title` | the title of the dialog |
| `button` | the label of the button that confirms |
| `folder` | where the dialog starts |
| `file_name` | the name a save dialog suggests |
| `filters` | the kinds of files, `appdata.FileFilter.new(name, extensions)`; the first one is chosen |

`dialog.open(.Files, several)` picks files, `dialog.open(.Folders, several)` folders, and `dialog.save()` asks for a
place to save to. `save` does not make the file. Each goes into `system.Ask.Files` and is answered with
`system.Event.Files`, with no paths if the person cancelled.

The same `Ask.Files` takes three requests that need no dialog. They are answered with `Done` or `Failed`:

<!-- blood: in fn shown(path: str, mut cx: native.Cx<Msg>) -->
```blood
system.ask(mut cx, .Files { tag: "usual", request: .OpenPath { path: path.clone() } })
system.ask(mut cx, .Files { tag: "show", request: .RevealPath { path: path.clone() } })
system.ask(mut cx, .Files { tag: "trash", request: .MoveToTrash { path: path.clone() } })
```

## Dropped files

A view with `native.WANTS_DROP` hears of files that are dropped on it, as paths. See
[The window](../window.md#what-is-dropped-on-it).

## Files that open the app

An app says which kinds of files it opens. Then it hears `system.Event.Open(path)` for a file that it was started with:

<!-- blood: in fn notes_app() -> system.App -->
```blood
system.App { id: "com.example.Notes", name: "Notes", opens: [appdata.FileType { name: "Note", extensions: ["note"], mime_types: ["text/x-note"] }] }
```

For an app with `opens` or `schemes`, `system.run` tells Linux with a desktop entry and Windows in the registry; the
latter was never run on Windows. On macOS the package of the app has to say it, see [Packaging](packaging.md).

## Platforms

| Platform | Reading and writing in jobs | Dialogs of `system` |
|---|---|---|
| Linux | works | tried on a virtual screen, against a stand-in desktop that the checks of `system` bring along |
| Windows | never run on Windows | written; the file dialogs were not checked |
| macOS | never run on a Mac | checked against GNUstep, never on a Mac |
| Terminal | `console` runs no jobs | no |
| iOS | the host runs no jobs, see below | picking, sharing and more, never run on iOS |
| Android, web | the hosts run no jobs | no |

The hosts for phones and for the browser have no `run_working`. On a phone, `appdata` finds the app's folders (see
[Storage](storage.md)), and reading a file there is up to your own code. On iOS the package `system` picks files,
pictures and shares, with a layer around the step of the app in place of `system.run`: see
[the notes for iOS](../../mobile/ios/README.md#asking-the-system-for-things).

In a browser there are no paths to the user's files. The package `web` picks files (`web.pick_files`), offers a
download (`web.download`) and keeps private files of the app (`web.read_file`, `web.write_file`). The answers come as
messages: see [web/README.md](../../web/README.md).

<!-- blood: new browser -->
```blood
pub fn choose() needs { web.Page } { web.pick_files("import") }

pub fn export(text: str) needs { web.Page } { web.download("notes.txt", std.bytes.of_str(text), "text/plain") }
```

## Traps

- A path from the command line, a drop or a link is input from outside. Check it before you write to it.
- `work.start` with the same name replaces the job that runs. Give a save and a load different names, or a load can
  cancel a save.
