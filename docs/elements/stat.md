# Stat

`base.stat` is one number that matters, with how it changed. `base.stat_with` adds something below it, such as a small
[chart](chart.md).

```blood
pub fn numbers_row<Msg>(mut v: native.View<Msg>) {
    let _ = v.open("row", style.new().row().wrap().gap(16.0))
    base.stat(mut v, "sales", "Sales", "$45,231", change: "12.5%", trend: .Up, text: "than last month",
        style: style.new().flex(1.0).min_w(200.0))
    base.stat(mut v, "errors", "Errors", "14", change: "3", trend: .Up, less_is_better: true,
        style: style.new().flex(1.0).min_w(200.0))
    v.close()
}
```

It takes a name and the value, written as it should be read.

## Options

`base.StatOptions`:

| Option | Default | What it does |
|---|---|---|
| `change` | `""` | How it changed |
| `trend` | `.None` | `base.Trend`: `.Up`, `.Down` or `.Flat`, with an arrow |
| `less_is_better` | `false` | For costs and errors: a rise is painted in the color of errors |
| `text` | `""` | Since when, or against what |
| `icon` | none | Beside the name |
| `framed` | `true` | Off: no frame, for a place that has one |
| `size` | `.Medium` | The value: `.Small` 20, `.Medium` 24, `.Large` 32 points |
| `enabled` | `true` | |
| `label` | made from the texts | What a screen reader says |
| `style` | none | |

## Screen readers

A tile is read as one sentence, such as "Sales: $45,231, up 12.5% than last month". The words "up" and "down" are
English; pass a `label` for another language. What `stat_with` adds is read by itself.

## Differences from nsh

nsh has no stat component.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
