# Popover

A panel beside the button that opens and closes it: details, a small form, a choice of color.

```blood
pub struct State {
    pub pressed: u64 = 0
    pub menu: bool = false
}
pub enum Msg { Press, Menu(bool) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.trigger(mut v, "more", "Details", variant: .Outline)
    base.popover(mut v, "more", align: .Start, arrow: true, label: "Details") { mut v =>
        v.text("text", "Shipped yesterday.")
        base.button(mut v, "press", "Pressed ${s.pressed} times", .Press, size: .Small)
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Press => s.pressed += 1
        .Menu(open) => s.menu = open
    }
}
```

`base.popover(mut v, key)` belongs to the node called `key` that was declared just before it in the same container.
Any node that can be pressed will do. `base.trigger` is a button that sends nothing and looks pressed while its
popover is open. It takes the options of `base.button`.

The popover keeps by itself whether it is open. `base.popover_is_open(mut v, "more")` tells you.

## Held by the app

`base.popover_with` also tells what happens. To close it from your code, hold the flag yourself: set `open` and take
over what `.Change` asks for.

<!-- blood: in fn held(s: State, mut v: native.View<Msg>) -->
```blood
base.trigger(mut v, "pick", "Pick")
base.popover_with(mut v, "pick", { e => match e { .Change { open, .. } => .Some(Msg.Menu(open)), _ => .None } }, open: .Some(s.menu)) { mut v =>
    base.button(mut v, "done", "Done", .Menu(false), variant: .Ghost)
}
```

| Event | When |
|---|---|
| `.Change { open, reason }` | The user opened or closed it. With `open` set, this only asks. |
| `.Tried(reason)` | The user tried to close it by Escape or a press outside. |
| `.Shown`, `.Gone` | It is all there, or all gone. |

## Options

| Option | Default | What it does |
|---|---|---|
| `side` | `.Bottom` | The side of its button. It takes the other side where this one has no room. |
| `align` | `.Center` | `.Start`, `.Center` or `.End` along the button. |
| `gap` | `6.0` | Distance from the button. |
| `along` | `0.0` | Moves it along the button's edge. |
| `margin` | `8.0` | Distance it keeps from the window's edges. |
| `arrow` | `false` | An arrow that points at the button. |
| `scrolls` | `false` | Its content scrolls when there is not enough room. |
| `beside` | `0` | The id of another node to stand beside. |
| `close_on_escape` | `true` | |
| `close_on_press_outside` | `true` | |
| `takes_focus` | `true` | The focus moves inside, and back on close. |
| `enabled` | `true` | A popover also stays closed while its button is disabled. |
| `open` | `.None` | Set it when the app decides. |
| `starts_open` | `false` | |
| `label` | `""` | What a screen reader calls it. |
| `motion` | 150 ms in, 100 ms out | `base.PopupMotion`: `enter`, `exit`, `opacity`, `scale`, `shift`. |
| `style` | none | The look of the panel. |

In a terminal, and when the user asked for less motion, it comes and goes at once.

## Keys, pointer and touch

Enter or Space on the button opens and closes it. Escape closes it and gives the focus back. A popover can stand in
another one; Escape closes the inner one first.

With a mouse, a press outside closes the popover and also reaches what was pressed. On a touch screen that press only
closes it, and the focus does not move into the popover.

## Screen readers

The panel is a dialog named by `label`. The button says whether it is expanded and what it controls.

## Compared with nsh

nsh gives the popover its trigger as an argument and leaves the look to the app. Here it is attached to the node before
it by key, and it has a look.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

See also [hover card](hover-card.md) and [tooltip](tooltip.md). The gallery's code is in `examples/gallery/popover.blood`.
