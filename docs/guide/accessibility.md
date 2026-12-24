# Accessibility

The views are the platform's, so a screen reader meets real widgets, and keyboard focus is the platform's. What your
app declares on top, a role, a name, a state, decides what the reader says.

## A first sample

```blood
pub struct State { pub muted: bool = false, pub found: u64 = 0 }

pub enum Msg { Mute, Search }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(8.0)) { mut v =>
        base.button(mut v, "mute", "", .Mute, icon: .Some(icons.X), label: if s.muted { "Unmute" } else { "Mute" })
        base.button(mut v, "search", "Search", .Search)
        v.text("found", "${s.found} results")
        v.describe("found") { mut a => { a.role = .Status; a.live = .Polite } }
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg {
        .Mute => s.muted = !s.muted
        .Search => {
            s.found = 3
            cx.announce("3 results")
        }
    }
}
```

A button with an icon alone needs a `label`. A live text says its new words by itself; `cx.announce` says words that
are not on screen. Use one of the two for one piece of news, not both.

## Saying what a node is

The components of `base` set their role and states. For your own views:

- `v.describe(key) { mut a => … }` changes a node's `native.Access`, and `v.describe_here` the container's.
- `v.pressable(key, style, msg, role: .Link, label: "…")` is a button unless you say otherwise.

| `Access` field | What it is |
|---|---|
| `role` | `.Button`, `.Link`, `.Heading`, `.Image`, `.Tab`, `.Status`, `.Alert`, `.Navigation` and others |
| `label`, `hint`, `value`, `description` | the name, more about it, its value in words |
| `level` | of a heading or a tree row |
| `checked`, `selected`, `expanded`, `pressed` | `.No`, `.Yes`, `.Mixed` |
| `disabled`, `read_only`, `required`, `invalid`, `busy` | |
| `range` | the number a slider or meter stands at |
| `position`, `count` | which of how many, where not all are declared |
| `live`, `current`, `popup` | |
| `hidden` | left out with all inside; for decoration |
| `skipped` | left out itself, its content is read |
| `one` | read as one thing, such as a card |
| `test_id` | a name for tests; nobody hears it |

`v.image` takes a `label`; a picture without one is hidden from the reader.

```blood
pub fn heading(mut v: native.View<Msg>) {
    v.text("title", "Inbox", style.new().font_size(24.0).weight(700))
    v.describe("title") { mut a => { a.role = .Heading; a.level = 1 } }
}
```

## Instead of a gesture

A swipe or a drag cannot be done with a reader. Offer the same as an action:

```blood
pub enum MailMsg { Delete }

pub fn mail(mut v: native.View<MailMsg>) {
    v.view("mail", style.new().pad(12.0)) { mut v => v.text("title", "Lunch on Friday?") }
    v.on_access_action("mail", "delete", "Delete", .Delete)
}
```

The Windows, macOS, iOS and Android hosts offer these actions. **The GTK and web hosts do not yet**, so give the same
thing a button or a key as well.

## Focus

- Everything that can be pressed can be reached with Tab and pressed with Enter or Space: use `pressable` or a
  component, not `on_press_at` on a plain box.
- `v.state(key).focus_visible` is true when the focus came from the keyboard. Draw a ring then.
- A dialog keeps Tab inside and gives the focus back. An overlay of your own takes `native.MODAL` or
  `native.TAKES_FOCUS`.
- `cx.focus(path)` moves the keyboard focus. `cx.focus_reader(path)` moves the reader alone, to a heading of a new
  page, say.

## Settings of the user

- `env.reduced_motion`: stand still. Transitions of components do.
- `env.high_contrast`: use stronger colors.
- `env.text_scale`: see [text size](device-and-environment.md#text-size-and-zoom). Do not give text containers a fixed
  height.
- `env.screen_reader`: leave messages up longer, load lists whole. Not every host reports it, so do not hide anything
  that depends on it.

## Testing

`rig` sees what a reader is told:

```blood
impl rig.App<Msg> for State {
    fn draw(s: Self, mut v: native.View<Msg>) { draw(s, mut v) }
    fn on(mut s: Self, move msg: Msg, mut cx: native.Cx<Msg>) { on(mut s, move msg, mut cx) }
}

test "the search says how many it found" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<State, Msg>(State {})
        assert r.access(["page", "found"]).live == .Polite
        r.press(["page", "search"])
        assert r.announced().contains("3 results")
    }
}
```

`r.labelled(role, label)` finds a node as a reader would, `r.act(path, name)` chooses an action.

## What differs per platform

| Host | Roles and names | `cx.announce` | Live texts | Actions | `cx.focus_reader` |
|---|---|---|---|---|---|
| Linux, GTK | GTK's accessibility | **does nothing** | only `.Status` and `.Alert` | no | no |
| macOS | NSAccessibility | yes | yes | yes | yes |
| Windows | UI Automation | yes | yes | yes | yes |
| Web | ARIA and HTML elements | yes | yes | no | yes |
| Android | Android's accessibility | yes | yes | yes | yes |
| iOS | VoiceOver's interface | yes | yes | yes | yes |
| Terminal | none | shown as a notice | no | no | no |

- On Linux only the text inside a node with the role `.Status` or `.Alert` is read by itself; `live` on another node is
  ignored there. So give a live text one of the two roles, as the first sample does. `cx.announce` does nothing, and
  `env.can(native.CAN_ANNOUNCE)` is false.
- The table is read from the host code. What was tried: the GTK host's accessibility interface is checked on Linux, on
  Ubuntu 24.04. Nobody has listened to the macOS, Windows, iOS or Android host with a screen reader on a real device.
  The web host was not tried with a screen reader either.

## Traps

- Test with the reader itself. A name in the tree does not mean that it reads well.
- A colour alone says nothing. Put the state in words or in `checked`, `selected` and `invalid`.
- `a.one = true` hides everything inside from the reader. Give such a node actions for its buttons.
