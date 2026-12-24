# Color picker

`base.color_picker` has an area for saturation and brightness, a slider for the hue, the color as text, and swatches.
`base.color_button` shows the color and opens the same in a popup, or a sheet on touch screens.

```blood
@derive(Copy) pub struct State {
    pub fill: style.Color = style.rgb(0x6366f1)
    pub tint: style.Color = style.rgba(0x0ea5e980)
}
pub enum Msg { Fill(base.ColorChange), Tint(base.ColorChange) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.color_picker(mut v, "fill", s.fill, swatches: [style.rgb(0xef4444), style.rgb(0x22c55e)], label: "Fill") { x => Msg.Fill(x.clone()) }
    base.color_button(mut v, "tint", s.tint, alpha: true, label: "Tint") { x => Msg.Tint(x.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Fill(x) => s.fill = x.color
        .Tint(x) => s.tint = x.color
    }
}
```

## Messages

A `base.ColorChange`:

| Field | What it is |
|---|---|
| `color` | The `style.Color` |
| `text` | The color as `format` writes it, ready to save |
| `format` | `.Hex`, `.Rgb`, `.Hsl`, `.Hsb` or `.Oklch` |
| `done` | `false` while a drag or typing goes on; `true` when it is over. Make an undo step here |

Store `color` on every message. If you keep the old color, the change is turned down.

## Options

`base.ColorPickerOptions`:

| Option | Default | What it does |
|---|---|---|
| `formats` | `[.Hex, .Rgb, .Hsl, .Hsb, .Oklch]` | What the user can choose from. It starts with the first |
| `alpha` | `false` | The opacity too. A picker narrower than 240 points has a slider for it but no field |
| `swatches` | `[]` | Colors to take with one press |
| `copyable` | `true` | A button that copies the text |
| `enabled` | `true` | |
| `label` | `words.color` | What a screen reader calls it |
| `words` | English | `base.ColorWords` |
| `style` | none | |

`base.ColorButtonOptions` has the same, and `size`.

`hsb(...)` is not a form that CSS knows.

## Parts

To lay it out yourself, use `base.color_parts(mut v, key, color, send)` with a closure that gets a `base.ColorParts`.
Inside it: `base.color_area`, `base.color_slider` (any channel of RGB, HSL, HSB, OKLCH or the alpha, also vertical),
`base.color_field`, `base.color_swatch` and `base.color_preview`. `base.color_chip` is a swatch on its own, which sends a
message of yours. The gallery page `examples/gallery/color_picker.blood` shows them.

## Keys

| Where | Keys |
|---|---|
| Area | Arrows move by one percent, with Shift by ten. Page Up and Page Down change the brightness by ten |
| Slider | Arrows move one step, with Shift ten. Page Up and Page Down too. Home and End go to the ends |
| Field | A number counts as it is typed. A whole color counts on Enter or when the field is left |

A field for the whole color reads the forms of CSS.

## Screen readers

The picker is a group with its `label`. The area and the sliders are sliders with a name, a value and a range. The fields
are text fields. A swatch is a button named by its color in hex, pressed or not.

## Differences from nsh

`base` has a finished picker and button; in nsh you lay out the parts. There is no eyedropper: no host offers one.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
