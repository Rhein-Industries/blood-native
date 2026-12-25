# Background work

`draw` and `on` run on the window's thread. While one of them works, the window stands still. Keep both short: a
hundredth of a second is fine, a second is not. This page shows what to do with the rest.

| You want to | Use |
|---|---|
| do something later or every second | [`cx.after` and `v.every`](#later-and-again) |
| read a file, run a program, compute for long | [`work.start`](#slow-work) |
| show whether something is loading, there or failed | [`work.Load`](#loading-a-value) |
| do long work without threads | [slices](#long-work-in-slices) |
| move something on screen | `style.Transition`, a [motion or a value](guide/animation.md), or [`v.animate`](#motion) in a component |

For requests and WebSockets, which run in jobs as well, see [Networking](networking.md).

## Later and again

`cx.after(ms, msg, key)` sends your own app a message after so many milliseconds. `v.every(key, ms, msg)` sends one
again and again, for as long as `draw` declares it:

```blood
pub struct State { pub query: str = "", pub found: str = "", pub seconds: u64 = 0 }

pub enum Msg { Query(str), Clear, Search, Tick }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(12.0)) { mut v =>
        v.field("query", native.Field { text: s.query.clone(), hint: "Search" }, style.new()) { move t => Msg.Query(move t) }
        v.button("clear", "Clear", .Clear)
        if !s.found.is_empty() {
            v.text("found", "${s.found}, ${s.seconds} seconds ago")
            v.every("age", 1000.0, .Tick)
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Query(text) => {
            s.query = move text
            cx.after(300.0, .Search, "search")
        }
        .Clear => {
            s = State {}
            cx.stop("search")
        }
        .Search => {
            s.found = "Results for ${s.query}"
            s.seconds = 0
        }
        .Tick => s.seconds += 1
    }
}
```

The search starts 300 milliseconds after the last letter. A timer with a key takes the place of the one that has
this key already, so typing puts it off. `cx.stop(key)` stops it. The clock runs only while there is a result: there is
nothing to stop, as it ends when it is no longer declared.

A test does not wait for real. `rig` has its own clock:

```blood
impl rig.App<Msg> for State {
    fn draw(s: Self, mut v: native.View<Msg>) { draw(s, mut v) }
    fn on(mut s: Self, move msg: Msg, mut cx: native.Cx<Msg>) { on(mut s, move msg, mut cx) }
}

test "the search waits until the user stops typing" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<State, Msg>(State {})
        r.move_focus(native.id(["page", "query"]))
        r.type("bl")
        r.wait(200.0)
        r.type("ood")
        r.wait(200.0)
        assert !r.shows(["page", "found"])
        r.wait(200.0)
        assert r.has_text("Results for blood, 0 seconds ago")
        r.wait(2000.0)
        assert r.has_text("Results for blood, 2 seconds ago")
    }
}
```

## Slow work

The package `work` does jobs on other threads and brings the result back as a message. Name the kinds of work in an
enum, and do them in one function:

<!-- blood: new words -->
<!-- blood: with
pub struct State { pub path: str = "", pub lines: u64 = 0, pub words: Option<u64> = .None, pub busy: bool = false, pub problem: str = "" }
-->
```blood
pub enum Job { Count(str) }

@derive(Copy) pub struct Counts { pub lines: u64 = 0, pub words: u64 = 0 }

pub enum Msg {
    Path(str)
    Count
    Stop
    Lines(u64)
    Counted(Result<Counts, work.Failure>)
}

fn do_job(move job: Job, mut t: work.Task<Msg>) -> Msg needs { std.sys.Fs } {
    match move job {
        .Count(path) => .Counted(try {
            let n = Counts {}
            for line in work.read_text(path)?.lines() {
                for word in line.split(" ") { if !word.is_empty() { n.words += 1 } }
                n.lines += 1
                if !t.latest(.Lines(n.lines)) { break }
            }
            n
        })
    }
}
```

What the function returns goes to `on`. On the way, `t.latest(msg)` reports progress: the app gets only the newest
report, so you can send as many as you like. The result replaces a report that still waits, so it has to say the last state
itself, as the lines do here. `t.tell(msg)` sends a part of the result, which arrives for sure and in
order. Both return `false` once nobody waits for the work any more. Stop then.

The function runs on another thread and cannot see the state. Put everything it needs into the job.

`on` starts the work and hears of it:

```blood
pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Path(text) => s.path = move text
        .Count => {
            s.busy = true
            s.problem = ""
            work.start(mut cx, "count", Job.Count(s.path.clone()))
        }
        .Stop => {
            work.cancel(mut cx, "count")
            s.busy = false
        }
        .Lines(n) => s.lines = n
        .Counted(result) => {
            s.busy = false
            match move result {
                .Ok(n) => {
                    s.lines = n.lines
                    s.words = .Some(n.words)
                }
                .Err(e) => s.problem = "$e"
            }
        }
    }
}
```

`"count"` is the name of the work. Only one piece of work has a name at a time: starting another one replaces it, and
the old answer is never heard. That is what a search wants that runs again with each letter.

The app has to be started with the function, and `main` provides what the work reaches for:

<!-- blood: with
pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(12.0)) { mut v =>
        base.input(mut v, "path", s.path, title: "File") { t => Msg.Path(t.clone()) }
        if s.busy { base.button(mut v, "stop", "Stop", .Stop, variant: .Outline) } else { base.button(mut v, "count", "Count", .Count) }
        v.text("lines", "${s.lines} lines")
        if s.words is .Some(n) { v.text("words", "$n words") }
        if !s.problem.is_empty() { v.text("problem", s.problem) }
    }
}
-->
<!-- blood: with
impl rig.App<Msg> for State {
    fn draw(s: Self, mut v: native.View<Msg>) { draw(s, mut v) }
    fn on(mut s: Self, move msg: Msg, mut cx: native.Cx<Msg>) { on(mut s, move msg, mut cx) }
}

test "the end of the work says the last number of lines" {
    provide { std.sys.Host, std.tasks.PoolTasks, native.Gauge.Estimate } {
        let path = "${std.sys.temp_dir()}/blood-native-docs-words.txt"
        assert (try std.sys.Fs.write(path, std.bytes.of_str("one two\n\nthree\n"))) is .Ok(_)
        let r = rig.start<State, Msg>(State { path: path.clone() })
        r.press(["page", "count"])
        for p in work.answers<Job, Msg>(std.mem.take(mut r.asked), do_job) { r.signal(.Post(p.clone())) }
        let _ = try std.sys.Fs.remove(path)
        assert r.has_text("3 lines") && r.has_text("3 words")
    }
}
-->
```blood
pub fn main() -> u8 {
    provide { desktop.Host, desktop.Bell, std.sys.Host, std.tasks.PoolTasks } {
        desktop.run_working<State, Msg, Job>("Words", 360.0, 240.0, State {}, draw, on, do_job)
    }
}
```

Add `Dep { name: "work" }` to `package.blood`. The library has to be part of your workspace for this:
[The library beside the app](project-structure.md#the-library-beside-the-app).

`work.start` takes more, by name:

| Option | What it does |
|---|---|
| `within: ["results"]` | ends the work when that node is no longer shown |
| `limit: 5000.0`, `late: .Some(msg)` | ends it after so many milliseconds, and says so |
| `group: "previews"` | lets `work.cancel_group` end several at once |
| `lasts: true` | lets it finish after the window has closed, for a file that is being saved |

`work.read`, `work.write`, `work.list` and others handle files, with limits and with errors that people can read.
`work.run` runs a program and returns what it wrote. It ends the program after 30 seconds unless `limit` says
otherwise; `work.talk` hands over each line as it comes and has no limit of its own. A program ends with its work: it and
what it started are asked to end, and ended a quarter of a second later. `blood map --sig work` lists them all, and `examples/foldersizes` is an
app that lists, counts and runs a program at once.

## Loading a value

A value that has to be fetched is in one of several stages. `work.Load` keeps them together, so you do not need a
flag, an error and a value side by side:

<!-- blood: new notes -->
```blood
pub struct Notes { pub folder: str = "", pub names: work.Load<Vec<str>, work.Failure> = work.Load.new() }

pub enum NotesMsg { Open(str), Again, Got(Result<Vec<str>, work.Failure>) }
pub enum NotesJob { List(str) }

pub fn on_notes(mut s: Notes, move msg: NotesMsg, mut cx: native.Cx<NotesMsg>) {
    let load = false
    match move msg {
        .Open(folder) => {
            s.folder = move folder
            load = s.names.wants(s.folder)
        }
        .Again => load = s.names.again()
        .Got(r) => s.names.take(move r)
    }
    if load { work.start(mut cx, "names", NotesJob.List(s.folder.clone())) }
}

pub fn draw_notes(s: Notes, mut v: native.View<NotesMsg>) {
    v.view("notes", style.new().gap(8.0)) { mut v =>
        if s.names.error is .Some(e) { base.alert(mut v, "error", "These notes cannot be shown", text: "$e", destructive: true) }
        if s.names.is_pending() { base.spinner(mut v, "wait") }
        for name in s.names.value ?? [] { v.text(name, name) }
        base.button(mut v, "again", "Look again", .Again, busy: s.names.is_loading())
    }
}
```

`wants` starts a load only if the source is another one than before. While it loads again, and after a failure, the
old value stays, so the list does not flicker.

## Testing it

A test does the work right away. `work.answers` takes what the app has asked for and returns the messages:

```blood
fn do_notes(move job: NotesJob, mut _t: work.Task<NotesMsg>) -> NotesMsg needs { std.sys.Fs } {
    match move job { .List(folder) => .Got(try { [e.name.clone() for e in work.list(folder)?] }) }
}

impl rig.App<NotesMsg> for Notes {
    fn draw(s: Self, mut v: native.View<NotesMsg>) { draw_notes(s, mut v) }
    fn on(mut s: Self, move msg: NotesMsg, mut cx: native.Cx<NotesMsg>) { on_notes(mut s, move msg, mut cx) }
}

test "a folder that is not there is reported" {
    provide { std.sys.Host, std.tasks.PoolTasks, native.Gauge.Estimate } {
        let r = rig.start<Notes, NotesMsg>(Notes { folder: "/nowhere" })
        r.press(["notes", "again"])
        assert r.shows(["notes", "wait"])
        for p in work.answers<NotesJob, NotesMsg>(std.mem.take(mut r.asked), do_notes) { r.signal(.Post(p.clone())) }
        assert r.has_text("These notes cannot be shown")
        assert !r.shows(["notes", "wait"])
    }
}
```

## Long work in slices

`cx.after(0.0, msg)` comes back as soon as the window has shown this update and heard what else is waiting. Do a slice
of the work for each message, and the window stays alive, shows how far it is and can stop it. The work runs on the
window's thread, so it can use the state:

<!-- blood: new slices -->
```blood
@derive(Copy) pub struct Search { pub next: u64 = 0, pub end: u64 = 0, pub primes: u64 = 0 }

@derive(Copy) pub enum SearchMsg { Begin, Slice, Cancel }

const SLICE: u64 = 2000

pub fn draw_search(s: Search, mut v: native.View<SearchMsg>) {
    v.view("page", style.new().fill().center().gap(12.0)) { mut v =>
        v.text("found", "${s.primes} primes below ${s.next}")
        if s.next < s.end {
            base.progress(mut v, "bar", .Some(s.next.to_f64() / s.end.to_f64() * 100.0), label: "Search", style: style.new().w(200.0))
            base.button(mut v, "cancel", "Cancel", .Cancel, variant: .Outline)
        } else {
            base.button(mut v, "begin", "Begin", .Begin)
        }
    }
}

pub fn on_search(mut s: Search, move msg: SearchMsg, mut cx: native.Cx<SearchMsg>) {
    match msg {
        .Begin => {
            s = Search { end: 100000 }
            cx.after(0.0, .Slice)
        }
        .Slice => if s.next < s.end {
            let to = std.num.min(s.next + SLICE, s.end)
            for n in s.next..to { if is_prime(n) { s.primes += 1 } }
            s.next = to
            cx.after(0.0, .Slice)
        }
        .Cancel => s.end = s.next
    }
}

fn is_prime(n: u64) -> bool {
    if n < 2 { return false }
    let d: u64 = 2
    while d * d <= n {
        if n % d == 0 { return false }
        d += 1
    }
    true
}
```

## Threads of your own

Code that already has a thread, such as a C library that calls back, sends the app a message with `desktop.tell`. It
comes to `on` as if a view had sent it. `examples/foldersizes` does not need this, and most apps will not either.

## Motion

Small changes of look need no work from the app. Give the style a `transition`, and the host runs it on the display's
clock:

<!-- blood: new motion -->
```blood
pub fn lamp(on: bool, mut v: native.View<bool>) {
    let look = style.new().size(24.0, 24.0).rounded(12.0).transition(style.Transition { ms: 200.0 })
    v.pressable("lamp", (move look).bg(if on { style.rgb(0xf5b301) } else { style.rgb(0xd0d7de) }), !on, label: "Lamp") { mut _v => () }
}
```

A component that computes its own motion calls `v.animate()` for one more frame, or `v.wake(at)` to be drawn at a
certain time. It goes by `v.env().now` and stands still if `v.env().reduced_motion` is set.
