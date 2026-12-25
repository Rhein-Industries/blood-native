# The desktop around the window

The package `system` asks the desktop for things on behalf of your app: file dialogs, message boxes, notifications, the
clipboard, an icon in the panel, shortcuts that work everywhere, the place of the window, media keys and more. Linux
does all that its desktops offer. The parts for macOS and Windows are new: the one for Windows has only run under Wine, the
one for macOS only against GNUstep, a stand-in for AppKit.

`blood show system.Ask` lists every request with its answer, `blood show system.Event` everything an app can hear.

## Ask, and hear the answer

Start the app with `system.run` instead of `desktop.run`. Ask from `on`; the answer comes as a message, because the person
may take their time. Each request has a `tag`, a name you choose, and gets one answer with the same tag. The manifest of
your package has to say `Dep { name: "system", allow_ffi: true }`.

<!-- blood: needs Dep { name: "system", allow_ffi: true } -->
```blood
pub struct State { pub paths: Vec<str> = [], pub trouble: str = "" }
pub enum Msg { Import, System(system.Event) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    system.listen(mut v) { move e => Msg.System(e) }
    base.button(mut v, "import", "Import…", .Import)
    v.text("files", "${s.paths.len()} files")
    v.text("trouble", s.trouble)
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Import => {
            let dialog = appdata.FileDialog { filters: [appdata.FileFilter.new("Text", ["txt", "md"])] }
            system.ask(mut cx, .Files { tag: "import", request: dialog.open(.Files, true) })
        }
        .System(.Files { tag: "import", paths }) => s.paths = paths.clone()
        .System(.Failed { why, .. }) => s.trouble = why.clone()
        .System(_) => {}
    }
}

pub fn main() -> u8 {
    provide { desktop.Host, desktop.Bell, system.Backend, std.sys.Host } {
        system.run<State, Msg>(system.App { id: "com.example.Notes", name: "Notes" }, State {}, draw, on)
    }
}
```

`id` is a name nobody else has. The desktop knows your app by it, so never change it.

## When something does not work

A request that fails is answered with `Event.Failed`. `why` is a sentence for a log, `reason` is for the app to decide by:

| `reason` | What it means |
|---|---|
| `.Unavailable` | this system, or what runs on it now, has no such thing: hide the button |
| `.Denied` | the person or the system said no |
| `.Invalid` | the request makes no sense |
| `.Missing` | what it is about is not there |
| `.Withdrawn` | the app took it back before it was done |
| `.Broken` | anything else |

Failures are also written to standard error, unless `App.logs` is off. Someone who closes a dialog is no failure: the
answer then has no files, no button or no color.

## Paths

Every path in a request is whole, from the root or on Windows from a drive or a share: opening, showing and trashing a
file, `CopyFiles` and the recent files. A relative one is `.Invalid` on every system before anything happens, because it
would be read against the folder of whoever started the app.

## Message boxes and menus

Enter presses `preferred`. A box that names none and has a `destructive` button gives Enter to the button that cancels,
else to the last one that loses nothing, on Linux and Windows. On macOS Enter then presses none.

A menu item with a role, such as `menus.standard(.Quit)`, is carried out by the system on macOS and Linux. Linux also
tells it as `MenuChosen`, so do not do it a second time. Windows only tells it.

## The window and the displays

`Event.Window` and `Event.Displays` come once at the start and at every change. `Ask.Window` changes the window: its mode, its size and place,
the middle of a display, or a placement that you kept earlier, fitted to the displays there are now. For its one window an
app need not keep that itself, because `App.keeps_window` is on.

A window that fills the screen gets its normal mode when you give it a size or a place, or put it in the middle.

On Wayland the desktop places the windows. There a place is refused as `.Unavailable`, and `x`, `y` and `frame` are none.

`App.starts_hidden` starts the app without showing its window. With `v.quit_mode(.Asked)` it also goes on after the window
was closed, as an app in the panel does.

## Links, files and shared texts

`App.schemes` and `App.opens` say what your app opens. On Linux and Windows it writes that down for the desktop as it
starts, on Linux unless an installer did.
Then these events come, whether the app was running or not: `Link` for a link, `Open` for a file, `Shared` for a
text from another app, which Linux and Windows do not have. Anyone can make a link, so check what is in it.

## A program around the app

A program can answer requests in place of the desktop, with a file picker or a share sheet of its own, or in a test. It
provides a `system.Provider` and calls `system.run_in`, or `system.run_working_in` for an app with background work. It is asked about
files, sharing and every URL that leaves the app, also those of links in the window.

```blood
layer Library: system.Provider {
    fn answer(a: system.Ask) -> system.Reply {
        match a {
            .Files { tag, request: .Open { .. } } => .Now(.Files { tag: tag.clone(), paths: ["/library/a.txt"] })
            _ => .Desktop
        }
    }
}

// `main` provides these as above, and `desktop.Alone` for `native.Outside`.
pub fn run_with_library() -> u8 needs { desktop.Host, desktop.Bell, system.Backend, native.Outside, std.sys.Host } {
    provide { Library } {
        system.run_in<State, Msg>(system.App { id: "com.example.Notes", name: "Notes" }, State {}, draw, on)
    }
}
```

A program in C has the same for every request with `bn_sys_provide` of `system/host/system_host.h`.
