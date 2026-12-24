# Your first app

You build a counter, run it, split off a component and test it without a window. First
[install](installation.md) Blood and what your system needs.

## Make a project

An app and the library live side by side in one Blood workspace. The library comes in as a Git submodule, so your
project remembers the exact commit:

```sh
blood new my_app --workspace
cd my_app
git init
git submodule add -b nsh-port https://github.com/Rhein-Industries/blood-native.git
blood new app
```

Two files say what belongs together. `workspace.blood` lists the packages and pins the compiler:

<!-- blood: file workspace.blood -->
```blood
Workspace {
    members: ["app", "blood-native/*", "blood-native/packages/*"]
    toolchain: "0.0.20"
}
```

`app/package.blood` says what the app uses:

<!-- blood: file app/package.blood -->
```blood
Package {
    name: "my_app"
    version: "0.1.0"
    entry: "my_app.main"
    deps: [
        Dep { name: "native" }
        Dep { name: "desktop", allow_ffi: true }
        Dep { name: "base", caps: [.Env], allow_ffi: true }
        Dep { name: "style" }
    ]
    test_deps: [Dep { name: "rig" }]
}
```

| Package | What it is for |
|---|---|
| `native` | The view, events and messages. Pure Blood, no platform code. |
| `desktop` | Opens the window and runs the app. It calls C, which `allow_ffi` permits. |
| `base` | Components: buttons, inputs, menus, dialogs and many more. Its terminal calls C and reads the environment, which `allow_ffi` and `caps` permit. |
| `style` | Colors, sizes and looks. |
| `rig` | Runs an app without a window, for tests. |

Then let Blood fetch the few packages of its own that the library uses, and pin them in `package.lock`:

```sh
blood pkg lock
```

> [!NOTE]
> A direct Git dependency (`blood pkg add github:...`) does not work yet. Blood gives a fetched package no access to
> the clock and to files, and two packages of the library contain functions that ask for them.

## The app

Replace `app/main.blood`:

<!-- blood: file app/main.blood -->
```blood
namespace my_app

@derive(Copy) pub struct State { pub count: i64 = 0 }
@derive(Copy) pub enum Msg { Add, Reset }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let c = v.colors()
    v.view("page", style.new().fill().center().gap(16.0).bg(c.background).color(c.foreground)) { mut v =>
        v.text("count", "${s.count}", style.new().font_size(48.0).weight(700))
        v.row("buttons", style.new().gap(8.0)) { mut v =>
            base.button(mut v, "add", "Add one", .Add)
            base.button(mut v, "reset", "Reset", .Reset, variant: .Outline, enabled: s.count != 0)
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg {
        .Add => s.count += 1
        .Reset => s.count = 0
    }
    cx.title("Count: ${s.count}")
}

pub fn main() -> u8 {
    provide { desktop.Host } { desktop.run<State, Msg>("Counter", 320.0, 240.0, State {}, draw, on) }
}
```

An app has four parts:

- **`State`** holds everything the app knows. What is on screen follows from it.
- **`Msg`** lists everything that can happen.
- **`draw`** declares the view for a state. It reads the state and cannot change it.
- **`on`** changes the state for one message. `cx` asks the platform for things: a title, the focus,
  the clipboard, a message later.

`@derive(Copy)` says that a value is small and may be copied freely. Leave it out once a field holds text or a list.

Each node has a **key**, the first text after the view: `"page"`, `"count"`, `"add"`. Keys keep a node the
same one from one update to the next ([Keys and identity](state.md#keys-and-identity)).

`style.new().fill().center()` fills the window and puts the content in the middle. Colors come from
`v.colors()`, so the app follows the light or dark appearance of the system.

## Run it

```sh
blood run my_app.main
```

The first build compiles the library and takes a while; later ones reuse it. On Linux you see this:

![The counter: the number 3 above the buttons Add one and Reset](first-app.png)

If your Clang has a version in its name, say so: `BLOOD_CC=clang-19 blood run my_app.main`. There is no hot reload yet: stop the
app, change the code and run it again. `blood check app` finds mistakes without building.

`blood build my_app.main -o counter` writes a program that starts without Blood. This one is smaller than 2 MB, and needs GTK 4 on the computer it runs on.

## Split off a component

A component is a function that declares nodes. Put the row of buttons into one:

```blood
fn buttons(mut v: native.View<Msg>, can_reset: bool) {
    v.row("buttons", style.new().gap(8.0)) { mut v =>
        base.button(mut v, "add", "Add one", .Add)
        base.button(mut v, "reset", "Reset", .Reset, variant: .Outline, enabled: can_reset)
    }
}
```

and call it in `draw`, in place of the row:

<!-- blood: in fn counter_page(s: State, mut v: native.View<Msg>) -->
```blood
buttons(mut v, s.count != 0)
```

[Components](components.md) shows components that other apps can use too.

## Test it

`rig` runs the app with everything but a window. It finds nodes by their path of keys. Put this into
`app/main_tests.blood`:

<!-- blood: file app/main_tests.blood -->
```blood
namespace my_app

impl rig.App<Msg> for State {
    fn draw(s: Self, mut v: native.View<Msg>) { draw(s, mut v) }
    fn on(mut s: Self, move msg: Msg, mut cx: native.Cx<Msg>) { on(mut s, move msg, mut cx) }
}

test "the buttons count and reset" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<State, Msg>(State {})
        r.press(["page", "buttons", "add"])
        r.press(["page", "buttons", "add"])
        assert r.app.state.count == 2
        assert r.has_text("2")
        r.press(["page", "buttons", "reset"])
        assert r.has_text("0")
    }
}
```

```sh
blood test app
```

Name the folder. Without one, `blood test` runs the tests of the whole library as well, which takes minutes and more
than 9 GB of memory.

`native.Gauge.Estimate` guesses the size of texts, which only a platform can measure. The test runs in
milliseconds and needs no display, so it works on every machine.

## Next

- [Project structure](project-structure.md): larger apps in several files
- [State and messages](state.md): the model in full
- [Components](components.md): write your own, and keep small state in them
- [Background work](background-work.md): timers and slow jobs
- `examples/gallery`: every component of `base`, with its options
