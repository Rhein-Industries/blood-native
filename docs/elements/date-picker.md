# Date picker

`base.date_picker` is a field for a date. It can be typed, or picked from a [calendar](calendar.md) that opens under it.
On touch screens the whole field is a button and the calendar is a sheet. `base.date_time_picker` adds a time, and
`base.range_picker` takes a first and a last day.

```blood
pub struct State {
    pub today: dates.Date
    pub due: Option<dates.Date> = .None
    pub meeting: Option<dates.DateTime> = .None
    pub trip: dates.Selection = .Range(.None, .None)
}
pub enum Msg { Due(Option<dates.Date>), Meeting(Option<dates.DateTime>), Trip(dates.Selection) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.date_picker(mut v, "due", s.due, s.today, clearable: true, label: "Due") { x => Msg.Due(x) }
    base.date_time_picker(mut v, "meeting", s.meeting, s.today, label: "Meeting") { x => Msg.Meeting(x) }
    let week = dates.DatePreset.new("Next 7 days", dates.Selection.range(s.today, s.today.add_days(6)))
    base.range_picker(mut v, "trip", s.trip.clone(), s.today, presets: [week], months: 2, label: "Trip") { x => Msg.Trip(x.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Due(x) => s.due = x
        .Meeting(x) => s.meeting = x
        .Trip(x) => s.trip = move x
    }
}
```

The app passes `today`; the [calendar](calendar.md) page shows how to get it.

## Options

The three share `base.DatePickerOptions`:

| Option | Default | What it does |
|---|---|---|
| `typed` | `true` | The date can be typed. `false`: the field is a button |
| `placeholder` | `""` | In an empty field. Without one, the order of the date's parts, or "Pick a date" |
| `pattern` | `""` | How the value is written and read, such as `%Y-%m-%d`. Empty: as the language writes it |
| `presets` | `[]` | `dates.DatePreset` buttons beside or above the calendar |
| `clearable` | `false` | A button that empties the field. Typing may then empty it too |
| `confirm` | `false` | Apply and Cancel under the calendar: a pick counts only with Apply |
| `sends_start` | `false` | Sends a range that has only its start. Not with `confirm` |
| `months` | `1` | Months side by side |
| `month`, `min`, `max`, `disabled_days`, `years`, `first_day`, `week_numbers`, `whole_weeks` | | As on the [calendar](calendar.md) |
| `precision` | `.Minute` | For a time: `.Minute` or `.Second` |
| `cycle` | the language's | `.Some(.H23)` or `.Some(.H12)` for 24 or 12 hours |
| `default_time` | midnight | The time of a date picked before a time is set |
| `side`, `align` | `.Bottom`, `.Start` | Where the calendar opens |
| `enabled`, `size`, `invalid` | `true`, `.Medium`, `false` | As on other fields |
| `language`, `words` | the user's, English | |
| `label`, `hint`, `described_by` | none | For screen readers |
| `style` | none | The look of the field |

## Typing

A typed text is read when the user presses Enter or leaves the field. It is read by `pattern`, else as the language
writes dates; `2026-10-16` is read in every language. After Enter, text that is no date, or a day that cannot be picked,
turns the field red and stays. Leaving the field drops it.

## Messages

`date_picker` sends `Option<dates.Date>`, `date_time_picker` sends `Option<dates.DateTime>` and `range_picker` a
`dates.Selection`. `.None` or an empty range means that the field was emptied. A value that is already there sends
nothing. A time picker keeps the calendar open after a pick.

## Keys

| Key | What it does |
|---|---|
| Down, in a typed field | Opens the calendar |
| Enter, in a typed field | Reads the text |
| Escape, in a typed field | Puts the value back |
| Down, Enter, Space on a field that is a button | Opens |
| Delete, Backspace on that button | Empties it, with `clearable` |
| Escape in the popup | Closes it |

In the popup Tab goes round as in a dialog. The days have the keys of the calendar, the time those of the
[time field](time-field.md), and Up and Down move between presets.

## Screen readers

A typed field is a group with its `label`, holding text fields; those of a range are named `words.start` and `words.end`.
A field that is a button is a combobox with its value and whether it is open. The popup is a dialog.

## Differences from nsh

`base` draws the field, which can be typed; in nsh the app draws what opens the picker. There are `whole_weeks` and a
`pattern`. You cannot open or close the calendar from outside, and there is no picker that keeps its own value.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
