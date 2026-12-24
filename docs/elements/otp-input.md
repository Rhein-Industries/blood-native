# OTP input

`base.otp_input` takes a one-time code, such as the six digits of a text message, and shows one cell for each character.

```blood
pub struct Login { pub code: str = "", pub checking: bool = false }
pub enum Msg { Code(str), Check }

pub fn draw(s: Login, mut v: native.View<Msg>) {
    base.otp_input(mut v, "code", s.code, title: "Code from the message", groups: 2, complete: .Some(Msg.Check)) { x => Msg.Code(x.clone()) }
}

pub fn on(mut s: Login, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Code(x) => s.code = move x
        .Check => s.checking = true
    }
}
```

The app owns the code. `send` gets the new code after each edit, and an app that keeps its old one turns the edit down.
`complete` is sent when the user fills the last cell, after the code itself.

All typing goes to one text field of the platform, which lies unseen over the cells. It is edited at its end only: a
character typed in the middle goes to the end, and deleting takes the last one away. A pasted text that holds a whole
code replaces what is there.

## Options

| Option | Default | What it does |
|---|---|---|
| `length` | `6` | How many characters the code has. |
| `kind` | `.Numeric` | `.Numeric`: digits. `.Alphanumeric`: letters too, made upper case. |
| `masked` | `false` | Shows bullets. |
| `groups` | `1` | Splits the cells into this many groups, as evenly as they go. |
| `separator` | `""` | Stands between the groups, such as `–`. |
| `title`, `text`, `error` | `""` | Above and below the cells, as in [input](text-input.md). |
| `enabled` | `true` | |
| `size` | `.Medium` | Cells are 28, 36 or 44 points wide. On a touch screen they are 44. |
| `autofocus` | `false` | Takes the focus when it first appears. |
| `complete` | `.None` | Sent when the last cell is filled. |
| `submit` | `.None` | Sent for Enter. Without it Enter goes on to what is around. |
| `focus`, `blur` | `.None` | Sent when the focus comes and goes. |
| `label` | `""` | What a screen reader calls it instead of `title`. Say what the code is for and how long it is. |
| `style`, `cell_style` | | The whole, and every cell. |

## Edge cases

- Where the cells do not fit, they get narrower, down to 16 points.
- The cells run from left to right in every language.
- The caret blinks. It stands still when the user wants less motion or the window is not active.
- The field does not tell the system that it holds a one-time code. A system that offers codes from messages may not offer
  them here. With `masked: true` the platform treats the field as a password field.

## Screen readers

A screen reader meets one text field with the name, the help or error, and the code so far. It does not meet the cells. A
masked code is not read out.

## Differences from nsh

nsh leaves the whole look to the app. Here the cells and the caret are drawn for you, with a title, help and error. nsh
tells iOS and Android that the field holds a one-time code; this one does not. The app always owns the code.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
