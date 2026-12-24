# Toast

Short messages over the page that go away by themselves: "Copied", "Draft deleted", "Could not send".

The app keeps a `base.Toasts` in its state and tells it what to show. One `base.toaster`, declared at the end of
`draw`, shows them.

```blood
pub struct State {
    pub toasts: base.Toasts = base.toasts()
    pub restored: bool = false
}
pub enum Msg { Delete, Closed(base.ToastClosed) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.button(mut v, "delete", "Delete", .Delete)
    base.toaster(mut v, "toasts", s.toasts) { e => Msg.Closed(e.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Delete => {
            let _ = s.toasts.show(title: "Message deleted", action: .Some(surfaces.ToastAction { id: "undo", title: "Undo" }))
        }
        .Closed(e) => if e.action == .Some("undo") { s.restored = true }
    }
}
```

Declare the toaster all the time. It remembers what it has shown. `send` hears of every toast that is gone, as a
`base.ToastClosed` with its `id` and, if its button closed it, the `action` id.

## What to show

The fields of a `surfaces.ToastContent`:

| Field | Default | What it is |
|---|---|---|
| `title` | `""` | The first line. |
| `text` | `""` | A second line. |
| `kind` | `.None` | `.Success`, `.Error`, `.Warning`, `.Info` or `.Loading`, each with its sign. |
| `progress` | `.None` | A bar, from 0 to 1. |
| `action` | `.None` | A button, a `surfaces.ToastAction`. Pressing it closes the toast. |
| `close_label` | `.None` | What a screen reader calls the cross. Without it, "Close". |
| `urgent` | `true` | A screen reader interrupts for it. |
| `duration` | `.None` | Milliseconds. Without it, the toaster's. `std.f64.INFINITY` stays until dismissed. |

## Methods

| Method | What it does |
|---|---|
| `show(content)` | Shows a toast and returns its id. |
| `show_as(id, content)` | Shows it in place of the one with this id. Use it for what should not pile up. |
| `update(id, content)` | Changes what a toast shows. A `duration` starts its time again. |
| `set_progress(id, x)` | Moves its bar. |
| `start(task)` | Shows the toast of work that begins and returns its id. |
| `settle(id, succeeded)` | Shows the success or error content of that work. Returns `false` if there is none. |
| `settle_with(id, content)` | Settles with content you did not have at the start. |
| `dismiss(id)`, `dismiss_all()` | |

<!-- blood: in fn upload(mut s: State) -->
```blood
let id = s.toasts.start(
    loading: surfaces.ToastContent { title: "Uploading", progress: .Some(0.0) }
    success: surfaces.ToastContent { title: "Uploaded" }
    error: surfaces.ToastContent { title: "The upload failed" }
)
s.toasts.set_progress(id, 0.5)
let _ = s.toasts.settle(id, true)
```

The toaster carries out these orders when it is next drawn. It keeps the last 64, so a window that is not drawn for a
long time can lose older ones.

## Toaster options

| Option | Default | What it does |
|---|---|---|
| `position` | `.None` | A `surfaces.Anchor`. Without it: lower right, and bottom center on touch screens. |
| `swipe` | `true` | A toast can be pulled off towards its edge. |
| `limit` | `3` | How many show at once. Older ones wait, and their time runs on. |
| `duration` | `5000.0` | Milliseconds. |
| `close_on_escape` | `true` | Escape dismisses the newest one. |
| `close_button` | `true` | Each toast has a cross. |
| `width` | `0.0` | `0.0` is 356 points, and on touch screens up to 480. |
| `margin` | `.None` | Space to the window's edges. Without it 16, and on touch screens 12 at the sides and 64 from the bottom. |
| `motion` | `surfaces.ToastMotion {}` | Times and the shape of the stack. |
| `style` | none | The look of one toast. |

The time stands still while the pointer is on the toasts, while the keyboard is on a button of one, and while the
window is not in front.

## Keys

Tab reaches the button and the cross. Escape dismisses the newest toast, if nothing else wants the key. A dialog
keeps its own keys. When a toast with the focus goes, the focus returns to where it was.

## Screen readers

The stack is a group named "Notifications". This name cannot be changed yet. An urgent toast is an alert, another one
a status. It is read as its title and text.

## Compared with nsh

nsh gives unstyled parts, and each app builds its own `toast` function on them. Here `base.Toasts` and `base.toaster`
are ready to use.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/toast.blood`.
