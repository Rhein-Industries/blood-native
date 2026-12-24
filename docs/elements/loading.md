# Loading

`base.spinner` is a ring that turns. `base.skeleton` is a grey shape in the place of something that is not there yet. For
a task with a known end use [progress](progress.md).

```blood
pub fn waiting<Msg>(mut v: native.View<Msg>) {
    base.spinner(mut v, "busy", label: "Loading messages")
    base.skeleton(mut v, "picture", round: true)
    base.skeleton(mut v, "lines", lines: 3)
}
```

A spinner turns as long as it is declared. The platform turns it, so your app is drawn only once a second.

## Options of `spinner`

| Option | Default | What it does |
|---|---|---|
| `size` | `16` | Points |
| `color` | the text's | |
| `label` | `"Loading"` | What a screen reader calls it. An empty one hides it, beside a text that says as much |
| `style` | none | |

In a terminal it is one character that moves. `v.spinner` is the platform's own spinner.

## Options of `skeleton`

| Option | Default | What it does |
|---|---|---|
| `lines` | `0` | So many lines of text, the last one shorter |
| `round` | `false` | A circle, 40 points across |
| `style` | none | The box, or each line. Without a size it is as wide as there is room and one line high |

It fades between full and half strength. With reduced motion it stands still.

## Screen readers

A spinner is busy progress with its label. A skeleton is hidden: say that something is loading in the label around it, or
with a spinner.

## Differences from nsh

nsh's component library has no spinner or skeleton. These follow shadcn/ui's looks.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
