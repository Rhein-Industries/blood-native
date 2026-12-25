# Testing and debugging

Two packages run an app without a window. `rig` is small and sends events straight to nodes, which suits components.
`testing` uses the app as a person would and refuses what a window would refuse. Tests run with `blood test`, without a
display and without real time.

## A first test

```blood
pub struct State { pub name: str = "", pub greeting: str = "" }

pub enum Msg { Name(str), Greet }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(8.0)) { mut v =>
        v.field("name", native.Field { text: s.name.clone(), hint: "Name" }, style.new()) { move t => Msg.Name(move t) }
        v.button("greet", "Greet", .Greet, enabled: !s.name.is_empty())
        if !s.greeting.is_empty() { v.text("greeting", s.greeting) }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Name(t) => s.name = move t
        .Greet => s.greeting = "Hello, ${s.name}"
    }
}

impl rig.App<Msg> for State {
    fn draw(s: Self, mut v: native.View<Msg>) { draw(s, mut v) }
    fn on(mut s: Self, move msg: Msg, mut cx: native.Cx<Msg>) { on(mut s, move msg, mut cx) }
}

test "the app greets by name" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<State, Msg>(State {})
        assert !r.shows(["page", "greeting"])
        r.move_focus(native.id(["page", "name"]))
        r.type("Ada")
        r.press(["page", "greet"])
        assert r.has_text("Hello, Ada")
        assert r.app.state.name == "Ada"
    }
}
```

By habit tests go into files that end in `_tests.blood`. Run them with `blood test`, or `blood test app -k "greets"` for those
whose name has that text. In an app, `blood-native test` does the same and can write a JUnit report: see
[Command line](command-line.md#the-commands). The package has to depend on `rig`.

A node is named by its path of keys, the same keys that `draw` gives. `native.Gauge.Estimate` measures texts roughly,
without fonts, so tests do not depend on the machine.

## What a rig can do

| Call | What it does |
|---|---|
| `r.press(path)` | presses the node |
| `r.type(text)`, `r.key("Escape", mods)` | types where the focus is; presses one key |
| `r.move_focus(id)`, the field `focus` | moves the focus; where it is |
| `r.send(id, input)` | says something to a node as a platform would, such as `.Text("x")` |
| `r.tap`, `r.click`, `r.swipe`, `r.hold`, `r.pinch`, `r.turn_wheel` | fingers, mouse and wheel at points such as `r.center(path)` |
| `r.drag_over`, `r.drop`, `r.paste` | things from other programs |
| `r.wait(ms)` | lets time pass, with every timer and frame in it |
| `r.shows(path)`, `r.has_text(t)`, `r.texts()`, `r.frame(path)` | what is on screen |
| `r.access(path)`, `r.act(path, name)`, `r.announced()` | what a screen reader is told and does |
| `r.tell([facts])`, `r.set_time(unix)` | the settings of the system and the clock |
| `r.close()`, `r.leave()`, `r.reopen()`, `r.go_back()` | the window and the app |
| the fields `asked`, `clipboard`, `quit`, `code` | what the app asked of the platform |

`rig.start(state, native.Env { width: 390.0, height: 844.0, touch: true })` starts in a window of another size, or with
fingers.

## As a user would

The package `testing` is stricter. You name nodes with a selector, and a step that a window would not let a user take
fails: a press on something disabled, hidden or covered, or typing where nothing can be typed. The message says why and
shows the views around the place. This tests the same app:

<!-- blood: needs Dep { name: "testing" } -->
```blood
test "the app greets a user by name" {
    let d = testing.open(State {}, draw, on, width: 460.0, height: 420.0)
    d.expect_disabled("id:greet")
    d.type_text("id:name", "Ada")
    d.press("role:button[Greet]")
    d.expect_text("id:greeting", "Hello, Ada")
    assert d.state().name == "Ada"
}
```

What an app asks of the system goes out as a post. `answer` plays the person or the system on the other side:

<!-- blood: needs Dep { name: "system", allow_ffi: true } -->
```blood
pub enum Ask { Delete, Told(system.Event) }

pub struct Notes { pub left: u64 = 3 }

pub fn notes(s: Notes, mut v: native.View<Ask>) {
    system.listen(mut v) { move e => Ask.Told(e) }
    v.view("page", style.new()) { mut v =>
        v.button("delete", "Delete all", .Delete)
        v.text("left", "${s.left} notes")
    }
}

pub fn on_ask(mut s: Notes, move msg: Ask, mut cx: native.Cx<Ask>) {
    match move msg {
        .Delete => system.ask(mut cx, .Alert { tag: "delete", alert: system.Alert { title: "Delete all?", buttons: ["Cancel", "Delete"] } })
        .Told(.Chosen { tag: "delete", button: .Some(1) }) => s.left = 0
        .Told(_) => {}
    }
}

/// Presses the second button of every message box.
fn agrees(p: native.Post) -> Vec<native.Post> {
    match system.Ask.of(p) {
        .Some(.Alert { tag, .. }) => [system.Event.Chosen { tag: tag.clone(), button: .Some(1) }.post()]
        _ => []
    }
}

test "deleting asks first" {
    let d = testing.open(Notes {}, notes, on_ask, answer: .Some(agrees))
    d.press("id:delete")
    assert d.asked("system").len() == 1
    d.expect_text("id:left", "0 notes")
}
```

`testing/package.blood` lists all there is: keys that stay down, composing with an input method, pasting pictures and
files, menus, the clock, the tree that a screen reader meets. For the whole message of a failure, and for the steps before
a trap in the app, pass `print: .Some(say)` with `fn say(text: str) { let _ = dbg(text.clone()) }`.

## Jobs, the network and the desktop

A rig runs no jobs. `work.answers` does what the app has asked for and returns the messages:

```blood
pub enum Job { Double(u64) }

pub enum Answer { Start, Got(u64) }

pub fn do_job(move job: Job, mut _t: work.Task<Answer>) -> Answer {
    match move job { .Double(n) => .Got(n * 2) }
}

pub struct Sum { pub n: u64 = 0 }

impl rig.App<Answer> for Sum {
    fn draw(s: Self, mut v: native.View<Answer>) {
        v.view("page", style.new()) { mut v =>
            v.button("go", "Go", .Start)
            v.text("n", "${s.n}")
        }
    }
    fn on(mut s: Self, move msg: Answer, mut cx: native.Cx<Answer>) {
        match msg {
            .Start => work.start(mut cx, "double", Job.Double(21))
            .Got(n) => s.n = n
        }
    }
}

test "a job brings its result" {
    provide { native.Gauge.Estimate, std.tasks.PoolTasks } {
        let r = rig.start<Sum, Answer>(Sum {})
        r.press(["page", "go"])
        for p in work.answers<Job, Answer>(std.mem.take(mut r.asked), do_job) { r.signal(.Post(p.clone())) }
        assert r.has_text("42")
    }
}
```

For the network provide `net.Scripted`, see [Networking](../networking.md#tests). For the desktop, make the answer
yourself and send it: `r.signal(.Post(system.Event.Files { tag: "open", paths: ["/a.txt"] }.post()))`. To see what the
app asked for, compare with `system.Ask.of(post)`. For files, provide `std.sys.MemFs`.

## Tests in a terminal

`console.open` drives an app in a terminal that is not there. You name nodes with a selector, and a step that a user
could not take fails: a press on something disabled, covered or not there.

<!-- blood: needs Dep { name: "console", caps: [.Clock, .Env, .Fs, .Process, .Stdio], allow_ffi: true } -->
<!-- blood: needs Dep { name: "terminal", source: .Blood, caps: [.Env], allow_ffi: true } -->
```blood
test "the app greets in a terminal" {
    provide { std.sys.SystemFs } {
        let d: console.Driver<State, Msg> = console.open(State {})
        d.type_text("id:name", "Ada")
        d.press("role:button[Greet]")
        assert d.shows("text:Hello, Ada")
        assert d.screen().contains("Hello, Ada")
        assert d.state().name == "Ada"
    }
}
```

`Driver` also has `key`, `paste`, `hover`, `drag`, `wheel`, `wait` and `resize`.

## Real windows

`rig` and `console` check your logic and the core's layout. They do not check what a platform does. Look at the app in a
real window before you release it. On Linux the repository's own checks drive real GTK widgets (`checks/`), under a
virtual X server with `xvfb-run`.

## Debugging

- `dbg(value)` prints the value to standard error and returns it. It works in `draw`, `on` and jobs. It prints nothing
  in a browser, and release builds leave it out: `blood build` without `--dev` makes one. For a message that has to
  stay, use `std.sys.Stdio.eprintln`, which needs `std.sys.Stdio`.
- `draw` runs at least twice for an event that sends something (see [State and messages](../state.md#drawing-twice)), so
  a `dbg` in it prints more than once.
- A trap ends a desktop app and prints why. A terminal app prints it after it has ended, or writes it to the file of
  `--log-file`, see [Command line](command-line.md#terminal-apps). While it runs, Ctrl+H, then E, shows what was printed
  on standard error.
- On Android, `adb logcat -s blood` shows what the app prints.
- In a browser the error goes to the page, with the name of the trap. A release build names the function by a number.
- `blood test --last` shows the last report again, and `--failed` runs the failures only.

The library has no inspector for a running app, and no hot reload.

## Traps

- A path in `press` or `shows` that is wrong makes `press` fail, but `shows` just says `false`. After a
  `!r.shows(...)` assert something that must be there, too.
- `rig` has its own clock. Code that reads `std.sys.Clock` does not see it: use `v.env().now`.
