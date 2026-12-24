# Shortcut input

`base.shortcut_input` records a keyboard shortcut: while it has the focus, the keys that the user presses are its value.

```blood
pub struct Prefs { pub new_tab: str = "ctrl+t" }
pub enum Msg { NewTab(str) }

pub fn draw(s: Prefs, mut v: native.View<Msg>) {
    base.shortcut_input(mut v, "tab", s.new_tab, label: "New tab") { x => Msg.NewTab(x.clone()) }
}

pub fn on(mut s: Prefs, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .NewTab(x) => s.new_tab = move x }
}
```

The value is text as a table of shortcuts writes it, such as `ctrl+shift+t`, and `""` for none. A recording names the keys
as they were pressed, `ctrl` or `cmd`, never `mod`. The keys show as the platform writes them: `Ctrl+Shift+T`, or `⇧⌘T` on
Apple's keyboards. A value that is no shortcut shows as it is.

To let the user change the shortcuts of the whole app, use `base.shortcut_settings` on [Shortcuts](shortcuts.md).

## Options

| Option | Default | What it does |
|---|---|---|
| `placeholder` | `"Record shortcut"` | Shown while there is no shortcut. |
| `waiting` | `"Press keys"` | Shown while it records and has none. |
| `enabled` | `true` | |
| `size` | `.Medium` | |
| `invalid` | `false` | The keys are wrong or taken: a red frame. The app decides that. |
| `max_strokes` | `1` | With `2`, `ctrl+k ctrl+s` is one shortcut. A further stroke starts over. |
| `clearable` | `true` | A button that takes the shortcut away. |
| `focus`, `blur` | `.None` | Sent when recording starts and stops. |
| `label` | `"Shortcut"` | What a screen reader calls it. |
| `clear_label` | `"Clear shortcut"` | The name of the button. |
| `style` | | |

## Keys

A press or Tab starts the recording.

| Key | Does |
|---|---|
| Escape | Ends the recording. The shortcut stays. In a dialog, a second Escape closes the dialog. |
| Backspace, Delete | Takes the shortcut away. |
| Tab, Shift+Tab | Goes to the next or previous control. |
| Any other key with its modifiers | Is recorded. It runs no shortcut of the app. |

A modifier alone records nothing. A key that is held down records once. The system keeps some keys for itself, and those
never arrive.

## Screen readers

It is a button with the `label`. Its value is the shortcut as the platform writes it. While it records, `waiting` is its
hint.

## Differences from nsh

nsh leaves the look to the app. Here it has one, with a button that clears it, `invalid`, and shortcuts of several strokes
with `max_strokes`. The app always owns the value.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
The system decides which keys reach the app.
