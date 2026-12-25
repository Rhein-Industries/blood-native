# Network in an app

Requests, streams, WebSockets and tests without a network are on [Networking](../networking.md). This page is about what
an app does around them: the state of the connection, downloads and the settings of a request.

## Know whether there is a connection

`v.env().network` says how the device is connected. `v.on_change` hears when that changes:

```blood
pub enum Msg { Online(bool) }

pub fn draw(mut v: native.View<Msg>) {
    let online = v.env().network.is_online()
    v.on_change("network", online, .Online(online))
    if !online { v.text("offline", "No connection") }
}
```

`network.kind` is `.Unknown` where the host does not say. `is_online` is then `true`, so that the app tries. The
hosts for the web, Windows, macOS and iOS report the network. The last three were not tried on a real system. **The GTK
host on Linux does not report it**, and neither does the Android host, so there it is always `.Unknown`. `expensive` and `constrained` say that the user would
like the app to send little.

## Download a file with a bar

`save` writes an answer into a file, which appears only when all of it is there. It tells how far it is:

<!-- blood: new download -->
```blood
pub enum Job { Get(str, str) }

pub enum Msg { Part(Option<f64>), Done(Result<net.Answer, net.Failure>) }

pub fn do_job(move job: Job, mut t: work.Task<Msg>) -> Msg needs { net.Net, std.sys.Fs } {
    match move job {
        .Get(url, path) => .Done(try net.get(url).save(path) { p => let _ = t.latest(.Part(p.part())) })
    }
}

pub fn draw(part: Option<f64>, mut v: native.View<Msg>) {
    let percent: Option<f64> = if part is .Some(p) { .Some(p * 100.0) } else { .None }
    base.progress(mut v, "bar", percent, label: "Download")
}
```

`Progress.part` is between 0 and 1, or `.None` while the server has not said how large the answer is. `base.progress`
takes values from 0 to 100, and shows with `.None` that nobody knows how far it is.

A status that is not a good one writes nothing. Look at `answer.status`.

## The settings of a request

A `net.Request` is a plain value. Set fields with `net.Request { limit: 5000.0, ..net.get(url) }`.

| Field | Meaning | Default |
|---|---|---|
| `connect_limit` | milliseconds to find the host and connect | 30 000 |
| `answer_limit` | milliseconds until the server begins to answer | 60 000 |
| `limit` | milliseconds for all of it; 0 for none | 0 |
| `redirects` | `.Follow`, `.ByHand` or `.Refuse` | `.Follow` |
| `cache` | `.Default`, `.Reload` or `.OnlyCached` | `.Default` |
| `cookies` | send cookies and keep those of the answer | `true` |
| `most` | how large an answer in memory may be | 64 MiB |
| `proxy` | the proxy of the system, or another | `.System` |

The desktop has no cache of its own, so `.OnlyCached` fails there with `.NotCached`.

`Follow` goes up to 20 times. To another origin it leaves out `Authorization`, `Cookie` and `Proxy-Authorization`.

## Sign in

<!-- blood: in fn me(token: str) -> str needs { net.Net } fails { net.Failure } -->
```blood
net.get("https://example.com/me").with_bearer(token).fetch_text()?
```

`with_password(user, password)` sends HTTP Basic. Nothing keeps a token for you, and there is no store for secrets:
see [Storage](storage.md#traps).

## In the browser

`net` is not made for the browser. An app in the browser asks with `web.request`. The answer comes as a message to an app that the page runs with
`web.step_with`:

<!-- blood: new browser -->
```blood
pub fn load() needs { web.Page } { web.request("notes", "/api/notes") }
```

The browser decides which other servers the page may ask. `web.cancel("notes")` gives up. See
[web/README.md](../../web/README.md).

## Platforms

The table of [Networking](../networking.md#what-works-where) applies. `net` has no host for the browser, and it was not
tried on a phone.

## Traps

- Every request waits for the network. Call it in a job, never in `draw` or `on`.
- The bundle of a web page needs the servers in its content policy, under `connect-src`.
