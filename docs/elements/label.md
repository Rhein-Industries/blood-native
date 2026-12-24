# Label and keys

`base.label` is the name of a field or control. `base.kbd` draws the keys of a shortcut as keys.

```blood
pub struct Form { pub name: str = "" }
pub enum Msg { Name(str) }

pub fn draw(s: Form, mut v: native.View<Msg>) {
    base.label(mut v, "name-label", "Name", to: v.id_of("name"), required: true)
    base.input(mut v, "name", s.name, label: "Name") { x => Msg.Name(x.clone()) }
    base.kbd(mut v, "find", "mod+k")
}

pub fn on(mut s: Form, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg { .Name(x) => s.name = move x }
}
```

Declare the label and its field in the same container. A press on the label then moves the focus to the field. The platform
does not connect the two for screen readers, so give the field a `label` as well.

The inputs of `base` have a `title` option that does all of this: see [Field](field.md).

## Options of `base.label`

| Option | Default | What it does |
|---|---|---|
| `to` | `0` | The id of the node it names. `v.id_of(key)` gives the id of a node in the same container. |
| `required` | `false` | A star after the text. It checks nothing. |
| `note` | `""` | A word behind the name in a softer color, such as `optional`. |
| `enabled` | `true` | `false` greys it out, and a press does nothing. |
| `label` | `""` | What a screen reader says instead of the text. |
| `style` | | |

## `base.kbd`

The keys are written as in a table of shortcuts. `mod+shift+k` shows as `⇧⌘K` on Apple's keyboards and as `Ctrl`, `Shift`,
`K` elsewhere. Strokes with a space between them are pressed one after the other, such as `g i`. Text that is no shortcut,
such as `1-9`, is drawn as it is.

| Option | Default | What it does |
|---|---|---|
| `on_touch` | `false` | Without it, nothing is drawn on a touch screen. |
| `enabled` | `true` | |
| `label` | `""` | What a screen reader says instead of the names of the keys. |
| `style` | | The look of each key. |

To show the keys of an action from the app's table, use `base.action_keys`: see [Shortcuts](shortcuts.md).

## Screen readers

A label is a group. It reads the words in it, or `label` alone when that is set. Keys drawn by `base.kbd` are read as one
image with the names of the keys.

## Differences from nsh

`nsh/base` has no label and no component that draws keys. Here both are ready.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
