# Forms and keyboard

Text is typed into the platform's own fields. There is no form component: a form is a column of fields and a button,
and the app checks what was typed.

## A first sample

```blood
pub struct State {
    pub mail: str = ""
    pub pass: str = ""
    pub tried: bool = false
    pub sent: bool = false
}

pub enum Msg { Mail(str), Pass(str), Send }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let wrong = if s.tried && !s.mail.contains("@") { "An address has an @ in it." } else { "" }
    v.view("form", style.new().w(320.0).pad(16.0).gap(12.0)) { mut v =>
        base.input(mut v, "mail", s.mail, title: "E-mail", error: wrong.clone(), purpose: .Email, autofocus: true) { x => Msg.Mail(x.clone()) }
        base.input(mut v, "pass", s.pass, title: "Password", purpose: .Password, submit: .Some(Msg.Send)) { x => Msg.Pass(x.clone()) }
        base.button(mut v, "send", "Sign in", .Send)
        v.on_key("Enter", .Send)
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg {
        .Mail(x) => s.mail = x
        .Pass(x) => s.pass = x
        .Send => if s.mail.contains("@") { s.sent = true } else {
            s.tried = true
            cx.focus(["form", "mail"])
        }
    }
}
```

`Enter` in the password field sends its `submit`. `Enter` in the address field has no `submit`, so it goes on to what is
around the field, where `v.on_key("Enter", …)` takes it.

The app holds the text. `send` gets the whole new text after each edit; an app that keeps its old text turns the edit
down.

## Fields

| Component | For |
|---|---|
| `base.input` | one line |
| `base.text_area` | several lines, growing with the text (`min_lines` 3, `max_lines` 10) |
| `base.number_input` | a number with `min`, `max`, `step` and buttons |
| `base.otp_input` | a code, one box for each character |
| `base.select`, `base.combobox` | one of many |
| `base.checkbox`, `base.switch`, `base.radio_group`, `base.slider` | |
| `base.date_picker` | a date |

The fields have a `title` above, help in `text` below, and `error`, which takes the place of the help and is read by a
screen reader when it appears. Options of `base.input` also include `placeholder`, `prefix`, `suffix`, `icon`,
`clearable`, `max_len`, `counted`, `read_only` and `select_on_focus`.

## The keyboard on the screen

`purpose` says what a field is for: `.Text`, `.Password`, `.Email`, `.Number`, `.Phone`, `.Url`, `.Search`. It chooses
the keys, the capitals, correction and what the system fills in. A password is never corrected or learned.

`purpose` is what all hosts act on: Android, iOS and the web choose the keys and what to fill in by it, and every
host hides a password.

The platform field, `v.field` with `native.Field`, has more: `keyboard` (`native.Keyboard`: `kind`, `capitals`,
`correct`, `spelling`, `label` for the return key, `look`), `autofill` (`native.Autofill`: names, addresses, cards,
one-time codes), `on_return` and `select_on_focus`.

```blood
pub enum CodeMsg { Code(str) }

pub fn code(text: str, mut v: native.View<CodeMsg>) {
    let field = native.Field {
        text: text.clone(), hint: "Code", max_len: 6, autofill: .OneTimeCode, keyboard: native.Keyboard { kind: .Digits },
    }
    v.field("code", field, style.new().w(120.0)) { move t => CodeMsg.Code(move t) }
}
```

The macOS, iOS and web hosts read `keyboard`, `autofill` and `on_return`. The GTK host reads `keyboard`, as a hint to the
system's input methods and without `label` and `look`, and `on_return`; the Windows host reads `on_return` alone. **The
Android host skips all three.** `max_len` and `purpose` work. In a field of one line GTK holds no more than 65,534 bytes.

With `on_return: .Send` a field of several lines sends `v.on_submit` for Enter, and Shift or Alt with Enter breaks the
line.

The keyboard on the screen covers part of the window. `v.env().insets.keyboard` says how much:
`base.safe_area` with `edges: base.SafeEdges { keyboard: true }` moves its content up.

## Keys

| Call | Scope |
|---|---|
| `v.on_key("Escape", msg)` | while the focus is inside the container being filled |
| `v.on_shortcut("mod+s", msg)` | the same, with modifiers; `mod` is Cmd on Apple's keyboards and Ctrl elsewhere |
| `v.use_keys(table)` with `v.on_action(name, msg)` | a table of named actions that a user can change |

Keys are named as on the web: `a`, `Enter`, `ArrowDown`, `Escape`, a space. Keys go from the focused node outwards, and
the innermost taker wins. A text field keeps the keys it edits with.

```blood
pub enum EditMsg { Save, Find }

pub fn editor(mut v: native.View<EditMsg>) {
    v.use_keys(r#"[{ "bindings": { "mod+f": "app::Find" } }]"#)
    v.view("page", style.new().fill()) { mut v =>
        v.on_shortcut("mod+s", .Save)
        v.on_action("app::Find", .Find)
        v.text("hint", "Save with ${v.key_label("mod+s")}, find with ${v.keys_of("app::Find")}")
    }
}
```

`use_keys` has to be called in every `draw`. A table with a mistake is left out: the window says so for the app's own
table, and `v.keys_mistake()` for the user's. `base.shortcut_settings` lets the user change keys,
`base.shortcut_input` records one, and `base.shortcut_sheet` lists them. The formats are in `packages/keymap`.

## Focus

Tab and Shift+Tab go through the fields and buttons in the order they were declared. `cx.focus(path)` moves the focus
from `on`, `cx.blur()` takes it away. In a dialog (`base.dialog`) Tab stays inside and the focus returns where it was.

## What differs per platform

- The fields are the platform's: input methods, selection, spelling and the context menu behave as there.
- The keyboard on the screen and autofill matter on phones. The Android and iOS hosts were never run on a device.
- The GTK, Windows, macOS and web hosts tell `v.on_caret`, `v.on_composing` and `v.on_typing`, and so does `rig`. The hosts
  for phones do not.
- `autofocus` in `native.Field` gives a field the focus as it comes. An iPhone brings its keyboard for that only if a tap
  opened what the field is in.
- A browser keeps some keys for itself, and a terminal cannot tell some apart, such as Cmd.

## Traps

- A check that only disables the button gives no reason. Show `error` after the first try.
- `on_shortcut` with `Enter` or a space does not fire while a button has the focus: they press the button.
- Do not keep a password in storage that is a plain file.
