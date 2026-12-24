# Switch

`base.switch` turns a setting on or off, and the change counts at once. `v.switch` is the platform's own.

```blood
@derive(Copy) pub struct State { pub light: bool = false }
@derive(Copy) pub enum Msg { Light(bool) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.switch(mut v, "light", "Light", s.light) { on => Msg.Light(on) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match msg { .Light(on) => s.light = on }
}
```

The switch shows what you pass. If `on` does not store the new value, it stays as it was.

## Options

`base.SwitchOptions`:

| Option | Default | What it does |
|---|---|---|
| `text` | `""` | A second line |
| `size` | `.Medium` | A track of 28x16, 32x18 or 40x22 points; larger on touch screens |
| `enabled` | `true` | Greys it out and takes no input |
| `invalid` | `false` | The track gets a red edge. Say why in `text` or `hint` |
| `card` | `false` | A frame around the whole |
| `behind` | `false` | The switch stands after the words, as in a list of settings |
| `icon` | `.None` | An icon on the thumb. Pass another one for on if you like |
| `label` | the title | What a screen reader says. A switch without words needs it |
| `hint` | `text` | What a screen reader adds to the name |
| `described_by` | `0` | The id of a node that explains it: `v.id_of("why")` |
| `slop` | `0` | How far around it a press still counts, in points |
| `tab_stop` | `true` | Turn it off inside something that handles the keys itself |
| `track_style`, `thumb_style`, `style` | none | The look of the parts and of the whole |

For words of your own beside the track, `base.open_switch` opens the row: declare the content and call `v.close()`. It
returns the value that a press asks for.

## Message

The opposite of the value you passed, once for each press.

## Keys

Tab stops at the switch. Space and Enter press it. There is no drag: the thumb follows presses only.

## Screen readers

A switch with its name, its hint and whether it is on.

## Differences from nsh

`base` draws the track and the thumb and takes the words as arguments. nsh leaves their look to the app.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
In a terminal it looks like a checkbox.
