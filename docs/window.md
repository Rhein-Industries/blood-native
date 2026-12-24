# The window

A window behaves as its desktop expects before you write any code. This page says what it does by itself, and how an app
draws its own title bar, changes the size of the window and takes what is dropped on it.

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

The title bar of the system is still there. On Linux, this takes it away when the app starts; the other platforms keep it so far:

<!-- blood: new frameless -->
```blood
@derive(Copy) pub struct State {}
@derive(Copy) pub enum Msg { Start }

pub fn draw(_s: State, mut v: native.View<Msg>) {
    v.on_start(.Start)
    v.view("page", style.new().fill()) { mut v =>
        base.title_bar(mut v, "bar", title: "Notes") { mut v => v.text("hint", "3 notes") }
    }
}

pub fn on(mut _s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg { .Start => cx.window(native.WindowOptions { framed: false, min: layout.Size { w: 320.0, h: 200.0 } }) }
}
```

`env.frame.bare` is set then, and `base.title_bar` draws the buttons that minimize, maximize and close the window. The other
fields of `native.WindowOptions` say whether the user can size the window, how small it gets, and whether what is behind it
shows. Each call sets all of them.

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

## The last selection

On Linux the middle button pastes what was selected last. Fields, the editors and selectable areas do that by
themselves. A view that draws its own text sets the selection with `v.ask(.CopySelected(text))` and asks for it with
`v.ask(.PasteSelected(id))`; the text comes as `Input.Paste`, and is empty if there is none or if the desktop has turned this off.
Elsewhere both do nothing.
