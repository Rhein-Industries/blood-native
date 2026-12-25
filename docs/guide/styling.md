# Styling

A `style.Style` says how a node is laid out, how its box looks and how its text looks. You build one by chaining, and
pass it to the node. There are no style sheets, selectors or class names.

```blood
pub fn note(mut v: native.View<bool>) {
    let c = v.colors()
    let card = style.new().pad(16.0).gap(8.0).bg(c.card).color(c.card_foreground).border(1.0, c.border).rounded(12.0)
    v.view("note", card) { mut v =>
        v.text("title", "Backups", style.new().font_size(17.0).weight(600))
        v.text("body", "The last one ran this morning.", style.new().color(c.muted_foreground))
    }
}
```

Numbers are points. This page is about the looks; see [Layout](layout.md) for places and sizes, and
[Text and fonts](text-and-fonts.md) for text.

## What is passed on

The text settings of a box (`color`, `font_size`, `weight`, `family` and the rest) hold for all texts inside it, until a
node inside says otherwise. Nothing else is passed on: a background, a border or a padding belongs to its own box.

## Colors

Take colors from `v.colors()`. They follow the light or dark appearance of the system, and the theme of the app
([Themes and Tailwind](themes-and-tailwind.md)). The fields come in pairs, a ground and what is written on it:
`background` and `foreground`, `card` and `card_foreground`, `primary` and `primary_foreground`, and more.

For colors of your own:

| Call | Meaning |
|---|---|
| `style.rgb(0x3b82f6)` | an opaque color |
| `style.rgba(0x0000001a)` | red, green, blue, then alpha |
| `c.primary.opacity(0.5)` | a share of its alpha |
| `style.Color.mix(a, b, 0.25)` | a quarter of the way from `a` to `b` |
| `style.Color.current()` | the color of the text around; borders, outlines and rings have it if you name none |

## The box

| Call | What it does |
|---|---|
| `bg(color)`, `gradient(style.linear(90.0, [a, b]))` | the ground; also `style.radial` and `style.conic` |
| `rounded(8.0)`, `rounded_on(.TopLeft, 8.0)`, `pill()` | corners |
| `border(1.0, color)`, `border_on(.Bottom, 1.0, color)` | lines that take room |
| `outline(2.0, offset, color)`, `ring(3.0, color)` | lines that take none |
| `shadow(style.Shadow { y: 2.0, blur: 8.0, color: style.rgba(0x00000033) })` | a shadow; call it again for a second one |
| `opacity(0.5)`, `hidden()`, `inert()` | see-through; neither drawn nor pressed; presses go to what is behind |
| `clip()` | cuts off what does not fit, at the round corners |
| `move_by(x, y)`, `rotate(45.0)`, `scale(1.1)` | drawn elsewhere, without a change of the layout |
| `cursor(.Pointer)`, `z(1)` | the pointer's shape; which sibling is in front |

`hidden` keeps the place of a node. `gone` gives it up, as if the node were not declared.

There are ready steps for spaces, corners, shadows and text sizes, those of Tailwind: `style.space(4.0)` is 16 points,
and `round(.Lg)`, `raised(.Md)` and `text_size(.Sm)` take a name.

## Hover, press and focus

A style has no `:hover`. Ask the view how a node is touched, and build the style from the answer. Only a node that
asked for these events gets them: `v.pressable` does, and so do the controls. A plain `v.view` is never `hovered`.

```blood
pub fn row(mut v: native.View<bool>) {
    let c = v.colors()
    let at = v.state("open")
    let look = style.new().row().pad(10.0).rounded(8.0).cursor(.Pointer)
    if at.hovered { look = (move look).bg(c.accent).color(c.accent_foreground) }
    if at.pressed { look = (move look).opacity(0.8) }
    if at.focus_visible { look = (move look).outline(2.0, 0.0, c.ring) }
    v.pressable("open", move look, true) { mut v =>
        v.text("name", "Open the report")
    }
}
```

`v.state("open")` is for the node that is declared as `"open"` in the same container. `focus_visible` is set when the
keyboard moved the focus there, and it is when a ring should show.

## Reusing styles

A style is a value. Return one from a function. `a.with(b)` lays `b` over `a`: what `b` says wins, the rest stays.
That is how every component in `base` takes its `style` option.

<!-- blood: in fn combined(c: style.Palette) -->
```blood
let button = style.new().pad_x(16.0).h(36.0).rounded(8.0).bg(c.secondary)
let mine = button.with(style.new().rounded(0.0).bg(c.primary))
```

`rounded(0.0)` counts as said, so it takes the round corners away. `reset([.RadiusTl])` puts one property back.

## What differs by platform

All hosts draw backgrounds, gradients, borders, corners and shadows. Several effects were written for the GTK host
first, and the library says that it alone shows them: filters other than `blur`, `backdrop`, `blend`, `clip_to`,
`mask`, `smooth`, `perspective`, `animation`, `also` and `accent`. `glass`, the materials, `ripple` and `elevation`
are recorded in the style but no host draws them yet. A host leaves out what it does not know, so check such a look on
each system you ship.

The Windows, macOS and iOS hosts have never run on those systems
([What works where](../../README.md#what-works-where)).

`base` components draw with the same styles. To change one, pass `style:`; see [Components](../components.md).
