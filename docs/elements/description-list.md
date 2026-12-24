# Description list

`base.description_list` shows names with their values: the facts about an order or a file.

```blood
pub fn order<Msg>(mut v: native.View<Msg>) {
    let facts = [
        base.fact("Number", "1042"), base.fact("Status", "Sent"),
        base.fact("Address", "12 Long Road").with_span(2)
    ]
    base.description_list(mut v, "order", facts, columns: 2, framed: true, label: "Order")
}
```

A `base.Fact` has a `name`, a `value` and a `span`, the number of columns it takes. The last fact of a row takes what is
left of it.

## Options

`base.DescriptionListOptions`:

| Option | Default | What it does |
|---|---|---|
| `columns` | `1` | Facts side by side. A window narrower than 600 points shows one below the other |
| `stacked` | `false` | The value stands below its name. It does so anyway where there is no room beside it |
| `framed` | `false` | Lines around it and between the facts |
| `name_width` | `120` | How wide the names are, beside their values |
| `selectable` | `false` | The values can be selected and copied |
| `size` | `.Medium` | `.Small`, `.Medium` or `.Large` |
| `label`, `style` | none | |

`base.description_list_with` takes a closure that declares the value at an index, such as a badge or a link.

## Messages and keys

It sends nothing and takes no keys.

## Screen readers

It is a list, and each fact is a list item with its name and value.

## Differences from nsh

nsh has no description list component.

## Platforms

Only Linux with GTK has been run with real widgets and input: see [What works where](../../README.md#what-works-where).
