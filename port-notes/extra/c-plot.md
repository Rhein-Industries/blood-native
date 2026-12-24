You move one finished component track of `blood-native` (a port of Native Shell, nsh, to Blood) onto the unified core and land it: port/c-plot.
Read first, completely: /tmp/claude-0/s/582132403189/scratchpad/PORTING.md (rules, paths, the queue wrapper $S/bb, traps, how components, hosts and the core work) and /tmp/claude-0/s/582132403189/scratchpad/CORE.md if it exists. The trunk is the branch `nsh-port`, checked out in /home/user/blood-native; never edit or commit there. Three other machines land on the same trunk: `/tmp/claude-0/s/582132403189/scratchpad/sync.sh` brings the local one up to date; run it before you make a worktree or merge `nsh-port`. Your worktree is /tmp/claude-0/s/582132403189/scratchpad/wt/c-plot on the branch port/c-plot, your temporary folder /tmp/claude-0/s/582132403189/scratchpad/tmp/c-plot (make it). Start every command with `cd /tmp/claude-0/s/582132403189/scratchpad/wt/c-plot &&`. nsh is in /tmp/claude-0/s/582132403189/scratchpad/nsh/src, paths of nsh are relative to it.
The machine has 4 cores for eight agents: check and test only the packages you change while you work, keep commands short, run slow ones in the background with long limits. Before a picture wait 1.5 s.
LANDING: `/tmp/claude-0/s/582132403189/scratchpad/land.sh /tmp/claude-0/s/582132403189/scratchpad/wt/c-plot` (in the background, up to 2 hours; it queues, lands everything that waits here together, checks and tests the whole tree and pushes; you can go on working meanwhile). Commit first. Exit 3 is a conflict: `/tmp/claude-0/s/582132403189/scratchpad/sync.sh; git merge nsh-port`, resolve so that both sides keep working, test, call it again. Exit 5 or 6: something in the whole tree breaks because of you or of the merge: find the cause, repair, call it again. Never skip or weaken a test to get through. Work that did not land does not exist for the others.
Commits end with the two attribution lines PORTING.md gives; no model names in anything you commit. Do not open pull requests, do not touch `main`. Your reply is data for the coordinator, not a message to a person.

It was NEVER REVIEWED: compare it with nsh option by option and key by key, attack it (huge and empty data, long and right-to-left text, changes while it is open, two with the same key, small windows) and repair what you find. The branch port/c-plot is in this clone. Make the worktree: `git -C /home/user/blood-native worktree add /tmp/claude-0/s/582132403189/scratchpad/wt/c-plot port/c-plot`. Unfinished work of an earlier agent is saved as the commit refs/wip/c-plot: `git merge --ff-only refs/wip/c-plot` brings it into the branch; look at what it did and go on from there. The reports of the earlier agents are at the end of this file. Then:
1. `git merge nsh-port`. The unified core has already taken in what this branch added to `native/`, `desktop/`, `packages/rig` and `packages/kept`, partly under other names: take the trunk's side there and adapt the component (/tmp/claude-0/s/582132403189/scratchpad/CORE.md has a table of old and new names; /tmp/claude-0/s/582132403189/scratchpad/adapt/ may hold a ready patch). If the core truly lacks something, add it again on top, the smallest way, with a test. In model packages keep both sides' repairs.
2. Remove work-arounds that the core made needless (it mirrors rows for right-to-left text now, wraps rows, reports focus correctly, sends wheel, keys and drags to nodes that want them).
3. Run its tests and lint, build the gallery, drive its page in a real window with mouse and keyboard, light and dark, and look at the pictures. Repair what is broken.
4. Land. Return the report.

---- REPORTS ----
build plot {
 "summary": "Lines, areas, bars (grouped, stacked, horizontal), scatter, candles, heat maps, sparklines, pies, donuts, gauges, radars, radial bars, sankeys and treemaps now work through one component, `base.chart`, with builders from plain lists, the theme's chart colors, axes, grid, legend, tooltip with crosshair, arrow keys, moves to new data and a text alternative for screen readers. The last full run passed 939 tests with 0 failures, `blood check` is ok, and lint reports nothing in the files I wrote. On this branch as it stands, the GTK window loses everything a canvas draws after its first opacity or dash; the fix is on port/h-core, and I made all pictures from a private copy that had it, so merge port/h-core before showing charts there.",
 "components": [
  "base.chart and base.chart_hover: base/chart.blood, base/chart_tests.blood (sizes itself, follows pointer, finger and keys, tooltip, focus ring, screen reader text, reduced motion)",
  "charts package, builders from plain lists: packages/charts/build.blood, packages/charts/build_tests.blood (lines, areas, bars, scatter, candles, sparkline, heat_map, pie, gauge, radial_bars, radar, sankey, treemap)",
  "charts package, state and look: packages/charts/chart.blood (state between updates, moves, hover, touch), packages/charts/theme.blood (theme colors on a plot), packages/charts/stamp.blood (detects changed data), packages/charts/chart_tests.blood, packages/charts/stamp_tests.blood",
  "charts package, texts: packages/charts/details.blood (tooltip and row text), packages/charts/words.blood (whole chart in words, replaceable for other languages), packages/charts/package.blood",
  "Gallery pages: examples/gallery/charts.blood, examples/gallery/shapes.blood (run scripts/gallery.py to list them in main.blood, which is committed unchanged)",
  "Kept state and dependencies: packages/kept/kept.blood, packages/kept/package.blood, base/package.blood, examples/gallery/package.blood"
 ],
 "missing": [
  "PlotAppearScope (a chart in a list that remembers it already appeared): not built; `round` and `timing.appear` cover a single chart",
  "Styling of the parts by Tailwind classes: this repository has no classes; apps change the plot.Plot fields or the style option",
  "Tooltip and hover parts made by the app: only the built-in panel, or `chart_hover` with a text of the app's own",
  "Springs for motion timings: only durations with one easing",
  "Screen reader increment and decrement actions to step through rows: the core has no such actions; the arrow keys do it and the row is given as the value",
  "Hover in layers of its own: here the whole chart is drawn again for each hovered row",
  "Right-to-left placing of axis and treemap labels: not built"
 ],
 "tests_passed": 939,
 "tests_failed": 0,
 "seen_in_window": [
  "All in the real GTK window, built from a private copy patched with the canvas fix described in core_changes",
  "Mouse, light and dark: hover with crosshair, dots and tooltip on lines and stacked areas, and `chart_hover` changing the text beside the buttons",
  "Mouse, light and dark: candles (others fade, open-close and low-high in the tooltip); scatter dots in light, heat map in dark",
  "Mouse, light and dark: pie slice, radial bars out from the middle, sankey node, treemap tile; in light only also radar and radial bars around the middle",
  "Mouse: 'New numbers' with 'Slowly' on, frames part way through the move for pie, donut, gauge and radar",
  "Keyboard: Tab to the lines and Right twice (focus ring, crosshair, tooltip)",
  "Keyboard: arrows in two directions through the heat map and the treemap, and Escape ending the hover in the treemap",
  "Hover on grouped, stacked and horizontal bars was looked at only before the last rewrite; afterwards these were seen without hover",
  "Not driven in a window: touch, a screen reader, and any host other than GTK; touch and the texts are covered by tests only"
 ],
 "committed": "3e7fd63",
 "core_changes": [
  "NEEDED, not made here: desktop/host/gtk_canvas.c lines 284 and 289 use MAX(bn_f32(in), 0) and CLAMP(bn_f32(in), 0, 1), which read the wire several times, so everything drawn after the first dash or opacity is lost. Fixed on port/h-core; I left the host alone as told",
  "ccea873 native/wire.blood: the Font operation of a canvas no longer sends the font's color, because the GTK host used it over the fill color although draw says the fill color counts. With a test",
  "4d01a00 native: native.Texts and View.text_size, so that a component can measure texts it places itself. With a test",
  "0c513bc native: Texts.new(), so that a component can take the text sizes out of the view during a layout and put them back",
  "Cherry-picked from other branches because the charts need them: 15b3d80 (from 9c544d4), 18db67a (from ac72394, View.size_of), 42c2264 (from f4a5e9b), 7a3e8f3 (from 0f6860c, the test rig draws frames while it waits)",
  "44c6fef merges the finished port/plot (ecbed17); packages/plot was not edited"
 ],
 "open_issues": [
  "Without the port/h-core canvas fix, charts are drawn incompletely in the GTK window on this branch",
  "In the GTK window the End key scrolled the page instead of reaching the focused chart (seen before the last rewrite, not tried again); the chart takes Home and End in tests",
  "A large chart is drawn again in full for every hovered row; I did not measure the cost",
  "Charts with more than 3000 values (rows times marks) show new data at once instead of moving",
  "The theme's default chart colors are greys: in dark mode the last ones are hard to tell from the paper, in light mode the first is faint. The charts use the theme as it is",
  "The names of middle nodes in a sankey stand on the links behind them and are harder to read there"
 ],
 "public_api": "base.chart<Msg>(mut v: native.View<Msg>, key: str, c: plot.Plot, move o: ChartOptions = ChartOptions {})\nbase.chart_hover<Msg>(mut v: native.View<Msg>, key: str, c: plot.Plot, move o: ChartOptions = ChartOptions {}, send: (Option<u64>) -> Msg)\nbase.ChartOptions { enabled, label, center, caption, interactive, tooltip, tooltip_side, tooltip_offset, format, timing, round, words, style }\ncharts.Series { name: str, values: Vec<f64>, color: Option<style.Color>, dash: Vec<f64> }\ncharts.Grouping { SideBySide, Stacked }\ncharts.lines(move names: Vec<str>, series: Vec<Series>) -> plot.Plot\ncharts.areas(move names: Vec<str>, series: Vec<Series>, grouping: Grouping) -> plot.Plot\ncharts.bars(move names: Vec<str>, series: Vec<Series>, grouping: Grouping, across: bool = false) -> plot.Plot\ncharts.scatter(move x: Vec<f64>, move y: Vec<f64>) -> plot.Plot\ncharts.candles(move names: Vec<str>, all: Vec<Candle>, up: style.Color, down: style.Color, words: CandleWords = CandleWords {}) -> plot.Plot\ncharts.sparkline(move values: Vec<f64>, color: Option<style.Color> = .None) -> plot.Plot\ncharts.heat_map(columns: Vec<str>, lines: Vec<str>, values: Vec<Vec<f64>>, name: str = \"\") -> plot.Plot\ncharts.pie(move names: Vec<str>, move values: Vec<f64>, o: PieOptions = PieOptions {}) -> plot.Plot\ncharts.gauge(value: f64, total: f64, o: GaugeOptions = GaugeOptions {}) -> plot.Plot\ncharts.radial_bars(move names: Vec<str>, move values: Vec<f64>, bend: plot.Bend = .Around, colors: Vec<style.Color> = []) -> plot.Plot\ncharts.radar(move names: Vec<str>, series: Vec<Series>, o: RadarOptions = RadarOptions {}) -> plot.Plot\ncharts.sankey(move names: Vec<str>, move links: Vec<plot.Link>, o: SankeyOptions = SankeyOptions {}) -> plot.Plot\ncharts.treemap(tiles: Vec<Tile>, o: TreemapOptions = TreemapOptions {}) -> plot.Plot\ncharts.Timing { appear: f64 = 0.0, update: f64 = 400.0, fade: f64 = 120.0, glide: f64 = 160.0 }\ncharts.dress(p: plot.Plot, theme: Theme) -> plot.Plot\ncharts.value_text(v: f64, f: plot.Format) -> str\ncharts.share_text(share: f64) -> str\ncharts.State.show(mut s: State, p: plot.Plot, move at: Place, now: f64, timing: Timing) needs { plot.TextSize }\ncharts.State.paint(mut s: State, now: f64, timing: Timing) -> bool\ncharts.State.point(mut s: State, at: layout.Point, now: f64) -> bool\ncharts.State.key(mut s: State, key: str, now: f64) -> bool\ncharts.State.details(s: State, row: u64, f: plot.Format) -> Option<plot.Details>\ncharts.State.summary(mut s: State, w: Words, f: plot.Format) -> str",
 "pictures": [
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-plot/v-1.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-plot/vd-4.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-plot/x-2.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-plot/u-1.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-plot/wd-m2.png",
  "/tmp/claude-0/s/582132403189/scratchpad/tmp/c-plot/wd-2.png"
 ]
}
running: build textview, build diff, review tree, review table, review dnd, review system, review chrome, review terminal, review plot, review editor, resume textview, resume diff
