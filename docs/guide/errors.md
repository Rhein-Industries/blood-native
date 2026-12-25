# Errors and cancelling

Work that can fail returns a `Result`, and the message that brings it carries the error. `work.Failure` and
`net.Failure` read as sentences that you can show. Work that is no longer wanted is cancelled by its name.

## A first sample

```blood
pub struct State { pub path: str = "notes.txt", pub text: work.Load<str, work.Failure> = work.Load.new() }

pub enum Msg { Load, Cancel, Loaded(Result<str, work.Failure>) }

pub enum Job { Read(str) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    v.view("page", style.new().fill().pad(16.0).gap(12.0)) { mut v =>
        if s.text.is_loading() {
            base.button(mut v, "cancel", "Cancel", .Cancel, variant: .Outline)
        } else {
            base.button(mut v, "load", "Load", .Load)
        }
        if s.text.is_pending() { base.spinner(mut v, "wait") }
        if s.text.error is .Some(e) { base.alert(mut v, "problem", "The file cannot be shown", text: "$e", destructive: true) }
        if s.text.value is .Some(t) { v.text("text", t) }
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Load => if s.text.again() { work.start(mut cx, "read", Job.Read(s.path.clone()), limit: 5000.0, late: .Some(Msg.Loaded(.Err(work.Failure { of: s.path.clone(), why: .TimedOut })))) }
        .Cancel => {
            work.cancel(mut cx, "read")
            s.text.stop()
        }
        .Loaded(r) => s.text.take(move r)
    }
}

pub fn do_job(move job: Job, mut _t: work.Task<Msg>) -> Msg needs { std.sys.Fs } {
    match move job { .Read(path) => .Loaded(try work.read_text(path)) }
}
```

`work.Load` keeps the value, the error and whether a load runs. The old value stays while another one loads, and after a
failure. `Load.again` replaces a load that runs, so start the work under the same name, which replaces its work. See
[Loading a value](../background-work.md#loading-a-value).

## What the errors say

`work.Failure` has `of`, the file or program, and `why`, a `work.Why`: `NotFound`, `Denied`, `Exists`, `NotFolder`,
`IsFolder`, `NotEmpty`, `TooLarge`, `TooMany`, `NotText`, `TimedOut`, `Cancelled`, `Unsupported` or `Other(str)`.

`net.Failure` has `of`, the host, and `why`, a `net.Why`. `why.is_passing()` says whether the same may work a moment
later: no server there, too busy, or a broken connection. A request that changes something may have arrived all the
same, so ask the user before you send it again.

A `system.Event.Failed` has `why`, a text, and `reason`, a `system.Refusal`: `Unavailable`, `Denied`, `Invalid`,
`Missing`, `Withdrawn` or `Broken`. Decide by `reason`, and show or log `why`.

<!-- blood: new choose -->
```blood
pub fn advice(f: net.Failure) -> str {
    match f.why {
        .NoHost | .Unreachable(_) => "Are you connected? Try again."
        .Status(401) | .Status(403) => "Sign in again."
        w if w.is_passing() => "The server is busy. Try again in a moment."
        _ => "$f"
    }
}
```

## Cancelling

| You do | What happens |
|---|---|
| `work.cancel(mut cx, "name")` | the job ends, and the app hears nothing more of it |
| start another job with that name | the old one is replaced, as for a search on each letter |
| `group:` in `work.start`, then `work.cancel_group` | all of a group end |
| `within: ["results"]` in `work.start` | the job ends when the app no longer shows that node |
| `limit:` in `work.start` | the job ends after that many milliseconds; `late:` is the message that says so |
| the window closes | all jobs end, except those started with `lasts: true` |

A job that computes has to look: `t.is_over()` is `true` once nobody waits, and `t.latest` and `t.tell` return `false`.
`t.wait(ms)` waits and returns `false` as soon as the job is over. A request, a program and a WebSocket end by
themselves.

After `work.cancel`, no `Loaded` comes. So tell the `Load` with `stop`, or it stays in `is_loading`.

## Bugs in your code

A trap, such as an index that is too large, is a bug in the app. What happens then depends on the platform:

| Platform | What happens |
|---|---|
| Linux, macOS, Windows | the program ends, with the reason on standard error and in the [log](log.md#crashes) |
| Terminals | the same; the text is also printed after the terminal is back |
| iOS, Android | the app goes on as it was before the event, and hears `v.on_failure` |
| Web | the app stops; the page hears the error, and the console has it |

`v.on_failure` is how an app on a phone tells the user. It never fires elsewhere:

<!-- blood: new sorry -->
```blood
@derive(Copy) pub struct State {}

pub enum Msg { Sorry(str) }

pub fn draw(_s: State, mut v: native.View<Msg>) {
    v.on_failure { why => Msg.Sorry(why.clone()) }
}
```

On Android an app that fails four times without anything going well in between is over.

See [the notes for Android](../../mobile/android/README.md) and [for iOS](../../mobile/ios/README.md) for the limits.
Neither has run on a device.

## Traps

- A `Result` that you drop is lost. Put it into a message.
- Do not show a `why` from the network to the user as your only text. Say what the app tried to do.
- A job runs on another thread and cannot change the state. It can only return messages.
