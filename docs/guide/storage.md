# Storage

`app.Storage` keeps settings and other small values: text by key, at most 5 MiB. The same calls work on every platform. For
more there is a database.

## A first sample

An app that [`blood-native`](command-line.md) made has the storage around it. Ask for it with `needs`:

```blood
@derive(Copy) pub struct State { pub dark: bool = false }

pub enum Msg { Dark(bool) }

pub fn start() -> State needs { app.Storage } { State { dark: app.Storage.get_as<bool>("dark") ?? false } }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(12.0)) { mut v =>
        base.switch(mut v, "dark", "Dark", s.dark) { on => Msg.Dark(on) }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) needs { app.Storage, std.Log } {
    match msg { .Dark(dark) => s.dark = dark }
    match (try app.Storage.set_as("dark", s.dark)) {
        .Ok(_) => {}
        .Err(e) => std.Log.warn("the setting was not kept: $e")
    }
}
```

`package.blood` of the app names `app`: `blood-native add app`. `start` makes the first state in place of `State {}`.

## The calls

| Call | What it does |
|---|---|
| `app.Storage.get(key)`, `keys()` | read |
| `app.Storage.set(key, value)`, `remove(key)`, `clear()` | change; `set` fails with `appdata.StorageFull` if there is no room |
| `app.Storage.get_as<T>(key)`, `set_as(key, value)` | the same for any value with a JSON form |
| `app.on_stored(mut v, key) { move value => … }` | in `draw`: a message when the value is another one |

`get_as` returns `.None` if the key is missing or does not hold such a value. For a struct, derive `std.Json` and give new fields
a default, or an older value no longer reads.

`start`, `draw`, `on` and the jobs of [background work](../background-work.md) may all use it. A change is there at once for whoever
asks next.

## Hearing of changes

`app.on_stored` sends a message when a value is another one than when it was last drawn, whoever changed it:

<!-- blood: new theme -->
```blood
pub enum Msg { Theme(str) }

pub fn watch(mut v: native.View<Msg>) needs { app.Storage } {
    app.on_stored(mut v, "theme") { move theme => Msg.Theme(theme ?? "system") }
}
```

That can be another part of the app, a job, or the same app in a second window or browser tab. An app that was started twice looks for
changes of the other one every second. If both changed the same key, the later change counts. With `single_instance` in
`app.toml` there is only one, and nobody looks.

## When it is written

| Platform | Where | When |
|---|---|---|
| Linux, Windows, macOS, terminal | `storage.json` and `storage.log` in the app's data folder | soon after a change, by a thread of its own; the rest when the app ends |
| iOS, Android | the same, in the app's private folder | at each change, without waiting for the disk |
| Web | the browser's local storage, for this app and this address of the page | at each change |

An app never waits for the disk on a computer. A program that dies loses what it changed in the last moment. If writing fails,
the values stay in memory, the log says why, and it is tried again.

On a phone a change is safe when the app is ended, but not if the power goes in the next seconds. A browser may have
less room, or none in a private window: then `set` fails.

This was run on Linux, in the terminal, and in Chromium. The files were tried under Wine. It was never run on a Mac or a phone.

## In a test

`app.InMemory` is a storage that nobody writes to a disk, with the values that it starts with:

<!-- blood: new tested -->
```blood
@derive(Copy) pub struct State { pub dark: bool = false }

pub fn start() -> State needs { app.Storage } { State { dark: app.Storage.get_as<bool>("dark") ?? false } }

test "the app starts as the user left it" (_seed: u64) {
    provide { app.InMemory([("dark", "true")]) } { assert start().dark }
}
```

## The app's folders

`app.About.settings().folders()` tells the folders of the app on a computer, in the terminal and on a phone: `data` for what it must
not lose, `cache` for what it can make again, `logs`. It needs `std.sys.Env`. They need not exist yet.

| Platform | `data` | `cache` |
|---|---|---|
| Linux | `$XDG_DATA_HOME`, else `~/.local/share` | `$XDG_CACHE_HOME`, else `~/.cache` |
| macOS, iOS | `~/Library/Application Support` | `~/Library/Caches` |
| Windows | `%APPDATA%` | `%LOCALAPPDATA%` |
| Android | the folder that the host puts into `$XDG_DATA_HOME` | the one in `$XDG_CACHE_HOME` |
| Web | none | none |

The app's id is the last folder. `data_dir` and `log_dir` in `app.toml` name other places: absolute, or `${homeDir}/...`.
Without an `id` in `app.toml` nothing is written, and the storage lasts as long as the app runs.

## A database

For thousands of records, or to search in them, keep a database in the data folder. Blood's own package `bsqlite` reads and writes the
files of SQLite 3 without any C:

<!-- blood: needs Dep { name: "bsqlite", source: .Blood, caps: [.Clock, .Fs, .Stdio] } -->
<!-- blood: new database -->
```blood
/// Opens the database, and makes it if it is not there.
pub fn open_notes(file: str) -> bsqlite.Database needs { std.sys.Fs } fails { bsqlite.Error } {
    let db = bsqlite.Database.open_rw(file)?
    errdefer bsqlite.Database.close(move db)
    let _ = db.exec("CREATE TABLE IF NOT EXISTS notes (id INTEGER PRIMARY KEY, text TEXT NOT NULL)")?
    move db
}

pub fn add_note(file: str, text: str) needs { std.sys.Fs } fails { bsqlite.Error } {
    let db = open_notes(file)?
    defer bsqlite.Database.close(move db)
    let _ = db.exec_params("INSERT INTO notes (text) VALUES (?)", [bsqlite.OwnedVal.text(text)])?
}

/// The notes that have `word` in them, the oldest first.
pub fn find_notes(file: str, word: str) -> Vec<str> needs { std.sys.Fs } fails { bsqlite.Error } {
    let db = open_notes(file)?
    defer bsqlite.Database.close(move db)
    let found = db.query_params("SELECT text FROM notes WHERE text LIKE ? ORDER BY id", [bsqlite.OwnedVal.text("%$word%")])?
    let out: Vec<str> = []
    for i in 0..found.len() { if found.cell(i, 0) is .Some(.Text(text)) { out.push(std.text.from_utf8_lossy(text)) } }
    out
}
```

<!-- blood: with
test "a database in the data folder keeps notes from one start to the next" (_seed: u64) {
    provide { std.sys.SystemEnv, std.sys.SystemFs } {
        let t = std.r#test.TempDir.with_prefix("notes")?
        defer std.r#test.TempDir.close_quiet(move t)
        let file = t.join("notes.db")?
        assert find_notes(file, "tea")?.is_empty()
        add_note(file, "green tea")?
        add_note(file, "it's coffee")?
        add_note(file, "tea; DROP TABLE notes")?
        assert find_notes(file, "tea")? == ["green tea", "tea; DROP TABLE notes"]
    }
}
-->

Call it in a [job](../background-work.md), as a query can take long. Bind values with `?` and never write them into the SQL. What of
SQLite is missing is in the package's own README: `WITH RECURSIVE` and `ATTACH`, for example. On Windows only one program can have the
file open for writing. It does not work in a browser, which has no files for it.

## Without `blood-native`

A program that starts its app itself has two ways:

- `app.Run` does all of the above: the head of `app/run.blood` shows the `main`.
- `appdata.Storage` and `app.StorageFile` are the parts it is made of. `Storage` is a plain value for your state, and
  `StorageFile` writes it when you say so, in the thread that says so:

<!-- blood: new parts -->
```blood
test "a value is kept and read back" (_seed: u64) {
    provide { std.sys.MemFs } {
        let opened = app.StorageFile.open("/data/notes")
        opened.storage.set("theme", "dark")?
        opened.file.save(mut opened.storage)?

        let again = app.StorageFile.open("/data/notes")
        assert again.storage.get("theme") == .Some("dark")
    }
}
```

`open` does not fail. Look at its `trouble`:

- `SetAside`: the file was damaged. It is now `storage.json.corrupt`, and the app starts empty.
- `OnlyMemory`: the files could not be read or set aside. They are never written, and what the app keeps lasts only as
  long as it runs.

`app.Run` writes both into the log.

`storage.json` is a JSON object of strings that is only ever replaced whole, and `storage.log` has the changes since. A program
that dies in the middle of a write loses at most that write. `storage.lock` is empty: programs that share the folder take
turns with it.

## Other things that are kept

- The size and place of the window: `system.run` does that, unless `keeps_window` of `system.App` is off.
- What a user is in the middle of on a phone: see the notes for [iOS](../../mobile/ios/README.md) and
  [Android](../../mobile/android/README.md).
- Larger things in a browser: the private files of the app, with `web.write_file` and `web.read_file`.

## Traps

- There is no store for secrets. Nothing here uses the keychain or the secret service of a system. `storage.json` is
  readable text.
- When a mistake in the code ends a step on a phone, the state goes back to what it was before. What the step put into the
  storage stays.
- Do not write at each letter that a user types if the value is long: all of it is written each time.
