# Navigation

Which page an app shows is part of its state. A tab bar, a sidebar or a stack of pages shows it and sends a message
when the user wants another one. There is no router and no address bar behind your back.

## A first sample

Pages over each other, with a way back:

```blood
@derive(Eq) pub enum Route { Inbox, Letter(u64) }

pub struct State { pub nav: structure.NavStack<Route> }

pub enum Msg { Open(u64), Nav(base.NavStep) }

pub fn start() -> State { State { nav: base.nav_routes([Route.Inbox]) } }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.nav_stack(mut v, "nav", s.nav, { step => .Nav(step) }) { move route, mut v =>
        match route {
            .Inbox => base.nav_page(mut v, title: "Inbox") { mut v =>
                v.button("first", "Lunch on Friday?", .Open(1))
            }
            .Letter(n) => base.nav_page(mut v, title: "Letter $n") { mut v => v.text("body", "Noon at the usual place.") }
        }
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Open(n) => { let _ = s.nav.push(.Letter(n)) }
        .Nav(step) => { let _ = base.nav_update(mut s.nav, step) }
    }
}
```

Pass every `NavStep` to `base.nav_update`. Without that the back button does nothing.

## The stack

`s.nav` is a `structure.NavStack<Route>` in your state. Change it with `push`, `pop(count)`, `pop_to_root`,
`pop_to(route)`, `replace`, `set_routes` and `remove`. `top()` is the page that shows and `routes()` all of them.
Each returns events that say what became of the pages; drop them if you do not care.

Covered pages stay as they are, with their scroll positions and what was typed, and the focus returns to where it was.

`base.NavStackOptions`:

| Option | Default | What it is |
|---|---|---|
| `swipe` | `.Auto` | a swipe from the edge goes back: `.Auto` where fingers point, `.Always`, `.Never` |
| `system_back` | `true` | goes back with the system's button or gesture, Escape and Alt with an arrow |
| `keeps_covered` | `true` | |
| `opaque` | `true` | each page gets the theme's background |
| `label`, `style` | | |

`base.nav_page` draws a header with `title` and a way back. Its options also have `large`, `header`, `back`,
`centered`, `floats` and `scroll`. `nav_page_with` adds buttons at the end of the header.

## Back

Any page can ask for the system's way back with `v.on_back(msg)`. Declare it only while there is something to go back
to; with nobody asking, back does what the system does, which is usually to leave the app.

<!-- blood: with
pub enum Back { Out }
-->
<!-- blood: in fn detail(open: bool, mut v: native.View<Back>) -->
```blood
if open { v.on_back(.Out) }
```

An open overlay is dismissed first. Among several on one page the last one declared gets it. `v.back_at(id)` tells of
each step of a gesture, for a page that follows the finger.

## Tabs, sidebar, bottom bar, breadcrumb

All take the id of the chosen place and send the one the user wants.

```blood
pub struct Places { pub at: str = "mail" }

pub enum PlaceMsg { Go(str) }

pub fn places(s: Places, mut v: native.View<PlaceMsg>) {
    let tabs: Vec<base.Tab> = [base.Tab { id: "mail", title: "Mail" }, base.Tab { id: "calendar", title: "Calendar" }]
    base.tabs(mut v, "tabs", tabs, s.at) { id => PlaceMsg.Go(id.clone()) }
    base.tab_panels(mut v, "panels", tabs, s.at, keep: true) { mut v, id => v.text("page", "This is $id") }
}
```

| Component | For |
|---|---|
| `base.tabs`, `base.tab_panels` | a few places in a row; `keep: true` leaves a panel's scroll position and half-typed text |
| `base.document_tabs` | tabs that are closed, moved and added |
| `base.sidebar` | grouped places at the side, or a strip of icons with `rail: true` |
| `base.bottom_bar` | places at the bottom of a phone |
| `base.breadcrumb` | the way down to the open page |
| `base.split_view` | a sidebar, an optional content column and the detail; in a narrow window a drawer or one column |

`v.env().is_compact()` says that the window is narrow (below 600 points), to choose between a sidebar and a bottom
bar. See [Device and environment](device-and-environment.md).

## Links into the app

`appdata.LinkTarget` takes a URL apart and matches it against routes:

```blood
pub fn letter_of(url: str) -> Option<str> {
    let link = try { appdata.LinkTarget.of(url)? } catch { appdata.Refused { .. } => return .None }
    if link.matches("/letters/:id") is .Some(route) { .Some(route.get("id")) } else { .None }
}
```

On a desktop, an app started with `system.run` names its schemes in `system.App.schemes` and hears
`system.Event.Link(url)`: see [Command line](command-line.md#one-app-at-a-time). In a browser the link is the address:
see above. On iOS the package `system` brings `system.Event.Link` too: see
[the notes for iOS](../../mobile/ios/README.md#asking-the-system-for-things); it was never run on iOS. **The Android
host hands no link to the app yet.** `appdata.LinkInbox` keeps links, and `appdata.AppLinks` says which an app claims.

`base.link` shows a link and opens web addresses in the browser. An address without a scheme, such as `/orders/42`, is
only reported, with `base.link_with`.

## What differs per platform

| | Escape, Alt+Left | System back button or gesture |
|---|---|---|
| Linux, macOS, Windows | yes | the Back key of a keyboard, the back button at the side of a mouse |
| Android | yes | button and gesture |
| iOS | with a keyboard | a swipe from the edge and VoiceOver's gesture |
| Web | yes | the browser's Back button, see below |

In a browser, Back closes an open dialog. It goes back a page of the app only if the app says how deep it is, with
`site.address` of the package `site`, and asks with `v.on_back`:

<!-- blood: in fn declare(depth: u64, mut v: native.View<bool>) -->
<!-- blood: needs Dep { name: "site" } -->
```blood
site.address(mut v, "/letters", depth: depth)
```

`site.on_move(mut v) { move to => … }` hears when the user goes to another address. All of this needs an app that is the
whole page, not one in a part of a page or in a frame. [web/README.md](../../web/README.md#addresses) has the rest.

On Apple's keyboards Command+[ goes back too. Pages slide where fingers point and change at once elsewhere;
`base.nav_routes(routes, animation)` sets it for all. With reduced motion they fade. Android and iOS were not run on a
device: see [Device and environment](device-and-environment.md#what-each-host-reports).

## Traps

- A `nav_stack` needs room: it fills its parent.
- Escape in a text field leaves the field, not the page.
- The app does not save the stack. To start where the user was, store the route yourself:
  see [Device and environment](device-and-environment.md#keeping-things).
