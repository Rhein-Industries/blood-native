# The window

A window behaves as its desktop expects before you write any code. This page says what it does by itself, and how an app
draws its own title bar, changes the size of the window, takes what is dropped on it, and lets the user drag things out.

## What works without code

| The user | What happens |
|---|---|
| presses Ctrl+W (Linux) | the window closes, as with its close button |
| presses Ctrl+Q (Linux) | the app ends |
| presses F11 (Linux) | the window fills the screen, or gets its size back |
| presses Escape in a field | the field loses the focus |
| presses an empty place beside a field | the same |
| changes the font, its smoothing or light and dark | the window follows while the app runs |

A key that your app uses is yours: with `v.on_key("w", .CloseTab, native.CTRL)`, Ctrl+W closes a tab and nothing else.

A press on a view that can be pressed but cannot take the focus, such as a tool bar's button, leaves the focus in the field on
purpose, so that it can act on the text there. Give the view `native.FOCUSABLE` if it should end the editing.

## Size

`cx.resize`, `cx.maximize`, `cx.minimize`, `cx.fullscreen` and `cx.restore` ask for a change. The size is that of
the content, without the title bar of the system. The window manager may refuse, and the user does the same without
you, so draw from what is there: `env.width`, `env.height` and `env.frame`.

```blood
@derive(Copy) pub struct State {}
@derive(Copy) pub enum Msg { Large, Usual }

pub fn draw(_s: State, mut v: native.View<Msg>) {
    let frame = v.env().frame
    v.view("page", style.new().fill()) { mut v =>
        if frame.maximized { v.button("usual", "Make it smaller", .Usual) } else { v.button("large", "Make it large", .Large) }
    }
}

pub fn on(mut _s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg { .Large => cx.maximize(), .Usual => cx.restore() }
}
```

On Wayland nobody tells a window that it was minimized, so `frame.minimized` stays `false` there.

## A title bar and edges of your own

`base.title_bar` is a ready title bar. To build one, give a view `native.WINDOW_DRAG`: dragging it moves the window, and a
double, middle or secondary click does what the desktop's settings say. Buttons, fields and other controls inside keep
their presses.

A view with one of `native.RESIZE_TOP`, `RESIZE_RIGHT`, `RESIZE_BOTTOM` and `RESIZE_LEFT` sizes the window by that edge. Two together
make a corner:

<!-- blood: in fn chrome(mut v: native.View<Msg>) -->
```blood
let _ = v.open("bar", style.new().row().h(40.0), native.WINDOW_DRAG)
v.text("name", "Notes")
v.close()
let _ = v.open("corner", style.new().absolute().bottom(0.0).right(0.0).size(16.0, 16.0), native.RESIZE_BOTTOM | native.RESIZE_RIGHT)
v.close()
```

`cx.window` takes the title bar of the system away, so that yours is the only one. Send it from `v.on_start`, and the
window never shows with both. The rest of `native.WindowOptions` makes the window transparent, keeps its size, or gives it a
least one:

<!-- blood: in fn begin(mut cx: native.Cx<Msg>) -->
```blood
cx.window(native.WindowOptions { framed: false, min: layout.Size { w: 400.0, h: 300.0 } })
```

`env.frame.bare` says whether that happened, and `base.title_bar` then draws the buttons that minimize, maximize and close the
window. So far this works on Linux alone. `cx.window` replaces all of the options, so name
those again that are to stay. GTK has no way to give a window a largest size, a place on the screen or a place in front of all
others.

## What is dropped on it

A view with `native.WANTS_DROP` hears of files, texts and links from other programs. A file of this computer comes as its
path. A link, a file on another computer, and a file whose name is no valid text come as text, with one address on
each line.

<!-- blood: with
pub fn add_file(_path: str) {}
pub fn add_text(_text: str) {}
-->
<!-- blood: in fn target(mut v: native.View<Msg>) -->
```blood
let id = v.open("target", style.new().size(200.0, 80.0), native.WANTS_DROP)
match v.take(id) {
    .Some(.Drop { what: .Files(paths), .. }) => for path in paths { add_file(path) }
    .Some(.Drop { what: .Text(text), .. }) => add_text(text)
    _ => {}
}
v.close()
```

## What is dragged out of it

`v.carry` lets the user drag a view to other programs, and to views with `native.WANTS_DROP`. It takes the paths of files, a text,
or both. The view hears `Input.Carried(true)` if something took it, and `Input.Carried(false)` if not:

<!-- blood: with
pub fn note(_taken: bool) {}
-->
<!-- blood: in fn source(mut v: native.View<Msg>) -->
```blood
let id = v.open("report", style.new().size(200.0, 40.0))
v.text("name", "report.pdf")
v.close()
v.carry("report", native.Carry { files: ["/home/ada/report.pdf"] })
if v.take(id) is .Some(.Carried(taken)) { note(taken) }
```

The other program gets a copy: nothing is moved or deleted. So far this works on Linux alone. A view that also has
`native.WANTS_POINTER` keeps its drags for itself and cannot be dragged out.

## Fonts in files

`cx.add_font("/usr/share/notes/Inter.ttf")` adds the font of a file for as long as the app runs; then name its family with
`style.new().family("Inter")`. Texts that named it before are laid out again. A file without a font changes nothing, and the log
says so. So far this works on Linux alone.

## The last selection

On Linux the middle button pastes what was selected last. Fields, the editors and selectable areas do that by
themselves. A view that draws its own text sets the selection with `v.ask(.CopySelected(text))` and asks for it with
`v.ask(.PasteSelected(id))`; the text comes as `Input.Paste`, and is empty if there is none or if the desktop has turned this off.
Elsewhere both do nothing.
