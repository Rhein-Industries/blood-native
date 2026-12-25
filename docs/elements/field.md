# Field

`base` has no component of this name. A field is what the inputs of `base` share: a title above, a frame around what is typed, and help
or an error below. [Input and text area](text-input.md), [number input](number-input.md) and [OTP input](otp-input.md)
draw it themselves.

```blood
pub struct Form { pub mail: str = "", pub age: Option<f64> = .None }
pub enum Msg { Mail(str), Age(Option<f64>), Check }

pub fn draw(s: Form, mut v: native.View<Msg>) {
    let wrong = if s.mail.is_empty() || s.mail.contains("@") { "" } else { "An address has an @ in it." }
    base.input(mut v, "mail", s.mail, title: "E-mail", error: wrong, text: "We send one message.", purpose: .Email) { x => Msg.Mail(x.clone()) }
    base.number_input(mut v, "age", s.age, title: "Age", text: "In years.") { x => Msg.Age(x) }
    base.button(mut v, "check", "Go to the address", .Check, variant: .Outline)
}

pub fn on(mut s: Form, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Mail(x) => s.mail = move x
        .Age(x) => s.age = x
        .Check => cx.focus(["mail"])
    }
}
```

## What the inputs have in common

| Option | What it does |
|---|---|
| `title` | Stands above and names the field. A press on it moves the focus into the field. |
| `text` | Help below. |
| `error` | Takes the place of `text`, colors the frame, and is announced as an alert. The app decides when there is one. |
| `label` | What a screen reader says instead of the title. |
| `enabled` | `false` greys out the whole field. |
| `autofocus` | Takes the focus when the field first appears. |
| `focus`, `blur` | Sent when the focus comes and goes. Check the input on `blur` to show errors late. |

A focus command with the field's key, such as `cx.focus(["mail"])`, moves the focus to where the user types.

There is no form component that collects the fields or validates them. The app keeps each value and works out each error
in `draw` or `on`.

## A title of your own

To put a title somewhere else, use [`base.label`](label.md) and give the input a `label` for screen readers.

## The platform's field

`v.field` is the text field alone, without the frame, title or error. You style it yourself. It takes a `native.Field`,
which has what the options of `base.input` leave out: `keyboard`, `autofill` and `on_return`.

<!-- blood: in fn code(s: Form, mut v: native.View<Msg>) -->
```blood
v.field("field", native.Field { text: s.mail.clone(), hint: "Code", label: "Code", max_len: 6, keyboard: native.Keyboard { kind: .Digits }, autofill: .OneTimeCode },
    style.new().w(160.0)) { move t => .Mail(t) }
v.on_submit("field", .Check)
```

`native/fields.blood` lists every setting. What a host does with them differs from system to system.

## Screen readers

The text field is called by `label`, or else by `title`, or else by `placeholder`. The error takes the place of the help,
and is read with the field. An error is also announced as an alert.

## Differences from nsh

`nsh/base` has no field with a title and an error: the nsh gallery shows how an app builds one. Here the inputs have it
built in, and you cannot put it around a control of your own.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
