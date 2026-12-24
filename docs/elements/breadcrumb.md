# Breadcrumb

`base.breadcrumb` is the way from the top of an app down to the page the user is on, to go back up by.

```blood
pub struct State { pub path: Vec<str> = ["Home", "Files", "Reports"] }
pub enum Msg { Up(u64) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let steps = [base.crumb(part) for part in s.path]
    base.breadcrumb(mut v, "way", steps) { i => Msg.Up(i) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg { .Up(i) => s.path.truncate(i + 1) }
}
```

The last crumb is the page the user is on.

## Crumbs

`base.crumb(text)` makes one with a title. A `base.Crumb` also has `icon`, `enabled` and `label`, which is what a screen
reader says instead of the text. A crumb with an icon alone needs a `label`.

## Options

`base.BreadcrumbOptions`:

| Option | Default | What it does |
|---|---|---|
| `max` | `0` | Leaves out steps in the middle so that this many remain, with a button that brings them back. `0` shows all, but 3 on a touch screen |
| `separator` | a chevron | The icon between steps |
| `enabled` | `true` | |
| `label` | `"Breadcrumb"` | What a screen reader calls it |
| `more_label` | `"Show all"` | What it calls the button for the steps left out |
| `style` | none | |

A long way goes on in a second line.

## Messages

The index of the crumb that was pressed. The last one cannot be pressed.

## Keys

Tab reaches each crumb but the last. Enter and Space press it. A crumb that was pressed keeps the focus when it becomes
the last one.

## Screen readers

It is navigation with its label. The steps are links, and the last one is marked as the current page.

## Differences from nsh

nsh has no breadcrumb component.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
Where text runs from right to left the chevrons are mirrored.
