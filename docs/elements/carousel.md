# Carousel

`base.carousel` shows slides one place at a time: the photos of a product, the steps of an introduction, a row of
cards. Users swipe, drag, turn the wheel, press the arrows and dots, or use the keys. It comes to rest on a slide.

```blood
pub struct State { pub at: u64 = 0 }
pub enum Msg { At(u64) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.carousel(mut v, "steps", 3, s.at, { i => Msg.At(i) }, label: "Steps", style: style.new().w(320.0),
        slide_style: style.new().h(160.0).center()) { mut v, i =>
        v.text("title", "Step ${i + 1}")
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .At(i) => s.at = i }
}
```

It takes the number of slides, the index of the slide that shows, a function that makes the message, and a closure that
declares each slide.

## Options

`base.CarouselOptions`:

| Option | Default | What it does |
|---|---|---|
| `axis` | `.Horizontal` | `.Vertical` is 320 points high unless you say |
| `looping` | `false` | The first slide follows the last |
| `per_view` | `1` | Slides side by side. `2.5` shows a half to say there is more |
| `gap` | `0` | Between slides |
| `peek` | `0` | How much shows of the slides beside those in view |
| `arrows` | `.Over` | `base.CarouselArrows`: `.None`, `.Over`, `.Beside` or `.Below` |
| `dots` | `true` | One for each place |
| `max_dots` | `12` | With more places a count stands for the dots |
| `autoplay` | `0` | Moves on every so many milliseconds, with a button that stops it |
| `enabled` | `true` | |
| `label` | `""` | What the slides are |
| `names` | `[]` | What each slide shows, for screen readers |
| `words` | English | `base.CarouselWords`: what screen readers say |
| `slide_style`, `style` | none | The box of each slide, and all of it |

Up to 24 slides are declared all the time. Of more, only those near the view.

Autoplay waits while the pointer is over the carousel, while the keyboard is in it, and for users who ask for less
motion.

## Message

The index of the slide that the user went to. With several in view it is the first. If you do not store it, the view
goes back.

## Keys

| Key | What it does |
|---|---|
| Right, Left (Down, Up if vertical) | The next or previous slide |
| Home, End | The first or last |

Right and Left trade places where text runs from right to left. Keys pressed in a field or a slide's controls are
theirs. Tab comes to the slides, to the arrows and to the current dot.

## Screen readers

The carousel is a region with its label. Each slide is a group that says its number, the count and its name. The dots
are buttons, and the current one is selected.

## Differences from nsh

The index is yours. There is no handle to send the carousel somewhere: change the index.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
A drag with the mouse moves the slides where there is no touch screen; on touch screens the system scrolls them.
