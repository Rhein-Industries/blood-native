# Layout

Every node is a box. Boxes are laid out by the rules of CSS flexbox, grid and block layout, computed by the library
itself, so a window looks alike on every host up to the size of its texts.

```blood
@derive(Copy) pub struct Page {}
@derive(Copy) pub enum Msg { Save }

pub fn draw(_s: Page, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(12.0)) { mut v =>
        v.text("title", "Settings", style.new().font_size(20.0).weight(700))
        v.view("body", style.new().flex(1.0)) { mut v =>
            v.text("hint", "This part takes the room that is left.")
        }
        v.row("foot", style.new().justify(.End).gap(8.0)) { mut v =>
            v.button("save", "Save", .Save)
        }
    }
}

pub fn on(mut _s: Page, move _msg: Msg, mut _cx: native.Cx<Msg>) {}
```

`style.new().fill()` on the outermost box makes it as large as the window.

## Where CSS and this differ

- A box is a **column** unless it says `row()`. `v.row(...)` is `v.view(...)` with `row()`.
- Sizes include padding and borders, as `box-sizing: border-box` does. `content_box()` turns that off.
- There are no units. A number is points; a share is `.Percent(0.5)`.

## Rows and columns

| Call | What it does |
|---|---|
| `gap(8.0)`, `gap_x`, `gap_y` | room between children |
| `items(.Center)` | across: `.Stretch` (default), `.Start`, `.End`, `.Center`, `.Baseline` |
| `justify(.SpaceBetween)` | along: where the room that is left goes |
| `center()` | both of these, centered |
| `grow(1.0)` | takes a share of the free room |
| `flex(1.0)` | takes a share of the room, whatever its content |
| `shrink(0.0)` | does not give way when there is too little room |
| `wrap()` | starts a new line for what does not fit |
| `self_align(.Start)` | this child alone, across |

## Sizes

`w`, `h`, `size`, `min_w`, `min_h`, `max_w` and `max_h` take points. `width`, `height` and their `min_`/`max_` forms
take a `layout.Length`:

<!-- blood: in fn sizes() -->
```blood
let half = style.new().width(.Percent(0.5)).aspect(16.0 / 9.0)
let centered = style.new().w_full().max_w(640.0).center_x()
```

`w_full`, `h_full` and `full` are all of the box around. `fit_w` is as wide as the content.

A box shrinks when there is no room, but not below its content. One long line of text therefore keeps a row wide. To
cut it off instead, say `truncate()` and `min_w(0.0)`:

```blood
pub fn file(mut v: native.View<bool>, name: str) {
    v.row("file", style.new().w(200.0).gap(8.0)) { mut v =>
        v.text("name", name, style.new().flex(1.0).min_w(0.0).truncate(.Middle))
        v.button("open", "Open", true)
    }
}
```

## Grids

`grid(3)` is three columns of the same width. `columns_from(200.0)` makes as many columns of at least 200 points as
fit. For columns of different widths, name the tracks:

```blood
pub fn form(mut v: native.View<bool>) {
    v.view("form", style.new().columns([.Px(120.0), .Fr(1.0)]).gap(8.0).items(.Center)) { mut v =>
        v.text("name", "Name")
        v.field("value", native.Field { text: "Ada" }, style.new()) { move _t => true }
        v.text("wide", "A line across both columns.", style.new().col_span(2))
    }
}
```

## Out of the flow

`absolute()` places a box by `top`, `left`, `right` and `bottom` inside the box around it, and `fixed()` inside the
window. `fill()` is `absolute().inset(0.0)`. `sticky().top(0.0)` keeps a heading in sight while its parent scrolls
past, on the hosts that can: see [Scrolling](scrolling.md#sticking). The others scroll it along.

For what floats above the window and closes again, such as a menu or a dialog, use `v.overlay` or the components of
`base`, not `absolute`.

## Scrolling

`v.scroll` is a box that scrolls when its content is larger. It needs a height that does not come from its content: give
it `flex(1.0)` in a column, or a fixed `h`.

```blood
pub fn log(mut v: native.View<bool>) {
    v.view("page", style.new().fill()) { mut v =>
        v.scroll("lines", style.new().flex(1.0).pad(8.0)) { mut v =>
            for i in 0..100u64 { v.text("line-${i}", "Line ${i}") }
        }
    }
}
```

For rows side by side pass `axes: native.ScrollAxes { x: true, y: false }`. A scroll box declares all its children. For
thousands of rows use `base.list` or `base.data_table`, which declare only those in view.

## Window size

`v.env()` has the window's `width` and `height`. `env.width_class()` is `.Compact` below 600 points unless the system
says otherwise. Draw another tree for another size:

```blood
pub fn panes(mut v: native.View<bool>) {
    let narrow = v.env().width_class() == .Compact
    let box = if narrow { style.new().fill() } else { style.new().fill().row() }
    v.view("page", box) { mut v =>
        v.view("list", if narrow { style.new() } else { style.new().w(240.0) }) { mut v => v.text("t", "List") }
        v.view("detail", style.new().flex(1.0)) { mut v => v.text("t", "Detail") }
    }
}
```

On a phone the system covers parts of the window, such as a notch or the keyboard. Put the page into `base.safe_area`.

## Right to left

For Arabic and Hebrew, rows run from the right without a change to your code. Use `pad_start`, `margin_end` and
`start` in place of the left and right forms where a side should mirror. `ltr()` keeps code, numbers and charts as
they are.

## Test a layout

`rig` lays the tree out, so a test can ask where a node is. It guesses the size of texts, so compare what does not
depend on a font.

```blood
impl rig.App<Msg> for Page {
    fn draw(s: Self, mut v: native.View<Msg>) { draw(s, mut v) }
    fn on(mut s: Self, move msg: Msg, mut cx: native.Cx<Msg>) { on(mut s, move msg, mut cx) }
}

test "the page fills the window" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<Page, Msg>(Page {}, native.Env { width: 400.0, height: 300.0 })
        assert r.frame(["page"]).w == 400.0
        assert r.frame(["page"]).h == 300.0
        assert r.frame(["page", "body"]).h > 100.0
    }
}

@derive(Copy) pub struct Names {}

impl rig.App<bool> for Names {
    fn draw(_s: Self, mut v: native.View<bool>) { file(mut v, "a-very-long-name-of-a-file-that-does-not-fit.txt") }
    fn on(mut _s: Self, move _msg: bool, mut _cx: native.Cx<bool>) {}
}

test "a long name is cut and leaves the button its place" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<Names, bool>(Names {})
        let button = r.frame(["file", "open"])
        assert button.x + button.w <= 200.5
    }
}
```
