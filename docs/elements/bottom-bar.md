# Bottom bar

The bar at the bottom of a phone's screen that switches between the main places of an app.

```blood
pub struct State { pub at: str = "mail" }
pub enum Msg { Go(str) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().flex(1.0)) { mut v => v.text("name", s.at) }
    base.bottom_bar(mut v, "bar", [
        base.Destination { id: "mail", title: "Mail", icon: icons.MAIL, badge: "12" },
        base.Destination { id: "days", title: "Days", icon: icons.CALENDAR }
    ], s.at, label: "Main") { to => Msg.Go(to.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Go(to) => s.at = move to }
}
```

`send` gets the id of the pressed place, also when it is the chosen one. Apps use that to go back to the first page or
to the top of a list.

The bar reaches under the line that is swiped to go home. To have a [navigation stack](nav-stack.md) cover it with
later pages, declare it inside the first page.

## A place

| `base.Destination` | Default | What it is |
|---|---|---|
| `id` | | What a press sends. |
| `title` | | |
| `icon` | | |
| `badge` | `""` | A few letters on the icon. `" "` is a dot alone. |
| `enabled` | `true` | |
| `label` | `""` | What a screen reader says instead of the title. |

## Options

| Option | Default | What it does |
|---|---|---|
| `titles` | `true` | Shows the titles. Without them only screen readers have them. |
| `label` | `""` | What a screen reader calls the bar. |
| `style` | none | |

Where each place has 160 points or more, the icon and title stand side by side.

## Keys

The bar is one stop of Tab. Left and Right go from place to place, and Home and End to the first and last. They move the
focus only; Enter or Space presses.

## Screen readers

The bar is a tab list. Each place is a tab that says its title, its badge and whether it is selected.

## Compared with nsh

nsh uses the system's tab bar on iOS and Android. `base.bottom_bar` is drawn by `base` everywhere.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers. So the bar was never tried on a phone.
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/bottom_bar.blood`.
