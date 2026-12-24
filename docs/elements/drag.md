# Drag and drop

`base.draggable` is a box that the user drags. `base.drop_target` is a box that takes it, or files and text from other
programs. For a list that the user puts in order, use [sortable](sortable.md).

```blood
pub struct State { pub basket: Vec<str> = [] }
pub enum Msg { Dropped(base.DropEvent) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    let chip = style.new().pad(8.0).border(1.0, v.colors().border)
    base.draggable(mut v, "fig", "fruit", "fig", .None, label: "Fig", style: chip.clone()) { mut v, _part =>
        v.text("name", "Fig")
    }
    base.drop_target(mut v, "basket", { move e => Msg.Dropped(move e) }, kinds: ["fruit"], label: "Basket", style: chip.clone()) { mut v, move at =>
        v.text("name", if at.over { "Let go" } else { "Basket: ${s.basket.len()}" })
    }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Dropped(e) => if e.what is .Item(item) { s.basket.push(item.value.clone()) }
    }
}
```

`draggable` takes a `kind`, which says what sort of thing it is, a `value`, which says which one, and a message for a
click on it, or `.None`. Keep the value short, such as an id. Its closure is called for the box in its place
(`.Source`) and for what follows the pointer (`.Preview`).

`base.dragged(mut v)` gives the `dnd.Item` that is under way, to draw something from it.

## Mouse, finger and keys

- A mouse drags once it moved four points, so a click stays a press.
- A finger rests for half a second first, as it scrolls otherwise.
- With the keyboard, Space picks the thing up. The arrow keys go from target to target. Space or Enter lets go.
  Escape puts it back. Moving the focus away puts it back, too. Enter on a `draggable` with a message sends that instead.

A scroll view under the pointer scrolls when the drag is near its edge. Buttons inside a draggable do not drag it.

## Options of `draggable`

`base.DragOptions`:

| Option | Default | What it does |
|---|---|---|
| `enabled` | `true` | |
| `label` | the value | What a screen reader calls it |
| `role` | `.Button` | |
| `style`, `away_style` | none, 40% opacity | The look, and what is added while it is on its way |
| `preview` | `true` | Whether something follows the pointer |
| `preview_style` | none | Its look. With one, its corner is at the pointer |
| `words` | English | A `base.DragWords`: what screen readers say |

It has to be declared as long as it is dragged. A list that only draws the rows in view keeps the row that is dragged.

## Options of `drop_target`

`base.DropOptions`:

| Option | Default | What it does |
|---|---|---|
| `kinds` | `[]` | The kinds it takes. None means every kind |
| `takes` | `true` | Whether it takes what is dragged now |
| `files`, `text` | `false` | Takes files, or text, from other programs |
| `follows` | `false` | Sends `.Enter`, `.Over` and `.Leave`, not only `.Drop` |
| `enabled` | `true` | |
| `label`, `role` | `""`, `.Group` | For screen readers |
| `highlight` | `true` | A ring while something it takes is over it, red if it does not take it |
| `style` | none | |

The closure gets a `base.DropState`: `wanted`, `over`, `refused`, and `at` and `size` for a line where the thing would
go. Of two targets inside each other, the inner one gets the thing, if it takes it.

## Message

A `base.DropEvent` has `phase`, `what`, `at` and `size`. `what` is one of `.Item(dnd.Item)`, `.Files(paths)`, `.Text(t)` or
`.Unknown`, for something from another program that was not let go yet.

## Screen readers

A thing that can be moved says "Press Space to move it". While it is moved with keys, they hear where it is, and at the
end whether it is in a new place or back.

## Limits

Drags stay inside the window. Nothing of yours can be dragged out to another program.

## Differences from nsh

A drag carries two texts, `kind` and `value`, not a value of any type.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
The hosts differ in what they take from other programs.
