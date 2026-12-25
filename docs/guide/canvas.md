# Canvas

A canvas draws what no other node does: a sparkline, a gauge, a board. You record operations into a `draw.Drawing`, and
the host replays them. The operations and their defaults are those of the HTML canvas.

```blood
fn line(values: [f64], w: f64, h: f64, c: style.Palette) -> draw.Drawing {
    let d = draw.new()
    d.stroke_color(c.primary)
    d.push(.LineWidth(2.0))
    d.begin()
    for i in 0..values.len {
        let x = w * i.to_f64() / (std.num.max<u64>(values.len, 2) - 1).to_f64()
        let y = h - h * values[i]
        if i == 0 { d.move_to(x, y) } else { d.line_to(x, y) }
    }
    d.stroke()
    move d
}

pub fn trend(mut v: native.View<bool>) {
    let c = v.colors()
    let values: [f64; 5] = [0.2, 0.5, 0.4, 0.8, 0.7]
    let dark: u64 = if v.env().dark { 1 } else { 0 }
    v.canvas("trend", style.new().size(200.0, 60.0), line(values, 200.0, 60.0, c), dark)
}
```

Here only the colors can change, so `rev` says which appearance it is. Points start at the top left of the canvas. Angles are radians, clockwise from the x axis. What is outside the box is
cut off.

For charts, do not start here: `base.chart` draws them from data.

## The revision number

The last argument of `v.canvas`, `rev`, stands for the drawing. The library compares only `rev`: **if the drawing
changes and `rev` does not, the old picture stays.** Make `rev` from everything the drawing depends on: the data, the
size, and the colors, which change with light and dark.

## Give it a size

A canvas has no size of its own. Give it `size`, or `flex` and `w_full`. To draw at the size that the layout gave,
ask for it. `size_of` answers for the previous layout, so it is `.None` at first:

```blood
pub fn meter(mut v: native.View<bool>, share: f64) {
    let size = v.size_of(v.id_of("meter")) ?? layout.Size { w: 0.0, h: 0.0 }
    let c = v.colors()
    let d = draw.new()
    d.fill_color(c.primary)
    d.fill_rect(layout.Rect { x: 0.0, y: 0.0, w: size.w * share, h: size.h })
    // The height is fixed, so the picture depends on the filled width and on the appearance.
    let dark: u64 = if v.env().dark { 1 } else { 0 }
    let rev = (size.w * share * 100.0).to_u64() * 2 + dark
    v.canvas("meter", style.new().w_full().h(8.0), move d, rev)
}
```

## The operations

`Drawing` has short forms for the common ones: `begin`, `move_to`, `line_to`, `close`, `fill`, `stroke`, `fill_rect`,
`fill_color`, `stroke_color` and `text`. The rest are pushed as a `draw.Op`:

| Group | Ops |
|---|---|
| Paths | `.Path(.Arc { ... })`, `.Quad`, `.Cubic`, `.ArcTo`, `.Ellipse`, `.Rect`, `.RoundRect` |
| Painting | `.Fill`, `.Stroke`, `.Clip`, `.FillRect`, `.StrokeRect`, `.ClearRect` |
| Paint | `.FillWith`, `.StrokeWith` with a color or a `.Linear`, `.Radial` or `.Conic` gradient |
| Lines | `.LineWidth`, `.Cap`, `.Join`, `.MiterLimit`, `.Dash` |
| State | `.Save`, `.Restore`, `.Translate`, `.Scale`, `.Rotate`, `.Transform`, `.Alpha`, `.BlendWith`, `.Shadow` |
| Text and pictures | `.Font`, `.Align`, `.Text`, `.Image` |

```blood
pub fn badge() -> draw.Drawing {
    let d = draw.new()
    d.begin()
    d.push(.Path(.Arc { x: 40.0, y: 40.0, radius: 32.0, start: 0.0, end: 2.0 * std.f64.PI, ccw: false }))
    d.fill_color(style.rgb(0x2563eb))
    d.fill()
    d.push(.Font(style.new().font_size(20.0).weight(700).text))
    d.push(.Align { x: .Center, y: .Middle })
    d.fill_color(style.rgb(0xffffff))
    d.text("7", 40.0, 40.0)
    move d
}
```

Text takes its color from `.FillWith`. A drawing cannot measure text; `v.text_size` in `draw` can.

## Pointer

A canvas is a picture to the pointer. Put it into a view that asks for events, and read them there. The place is in
points of that view.

<!-- blood: in fn pad(mut v: native.View<layout.Point>) -->
```blood
let id = v.open("under", style.new().size(300.0, 180.0), native.WANTS_POINTER)
if v.take(id) is .Some(.Pointer(p)) { v.send(p.at) }
v.canvas("board", style.new().fill(), draw.new(), 0)
v.close()
```

## Accessibility

A screen reader sees nothing in a canvas. Say what it shows:
`v.describe("trend") { mut a => a.role = .Image; a.label = "Sales, rising" }`, after the canvas. `Drawing.marks`
exists, but nothing hands the marks to a screen reader.

The gallery's page `examples/gallery/canvas.blood` has a star that follows a slider and a board that follows the
pointer.
