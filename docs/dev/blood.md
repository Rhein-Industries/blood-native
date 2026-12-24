# Blood for contributors

Blood is young, and few people know it. Its own guide is good: run `blood guide`, then `blood guide language`,
`blood guide ownership` and `blood guide traps`. This page lists what bites in this repository.

## What looks different

- There are no imports. Write the full path: `style.new()`, `layout.Rect`.
- `let` can be changed later. There is no `let mut`.
- Parameters are borrowed. `mut` lends for changing, `move` gives away, and the call says so too: `f(mut x, move y)`.
- A struct can be copied freely only with `@derive(Copy)`. Otherwise use `.clone()` or `move`.
- Functions say what they reach for, as in `needs { std.sys.Fs }`. `main` and tests provide it.
- Options are a struct with defaults as the last parameter. The caller writes its fields as labels: `enabled: false`.
- Tests stand next to the code: `test "name" { assert a == b }`, or in `<file>_tests.blood`.

## What bites

| You write | What happens | Write instead |
|---|---|---|
| A closure in a variable or a field | Refused: a closure is only an argument | An enum of what can happen, or a service |
| A closure that calls another closure | `view_escapes` | `v.open(...)`, then the call, then `v.close()` |
| `.Some(x)` where no type is known | An error about the type | `Option.Some(x)`, or a type on the variable |
| `[a, b]` for a `Vec` | An array of fixed size | `let xs: Vec<T> = [a, b]` |
| `f(mut a, mut a.b)` | Refused: two loans of one struct | `std.mem.take(mut a.b)` first, or pass an index |
| `a - b` on `u64` | Stops the app if `b` is larger | Compare first |
| Arithmetic in a hash | Stops the app on overflow | `@overflow(wrap)` on the function |
| `/* ... */` | Not a comment | `//` |

Names are shared by all files of a namespace, tests included. Give a helper in a test file a name that nobody else would
pick.

## Commands

- Never run two `blood` commands at once in one checkout. They cancel each other.
- `blood check base` checks one package. `blood test base -k "slider"` runs the tests whose name contains the word.
- `picked`, `passed`, `failed`, `skipped` and `refused` end every test run. A refused or skipped test is not a passed one.
- A test that takes more than 30 seconds fails. On a busy machine, `--timeout 120` gives it more.
- If a run names something that you have removed or repaired, delete `.blood/` and run it again. Blood 0.0.20 sometimes keeps
  a refusal after its reason is gone.
- A program that stops with `blood trap` names the reason and the place. Exit code 137 means that the system ran out of
  memory and has nothing to do with your code.
- `package.lock` is written by `blood pkg lock`. If a merge conflicts in it, take either side and run that again.
