# Alert dialog

A question with its answers, and at most one text field. Use `base.alert_dialog` to ask before something is deleted,
to name something, or to offer a few actions from the bottom of the window.

```blood
pub struct State {
    pub asking: bool = false
    pub said: str = ""
}
pub enum Msg { Ask, Answer(surfaces.AlertAnswer) }

fn question() -> surfaces.AlertOptions {
    surfaces.alert().title("Delete the photo?").text("This cannot be undone.").cancel("keep", "Cancel").destructive("delete", "Delete")
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.button(mut v, "delete", "Delete", .Ask, variant: .Destructive)
    base.alert_dialog(mut v, "alert", s.asking, question()) { a => Msg.Answer(a.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Ask => s.asking = true
        .Answer(a) => {
            s.asking = false
            s.said = a.action ?? "nothing"
        }
    }
}
```

## The answer

`send` gets a `surfaces.AlertAnswer`:

| Field | Meaning |
|---|---|
| `action` | The id of the chosen action. `.None` when it closed without one. |
| `value` | What was in the field. `.None` without a field. |

Your app closes the dialog. If it leaves it open, the answer is turned down: the user can choose again, and what was
typed is still there. With another title, form, field or other action ids it is another question, which starts afresh.

## The question

`surfaces.alert()` starts an empty question. These methods add to it, and actions show in the order you add them.

| Method | What it adds |
|---|---|
| `.title(t)`, `.text(t)` | The heading and a line below it. |
| `.action(id, title)` | An ordinary action. |
| `.cancel(id, title)` | The action that does nothing. |
| `.destructive(id, title)` | An action that deletes or destroys. |
| `.input(field)` | A text field, a `surfaces.AlertInput`. |
| `.action_sheet()` | Shows the actions as a list that comes up from the bottom. |

An open question needs at least one action, and an action sheet cannot have a field. `alert_dialog` requires both.

`surfaces.AlertInput` has `default_value`, `placeholder`, `select_text_on_focus` and `required`. While a required field
is empty, only a `.cancel` action can be chosen.

<!-- blood: in fn name_it() -> surfaces.AlertOptions -->
```blood
surfaces.alert().title("Name the folder").cancel("keep", "Cancel").action("create", "Create")
    .input(surfaces.AlertInput { placeholder: .Some("Name"), required: true })
```

The fields `close_on_escape` and `close_on_backdrop_press` of the question say whether it can be closed without an
answer. Without a value, an action sheet can and an alert cannot.

## Options of the component

| Option | Default | What it does |
|---|---|---|
| `label` | `""` | What a screen reader calls it. Without it, the title. |
| `width` | `0.0` | In points. `0.0` is 440 for an alert and 400 for an action sheet. |
| `style` | none | The look of the box. |
| `shade_style` | none | The look of the dimmed page. |

More than three actions, or a window under 480 points wide, puts the buttons below each other.

## Keys and focus

The field has the focus if there is one. Otherwise the focus starts on the last ordinary action, or on the cancel
action. A question whose actions are all destructive gets no focus by itself.

| Key | What it does |
|---|---|
| Escape | Chooses the cancel action. Without one it closes with no answer, if the question allows that. |
| Enter in the field | Chooses the last ordinary action. |
| Arrow keys | Go round the actions. In the field they move the cursor. |
| Tab, Shift+Tab | Move the focus, which stays inside. |
| Page Up, Page Down | Scroll a long text, or a long action sheet. |

A press beside an alert does nothing by default. A press beside an action sheet closes it with no answer.

## Screen readers

It is an alert dialog, named by `label` or the title, and described by the text.

## Compared with nsh

nsh shows the platform's own alert or action sheet. `base.alert_dialog` draws its own, the same on every platform.
The answer comes as a message and not as a future.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system. The macOS, Windows, iOS and Android
hosts were not, and the web build was only checked in test browsers.
See [what works where](../../README.md#what-works-where).

For your own content, use [dialog](dialog.md). The gallery's code is in `examples/gallery/alert_dialog.blood`.
