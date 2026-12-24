# Porting from nsh

Most behavior here comes from [Native Shell](https://github.com/longbridge/nsh). It is licensed under Apache-2.0, which allows this as
long as we say where things come from.

## Rules

- Work from nsh's source, not from memory. The crates are in `crates/`, the pages for authors in `website/`, the notes in
  `docs/dev/`.
- A file with code, tables or behavior from nsh starts with this line, with the path filled in:

  ```text
  // Ported from nsh crates/nsh-base/src/select.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
  ```

- Bring over the tests as well. They hold the edge cases.
- Go through the public functions of the module as a checklist. If you leave one out, say so in the pull request.
- Keep names, constants and defaults unless Blood asks for something else. If a behavior differs on purpose, say so in the
  comment of the function.
- Write your own comments. Do not copy nsh's prose.
- Other sources need their licence in `NOTICE`.

## From signals to values

| nsh | Here |
|---|---|
| a component with signals | a model: a plain struct and functions that change it and return what happened |
| a callback `on_change` | an event in the result, which `base` turns into a message |
| an effect or a timer | the time as a parameter, and a function that says when it wants to be called again |
| context | a parameter |
| `Rc`, `RefCell` | none: the view keeps the model and lends it |

`packages/choices/select.blood` and `base/select.blood` are nsh's `select.rs` after this treatment.
