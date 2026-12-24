# Link

`base.link` is text that leads somewhere: a web page, another app, or a page of your own. Where it leads shows in a hint
below it, whatever the text says.

```blood
pub struct State { pub page: str = "/" }
pub enum Msg { Go(str) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.link(mut v, "guide", "the guide", "https://example.com/guide")
    base.link_with(mut v, "orders", "Orders", "/orders", opens: .App, current: s.page == "/orders") { to => Msg.Go(to.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Go(to) => s.page = move to }
}
```

With `opens: .System`, the default, the system opens an address with a scheme in the browser or the app it belongs to.
An address without a scheme, such as `/orders/42`, is a page of your app: it is only reported. Addresses with
`javascript:`, `vbscript:`, `data:`, `blob:`, `file:`, `about:` or `asset:` are never handed to the system, and neither
is one with white space or a web address without a host. With `opens: .App` nothing is opened.

## Options

`base.LinkOptions`:

| Option | Default | What it does |
|---|---|---|
| `opens` | `.System` | `base.LinkOpens`: `.System` or `.App` |
| `title` | `""` | The name of the page, above the address in the hint |
| `enabled` | `true` | |
| `current` | `false` | It leads to the open page |
| `quiet` | `false` | No line below until the pointer comes, for navigation |
| `after` | none | An icon behind the text, such as `icons.EXTERNAL_LINK` |
| `slop` | `0` | How far outside of it a press still counts |
| `label` | the text | What a screen reader says |
| `hint` | `""` | What a screen reader says that a press does |
| `style` | none | |

## Three forms

- `base.link` opens the address. It tells you nothing.
- `base.link_with` also sends a message with the address.
- `base.link_box` is a link around content of your own. Its function returns an `Option<Msg>`. Without text in it, give
  it a `label`.

## Keys

Tab reaches it. Enter and Space press it.

## The hint

It shows while the pointer rests on the link or the keyboard is on it, not on a touch screen. The host of an address is
never cut off, and a host in another script shows in its ASCII form, so it cannot pass for another one.

## Screen readers

It is a link. An enabled link that the system opens also tells them the address.

## Differences from nsh

The app hears of a press with a message, not with a callback.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
