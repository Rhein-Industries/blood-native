# Safe area

Keeps content clear of what the system has at the edges of the window: a status bar, a notch, the line to swipe home,
a keyboard on the screen.

```blood
pub struct State { pub sent: u64 = 0 }
pub enum Msg { Send }

pub fn draw(_s: State, mut v: native.View<Msg>) {
    base.safe_area(mut v, "page", edges: base.SafeEdges { keyboard: true }, least: 12.0) { mut v =>
        v.view("text", style.new().flex(1.0)) { mut v => v.text("name", "A message") }
        base.button(mut v, "send", "Send", .Send)
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg { .Send => s.sent += 1 }
}
```

A box counts only what really lies over it. Below a header there is nothing to avoid at the top, so areas can be
nested. A background on the area itself still reaches the edge of the screen.

Do not put a safe area inside something that scrolls. What scrolls moves out of the way by itself.

## Options

| Option | Default | What it does |
|---|---|---|
| `edges` | all but the keyboard | A `base.SafeEdges`: `top`, `right`, `bottom`, `left` (`true`) and `keyboard` (`false`). |
| `least` | `0.0` | Room at least at these edges, also where the system has nothing. |
| `margin` | `false` | Moves the box away from the edges, instead of its content. |
| `style` | none | Padding set here comes on top of the inset. |

The box fills its parent unless `style` says otherwise.

## The numbers

`env.insets` (from `v.env()`) has `top`, `right`, `bottom`, `left` and `keyboard` in points, for the whole window.
`base.safe_insets(env, rect)` says how much of a rectangle is covered. `base.title_bar`, `base.status_line`,
`base.bottom_bar`, sheets and the other components that reach an edge keep clear by themselves.

## Screen readers

The box has no role and no name. They meet what is in it.

## Differences from nsh

nsh has CSS-like `env(safe-area-inset-*)` values in styles. Here there is a component, and `env.insets` for your own
sums.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms). A
desktop window has no insets, so there the box adds only `least`. The hosts for iOS and Android were never run on a
device, so none of this has been seen with real insets.
