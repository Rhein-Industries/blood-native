# Status line

The line at the bottom of a window: what the app is doing or has just done, and facts about what is open. In a terminal
it is the last row of the screen.

```blood
pub struct State {
    pub messages: Vec<str> = []
    pub line: u64 = 1
}
pub enum Msg { Save, Jump }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().flex(1.0)) { mut v => base.button(mut v, "save", "Save", .Save) }
    base.status_line(mut v, "status", s.messages, text: "Ready") { mut v =>
        base.status_item(mut v, "place", "Ln ${s.line}", .Jump, label: "Go to line")
        v.text("kind", "UTF-8")
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Save => s.messages.push("Saved")
        .Jump => s.line += 1
    }
}
```

Put it at the end of a column that fills the window. `messages` holds what there is to say now, newest last. Only the
newest shows. When you remove it, the one before shows again. The app removes messages; the line has no timer.

The block declares the facts at the end of the line. `base.status_item` is one that can be pressed.

## Options

| Option of the line | Default | What it does |
|---|---|---|
| `text` | `""` | Shown while there is no message. |
| `icon` | `.None` | A sign before the text. |
| `busy` | `false` | A spinner in the place of the sign. |
| `enabled` | `true` | With `false` everything in it is disabled. |
| `label` | `"Status"` | What a screen reader calls the line. |
| `style` | none | |

| Option of an item | Default | What it does |
|---|---|---|
| `icon` | `.None` | |
| `enabled` | `true` | |
| `label` | `""` | What a screen reader says. Without it, the text. |
| `style` | none | |

The line is 26 points high, taller on touch screens, and grows by the bottom inset. A long message is cut off with
dots. What does not fit at the end is cut off; there is no menu for it.

## Keys and screen readers

Tab reaches each item that can be pressed, and Enter or Space presses it.

The line is a region named by `label`. The message is a status, so screen readers read changes to it. An item is a
button.

## Compared with nsh

The options and the rule for messages are ported from nsh.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers. The terminal host was run on Linux only. See
[what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/status_line.blood`.
