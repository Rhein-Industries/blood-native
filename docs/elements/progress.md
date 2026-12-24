# Progress

`base.progress` is a bar, `base.progress_ring` a ring, and `base.meter` shows how much there is of something with known
limits, such as a disk or a battery. They only report: nothing in them is pressed or takes the focus. The platform's own
bar is `v.progress`.

```blood
pub fn status<Msg>(mut v: native.View<Msg>, done: f64, used: f64) {
    base.progress(mut v, "copy", .Some(done), label: "Copying files")
    base.progress(mut v, "connect", .None, label: "Connecting")
    base.progress_ring(mut v, "ring", .Some(done), text: "${done.round()}%", label: "Copying files")
    let full = v.colors().destructive
    base.meter(mut v, "disk", used, max: 16.0, label: "Disk", value_text: "${used} of 16 GB",
        zones: [base.MeterZone { from: 14.0, color: full, name: "Almost full" }])
}
```

A percentage goes from 0 to 100. `.None` is for a task whose end is not known: the bar keeps moving. With reduced motion
it stands still.

## Options of `progress`

`base.ProgressOptions`: `size` (`.Small`, `.Medium`, `.Large`: 4, 8 and 12 points), `label`, `value_text` (what a screen
reader says in place of the percentage), `style` (the track) and `fill_style` (the filled part).

## Options of `progress_ring`

| Option | Default | What it does |
|---|---|---|
| `size`, `line` | `40`, `4` | Across, and how thick, in points |
| `color` | the theme's `primary` | The filled part |
| `text` | `""` | In the middle |
| `label`, `style` | none | |

## Options of `meter`

| Option | Default | What it does |
|---|---|---|
| `min`, `max` | `0`, `100` | The limits |
| `zones` | `[]` | `base.MeterZone { from, color, name }`: from this value on, the meter has this color |
| `parts` | `1` | Cuts it into equal parts |
| `size`, `label`, `value_text` | | As for `progress` |
| `style`, `rail_style` | none | The whole, and the track |

Not everyone can tell colors apart. Give zones a name, and show it beside the meter too.

## Screen readers

A bar and a ring are a progress indicator with the value, or none while the end is not known. A meter is a meter with its
value; the name of the zone is said after it.

## Differences from nsh

nsh has no ring and no meter.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
