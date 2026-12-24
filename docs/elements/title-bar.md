# Title bar

A row that your app draws at the top of its window. Dragging it moves the window. It keeps clear of the system's window
buttons, and can draw its own.

```blood
pub struct State { pub asked: bool = false }
pub enum Msg { Close, Side }

pub fn draw(_s: State, mut v: native.View<Msg>) {
    base.title_bar(mut v, "bar", title: "Notes", buttons: base.WindowButtonsOptions { on_close: .Some(.Close) }) { mut v =>
        base.button(mut v, "side", "Sidebar", .Side, variant: .Ghost, size: .Small)
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Close => s.asked = true
        .Side => ()
    }
}
```

Buttons and fields inside the bar keep their presses. A double, middle or secondary click on the bar does what the
desktop's settings say; see [the window](../window.md).

A window without the system's title bar is not offered on Linux yet. There your bar stands below the system's, and
`.Auto` draws no window buttons.

## Options

| Option | Default | What it does |
|---|---|---|
| `title` | `""` | In the middle of the bar; first in the row in the Windows look. |
| `controls` | `.Auto` | Window buttons: `.Auto` (only where neither the system's title bar nor its buttons are there), `.Always` or `.Never`. |
| `buttons` | | A `base.WindowButtonsOptions`, below. |
| `height` | `0.0` | At least this high. `0.0` is the platform's usual height. |
| `style` | none | Its padding goes around your content, not around the window buttons. |

With several bars side by side, only the one at the window's corner gets the buttons and makes room for the system's.
`controls: .Always` draws them in any bar.

## Window buttons

| Option | Default | What it does |
|---|---|---|
| `os` | `.None` | The platform to look like: `.Linux`, `.Windows` or `.MacOs`. Without it, the one the app runs on. |
| `minimize`, `maximize`, `close` | `true` | Which buttons there are. |
| `on_close` | `.None` | Sent when the user presses close. Without it the app quits. |
| `words` | English | `base.WindowWords`: `minimize`, `maximize`, `restore`, `close`. |
| `height` | `32.0` | The height of the bar they stand in. `title_bar` sets it. |
| `style` | none | |

`base.window_buttons` draws the buttons alone, for an app with a top of its own.

`on_close` covers the button that `base` draws, not the close button of the system's title bar.

## Keys and screen readers

Tab passes over the window buttons, as it passes over the system's. Screen readers read each as a button, with the
words above.

## Compared with nsh

nsh's title bar is a row for your content. This one can also draw window buttons in the look of three platforms.

## Platforms

Only the Linux (GTK) host was used on its own system. The macOS and Windows hosts were never run there, so the room
left for their buttons has not been seen on those systems. See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/title_bar.blood`.
