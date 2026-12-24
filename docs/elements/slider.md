# Slider

`base.slider` picks a number along a track. `base.range_slider` has a thumb for each of several numbers. `v.slider` is
the platform's own.

```blood
pub struct State { pub volume: f64 = 60.0, pub saved: f64 = 60.0, pub price: Vec<f64> = [200.0, 800.0] }
pub enum Msg { Volume(f64), Saved(f64), Price(Vec<f64>) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.slider(mut v, "volume", s.volume, label: "Volume") { x => Msg.Volume(x) }
    base.on_slider_end(mut v, "volume") { xs => Msg.Saved(xs[0]) }
    base.range_slider(mut v, "price", s.price, max: 1000.0, step: 10.0, bubble: .Auto, label: "Price", labels: ["From", "To"]) { x => Msg.Price(x.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Volume(x) => s.volume = x
        .Saved(x) => s.saved = x
        .Price(x) => s.price = move x
    }
}
```

## Options

`base.SliderOptions`:

| Option | Default | What it does |
|---|---|---|
| `min`, `max` | `0`, `100` | The ends |
| `step` | `1` | The user picks whole steps from `min`, and `max`. `0` takes any value |
| `scale` | `.Linear` | `.Logarithmic` spreads by orders of magnitude, for a `min` above 0 |
| `axis` | `.Horizontal` | `.Vertical` has `min` at the bottom and is 160 points high |
| `size` | `.Medium` | How thick the track and the thumbs are |
| `enabled` | `true` | Greys it out and takes no input |
| `min_distance` | `0` | How close two thumbs can come. They never cross |
| `marks` | `[]` | `numbers.Slider.Mark { value, title }`: a dot, and a label if it has a title |
| `marks_only` | `false` | The user picks marks, not steps |
| `bubble` | `.Never` | A value over the thumb: `.Never`, `.Auto` (while dragged, hovered or moved by keys) or `.Always` |
| `value_texts` | `[]` | What bubbles and screen readers say of each thumb instead of its number |
| `label` | `""` | What a screen reader calls it |
| `labels` | `[]` | What a screen reader calls each thumb of a range |
| `hint`, `described_by` | none | A help line or an error |
| `style`, `rail_style`, `range_style`, `thumb_style` | none | The look of the parts |

A horizontal slider takes the full width. Labels of marks make no room for each other, and the outer ones reach past the
slider.

## Messages

- `slider` sends each new value: on a press on the track, at each step of a drag and for each key.
- `range_slider` sends all values, in order.
- `on_slider_end`, declared right after the slider with the same key, sends the values once when the pointer or key comes
  up. Save there. A drag that is cut off because the slider was disabled sends nothing.

While a thumb is dragged it follows the pointer. After that it stands where your value is.

To focus a thumb from `on`, use `cx.focus(base.thumb_path(["form", "volume"]))` with the path of the slider. A second
argument picks the thumb.

## Keys

Each thumb is a stop of Tab.

| Key | What it does |
|---|---|
| Right, Up | One step up |
| Left, Down | One step down |
| Page Up, Page Down | A tenth of the range, at least one step |
| Home, End | As far down or up as the thumb can go |

With `step: 0` an arrow moves by a hundredth of the range. Where text runs from right to left, the slider is mirrored;
give it `style: style.new().ltr()` if it is not about text, such as the position in a song.

## Screen readers

Each thumb is a slider with its name, its value, the lowest and highest value it can take, and its direction. During a
drag they keep hearing the value from before, until it ends. A range is a group with its `label`.

## Differences from nsh

`base` draws the track and has `marks`, a `bubble` and values as text. There is no slider that keeps its own value, and no
content of your own in a thumb.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
A terminal does not report that a key came up, so there each key press ends a change.
