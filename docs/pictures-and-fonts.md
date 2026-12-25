# Pictures and fonts

`v.image` shows a file, a `data:` address or a picture that the app has in memory. A font comes from a file or from bytes, for this
app alone.

## Pictures

```blood
pub struct State { pub cover: str = "" }
pub enum Msg { Came(Vec<u8>), Rendered { w: u32, h: u32, rgba: Vec<u8> }, Done }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.image("cover", native.Image { uri: s.cover.clone(), fit: .Cover }, style.new().size(200.0, 120.0).rounded(8.0).object_at(style.Spot { x: style.share(0.5), y: style.share(0.0) }), "The cover")
    match v.picture_state("cover") {
        .Loading { got, total } => if total > 0 { v.progress("bar", got.to_f64() / total.to_f64()) }
        .Failed(why) => v.text("why", "There is no cover: $why")
        .Waiting | .Shown { .. } => {}
    }
    v.image("page", native.Image { uri: native.kept("page"), density: 2.0 }, style.new())
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg {
        .Came(bytes) => { cx.keep_picture("cover", .Encoded(bytes)); s.cover = native.kept("cover") }
        .Rendered { w, h, rgba } => cx.keep_picture("page", .Pixels { w, h, rgba })
        .Done => cx.drop_picture("page")
    }
}
```

- `cx.keep_picture` gives the platform a picture under a name, as the content of a file or as pixels. `native.kept` is its address,
  for images and for what a canvas draws. Keep another one under the same name and it shows wherever the first one did.
- An image without a size is as large as its picture. `density` says how many pixels make a point.
- `object_fit` and `object_at` of a style say how a picture fills its box and which part of it shows, `hard_pixels` keeps the pixels of a
  small one sharp, and `tint` paints its shape in one color.

So far the GTK host alone has pictures from memory and says why one cannot be shown. How much of one is there needs a host
that loads from the net by itself, which none does yet with that event.

## A picture of what shows

`cx.snapshot(["chart"], 2.0)` makes a PNG of a node and all that is in it, with two pixels to a point. The app gets it in `draw`:

<!-- blood: new shots -->
<!-- blood: with
@derive(Copy) pub struct State {}
pub enum Msg { Save(Vec<u8>), Sorry(str) }
-->
```blood
pub fn draw(_s: State, mut v: native.View<Msg>) {
    v.text("chart", "42 %", style.new().font_size(40.0))
    match v.snapshot_of("chart") {
        .Some(.Png(bytes)) => v.send(.Save(bytes))
        .Some(.Failed(why)) => v.send(.Sorry(why))
        .None => {}
    }
}
```

This also works on the GTK host alone so far.

## Fonts

<!-- blood: in fn add(mut cx: native.Cx<Msg>, bytes: Vec<u8>, dir: str) -->
```blood
// The name of the family is in the file.
let _ = cx.keep_font(native.Font { from: .Bytes(bytes.clone()) })
// Or give several files one name.
let _ = cx.keep_font(native.Font { from: .File("$dir/text-regular.ttf"), family: "Text" })
let _ = cx.keep_font(native.Font { from: .File("$dir/text-bold.ttf"), family: "Text", weight: 700 })
```

Styles name the family: `style.new().family("Text, sans-serif").weight(700)`. A text gets the face that is nearest to its weight and
slant. Texts that were drawn before the font was there are laid out again. `v.font_state("Text")` says whether the platform
has it, or why not.
