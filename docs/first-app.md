# Your first app

You build a counter, run it, split off a component, test it without a window and make a package of it. First
[install](installation.md) Blood, what your system needs, and the tool `blood-native`.

## Make a project

```sh
blood-native new my_app --branch nsh-port
cd my_app
blood-native add base
```

`new` writes an app that runs as it is and fetches the library from GitHub. Without `--branch` it looks at `main`, which still
holds the first version of the library. `add` brings the package `base` with the components, and allows what
that needs: its terminal calls C and reads the environment.

| File | What it is |
|---|---|
| `main.blood` | The app: its state, what the window shows, what the messages change |
| `main_tests.blood` | Its tests |
| `app.toml` | Its name, id, version, icon and window |
| `package.blood` | The packages it uses |
| `workspace.blood` | The version of the compiler, and what fetched packages may do |
| `package.lock` | The exact state of everything fetched. Commit it. |

## The app

Replace `main.blood`:

<!-- blood: file main.blood -->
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

There is no `main`. For each platform, `blood-native` writes a small program that starts the app, into `build/platforms`. The
size of the window is in `app.toml`.

## Run it

```sh
blood-native dev
```

The first build compiles the library and takes a minute or more; later ones reuse it. On Linux you see this:

![The counter: the number 3 above the buttons Add one and Reset](first-app.png)

Leave it running. When you save a change, it builds the app and starts it again, in a few seconds. The app begins with
a fresh state then. If the change does not compile, the errors show in the terminal and the old window stays.

The same app runs in a terminal, and in a browser as a folder for any web server:

```sh
blood-native run --target terminal
blood-native build --target web      # writes build/web
```

If one of them says that a package `is pinned twice`, the library has changed on GitHub since you made the app. Run
`blood-native update` and try again.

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

The package `rig` runs the app with everything but a window. It finds nodes by their path of keys. Replace
`main_tests.blood`:

<!-- blood: file main_tests.blood -->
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
blood-native test
```

`native.Gauge.Estimate` guesses the size of texts, which only a platform can measure. The test runs in
milliseconds and needs no display, so it works on every machine.

## Give it away

```sh
blood-native package
```

This makes packages in `build/package`. On Linux these are a folder with the program, a `.tar.gz`, a `.deb` and an `.rpm`, each
smaller than 2 MB. They need GTK 4 on the computer they run on, but not Blood. Before you publish one, give the app an `id` of
your own in `app.toml`.

## Next

- [Project structure](project-structure.md): larger apps in several files, pictures, updates
- [State and messages](state.md): the model in full
- [Components](components.md): write your own, and keep small state in them
- [Background work](background-work.md): timers and slow jobs
- `examples/gallery`: every component of `base`, with its options
