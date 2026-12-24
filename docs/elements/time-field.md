# Time field

`base.time_field` sets a time part by part: hours, minutes and, if asked, seconds. Each part takes digits and the arrow
keys. `base.date_field` does the same for a date.

```blood
@derive(Copy) pub struct State {
    pub time: dates.Time = dates.Time { hour: 9, minute: 30 }
    pub born: Option<dates.Date> = .None
    pub today: dates.Date = dates.Date { year: 2026, month: 1, day: 1 }
}
@derive(Copy) pub enum Msg { Time(dates.Time), Born(Option<dates.Date>) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.time_field(mut v, "start", s.time, label: "Start", min: .Some(dates.Time { hour: 8 })) { x => Msg.Time(x) }
    base.date_field(mut v, "born", s.born, s.today, label: "Born") { x => Msg.Born(x) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg {
        .Time(x) => s.time = x
        .Born(x) => s.born = x
    }
}
```

`today` is where the arrow keys start in an empty part of a date. The [calendar](calendar.md) page shows how to get the
real date.

## Options

`base.TimeFieldOptions`:

| Option | Default | What it does |
|---|---|---|
| `precision` | `.Minute` | `.Second` adds the seconds |
| `cycle` | the language's | `.Some(.H23)` for 24 hours, `.Some(.H12)` for 12 with AM and PM |
| `min`, `max` | `.None` | The first and last time. They do not go around midnight; with `max` before `min` both are ignored |
| `enabled`, `size`, `invalid` | `true`, `.Medium`, `false` | As on other fields |
| `language` | the user's | For AM, PM and the digits |
| `words` | English | What screen readers call the parts |
| `label`, `hint`, `described_by` | none | For screen readers |
| `style` | none | |

`base.DateFieldOptions` has `min`, `max`, `enabled`, `size`, `invalid`, `language` (which decides the order of the parts),
`words`, `label`, `hint`, `described_by` and `style`.

The parts are laid out left to right in every language.

## Messages

`time_field` sends the time after every change, also while the user is still typing it. `date_field` sends a date once all
parts have a value, and `.None` when one is emptied.

## Keys

| Key | Time | Date |
|---|---|---|
| Digits | Fill the part and move on | The same |
| Up, Down | One step, round within the part | One step; an empty part starts at `today`'s |
| Left, Right, Tab | The part beside | The same; `/`, `-`, `.` and Space move on |
| Backspace, Delete | Reset the part | Empty the part |
| A, P | On the AM and PM part | |

A step that would pass `min` or `max` stops on it. A typed time outside them is moved to the nearer one.

Paste a whole time or date in one of the language's forms.

## Screen readers

The field is a group with its `label` and the whole value. Each part is a spin button named from `words`, with its number
and range.

On touch screens the parts are not stops of the focus: a hidden text field takes what the keyboard of the screen types.

## Differences from nsh

Without `cycle` the language decides between 12 and 24 hours; nsh shows 24.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
Touch screens have not been tried on a device.
