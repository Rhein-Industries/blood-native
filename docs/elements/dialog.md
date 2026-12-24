# Dialog

A dialog is a box over the page that has to be dealt with first. The page behind it is dimmed and takes no input.
`base.dialog` draws it inside the window; it is not a second window.

```blood
pub struct State {
    pub asking: bool = false
    pub deleted: u64 = 0
}
pub enum Msg { Ask, Close, Delete }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.button(mut v, "delete", "Delete", .Ask, variant: .Destructive)
    base.dialog(mut v, "ask", s.asking, .Close, title: "Delete this file?", text: "It cannot be brought back.", width: 420.0) { mut v =>
        base.dialog_buttons(mut v, "foot") { mut v =>
            base.button(mut v, "cancel", "Cancel", .Close, variant: .Outline)
            base.button(mut v, "yes", "Delete", .Delete, variant: .Destructive)
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Ask => s.asking = true
        .Close => s.asking = false
        .Delete => {
            s.deleted += 1
            s.asking = false
        }
    }
}
```

Declare the dialog all the time and say whether it is `open`. Only then can it leave with its motion. While it leaves,
`body` is still drawn from your state. So do not clear what the dialog shows in the same step that closes it.

The message after `open` asks to close the dialog. The dialog stays open until your state says otherwise. So you can
ask first, for example with a second dialog declared inside the first one.

## Long content

`base.dialog_body` holds what may be taller than the window. It scrolls, and the title and the buttons stay in sight.
`base.dialog_buttons` lines up buttons at the end of a row and wraps them when they do not fit. When less than 240
points of height are free, the whole dialog scrolls.

<!-- blood: in fn terms(s: State, mut v: native.View<Msg>) -->
```blood
base.dialog(mut v, "terms", s.asking, .Close, title: "Terms of use") { mut v =>
    base.dialog_body(mut v, "body") { mut v =>
        for i in 1..30u64 { v.text("part-$i", "Part $i of a long text.", style.new().shrink(0.0)) }
    }
    base.dialog_buttons(mut v, "foot") { mut v => base.button(mut v, "agree", "Agree", .Close) }
}
```

## Options

| Option | Default | What it does |
|---|---|---|
| `title` | `""` | The heading. |
| `text` | `""` | A line below it. |
| `dismissable` | `true` | Escape, a press beside the dialog and the cross close it. With `false` none of them does. |
| `close_on_escape` | `true` | Turns off Escape alone. |
| `close_on_press_outside` | `true` | Turns off the press beside it alone. |
| `close_button` | `true` | Shows the cross. |
| `close_label` | `"Close"` | What a screen reader calls the cross. |
| `alert` | `false` | Screen readers announce it as an alert. |
| `label` | `""` | What a screen reader calls it. Without it, `title`. |
| `autofocus` | `true` | The first control gets the focus. With `false` the focus moves in with Tab only, so a key that the user was typing answers nothing. |
| `motion` | `.Zoom` | `.Zoom`, `.Fade`, `.Slide` (from below) or `.None`. |
| `width` | `512.0` | In points. A narrow window makes it narrower. |
| `full_screen` | `false` | Covers the whole window. `width` does not count then. |
| `style` | none | The look of the dialog. |
| `shade_style` | none | The look of the dimmed page. |
| `opened`, `closed` | `.None` | Messages sent once it is all there, and once it is all gone. |

If the user asked the system for less motion, it opens and closes at once.

## Keys

| Key | What it does |
|---|---|
| Escape | Asks to close. |
| Tab, Shift+Tab | Moves the focus. It stays inside the dialog. |
| Page Up, Page Down | Scrolls `dialog_body`, or the title and text when there is no body. |

When the dialog closes, the focus goes back to where it was.

## Screen readers

It is a dialog with the name from `label` or `title` and the description from `text`. With `alert: true` or
`dismissable: false` it is an alert dialog. The cross is a button named by `close_label`.

## Compared with nsh

nsh can show a dialog in a window layer of the system, such as a sheet on iOS. Here it is drawn inside your window on
every platform. It also comes with a look, where nsh's leaves the look to the app.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

`blood run gallery.main` shows it; the code is in `examples/gallery/dialog.blood`. For a short question, use
[alert dialog](alert-dialog.md).
