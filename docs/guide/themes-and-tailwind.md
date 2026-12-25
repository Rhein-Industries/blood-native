# Themes and Tailwind

A **theme** is the set of colors and the corner radius that components draw with. Without one, an app has the neutral
theme of [shadcn/ui](https://ui.shadcn.com), light or dark as the system is. The package `theme` reads themes in
shadcn's formats. The package `tailwind` turns Tailwind classes into styles.

## Use your own theme

Give the view a `style.Palette` with `v.use_colors` at the start of `draw`. Everything declared after it, components
included, draws with it.

```blood
pub struct State { pub design: theme.Theme }
@derive(Copy) pub enum Msg { Save }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let c = s.design.palette(theme.Appearance.of(v.env().dark))
    v.use_colors(c)
    v.view("page", style.new().fill().center().bg(c.background).color(c.foreground)) { mut v =>
        base.button(mut v, "save", "Save", .Save)
    }
}

pub fn on(mut _s: State, move _msg: Msg, mut _cx: native.Cx<Msg>) {}
```

Paint the background yourself, as `page` does here: `use_colors` colors what you declare, not the window.

## Read a theme

`Theme.from_css` reads the custom properties of shadcn's `globals.css`, with `:root`, `.dark` and `@theme`.
`Theme.from_json` reads a shadcn registry item, as tweakcn exports, and fails on text that is not JSON. Both leave out
the values that they cannot read, and give a list of them. Parse once, and keep the theme in the state.

```blood
pub fn design() -> (theme.Theme, Vec<str>) {
    theme.Theme.from_css(":root { --primary: #2563eb; --radius: 6px; } .dark { --primary: #60a5fa; }")
}
```

To change single colors of the standard theme:

```blood
pub fn brand() -> theme.Theme {
    let t = theme.Theme.standard()
    t.set_color("primary", theme.Adaptive.rgb(0x2563eb, 0x60a5fa))
    t.set_number("radius", 6.0)
    move t
}

test "a theme has a color for each appearance" {
    let t = brand()
    assert t.palette(.Light).primary == style.rgb(0x2563eb)
    assert t.palette(.Dark).primary == style.rgb(0x60a5fa)
    assert t.palette(.Light).radius == 6.0
}
```

The fields `font_sans` and `font_mono` of a theme are the families that the theme names, if it names any. Nothing applies them for you:
put them into `style.new().family(...)` on your page.

## Light and dark

`v.env().dark` follows the system. `cx.appearance(.Dark)` sets light or dark for this app, in the title bar, menus
and native controls too, and `.System` gives it back.

Components also have looks by part and state in `theme` (`theme.button`, `theme.checkbox` and others), for when you
draw your own controls.

## Tailwind classes

No node takes a class string. `tailwind` reads classes into a `style.Style`, which you then pass to a node as any
other. No component of `base` uses it.

```blood
pub fn card(mut v: native.View<bool>) {
    let design = tailwind.Theme.of(theme.Theme.standard().tokens())
    let cx = tailwind.Context { dark: v.env().dark, window: layout.Size { w: v.env().width, h: v.env().height } }
    let look = tailwind.styled(design, "flex flex-col gap-2 rounded-lg border bg-card p-4 text-card-foreground", cx)
    v.view("card", look.style) { mut v =>
        v.text("title", "Styled by classes")
    }
}
```

The classes are read against two things. The scales are Tailwind's (`p-4`, `text-sm`, `md:`). The tokens are the
colors of your design: without them, `bg-card` means nothing. `Theme.tokens()` of a theme has them.

### Variants

`hover:`, `focus:`, `dark:`, `md:` and the rest are decided by the `tailwind.Context` that you give. It is not filled
for you: set `states` from `v.state(key)`, `dark`, `window` and `rtl` from `v.env()`. It starts out as a touch phone,
with `platform: .Ios` and `pointer: .Coarse`, so set both if your classes use `ios:`, `android:` or `pointer-fine:`.
For a desktop they are `.Other` and `.Fine`.

```blood
pub fn button(mut v: native.View<bool>) {
    let at = v.state("save")
    let states: u32 = 0
    if at.hovered { states |= tailwind.HOVERED }
    if at.pressed { states |= tailwind.PRESSED }
    let design = tailwind.Theme.of(theme.Theme.standard().tokens())
    let look = tailwind.styled(design, "rounded-md bg-primary px-4 py-2 text-primary-foreground hover:bg-primary/90", tailwind.Context { states, dark: v.env().dark })
    v.pressable("save", look.style, true) { mut v => v.text("text", "Save") }
}
```

`tailwind.styled` reads the string each time. To read it once, keep what `tailwind.parse` returns and call
`resolve(cx)` in `draw`. `space-x-*` and `space-y-*` concern the children: apply `look.space` to each child's style,
all but the last.

### What is not understood

```blood
test "unknown classes are listed" {
    let design = tailwind.Theme.standard()
    let classes = tailwind.parse(design, "p-4 rounded-mdd")
    assert classes.unknown().len() == 1
}
```

`unknown()` lists classes that mean nothing, and `tailwind.suggest` guesses what was meant. `unsupported()` lists
classes that are right but that a `style.Style` cannot hold. Neither fails by itself, so check them in a test.

A box made from classes is a column, as every box here is, until it says `flex` or `flex-row`. Among classes with the
same variants the later one in the string wins, not the later one in a style sheet. What a class asks for still has to
be drawn by the host: see [Styling](styling.md#what-differs-by-platform).

For a list of CSS declarations in place of classes, `css.apply(mut look, "padding: 4px 8px")` sets them on a style and
returns what it could not set.
