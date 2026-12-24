# Divider

`base.separator` is a thin line between things.

```blood
pub fn choices<Msg>(mut v: native.View<Msg>) {
    v.text("first", "Sign in with your account")
    base.separator(mut v, "or", text: "or")
    v.text("second", "Continue as a guest")
    let _ = v.open("row", style.new().row().gap(8.0))
    v.text("left", "Left")
    base.separator(mut v, "bar", axis: .Vertical)
    v.text("right", "Right")
    v.close()
}
```

## Options

`base.SeparatorOptions`:

| Option | Default | What it does |
|---|---|---|
| `axis` | `.Horizontal` | `.Vertical` stands between things in a row and is as high as the row |
| `text` | `""` | Words in the middle of the line |
| `decorative` | `true` | Screen readers pass over the line. The words are read |
| `label` | the text | What they call one that is not decorative |
| `style` | none | |

Turn `decorative` off where the line says that something else begins. Screen readers then meet a separator.

The handle that you drag between two panes is part of [resizable](resizable.md), not this.

## Differences from nsh

nsh has no separator component. The look follows shadcn/ui.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
