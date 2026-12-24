# Number input

`base.number_input` is a number that the user types or steps with two buttons and the arrow keys.

```blood
pub struct Order { pub count: Option<f64> = .Some(1.0) }
pub enum Msg { Count(Option<f64>) }

pub fn draw(s: Order, mut v: native.View<Msg>) {
    base.number_input(mut v, "count", s.count, title: "Count", min: .Some(0.0), max: .Some(99.0)) { x => Msg.Count(x) }
}

pub fn on(mut s: Order, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg { .Count(x) => s.count = x }
}
```

The value is `Option<f64>`, and `.None` is an empty field. `send` gets the number that the field reads as, each time that
changes. An app that keeps its old number turns a step down at once, and typed text when the field is left.

## Typing and the range

The field takes a number and what is on the way to one, such as `-` or `2.`. Other characters are turned down. A point and
a comma both work as the decimal separator.

While the user types, the number can be outside `min` and `max`, and the app is told. Leaving the field or pressing Enter
holds it to the range and sends the held number. Steps stop at the bounds, and the button at a bound is off.

## A format

`format` says how the number looks while nobody types. It is a `numbers.Format`, such as money in the user's language:

<!-- blood: in fn price(s: Order, mut v: native.View<Msg>) -->
```blood
base.number_input(mut v, "price", s.count, title: "Price", format: .Some(numbers.Format.money(v.locale(), "EUR")), buttons: .Stacked) { x => Msg.Count(x) }
```

`numbers.Format.number` and `numbers.Format.percent` are the other two. With a format, its decimals count and `decimals`
does not. The package is `numbers` in `packages/numbers`.

## Options

| Option | Default | What it does |
|---|---|---|
| `title`, `text`, `error`, `placeholder` | `""` | As in [input](text-input.md). |
| `min`, `max` | `.None` | The range. |
| `step` | `1.0` | What one button press or arrow key adds. |
| `shift_steps`, `alt_steps` | `0.0` | How many steps the arrows go with Shift and with Alt. At `0` those keys stay with the text field. |
| `decimals` | `.None` | The most decimals it takes and steps give, without a `format`. |
| `format` | `.None` | How the number is written while nobody types. |
| `buttons` | `.Around` | `.Around`: one on each side. `.Stacked`: two above each other at the end. `.InRow`: two side by side at the end. |
| `wheel` | `true` | The wheel steps the number while the field has the focus. |
| `enabled`, `read_only` | `true`, `false` | A read-only number can be selected and copied. |
| `size` | `.Medium` | As in input. |
| `prefix`, `suffix`, `icon` | | Inside the buttons, around the number. |
| `autofocus` | `false` | Takes the focus when it first appears. |
| `submit`, `focus`, `blur` | `.None` | `submit` is sent for Enter, after the number was held to the range. |
| `label` | `""` | What a screen reader calls it instead of `title`. |
| `less_label`, `more_label` | `"Decrease"`, `"Increase"` | The names of the buttons for a screen reader on touch screens. |
| `style` | | Width and margins go to the whole field, the rest to its frame. |

`.Stacked` becomes `.InRow` on a touch screen and in a terminal, where each button needs room.

## Keys and pointer

| Input | Does |
|---|---|
| Up, Down | One step |
| Page Up, Page Down | Ten steps |
| Shift or Alt with Up or Down | `shift_steps` or `alt_steps` steps |
| Enter | Holds the number to the range, then `submit` |
| Home, End | Move the cursor |

A button steps when it goes down and keeps stepping while it is held. Under a finger the first step waits until the finger
comes up, because the finger may be about to scroll. Tab does not stop at the buttons.

## Screen readers

The field is a spin button with the range, the value and the text as it shows. The buttons are hidden from screen readers
unless the screen is a touch screen: with a keyboard, the arrows of the field step.

## Differences from nsh

The app always owns the value. `base` adds the title, help and error, the `format` for money and percent, and a choice of
three places for the buttons. The buttons have their own look: you cannot give them other content, and there is one
`style`, not one for each part.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
