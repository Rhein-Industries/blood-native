# Background work

`draw` and `on` run on the window's thread, so while one of them works, the window stands still. Keep both short:
a hundredth of a second is fine, a second is not. This page shows what to do with the rest.

> [!NOTE]
> The library has timers and a way in for messages from outside the window. It has no pool of workers, no
> requests over the network and no cancelling of its own yet; you use Blood's tasks for that, as shown below.

| You want to | Use |
|---|---|
| do something later or every second | [`cx.after`](#later-and-again) |
| do long work on the state | [work in slices](#long-work-in-slices) |
| do slow work beside the window | [a task that answers with posts](#a-task-beside-the-window) |
| move something on screen | `style.Transition`, or [`v.animate`](#motion) in a component |

## Later and again

`cx.after(ms, msg)` sends a message to your own app after so many milliseconds. A clock sends itself the next tick:

```blood
@derive(Copy) pub struct Timer { pub seconds: u64 = 0, pub running: bool = false, pub run: u64 = 0 }

@derive(Copy) pub enum TimerMsg { Start, Stop, Tick(u64) }

pub fn on_timer(mut s: Timer, move msg: TimerMsg, mut cx: native.Cx<TimerMsg>) {
    match msg {
        .Start => {
            s.running = true
            s.run += 1
            cx.after(1000.0, .Tick(s.run))
        }
        .Stop => s.running = false
        .Tick(run) => if s.running && run == s.run {
            s.seconds += 1
            cx.after(1000.0, .Tick(run))
        }
    }
}
```

Each tick counts from the one before, so such a clock falls behind a little. To show the time that passed, store
`cx.env.now` at the start and take the difference.

A message that was sent cannot be taken back. `run` tells an old tick from a new one: without it, Stop and Start
within a second would leave two clocks running. The same number helps wherever only the newest answer counts, such
as a search that waits until the user stops typing.

A test does not wait for real: `rig` has its own clock.

```blood
impl rig.App<TimerMsg> for Timer {
    fn draw(s: Self, mut v: native.View<TimerMsg>) { v.text("seconds", "${s.seconds}") }
    fn on(mut s: Self, move msg: TimerMsg, mut cx: native.Cx<TimerMsg>) { on_timer(mut s, move msg, mut cx) }
}

test "stop and start within a second leave one clock" {
    provide { native.Gauge.Estimate } {
        let r = rig.start<Timer, TimerMsg>(Timer {})
        let cx = native.Cx.new<TimerMsg>(native.Env {})
        on_timer(mut r.app.state, .Start, mut cx)
        on_timer(mut r.app.state, .Stop, mut cx)
        on_timer(mut r.app.state, .Start, mut cx)
        r.app.later = move cx.later
        r.wait(3500.0)
        assert r.app.state.seconds == 3
    }
}
```

## Long work in slices

`cx.after(0.0, msg)` comes back as soon as the window has shown this update and heard what else is waiting. Do a slice
of the work for each message, and the window stays alive, shows how far it is and can stop it. This needs no
threads, so it works on every platform:

<!-- blood: new -->
```blood
@derive(Copy) pub struct Search { pub next: u64 = 0, pub end: u64 = 0, pub primes: u64 = 0 }

@derive(Copy) pub enum SearchMsg { Begin, Slice, Cancel }

const SLICE: u64 = 2000

pub fn draw_search(s: Search, mut v: native.View<SearchMsg>) {
    v.view("page", style.new().fill().center().gap(12.0)) { mut v =>
        v.text("found", "${s.primes} primes below ${s.next}")
        if s.next < s.end {
            base.progress(mut v, "bar", .Some(s.next.to_f64() / s.end.to_f64() * 100.0), label: "Search", style: style.new().w(200.0))
            base.button(mut v, "cancel", "Cancel", .Cancel, variant: .Outline)
        } else {
            base.button(mut v, "begin", "Begin", .Begin)
        }
    }
}

pub fn on_search(mut s: Search, move msg: SearchMsg, mut cx: native.Cx<SearchMsg>) {
    match msg {
        .Begin => {
            s = Search { end: 100000 }
            cx.after(0.0, .Slice)
        }
        .Slice => if s.next < s.end {
            let to = std.num.min(s.next + SLICE, s.end)
            for n in s.next..to { if is_prime(n) { s.primes += 1 } }
            s.next = to
            cx.after(0.0, .Slice)
        }
        .Cancel => s.end = s.next
    }
}

fn is_prime(n: u64) -> bool {
    if n < 2 { return false }
    let d: u64 = 2
    while d * d <= n {
        if n % d == 0 { return false }
        d += 1
    }
    true
}
```

## A task beside the window

Reading a large file or asking a server cannot be cut into slices. For that, run a task beside the window. The two talk
in **posts**: a name and some bytes.

- `cx.post("slow", bytes)` hands a post to whatever is outside the window.
- `v.post("slow")` in `draw` gives the post that has come back, if one has. Turn it into a message there.
- `desktop.run_in` runs the app with a layer around it that you write, a `native.Outside`. It takes the posts of
  the app and hands over the answers.

<!-- blood: new -->
```blood
pub struct State { pub waiting: bool = false, pub answer: str = "" }

pub enum Msg { Ask, Look, Answer(str) }

pub fn draw(s: State, mut v: native.View<Msg>) {
    if v.post("slow") is .Some(p) {
        v.send(.Answer(std.text.from_utf8_lossy(p.bytes)))
        v.stop()
    }
    v.view("page", style.new().fill().center().gap(12.0)) { mut v =>
        v.text("answer", if s.answer.is_empty() { "Nothing yet" } else { s.answer })
        base.button(mut v, "ask", "Ask", .Ask, busy: s.waiting)
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Ask => {
            s.waiting = true
            cx.post("slow", std.bytes.of_str("a question"))
            cx.after(50.0, .Look)
        }
        .Look => if s.waiting { cx.after(50.0, .Look) }
        .Answer(text) => {
            s.waiting = false
            s.answer = move text
        }
    }
}

/// Hands questions to the task and answers to the app.
layer Desk(questions: view std.sync.Channel<str>, answers: view std.sync.Channel<str>): native.Outside {
    fn opened() {}
    fn send(post: native.Post) { let _ = questions.try_send(std.text.from_utf8_lossy(post.bytes)) }
    fn next() -> Option<native.Post> {
        match answers.try_recv() { .Ok(text) => .Some(native.Post { of: "slow", bytes: std.bytes.of_str(text) }), .Err(_) => .None }
    }
    fn settled() {}
}

/// The task: one question after the other, until there are no more.
fn work(questions: std.sync.Channel<str>, answers: std.sync.Channel<str>) needs { std.tasks.Tasks } {
    while true {
        let question = questions.recv() catch { std.sync.ChannelClosed { .. } => return }
        std.tasks.sleep(std.time.seconds(2)) catch { std.tasks.Cancelled { .. } => return }
        let _ = answers.try_send("The answer to $question")
    }
}

pub fn main() -> u8 {
    provide { desktop.Host, std.tasks.PoolTasks } {
        let questions: std.sync.Channel<str> = std.sync.Channel.new<str>(0)
        let answers: std.sync.Channel<str> = std.sync.Channel.new<str>(0)
        let status = scope {
            let worker = fork { work(questions, answers) }
            let status = provide { Desk(questions, answers) } { desktop.run_in<State, Msg>("Ask", 320.0, 200.0, State {}, draw, on) }
            worker.cancel()
            status
        }
        std.sync.Channel.release(move questions)
        std.sync.Channel.release(move answers)
        status
    }
}
```

`Desk` runs on the window's thread and must not block. The task runs beside it and reaches the window only through the
two channels. A task may not wake the window yet, so `.Look` has the app look for an answer twenty times a second
while it waits for one. `worker.cancel()` ends the task when the window closes, even in the middle of its sleep.

In a real app, `work` would call `std.sys.Fs` or the package `http` of Blood in place of `sleep`. Failures belong in
the answer: send back what went wrong, and show it.

## Motion

Small changes of look need no work from the app. Give the style a `transition`, and the host runs it on the display's
clock:

<!-- blood: new -->
```blood
pub fn lamp(on: bool, mut v: native.View<bool>) {
    let look = style.new().size(24.0, 24.0).rounded(12.0).transition(style.Transition { ms: 200.0 })
    v.pressable("lamp", (move look).bg(if on { style.rgb(0xf5b301) } else { style.rgb(0xd0d7de) }), !on, label: "Lamp") { mut _v => () }
}
```

A component that computes its own motion calls `v.animate()` for one more frame, or `v.wake(at)` to be drawn at a
certain time. It goes by `v.env().now` and stands still if `v.env().reduced_motion` is set.
