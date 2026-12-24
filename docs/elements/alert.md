# Alert

`base.alert` is a message that stands on the page. `base.empty` is what a list or a page shows while it has nothing. For
a question that has to be answered first, use an [alert dialog](alert-dialog.md).

```blood
pub struct State { pub warned: bool = true }
pub enum Msg { Close, Add }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.alert(mut v, "saved", "Saved", text: "Your changes are on disk.")
    if s.warned {
        base.alert_with(mut v, "disk", "The disk is almost full", .Some(.Close), destructive: true) { mut v =>
            v.text("more", "Delete files you no longer need.")
        }
    }
    base.empty_with(mut v, "none", "No projects yet", text: "Make your first one.", framed: true) { mut v =>
        base.button(mut v, "add", "New project", .Add)
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Close => s.warned = false
        .Add => {}
    }
}
```

## Alert

`alert_with` takes a message that a cross in the corner sends, or `.None` for no cross, and a closure for more, such as
buttons. The alert does not go away by itself: stop declaring it.

`base.AlertOptions`:

| Option | Default | What it does |
|---|---|---|
| `text` | `""` | Below the title |
| `destructive` | `false` | The color of errors, and an icon |
| `icon` | none | A destructive alert has one of its own |
| `enabled` | `true` | |
| `label` | `""` | What a screen reader calls it. The texts are read in any case |
| `close_label` | `"Dismiss"` | What a screen reader calls the cross |
| `style` | none | |

## Empty state

`base.empty` and `base.empty_with` take a title and `base.EmptyOptions`: `icon`, `text`, `framed` (a dashed line around
it), `level` (`3`), `label` and `style`.

## Screen readers

A destructive alert is an alert: screen readers interrupt to say it when it appears. Others are a status. An empty state
is a group, and its title a heading.

## Differences from nsh

nsh has no alert component.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
