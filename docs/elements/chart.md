# Chart

`base.chart` shows a chart: lines, areas, bars, dots, candles, heat maps, pies, gauges, radars, sankeys and treemaps.
The pointer, a finger and the arrow keys go through what it shows.

A function of the package `charts` makes a `plot.Plot` from lists, and `base.chart` shows it.

```blood
pub struct State { pub day: Option<u64> = .None }
pub enum Msg { Day(Option<u64>) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let days: Vec<str> = ["Mon", "Tue", "Wed"]
    let visits = charts.Series { name: "Visits", values: [186.0, 305.0, 237.0] }
    base.chart_hover(mut v, "visits", charts.lines(days, [visits]), label: "Visits this week") { row => Msg.Day(row) }
    if s.day is .Some(i) { v.text("day", "Row ${i}") }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Day(row) => s.day = row }
}
```

## Kinds of chart

| Function | What it makes |
|---|---|
| `charts.lines(names, series)` | A line for each series |
| `charts.areas(names, series, grouping)` | Areas. `.Stacked` puts them on top of each other |
| `charts.bars(names, series, grouping, across: false)` | Bars, `.SideBySide` or `.Stacked`. `across` runs them to the right |
| `charts.scatter(x, y)` | A dot at each pair |
| `charts.candles(names, candles, up, down)` | Prices with open, high, low and close |
| `charts.sparkline(values)` | A line without axes and hover |
| `charts.heat_map(columns, lines, values)` | Cells as strong as their value |
| `charts.pie(names, values)` | Slices. `charts.PieOptions` with `inner` makes a donut |
| `charts.gauge(value, total)` | How much of a total, as an arc |
| `charts.radial_bars(names, values)` | Bars bent around the middle |
| `charts.radar(names, series)` | A spoke for each name |
| `charts.sankey(names, links)` | Flows between nodes |
| `charts.treemap(tiles)` | Boxes as large as their values |

A `charts.Series` has `name`, `values`, `color`, `dash`, `curve` (`.Natural` by default) and `dots`. A value of `NaN`
is a row without one. A series without a `color` takes one of the five chart colors of the theme.

The result is a `plot.Plot`. You can change its parts, or put one together yourself. `charts.write_axis(plot, edge,
format)` changes how the values along an axis are written.

## Other forms

| Function | What it adds |
|---|---|
| `base.chart` | Nothing: it shows the chart |
| `base.chart_hover` | Sends the hovered row, `.None` when the pointer or keys left. For a number beside the chart |
| `base.chart_tip` | You declare what is in the panel over the chart, for the row `d.row` |
| `base.chart_scope` | Remembers which charts have appeared, so that charts in a list do not appear again |

## Options

`base.ChartOptions`:

| Option | Default | What it does |
|---|---|---|
| `label` | the plot's | What a screen reader calls the chart |
| `center`, `caption` | `""` | A text in the middle of a donut or gauge, and a smaller one below |
| `interactive` | `true` | Follows the pointer and can be reached with Tab |
| `tooltip` | `true` | A panel with the values of the hovered row |
| `tooltip_side`, `tooltip_offset` | `.Pointer`, `12` | `plot.TipSide`: beside the pointer, or `.Top` |
| `format`, `y2_format` | plain | A `plot.Format`: `wording`, `prefix`, `suffix`. For the panel and screen readers |
| `timing` | | A `charts.Timing`: `appear` 0, `update` 400, `fade` 120, `glide` 160, in milliseconds |
| `round` | `0` | With another number the chart appears once more |
| `scope` | `0` | From `chart_scope` |
| `words` | English | A `charts.Words`: what screen readers say |
| `enabled` | `true` | Greys it out |
| `style` | none | 240 points high and as wide as its column. In a row give it a width or a `flex` |

When the data changes, the values move to the new ones. With reduced motion nothing moves.

The panel shows 12 values at most, then an ellipsis. Screen readers hear all of them.

## Keys

| Key | What it does |
|---|---|
| Left, Right | The row before or after |
| Up, Down | In a grid, such as a heat map: the line above or below |
| Home, End | The first or last row |
| Escape | Ends the hover |

On a touch screen, a sideways drag moves the hover and a tap shows a row; a second tap on it hides it.

## Screen readers

A chart is an image with its label. A summary of what it shows is its hint, and the hovered row is its value. The
panel is hidden from them.

## Differences from nsh

The hovered row is the only thing a chart tells you. There is no message for a press on a bar or slice.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
