# Programs

An app runs other programs in a job, with `work.run` or `work.talk`. The window goes on drawing meanwhile. For jobs in
general see [Background work](../background-work.md).

## Run a program and take what it wrote

```blood
pub enum Job { Log(str) }

pub enum Msg { Got(Result<str, work.Failure>) }

pub fn do_job(move job: Job, mut t: work.Task<Msg>) -> Msg needs { std.sys.Process } {
    match move job {
        .Log(folder) => .Got(try {
            let ran = work.run(work.Program { name: "git", args: ["log", "--oneline", "-20"], folder: folder.clone(), limit: 5000.0 }, t)?
            if ran.end.is_ok() { ran.text() } else { ran.errors() }
        })
    }
}
```

Start it with `work.start(mut cx, "log", Job.Log(folder))` in `on`, and give `do_job` to `desktop.run_working`.
`main` provides `std.sys.Host`, which includes `std.sys.Process`.

An exit code is no failure: look at `ran.end`. `work.run` fails when the program cannot be started, when it takes
longer than `limit`, or when it writes more than `most`.

| Field of `work.Program` | Meaning | Default |
|---|---|---|
| `name` | a path, or a name that is looked up in `PATH` | |
| `args` | each arrives as it is, no shell reads them | none |
| `folder` | where it runs | that of the app |
| `env` | variables besides those of the app, or in place of them | none |
| `input` | bytes that it reads from its input | none |
| `limit` | milliseconds until it is ended | `run`: 30 000; `talk`: no limit |
| `most` | how much `run` takes of each output | 8 MiB |

At most 32 programs run at once. One more fails with `.TooMany`.

## Talk to a program

`work.talk` hands you each line as it is written, and lets the app send input to the program while it runs:

<!-- blood: new shell -->
```blood
pub enum Job { Shell }

pub enum Msg { Start, Command(str), Close, Line(str), Ended(Result<work.End, work.Failure>) }

pub fn do_job(move _job: Job, mut t: work.Task<Msg>) -> Msg needs { std.sys.Process } {
    .Ended(try work.talk(work.Program { name: "sh" }, mut t) { mut t, move said =>
        match move said {
            .Out(line) => { let _ = t.tell(.Line(line)) }
            .Err(line) => { let _ = t.tell(.Line(line)) }
            .Started(_) => {}
        }
    })
}

pub fn on(move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Start => work.start(mut cx, "shell", Job.Shell)
        .Command(line) => work.send_text(mut cx, "shell", "$line\n")
        .Close => work.end_input(mut cx, "shell")
        _ => ()
    }
}
```

`t.tell` waits while the app is busy, and then the program waits too. So nothing piles up. A line that is longer than
8 MiB comes in pieces.

## Ending a program

A program ends with its job: `work.cancel(mut cx, "shell")`, a new job of the same name, a limit, or the window that
closes. It is asked to end, and ended a quarter of a second later if it still runs. On Linux and macOS the programs that
it started are asked to end as well. On Windows only the program itself is asked.

## Open something in its usual app

To open a file, or to show it in the file manager, use `system.Ask.Files`: see [Files](files.md#the-dialogs). To open a
web address, use `cx.open_url(url)`, or `system.Ask.OpenUrl` to hear whether it opened. Both refuse addresses that run
code or name a file.

## Platforms

- Linux: works, and the tests of `work` run there.
- macOS and Windows: written, never run on a real system.
- Terminals, phones and the browser run no jobs, so there is no `work.run` for them.

## Traps

- Never put input from a user into the text of a shell command. Pass it as an argument: `args: ["--", name]`.
- A program that asks for a password on a terminal has none. Use the flags of the program that avoid questions.
- Output is bytes. `ran.text()` replaces what is not UTF-8.
