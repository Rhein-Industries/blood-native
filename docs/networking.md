# Networking

The package `net` loads from the web and talks to servers: requests with streams, WebSockets and TCP. It uses the
network library of the system, with its certificates and proxies: libcurl on Linux and WinHTTP on Windows.

All of it waits for the network, so it belongs into a job of the package `work` (see [Background work](background-work.md)).
The app goes on drawing meanwhile.

## Loading JSON

Name what to load in an enum, load it in one function, and hear of it in `on`:

```blood
@derive(std.Json) pub struct Post { pub id: u64, pub title: str }

pub struct State { pub posts: work.Load<Vec<Post>, net.Failure> = work.Load.new() }

pub enum Msg { Again, GotPosts(Result<Vec<Post>, net.Failure>) }

@derive(Copy) pub enum Job { Posts(u64) }

pub fn do_job(move job: Job, mut _t: work.Task<Msg>) -> Msg needs { net.Net } {
    match move job {
        .Posts(page) => .GotPosts(try net.get("https://example.com/posts").with_query("page", "$page").fetch_json<Vec<Post>>())
    }
}

pub fn on(mut s: State, move msg: Msg, mut cx: native.Cx<Msg>) {
    match move msg {
        .Again => if s.posts.again() { work.start(mut cx, "posts", Job.Posts(1)) }
        .GotPosts(r) => s.posts.take(move r)
    }
}

pub fn draw(s: State, mut v: native.View<Msg>) {
    base.button(mut v, "again", "Load", .Again, busy: s.posts.is_loading())
    if s.posts.error is .Some(e) { v.text("why", "$e") }
    for p in s.posts.value ?? [] { v.text("${p.id}", p.title) }
}

pub fn main() -> u8 {
    provide { desktop.Host, desktop.Bell, std.sys.Host, std.tasks.PoolTasks, net.Live } {
        desktop.run_working<State, Msg, Job>("Posts", 480.0, 640.0, State {}, draw, on, do_job)
    }
}
```

`net.Live` brings the real network. In the app's `package.blood`, `net` needs `allow_ffi: true`. As it works
in the background, the library has to be part of your workspace: [The library beside the app](project-structure.md#the-library-beside-the-app).

`fetch_json`, `fetch_text` and `fetch_bytes` fail when the status is not a good one. `fetch` returns every answer, also a
404, with `status`, `headers`, `body` and the final address. It fails only if there is no answer. A `net.Failure` is a
sentence for the user: `example.com: Could not find the server`.

## Sending

<!-- blood: in fn send(token: str, post: Post, photo: str) needs { net.Net } fails { net.Failure } -->
```blood
let _ = net.post("https://example.com/posts").with_bearer(token).with_json(post).fetch()?
let _ = net.post("https://example.com/login").with_form([("user", "ada"), ("password", "…")]).fetch()?
let _ = net.request("DELETE", "https://example.com/posts/1").fetch()?
// A form with a file, which is read while it is sent.
let _ = net.post("https://example.com/photos").with_parts([net.field("title", "Sunset"), net.file_field("photo", photo, "image/jpeg")]).fetch()?
```

`fetch_with` tells how much went out and came back. `fetch_from` sends a body that a function makes piece by piece.

## Answers that come bit by bit

`stream` gives you the bytes as they come, `stream_text` text, `lines` lines, and `events` the events of a server, as
chats send them. Hand them to the app with `t.tell`:

<!-- blood: new chat -->
```blood
pub enum Msg { Word(str), Answered(Result<net.Answer, net.Failure>) }

pub fn ask(question: str, mut t: work.Task<Msg>) -> Msg needs { net.Net } {
    .Answered(try net.post("https://example.com/chat").with_text(question).events { e => t.tell(.Word(e.data.clone())) })
}
```

If the app is slow, `tell` waits, and then the server waits as well: at most 1 MiB is kept. With HTTP/2 libcurl may
hold about 15 MiB more, and an answer that was packed very tightly can take more once unpacked. `false` from the function ends the request. If the status is an error, the function is not
called, and the answer has the body.

`save` writes an answer into a file, which appears when all of it is there.

## Stopping

`work.cancel(mut cx, "posts")` ends the work and closes its connection. So does starting other work with that name, which is
what a search does at each letter.

A request gives up when connecting takes 30 seconds, or when the server has not begun to answer after 60 more. Set
`connect_limit` and `answer_limit` for other times, and `limit` for all of it:

<!-- blood: in fn quick() -> str needs { net.Net } fails { net.Failure } -->
```blood
net.Request { limit: 5000.0, ..net.get("https://example.com/now") }.fetch_text()?
```

The same way you set `redirects`, `cookies`, `proxy` and `most`, the size that an answer in memory may have.

## WebSocket

`net.talk` holds a connection until one side closes it, or fails if it breaks off. The app speaks with `net.say` and
`net.hang_up`, by the name of the work. Once the work knows of `hang_up`, only the end is heard:

<!-- blood: new room -->
```blood
pub enum Msg { Join, Send(str), Leave, Joined, Line(str), Left(Result<net.Closed, net.Failure>) }

@derive(Copy) pub enum Job { Join }

pub fn do_job(move _job: Job, mut t: work.Task<Msg>) -> Msg needs { net.Net, std.tasks.Tasks } {
    .Left(try net.talk(net.WebSocket { url: "wss://example.com/lobby" }, mut t) { mut t, move said =>
        match move said {
            .Open(_) => t.tell(.Joined)
            .Text(line) => t.tell(.Line(line))
            .Binary(_) => true
        }
    })
}

pub fn on(move msg: Msg, mut cx: native.Cx<Msg>) {
    match msg {
        .Join => work.start(mut cx, "room", Job.Join)
        .Send(text) => net.say(mut cx, "room", text)
        .Leave => net.hang_up(mut cx, "room")
        _ => ()
    }
}
```

For servers that speak neither HTTP nor WebSocket there is `net.exchange` with a `net.Tcp`.

## Which hosts an app may reach

Without a list an app may reach every host. `net.Only` limits it, redirects and WebSockets included:

<!-- blood: new listed -->
<!-- blood: with
fn run_app() needs { net.Net } { assert (try net.get("https://not-on-the-list.invalid/").fetch()).is_err() }
-->
<!-- blood: in test "a host that is not listed is not asked" -->
```blood
let mine = net.Hosts { hosts: ["api.example.com", "*.cdn.example.com"] }
assert !mine.allows("GET", "https://not-on-the-list.invalid/")
provide { std.sys.Host, net.Live, net.Only(move mine) } { run_app() }
```

`Hosts.rules` allows only some methods or paths of a host. An entry that cannot be a host, such as `https://a.example`, is
named in the failure. A proxy that the app names with `net.Proxy.At` has to be listed, too; one of the system does not.
TCP connections have a list of their own, `Hosts.sockets`.

## Tests

`net.Scripted` stands in for the network and answers what the test tells it to:

<!-- blood: new tested -->
```blood
test "a post is loaded" {
    provide { net.Scripted([net.answers("https://example.com/posts/1", "Hello")]) } {
        assert net.get("https://example.com/posts/1").fetch_text()? == "Hello"
        assert net.Script.asked()[0].method == "GET"
    }
}
```

With `work.answers` it also stands behind the jobs of an app that `rig` drives: see `examples/webreader`.

## What works where

| Platform | State |
|---|---|
| Linux | Works and is tested. It opens `libcurl.so.4` (7.68 or newer) when the first request begins. Before 7.80 the limits for connecting and for the first answer count together, and before 7.87 stopping can wait for a name that is being looked up. IPv6 was not tried yet, as the machines that test have none. |
| Windows | The host in C passes its checks under Wine. It has not run on Windows. TCP goes without TLS and without a proxy. |
| macOS | Uses libcurl as on Linux. It has never run there. |
| Others | Not yet |

`net/checks/run.sh` tries TLS, proxies and WebSockets against servers on your machine.
