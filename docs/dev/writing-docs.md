# Writing docs

A page is for a person who wants to get something done. The rules follow nsh's.

## Pages

1. Say what it is in one or two sentences.
2. Show the smallest example that works.
3. Then the details: options, limits, edge cases.

- Keep sentences short, with one idea each. Read them aloud. If you would not say it to a colleague, rewrite it.
- Name the function, the file and the platform. Use one word for one thing on all pages.
- No advertising. A claim about speed or size needs a number, and one that you measured.
- Say what does not work, where a reader would run into it. Never describe plans as if they were there.

`blood show NAME` prints the `///` comment of a public name, so it has to make sense alone. Say what the name does not: the
unit, the default, what happens at the edges. Many names in `packages/` have none yet, as they say it all or as nobody has
written it.

## Samples

Every block marked `blood` in `README.md` and `docs/` is compiled. After a change, run:

```sh
scripts/docs.py
blood check docs/samples/*
blood test docs/samples/*
```

`scripts/docs.py` writes the samples of each page into a package in `docs/samples/`. Commit it: then `blood check` tells whoever
changes the library that a sample no longer fits.

- All samples of a page share one namespace, so a later one can use what an earlier one declares.
- A sample holds whole definitions. A few statements, or code that a reader does not need, go into comments that the script
  understands. Its first lines describe them.
- A block that is no Blood, or is wrong on purpose, says `text`, `sh` or another language.

The script also follows links, and what the text says in code has to be there: files, public names such as `cx.after`, and the
examples that commands run. `scripts/docs.py --web` asks other sites as well.
`scripts/docs.py --app` makes the app of [Your first app](../first-app.md) in an empty folder with `blood-native`, then one with
[the library beside the app](../project-structure.md#the-library-beside-the-app), and tests and builds both.

## Components

Each component of `base/` has a page in `docs/elements/`, a line in [the index there](../elements/README.md) and a use in
`examples/gallery/`. `scripts/docs.py` fails if one of the three is missing. A page has the same parts in the same order as
the others: what it is, a sample, options, messages, keys, screen readers, differences from nsh, platforms.
`scripts/docs_test.py` tests the check.

## Pictures

Take them from a real window. Put them next to the page and describe them in the brackets: `![The counter: ...](first-app.png)`.
