# Text and fonts

`v.text` shows a text in one style. `v.rich` shows one with several styles and links. The platform shapes and draws
the letters, so every script and emoji look as they do in other apps of the system.

```blood
pub fn intro(mut v: native.View<bool>) {
    v.view("page", style.new().pad(16.0).gap(8.0)) { mut v =>
        v.text("title", "Release notes", style.new().font_size(24.0).weight(700))
        v.rich("body", native.Text { spans: [
            native.Span { text: "Read the " },
            native.Span { text: "full list", style: style.new().underlined().text, link: "https://example.org/notes" },
            native.Span { text: " before you " },
            native.Span { text: "update", style: style.new().weight(700).text },
            native.Span { text: "." },
        ] })
    }
}
```

A press on a span with a `link` opens it. A span's style is a `style.TextStyle`, which is the `text` field of a built
style.

## The settings

| Call | Meaning |
|---|---|
| `font_size(14.0)`, `text_size(.Sm)` | size; the second also sets the height of the lines |
| `weight(400)` | from 100 to 900, as far as the font has it |
| `italic()` | |
| `family("Inter, sans-serif")` | names in order of preference; `monospace` is the system's |
| `line_height(20.0)`, `line_factor(1.4)` | height of a line in points, or as a multiple of the size |
| `spacing(0.5)`, `spacing_em(-0.02)` | room between letters |
| `text_align(.Center)` | `.Start`, `.Center`, `.End`, `.Justify`, `.Left`, `.Right`, `.Natural` |
| `underlined()`, `strike()` | lines |
| `case(.Upper)` | shows capitals; the text itself stays |

Said on a box, these hold for all texts inside it. A size of `0` or an empty family takes the surrounding one, then the
system's.

## Lines and what does not fit

A text breaks its lines at the width it gets.

| Call | Meaning |
|---|---|
| `lines(2)` | at most two lines, then an ellipsis |
| `truncate()` | one line, then an ellipsis; `truncate(.Middle)` for paths, `.Start`, `.Clip` |
| `nowrap()` | no line breaks |
| `shrink_text(0.5)` | gets smaller until it fits, down to half its size |
| `pretty()` | no single word on the last line |
| `selectable()` | the user can select and copy it |

In a row, a truncated text also needs `min_w(0.0)`: see [Layout](layout.md#sizes).

```blood
pub fn tile(mut v: native.View<bool>) {
    v.view("tile", style.new().w(120.0).pad(8.0)) { mut v =>
        v.text("total", "1,204,337", style.new().font_size(32.0).nowrap().shrink_text())
        v.text("path", "/home/ada/reports/2026/summary.pdf", style.new().truncate(.Middle).selectable())
    }
}
```

## The user's text size

Users can set a larger text size in their system. Texts and fields grow by themselves (`v.env().text_scale`). A box of
a fixed height does not, so use `min_h` around text. A text that must stay, such as a letter drawn as a picture, says
so: `v.text("logo", "N", look, scale: .Fixed)`. `.UpTo(1.3)` lets it grow only that far.

An app can offer its own setting with `cx.text_scale`, and zoom the whole window with `cx.zoom`.

## Your own fonts

How a font file reaches the app differs by platform:

| Platform | How |
|---|---|
| Linux | `cx.add_font(path)`, then name the family |
| Android | put `fonts/<family>.ttf` or `.otf` among the assets of the app, and name the family |
| Browser | load it with `@font-face` in your page's CSS |
| macOS, Windows, iOS | `cx.add_font` does nothing so far; only installed fonts are found |

```blood
@derive(Copy) pub struct State {}
@derive(Copy) pub enum Msg { Load }

pub fn draw(_s: State, mut v: native.View<Msg>) {
    v.on_start(.Load)
    v.text("quote", "Set in its own font", style.new().family("Inter, sans-serif"))
}

pub fn on(mut _s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg { .Load => cx.add_font("assets/Inter.ttf") }
}
```

A relative path is read from the folder in which the app was started, which is often not the folder of the program.
When a font cannot be read, the app goes on with another one, and GTK prints a warning. Name a fallback after your
family. In a terminal the terminal's own font is
shown, whatever you name.

## Measure a text

`v.text_size(text, look.text)` is the size of a text on one line, for what places texts by itself, such as a
[canvas](canvas.md). The platform measures it, so the first answer for a new text is a guess; the next frame has the
real size. `v.width_of` gives `.None` in place of a guess.

## What differs by platform

Some settings are shown by the GTK host alone so far, apart from `selectable`, `hint` and `pretty`: `clear_text`, the
form, color and thickness of underlines and strikes, and everything from `text_shadow` to `runs`, `indent`,
`selection` and `caret` in `packages/style/text_builders.blood`.

`v.mixed` puts your own nodes into the holes of a text. So far the GTK host alone leaves room for them.

For Markdown and other long documents see `base.text_view`.
