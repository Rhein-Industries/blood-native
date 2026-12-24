# Avatar

`base.avatar` is a person's picture. Their initials stand in while it loads, when it cannot be read and when there is
none. `base.avatar_group` is a row of them.

```blood
pub fn team<Msg>(mut v: native.View<Msg>) {
    base.avatar(mut v, "ada", "Ada Lovelace", "")
    let people = [base.person("Ada Lovelace"), base.person("Grace Hopper"), base.person("Alan Turing"), base.person("Edsger Dijkstra")]
    base.avatar_group(mut v, "team", people, label: "Ada, Grace and 2 others")
}
```

The third argument is a file or a `data:` URL, or empty for none.

## Options of `avatar`

`base.AvatarOptions`:

| Option | Default | What it does |
|---|---|---|
| `size` | `0` | The diameter. `0` is 32 points, or 40 on a touch screen |
| `label` | the name | What a screen reader says |
| `decorative` | `false` | Screen readers leave it out, for a picture beside the name |
| `text` | `""` | Instead of the initials, such as an emoji |
| `icon` | none | Instead of the initials. Without a name there is a figure |
| `fit` | `.Cover` | How the picture fills it |
| `dot` | clear | A dot at its lower edge, for online. Say what it means in `label` |
| `delay` | `0` | Milliseconds before the initials show while the picture loads |
| `enabled` | `true` | |
| `style`, `picture_style`, `fallback_style` | none | A `rounded` in `style` makes a rounded square |

`base.watched_avatar` also sends a message with what became of the picture, `.Loaded` or `.Failed`.
`base.avatar_with` lets you declare more over it, such as a badge in a corner. Put nothing to press in it.

## Options of `avatar_group`

| Option | Default | What it does |
|---|---|---|
| `limit` | `3` | How many show |
| `total` | none | How many people it stands for, if you pass only some |
| `more`, `more_label` | the number | What stands for the others, and what a screen reader says |
| `overlap` | `0.25` | How much the next one covers, from 0 to 1 |
| `size`, `delay`, `enabled`, `label`, `style`, `avatar_style` | | |

A `base.Person` has `name`, `source`, `label` and `icon`.

## Screen readers

An avatar is an image with its label or name. A group is a group with its `label`.

## Differences from nsh

The options are on the function; there are no separate parts for the picture and the fallback.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
