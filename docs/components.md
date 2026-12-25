# Components

A component is a function that declares nodes. There is no class and nothing to register. The package `base` has
more than sixty of them; this page shows how to use them and how to write your own. Each one has
[a page of its own](elements/README.md).

## Using the components of `base`

```blood
pub struct Settings { pub mail: str = "", pub news: bool = false }
pub enum SettingsMsg { Mail(str), News(bool), Save }

pub fn draw_settings(s: Settings, mut v: native.View<SettingsMsg>) {
    v.view("form", style.new().w(320.0).pad(16.0).gap(12.0)) { mut v =>
        base.input(mut v, "mail", s.mail, title: "E-mail", purpose: .Email, submit: .Some(SettingsMsg.Save)) { x => SettingsMsg.Mail(x.clone()) }
        base.switch(mut v, "news", "Send me news", s.news) { on => SettingsMsg.News(on) }
        base.button(mut v, "save", "Save", .Save, enabled: s.mail.contains("@"))
    }
}
```

They all follow one pattern:

- The view comes first, passed with `mut`, then the key, then what the component cannot do without.
- Everything else is optional and written with its name: `title: "E-mail"`. The struct of options lists it with its
  defaults, for example `base.InputOptions`.
- The value goes in, and the new one comes back as a message. The app owns it.
- `style` changes the look, `label` is what a screen reader says.

The same thing has the same name everywhere, in options and in items such as `choices.Item`, `menus.Item` or `base.Crumb`:

| Name | What it is |
|---|---|
| `title` | The words that show |
| `text` | A second line below them, that explains |
| `note`, `badge` | A short text at the end, such as a size; how much is new |
| `label` | What a screen reader says instead of the title |
| `hint` | What a screen reader adds to it |
| `placeholder` | What stands in an empty field |
| `value`, `id` | What stands for an item in messages: the value it chooses, or the place, command or panel that it is |
| `enabled` | `false` greys it out and takes no input |
| `variant`, `size`, `axis`, `framed` | A ready-made look: which one, how large, in which direction, with a line around it |
| `style`, `row_style` and the like | Your own look, for the whole and for a part |
| `words`, `close_label` and the like | What the component says by itself, for another language |

Some components have a state of their own that is too large for a value: a tree, a data table, an editor, a terminal. The app
keeps it, for example a `base.DataTableState`. The component sends a step (`base.DataTableStep`), the app passes it to
`state.update(step)`, and gets back what happened (`base.DataTableEvent`).

`blood show base.input` prints the comment and the code of one, `blood map --sig base` the signatures of all, and
`blood run gallery.main` in a checkout of this repository shows them on screen.

`native` has widgets of its own, drawn by the platform: `v.button`, `v.checkbox`, `v.switch`, `v.slider`, `v.progress`,
`v.spinner`. They look like the rest of the system. Those of `base` look the same everywhere and follow the theme.

## Writing one

This panel takes a title and holds whatever its caller declares in it. `Msg` stays open, so any app can use it:

```blood
pub struct PanelOptions {
    /// Stands below the title.
    pub note: str = ""
    pub style: style.Style = style.Style {}
}

/// A box with a title. `body` declares what is in it.
pub fn panel<Msg>(
    mut v: native.View<Msg>, key: str, title: str, move o: PanelOptions = PanelOptions {}, body: (mut native.View<Msg>) -> (),
) {
    let c = v.colors()
    let look = style.new().pad(16.0).gap(8.0).bg(c.card).color(c.card_foreground).border(1.0, c.border).rounded(c.radius)
    let _ = v.open(key, look.with(o.style.clone()))
    v.text("title", title, style.new().weight(600))
    if !o.note.is_empty() { v.text("note", o.note, style.new().color(c.muted_foreground)) }
    body(mut v)
    v.close()
}
```

Its caller writes the options with their names, and the content in braces:

<!-- blood: in fn account(mut v: native.View<SettingsMsg>) -->
```blood
panel(mut v, "account", "Account", note: "Only you can see this") { mut v =>
    v.button("save", "Save", .Save)
}
```

- `v.open` and `v.close` do what `v.view` does with braces. A component that takes a `body` needs them, because Blood
  does not let one closure call another ([Closures and recursion](#closures-and-recursion)).
- `look.with(own)` puts the caller's style over yours.
- Take colors from `v.colors()`. They follow the theme and the light or dark appearance.
- Use one node for the component's key, so that its caller can place and find it.

## Pointer, keyboard and focus

`v.state(key)` tells how the user touches a node of the container you are in: `hovered`, `pressed`, `focused` and
`focus_visible`, which is true only when the focus came from the keyboard and wants a ring.

```blood
/// A row that lights up under the pointer.
pub fn entry<Msg>(mut v: native.View<Msg>, key: str, title: str, move msg: Msg) {
    let at = v.state(key)
    let c = v.colors()
    let look = style.new().pad_x(12.0).pad_y(8.0).rounded(6.0).cursor(.Pointer).transition(style.Transition { ms: 100.0 })
    if at.hovered { look = (move look).bg(c.accent) }
    if at.focus_visible { look = (move look).outline(2.0, 2.0, c.ring) }
    v.pressable(key, move look, move msg) { mut v => v.text("title", title) }
}
```

`v.pressable` can be reached with Tab and pressed with Enter or Space, and a screen reader calls it a button. Take
`role:` for another part, such as `.MenuItem`. The host animates a change of look by itself when it has a
`transition`.

For other keys, `v.on_key("Escape", .Close)` belongs to the container you are in: it counts while the focus is
somewhere inside.

## State a component keeps

Whether a section is folded matters to nobody but the section. A component can keep such things for its node. They
stay as long as the node is declared and go with it.

```blood
/// A title that shows and hides what is below it.
pub fn section<Msg>(mut v: native.View<Msg>, key: str, title: str, body: (mut native.View<Msg>) -> ()) {
    let id = v.next_id(key)
    let shown = v.flag(id)
    let _ = v.open(key, style.new().gap(8.0))
    if v.open_press("head", style.new().row(), expanded: if shown { .Yes } else { .No }) {
        shown = !shown
        v.keep(id, .Flag(shown))
    }
    v.text("title", title, style.new().weight(600))
    v.close()
    if shown { body(mut v) }
    v.close()
}
```

`v.open_press` opens the node and says whether the event on its way is a press on it. The run of `draw` that carries
the press changes what is kept, and the next run shows it ([Drawing twice](state.md#drawing-twice)).

`v.keep` stores a flag, a number, a text or a list of numbers; `v.flag`, `v.number`, `v.kept_text` and `v.numbers` read them.
For a struct of your own, derive `bind.Pack`:

```blood
@derive(Copy, bind.Pack) pub struct Zoom { pub by: f64 = 1.0, pub shown: bool = false }

pub fn zoomed<Msg>(mut v: native.View<Msg>, key: str) {
    let id = v.next_id(key)
    let z = v.own(id, Zoom {})
    if v.open_press(key, style.new().pad(8.0), label: "Zoom") {
        z = Zoom { by: z.by * 2.0, shown: true }
        v.keep_own(id, z)
    }
    v.text("by", if z.shown { "${z.by} times" } else { "Press to zoom" })
    v.close()
}
```

The value is written down as bytes each time, so keep it small. A document belongs into the app's state.

## Closures and recursion

A closure in Blood is only an argument. It cannot be stored in a variable or a field, and it cannot be used inside
another closure. A function that calls itself cannot take one either. In all these cases, open and close the container
yourself:

```blood
pub struct Folder { pub name: str, pub inside: Vec<Folder> = [] }

fn tree<Msg>(mut v: native.View<Msg>, f: Folder) {
    let _ = v.open(f.name, style.new().pad_x(12.0))
    v.text("name", f.name)
    for g in f.inside { tree(mut v, g) }
    v.close()
}
```

Every `v.open` needs its `v.close()`, or the app stops with an error.

## Testing one

Give the test a small app that shows it:

```blood
@derive(Copy) pub struct Demo { pub saved: bool = false }

impl rig.App<SettingsMsg> for Demo {
    fn draw(s: Self, mut v: native.View<SettingsMsg>) {
        section(mut v, "more", "More") { mut v => v.button("save", if s.saved { "Saved" } else { "Save" }, .Save) }
    }
    fn on(mut s: Self, move msg: SettingsMsg, mut _cx: native.Cx<SettingsMsg>) { s.saved = msg is .Save }
}

test "a section opens and its content works" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<Demo, SettingsMsg>(Demo {})
        assert !r.shows(["more", "save"])
        r.press(["more", "head"])
        assert r.access(["more", "head"]).expanded == .Yes
        r.press(["more", "save"])
        assert r.app.state.saved
    }
}
```

The rig acts and looks like a user:

| Call | What it does |
|---|---|
| `r.press(path)`, `r.click(at)`, `r.tap(at)`, `r.drag(from, to)` | presses a node, or a place in the window: `r.center(path)` |
| `r.move_focus(id)`, `r.type(text)`, `r.key("Escape")` | goes to the node `native.id(path)`, types there, presses a key |
| `r.wait(300.0)` | lets time go by |
| `r.shows(path)`, `r.has_text("Save")`, `r.access(path)` | whether a node is there, whether a text is, and what a screen reader is told |
| `r.app.state` | the state |

`r.send(id, input)` stands for whatever else a platform reports. `blood map --sig rig` lists everything.

A passing test says nothing about the look. Run the app and look at it, in light and dark and in a small window.
