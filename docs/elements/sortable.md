# Sortable

`base.sortable` is a list that the user puts in order by dragging. The others make room. Lists with the same `group`
are a board: an item goes from one to another. Mouse, finger and keys work as for [drag and drop](drag.md). A
finger on a grip drags at once.

```blood
pub struct State { pub songs: Vec<str> = ["One", "Two", "Three"] }
pub enum Msg { Songs(base.SortableEvent) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.sortable(mut v, "songs", s.songs.len(), { i => s.songs[i].clone() }, { i => s.songs[i].clone() },
        { move e => Msg.Songs(move e) }, label: "Songs") { mut v, i => v.text("name", s.songs[i]) }
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Songs(e) => match move e {
            .Moved { from, to, .. } => if from is .Some(i) { dnd.move_item(mut s.songs, i, to) }
            .Pressed { .. } => {}
        }
    }
}
```

It takes the number of items, a function for the id of the item at an index, one for its name, a function that makes
the message, and a closure that declares what is in an item. An id stays with its item, and no two items of a group
have the same.

## Options

`base.SortOptions`:

| Option | Default | What it does |
|---|---|---|
| `axis` | `.Vertical` | `dnd.Axis`: `.Horizontal`, or `.Grid`, which needs `cell`; without it a grid is a vertical list |
| `gap` | `0` | Between items |
| `group` | `""` | Lists of one group exchange items, and take a `draggable` of this kind |
| `handle` | `.Whole` | `base.Handle`: `.Start` or `.End` draws a grip, and only that drags |
| `cell` | none | The size of every item. With it the list scrolls by itself and only draws the items in view. Give it a height then. A horizontal list does not use it |
| `takes` | `true` | Whether it takes items from elsewhere now. Its own items can always go back |
| `enabled` | `true` | |
| `label` | `""` | What a screen reader calls the list |
| `style`, `item_style`, `lifted_style` | none | The list, an item, and what is added to the one that follows the pointer |
| `highlight` | `true` | A ring while an item of another list is over it |
| `words` | English | A `base.DragWords` |

A list that may become empty needs a minimum height or width, so that something can be dropped on it.

## Messages

`base.SortableEvent`:

- `Moved { id, from, to }`: move the item to the index `to` of this list. `from` is the index it had here, or `.None` if
  it came from another list: then take it out of that one. `to` counts the other items only. `dnd.move_item` moves one
  inside a `Vec`, and `dnd.insert_item` puts one in.
- `Pressed { id }`: a click on an item, or Enter.

The list does not change by itself.

## Keys

| Key | What it does |
|---|---|
| Tab | Goes to one item, or one grip |
| Arrows, Home, End | Go from item to item |
| Space | Picks the item up, and lets it go |
| Arrows, Home, End while it is up | Move it. One more press at an end leaves the list |
| Escape | Puts it back |

## Screen readers

It is a list of list items with their names. While an item is moved with keys, they hear its place and the count. With
`cell` each item says its own place, as only the ones in view are there.

## Differences from nsh

The order is yours, and there is one message for a move, also between lists.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
