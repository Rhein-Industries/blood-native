# Navigation stack

Pages over each other. The top one shows, and there is a way back. On touch screens a new page slides in; elsewhere
pages change at once unless you ask for motion.

The app keeps the stack in its state, as a `structure.NavStack` of routes. A route is a value of your own.

```blood
@derive(Copy, Eq) pub enum Screen { Inbox, Letter(u64) }

pub struct State { pub nav: structure.NavStack<Screen> }
pub enum Msg { Nav(base.NavStep), Open(u64) }

pub fn start() -> State { State { nav: base.nav_routes([Screen.Inbox]) } }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.nav_stack(mut v, "nav", s.nav, { step => Msg.Nav(step) }) { move route, mut v =>
        match route {
            .Inbox => base.nav_page(mut v, title: "Inbox", large: true) { mut v =>
                for i in 0..3u64 { base.button(mut v, "letter-$i", "Letter $i", .Open(i), variant: .Ghost) }
            }
            .Letter(i) => base.nav_page(mut v, title: "Letter $i") { mut v => v.text("text", "Dear reader,") }
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Nav(step) => { let _ = base.nav_update(mut s.nav, step) }
        .Open(i) => { let _ = s.nav.push(.Letter(i)) }
    }
}
```

Every `.Nav` step has to reach `base.nav_update`. It applies what the user or the clock did and returns what happened.

## Going somewhere

| Method of the stack | What it does |
|---|---|
| `push(route)` | Adds a page on top. |
| `pop(count)`, `pop_to_root()` | Goes back. The first page stays. |
| `pop_to(route)` | Goes back to the topmost page of that route. |
| `replace(route)` | Puts a page in the place of the top one. |
| `set_routes(routes)` | Takes these routes in place of all. A route that was there keeps its page. |
| `remove(route)` | Takes a page away, wherever it is. |
| `go_forward()` | Brings back the page popped last. |

`set_options(page, options)` gives one page a `structure.PageOptions`: `animation`, `pop_on_back` and `pop_on_swipe`.
With `pop_on_back: false` the page stays when the user goes back, and `nav_update` returns `.BackPress`, so you can ask
about unsaved changes.

The second argument of `base.nav_routes` is the animation of all pages: `.Default`, `.Slide`, `.Fade` or `.Shared`.

## Options of the stack

| Option | Default | What it does |
|---|---|---|
| `swipe` | `.Auto` | A swipe from the edge goes back: `.Auto` (touch screens), `.Always` or `.Never`. |
| `system_back` | `true` | The system's back button or gesture and the keys below go back. |
| `keeps_covered` | `true` | Covered pages keep their state. With `false` they are drawn anew. |
| `opaque` | `true` | Each page has the theme's background. |
| `label` | `""` | What a screen reader calls the stack. |
| `style` | none | |

## Options of a page

| Option | Default | What it does |
|---|---|---|
| `title` | `""` | |
| `large` | `false` | A large title that scrolls away into the header. |
| `header` | `true` | Without it the page begins at the edge: see [safe area](safe-area.md). |
| `back` | `true` | Shows the way back where there is one. |
| `back_title` | `""` | What the way back from the page above says on iOS, in place of this title. |
| `back_label` | `"Back"` | What a screen reader calls the way back. |
| `centered` | `.None` | The title in the middle. Unset: on Apple's systems. |
| `floats` | `false` | The page begins under a header without background, until something scrolls under it. |
| `scroll` | `true` | The page scrolls under its header. |
| `bar_style`, `style` | none | The header and the content. |

`base.nav_page_with` takes a first block for the end of the header, such as an edit button. `base.nav_page_slots`
asks you for each part of the header: `.Start`, `.Title` and `.End`.

<!-- blood: in fn editor(mut v: native.View<Msg>) -->
```blood
base.nav_page_with(mut v, { mut v => base.button(mut v, "edit", "Edit", .Open(0), variant: .Ghost) }, title: "Draft") { mut v =>
    v.text("text", "Not sent yet.")
}
```

## Keys

Escape and Alt+Left go back, if nothing else wants the key. In a text field Escape only leaves the field. Alt+Right
goes forward. In a right-to-left language the arrows change places. On Apple's systems Command+[ goes back and
Command+] forward. With several stacks, the one with the focus goes back, and an inner one before the one around it.

A page that shows again gets back its scroll position and the focus.

## Screen readers

The stack is a region named by `label`. The page title is a heading, and the way back is a button named by
`back_label`. Covered pages are hidden.

## Compared with nsh

On iOS and Android nsh uses the system's navigation controller and header. Here the pages and the header are drawn by
`base` on every platform. The routes live in a `structure.NavStack`, and `go_forward` is new.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
So the edge swipe and the system back gestures of phones were never tried on a device.
See [what works where](../../README.md#what-works-where).

The gallery's code is in `examples/gallery/nav_stack.blood`. See also [bottom bar](bottom-bar.md).
