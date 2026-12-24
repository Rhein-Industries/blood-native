# Input and text area

`base.input` is one line of text that the user types. `base.text_area` is several lines. Both use the platform's own text
field, so input methods, selection and the clipboard work as they do elsewhere on that system.

```blood
pub struct Form { pub name: str = "", pub note: str = "" }
pub enum Msg { Name(str), Note(str), Save }

pub fn draw(s: Form, mut v: native.View<Msg>) {
    base.input(mut v, "name", s.name, title: "Name", submit: .Some(Msg.Save)) { x => Msg.Name(x.clone()) }
    base.text_area(mut v, "note", s.note, title: "Note") { x => Msg.Note(x.clone()) }
}

pub fn on(mut s: Form, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Name(x) => s.name = move x
        .Note(x) => s.note = move x
        .Save => ()
    }
}
```

The app owns the text. The component sends the whole new text after each edit. If the app keeps its old text, the edit is
turned down and the field shows the old text again. When the app changes what was typed, the cursor stays where the user
was typing, counted from the end.

## Options of `base.input`

| Option | Default | What it does |
|---|---|---|
| `title` | `""` | Words above the field. A press on them moves the focus to the field. |
| `text` | `""` | Help below the field. |
| `error` | `""` | What is wrong. It takes the place of `text` and colors the frame. |
| `placeholder` | `""` | Shown while the field is empty. |
| `enabled` | `true` | `false` greys the field out. It takes no input. |
| `read_only` | `false` | The text can be selected and copied, not changed. |
| `size` | `.Medium` | `.Small`, `.Medium` or `.Large`: 32, 36 or 40 points high, 8 more on a touch screen. |
| `purpose` | `.Text` | `.Text`, `.Password`, `.Email`, `.Number`, `.Phone`, `.Url`, `.Search`. It chooses the keyboard on a phone. `.Password` hides the text. |
| `revealable` | `true` | A password gets a button that shows it. |
| `prefix`, `suffix` | `""` | Text inside the frame, before and after what is typed, such as `kg`. |
| `icon`, `after` | `.None` | An icon at the start and one at the end. |
| `clearable` | `false` | A button that empties the field while it has text. |
| `max_len` | `0` | The most characters, `0` for any number. |
| `counted` | `false` | Shows the number of characters below, as `3/12` with a limit. |
| `autofocus` | `false` | Takes the focus when it first appears. |
| `select_on_focus` | `false` | Selects all text each time the field gets the focus. |
| `submit` | `.None` | Sent for Enter. |
| `focus`, `blur` | `.None` | Sent once when the focus comes and once when it goes, also when the field is disabled while focused. |
| `label` | `""` | What a screen reader calls it instead of `title`. |
| `clear_label`, `show_label`, `hide_label` | `"Clear"`, `"Show password"`, `"Hide password"` | The names of the buttons for a screen reader. |
| `style` | | Width and margins go to the whole field, the rest to its frame. |

## Options of `base.text_area`

It has `title`, `text`, `error`, `placeholder`, `enabled`, `read_only`, `max_len`, `counted`, `autofocus`, `focus`, `blur`,
`label` and `style` as above, and two of its own:

| Option | Default | What it does |
|---|---|---|
| `min_lines` | `3` | The field is never lower than this. |
| `max_lines` | `10` | The field grows with its text up to this, then it scrolls. `0` lets it grow without end. |

It has no `size`, `submit`, prefix, suffix, icons or clear button. Enter starts a new line.

## Keys

- Enter in `base.input` sends `submit`, and the field keeps the focus. Without `submit`, Enter goes on to what is around the
  field, such as a form.
- Escape empties a `clearable` field that has text. Otherwise it goes on, for example to a dialog.
- Everything else is the platform's text field.

## Limits

- `max_len` counts characters. Of a long paste, what fits goes in. A character made of several code points, such as an
  emoji with a skin tone, is never cut in half.
- `max_len` limits what the user adds. A longer text that the app passes in stays as it is.
- A one-line field drops line breaks.
- The options do not set autofill, capitals, spelling or the label of the return key. The platform's own `v.field` takes
  them: see [Field](field.md#the-platforms-field).
- A password that the button shows is an ordinary text field to the platform until it is hidden again. A phone keyboard
  may then correct it or learn it, and shortcuts that skip password fields do not skip it. Set `revealable: false` where
  that matters.

## Screen readers

The field is a text field. It is called by `label`, or else by `title`, or else by `placeholder`. The error or the help is
read with it, and so is whether it is invalid or read-only. An error is also announced as an alert when it appears. The
clear and reveal buttons are buttons with the names above.

## Differences from nsh

The app always owns the text: there is no field that keeps its own. `base` adds what nsh leaves to each app: the title, help
and error, the counter, the text and icons in the frame, and the buttons that clear and reveal. The keyboard, the return
key, capitals, correction, autofill and the colors of the caret are not options here. The platform's own `v.field` has
them.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
The field is the platform's, so input methods, the context menu and selection differ with the system.

## A number, a code, a password

For numbers use [number input](number-input.md), and for a one-time code [OTP input](otp-input.md). For a document with
line numbers or styles there are the [editor](editor.md) and the [rich editor](rich-editor.md).
