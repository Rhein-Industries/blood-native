# Calendar

`base.calendar` shows months laid out in weeks and picks a day, several days or a range. To pick in a popup under a
field, use a [date picker](date-picker.md).

```blood
pub struct State {
    pub today: dates.Date
    pub day: dates.Selection = .Single(.None)
    pub trip: dates.Selection = .Range(.None, .None)
}
pub enum Msg { Day(dates.Selection), Trip(dates.Selection) }

/// What the app starts with. Call it in `main`: `draw` cannot read the clock.
pub fn start() -> State needs { std.sys.Clock } {
    let today = try { dates.local_now()?.date } catch { std.sys.IoError { .. } => dates.Date { year: 2026, month: 1, day: 1 } }
    State { today }
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.calendar(mut v, "day", s.day.clone(), s.today, label: "Day") { x => Msg.Day(x.clone()) }
    base.calendar(mut v, "trip", s.trip.clone(), s.today, months: 2, disabled_days: .Some(dates.Matcher.weekends()), label: "Trip") { x => Msg.Trip(x.clone()) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Day(x) => s.day = move x
        .Trip(x) => s.trip = move x
    }
}
```

## The value

The shape of the value says what is picked.

| Value | A press |
|---|---|
| `.Single(.None)` | Picks that day |
| `.Multiple([])` | Adds the day, or takes it away |
| `.Range(.None, .None)` | The first press is the start, the second the end. A day before the start, or a third press, starts again |

`today` is marked in the calendar. The app passes it in.

## Options

`base.CalendarOptions`:

| Option | Default | What it does |
|---|---|---|
| `months` | `1` | Months side by side; fewer if the window is too narrow |
| `month` | `.None` | A day of the month to show first while nothing is picked |
| `min`, `max` | `.None` | The first and last day that can be picked |
| `disabled_days` | `.None` | A `dates.Matcher` for other days that cannot be picked |
| `years` | `.None` | The years to choose from. Without them: those of `min` and `max`, else 50 to each side of today |
| `first_day` | the language's | The weekday a week begins on, `0` for Sunday |
| `week_numbers` | `false` | ISO 8601 week numbers |
| `whole_weeks` | `false` | A press picks the whole week, as a range |
| `outside_days` | `true` | Days of the months around fill the first and last week |
| `sends_start` | `false` | Sends a range that has only its start, too |
| `enabled` | `true` | |
| `size` | `.Medium` | The size of a day. On touch screens it is at least 44 points |
| `language` | the user's | Such as `de-AT` |
| `words` | English | `base.DateWords`: what buttons and screen readers say |
| `label` | `""` | What a screen reader calls it |
| `framed` | `true` | A border around it |
| `style` | none | |

A `dates.Matcher` is `.Weekdays(list)` (0 is Sunday), `.Dates(list)`, `.Within { from, to }`, `.Outside { before, after }`
or `.Any(list)`. `dates.Matcher.weekends()` is Saturday and Sunday.

The names of months and weekdays follow `language`. The other words are English until you set `words`. A language
without data is written as `en-US`.

`base.calendar_with` takes one more closure, which draws something under each day, such as a price. It comes after
`today`, and gets the `dates.DayCell`.

## Messages

`dates.Selection`, once for each complete pick: a range is sent with both ends unless `sends_start` is set. If you keep
the old value, the pick is turned down.

## Keys

| Key | Among the days | Among months or years |
|---|---|---|
| Left, Right | A day | One |
| Up, Down | A week | A row |
| Home, End | The ends of the week | The ends of the row |
| Page Up, Page Down | A month; with Shift a year | A page of years; nothing among months |
| Enter, Space | Picks | Chooses, and goes back to the days |

The keys pass over days that cannot be picked.

## Screen readers

The calendar is a group with its `label`. Each month is a grid named by month and year. Each day is a button named by its
full date, selected or not; today has a hint. The arrows of the header and the month and year buttons are named from
`words`.

## Differences from nsh

The first day of the week follows the language; in nsh it is Sunday unless set. `whole_weeks` and `week_numbers` are built
in. There is no calendar that keeps its own value, and you cannot draw a day yourself; you can add something under it.

## Platforms

Of the native hosts, only the one for Linux with GTK was used on its own system: see [platforms](README.md#platforms).
