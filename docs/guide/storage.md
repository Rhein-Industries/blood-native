# Storage

`appdata.Storage` keeps settings and other small values: text by key, at most 5 MiB. It is a plain value that you can
hold in your state. `appdata.StorageFile` writes it to disk and reads it back.

Nothing saves by itself. No host does it for you.

## A first sample

```blood
test "a value is kept and read back" (_seed: u64) {
    provide { std.sys.MemFs } {
        let opened = appdata.StorageFile.open("/data/notes")
        opened.storage.set("theme", "dark")?
        opened.file.save(mut opened.storage)?

        let again = appdata.StorageFile.open("/data/notes")
        assert again.storage.get("theme") == .Some("dark")
    }
}
```

`std.sys.MemFs` keeps the files of a test in memory.

## Where the files go

`appdata.AppDirs.of` gives the folders of an app:

```blood
pub fn notes_folder() -> Option<str> needs { std.sys.Env } {
    let dirs = appdata.AppDirs.of("com.example.Notes", appdata.Platform.host())?
    .Some(dirs.data.clone())
}
```

`AppDirs` has `data`, `cache` and `logs`. It is `.None` where the system has no folder for apps.

| Platform | `data` | `cache` |
|---|---|---|
| Linux | `$XDG_DATA_HOME`, else `~/.local/share` | `$XDG_CACHE_HOME`, else `~/.cache` |
| macOS, iOS | `~/Library/Application Support` | `~/Library/Caches` |
| Windows | `%APPDATA%` | `%LOCALAPPDATA%` |
| Android | the folder that the host puts into `$XDG_DATA_HOME` | the one in `$XDG_CACHE_HOME` |
| Web | none | none |

The app's id is added as the last folder. `logs` is inside `data`. On a phone pass `.Ios` or `.Android`:
`Platform.host()` cannot tell them from macOS and Linux.

## In an app

Open the storage in `main`, keep it and its file in the state, and save in `on` after a change:

<!-- blood: new app -->
```blood
pub struct State { pub storage: appdata.Storage, pub file: appdata.StorageFile, pub dark: bool, pub problem: str = "" }

pub enum Msg { Dark(bool) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(12.0)) { mut v =>
        base.switch(mut v, "dark", "Dark", s.dark) { on => Msg.Dark(on) }
        if !s.problem.is_empty() { v.text("problem", s.problem) }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) needs { std.sys.Fs } {
    match msg { .Dark(dark) => s.dark = dark }
    try {
        s.storage.set_as("dark", s.dark)?
        s.file.save(mut s.storage)?
    } catch {
        appdata.StorageFull.OverQuota { .. } => s.problem = "too large"
        appdata.StorageFull.Refused { .. } => s.problem = "refused"
        e => s.problem = "$e"
    }
}

pub fn main() -> u8 {
    provide { desktop.Host, desktop.Bell, std.sys.Host } {
        let dirs = appdata.AppDirs.of("com.example.Notes", appdata.Platform.host()) ?? return 1
        let opened = appdata.StorageFile.open(dirs.data)
        if opened.trouble is .Some(t) { std.sys.Stdio.eprintln("$t") }
        let dark = opened.storage.get_as<bool>("dark") ?? false
        let appdata.KeptStorage { storage, file, .. } = move opened
        desktop.run<State, Msg>("Notes", 320.0, 200.0, State { storage: move storage, file: move file, dark }, draw, on)
    }
}
```

A save adds one line to a log and flushes it to disk. That is short for a few settings, so `on` may do it. It runs on the
window's thread: do not save a large value on each letter.

Keep to one `StorageFile` for a folder. Do not open the folder again in a job while the app has it open.

An `on` with `needs` does not fit the `App` trait of `rig`, whose `on` asks for nothing. Keep the part that you want to test in a
function without `needs`.

`get_as` returns `.None` if the key is missing or does not hold such a value. For a struct, derive `std.Json` and give
new fields a default, or an older value no longer reads.

## `Storage`

| Function | What it does |
|---|---|
| `get(key)`, `has(key)`, `keys()`, `entries()` | read |
| `set(key, value)`, `remove(key)`, `clear()` | change; `set` fails with `appdata.StorageFull` over the quota |
| `get_as<T>(key)`, `set_as(key, value)` | the same for a JSON value |
| `has_unsaved()`, `take_unsaved()` | the changes that were not written yet |
| `watch()`, `heard(watcher)` | several parts of an app hear of each other's changes |

`appdata.Storage.new(quota)` and `StorageFile.open(folder, quota)` set another limit than `appdata.STORAGE_QUOTA`.

## What is on disk

`StorageFile` writes two files in its folder: `storage.json`, a JSON object of strings that is only ever replaced
whole, and `storage.log`, the changes since. A program that dies in the middle of a write loses at most that write.
`save` adds to the log, and writes `storage.json` anew once the log has grown. `close` saves and folds the log into
`storage.json`.

`open` does not fail. Look at `trouble`:

- `SetAside`: the file was damaged. It is now `storage.json.corrupt`, and the app starts empty.
- `OnlyMemory`: the files could not be read or set aside. They are never written, and what the app keeps lasts only as
  long as it runs. Tell the user.

## In the browser

There are no files. `web.saved`, `web.save` and `web.erase` keep values in the browser, for this app and this address:

<!-- blood: new browser -->
```blood
pub fn remember(name: str) -> bool needs { web.Page } { web.save("name", name) }

pub fn recall() -> Option<str> needs { web.Page } { web.saved("name") }
```

`save` returns `false` if the browser did not keep the value. Most browsers stop at 5 MB. For more there are the
private files of the app, with `web.write_file` and `web.read_file`.

## Other things that are kept

- The size and place of the window: `system.run` does that, unless `keeps_window` of `system.App` is off.
- What a user is in the middle of on a phone: see the notes for [iOS](../../mobile/ios/README.md) and
  [Android](../../mobile/android/README.md).

## Traps

- There is no store for secrets. Nothing here uses the keychain or the secret service of a system. `storage.json` is
  readable text.
- Do not call `open` or `save` in `draw`, which runs often.
- `set` on a `Storage` changes memory only. Call `save`.
