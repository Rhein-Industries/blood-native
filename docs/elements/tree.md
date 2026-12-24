# Tree

`base.tree` shows items that hold items: the files of a project, an outline, the sections of a sidebar. Only the rows in
view are made.

You keep a `base.TreeState`. The component sends steps, and you pass them to `update`.

```blood
pub struct State { pub files: base.TreeState = base.TreeState.new(project()), pub open: str = "" }
pub enum Msg { Files(base.TreeStep) }

fn project() -> Vec<structure.TreeItem> {
    [
        structure.TreeItem.new("src", "src").with_children([structure.TreeItem.new("src/main", "main.blood")]),
        structure.TreeItem.new("readme", "README.md")
    ]
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.tree(mut v, "files", s.files, label: "Files", style: style.new().h(240.0)) { x => Msg.Files(x.clone()) }
    v.text("open", s.open)
}

pub fn on(mut s: State, move msg: Msg, mut _cx: native.Cx<Msg>) {
    match move msg {
        .Files(step) => for e in s.files.update(step) {
            if e is .Action(id) { s.open = id.clone() }
        }
    }
}
```

Give the tree a height, or let it grow where its parent has one. The rows scroll inside it.

## Items

A `structure.TreeItem` has an `id` and a `title`. Of two items with the same id, only the first can be selected, opened
or moved.

| Field | Default | What it does |
|---|---|---|
| `children` | `[]` | The items in it. Set them with `with_children` |
| `expandable` | `false` | A folder even without items: an empty one, or one whose items come when it opens |
| `enabled` | `true` | Off: it cannot be selected, opened, checked or moved |

## The state

`s.files.tree` is a `structure.Tree`. Change it as you like: `set_items`, `set_expanded`, `expand_all`, `set_selected`,
`set_checked`, `set_filter(text)`. Two fields change what a tree does:

- `multiple = true`: several items can be selected.
- `checkable = true`: each row has a checkbox. A folder's box follows the items in it.

`reveal(id)` opens the folders above an item and scrolls to it. `start_rename(id)` puts a field in place of its name.

## Options

`base.TreeOptions`:

| Option | Default | What it does |
|---|---|---|
| `enabled` | `true` | Off: it shows the rows and takes no input |
| `label` | `""` | What a screen reader calls it |
| `movable` | `false` | Rows are moved by dragging, or with Alt and the arrows |
| `renamable` | `false` | F2 edits a name in place |
| `menu` | `false` | Asks for a menu on a secondary click, a long press or the menu key |
| `guides` | `true` | Lines down from each open folder |
| `icons` | `true` | A folder or file icon before each name |
| `own_names` | `false` | You draw the names, with `base.tree_with` |
| `animate` | `false` | Rows glide when a folder opens or closes |
| `row_height` | `0` | `0` means 28 points, 44 on a touch screen, one line in a terminal |
| `indent` | `16` | Points for each level |
| `empty` | `""` | Shown when no item shows |
| `padding` | `4` | Around the rows |
| `row_style`, `open_style`, `selected_style`, `hovered_style`, `focused_style`, `style` | none | The looks |

`base.tree_with` also takes a closure that draws a `base.TreePart`: `Head` above the first row, `Lead(row)` between the
arrow and the name, `Tail(row)` at the end of a row, and `Empty`.

## Events

`update` returns `base.TreeEvent` values. The tree has changed already.

| Event | Meaning |
|---|---|
| `Action(id)` | Enter on a leaf, or a double press on an item. Open files here |
| `SelectedChange(ids)`, `ExpandedChange(ids)`, `CheckedChange(ids)` | What is selected, open or checked now |
| `Expand(id)`, `Collapse(id)` | A folder opened or closed |
| `ItemPress { id, clicks }` | A row was pressed. Keys do not send it |
| `Load(id)` | A folder with no items was opened for the first time. Give them with `tree.set_children`, or call `tree.fail_load` |
| `Move(relocation)` | Items are in a new place |
| `Rename { id, title }` | An item has a new name. An empty name changes nothing |
| `Menu { id, at }` | A menu was asked for, at a point of the window |

## Keys

| Key | What it does |
|---|---|
| Up, Down | Select the row before or after, around the ends |
| Home, End | The first or last row |
| Page Up, Page Down | A screenful |
| Right | Open a folder, then go to its first item |
| Left | Close it, then go to the item above |
| Enter | Open or close a folder; `Action` on a leaf |
| Space | Open or close; checks in a `checkable` tree |
| Letters | Select the item that starts with them |
| `*` | Open all folders beside this one |
| Shift with a move | `multiple`: selects from where it started |
| Ctrl or Cmd with a move, Space or A | `multiple`: moves without selecting; selects one more; selects all |
| Alt with arrows | `movable`: moves the selected items |
| F2 | `renamable`: edits the name. Enter takes it, Escape drops it |
| Shift with F10, or the menu key | `menu`: asks for the menu |
| Escape | Ends a drag |

Right and Left trade places where text runs from right to left.

## Screen readers

It is a tree. Each row is a tree item with its level, its place among its neighbours, and whether it is selected, open
and checked. A folder that waits for its items says it is busy.

## Limits

On a touch screen rows cannot be dragged.

## Differences from nsh

nsh's tree has no look of its own, and it has no dragging, renaming, multiple selection, checkboxes, guides or Page Up
and Down.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
