# Native apps in the browser

`web` runs an app of `native` as WebAssembly, with real elements: text is text, fields are the browser's fields,
headings, lists, paragraphs and navigation are the HTML elements for them, and everything else says in ARIA what
it is. The layout, the order of Tab, shortcuts and overlays are the same core as on the desktop.

```sh
web/build.sh my_app out     # out/ is a folder for any web server
```

`host.blood` says what the package of such an app looks like. What the browser does for it:

| File | What is in it |
|---|---|
| `page.blood` | Values that stay, the text the user has selected, words to the page |
| `request.blood` | Requests, answers in pieces, WebSockets, functions of the page |
| `files.blood` | Picking files and pictures, downloads, the browser's private files |
| `around.blood` | The start address and data, the clipboard, notifications, keys for music, a color of the screen |
| `message.blood` | `Message`, in which all of that answers |
| `site/` | The package `site`: the address of what is shown, and what search engines and previews see |

`examples/notebook` uses most of it in 130 lines.

The rest is where it is on other platforms. `v.env()` and `v.regional()` know the languages, the time zone, the time
of day, the size of texts, the network and whether this is a phone. `v.env().background` says that the page is hidden
or frozen, `v.on_close` has the browser ask before unsaved work is lost, and `v.on_quit` is the last moment to save.
Random numbers come from `std.sys.Random`, and `web.Clock` is the
clock for code that asks `std.sys.Clock`.

## Addresses

```blood
site.address(mut v, "/notes/${site.part(s.name)}")
site.on_move(mut v) { m => .Go(m.url.clone()) }
site.head(mut v, site.Head { title: s.name, description: s.summary })
```

`draw` says where the app is, and the browser gets an entry for each address, one for each open dialog, and the title
of the page. Back and forward come as messages. An app that is opened at one of its addresses starts there with
`web.location()`. All of this needs an app that is the whole page: in a part of a page or in a frame the address
belongs to the page around it.

For such an address the server has to send `index.html`, and that has to know where its files are:

```sh
web/build.sh --base /notes/ my_app out     # or --base / for a site of its own
```

| Server | What sends `index.html` for addresses without a file |
|---|---|
| nginx | `location /notes/ { try_files $uri /notes/index.html; }` |
| Caddy | `try_files {path} /notes/index.html` |
| Netlify, Cloudflare Pages | `/notes/*  /notes/index.html  200` in `_redirects` |
| GitHub Pages | a copy of `index.html` as `404.html` |

The lines for nginx and Caddy were tried with an app opened at deeper addresses, the others were not.

A program on a server can write a whole document for each address, which search engines read without the app:
`web_html.document(state, env, draw, base: "https://example.com/notes/")`. The script then takes it over. Links, pictures
and the script are looked for in the folder of `base`, and `data` is what `web.start_data` then has. The style of
such a document is in itself, so a content policy needs `style-src 'unsafe-inline'` or its hash.

## In a page of your own

```js
import { run } from './js/native.js'
const app = await run('app.wasm', document.getElementById('app'), { onQuit: () => history.back() })
```

An app that fills the window owns it: nothing bounces, zooms or pulls. In a part of a page, or in a frame, swipes and
wheels that it has no use for go on to the page, and Tab goes in at its first stop and out behind its last one.
`embedded` says which of the two it is if that is not clear from its size. All options are described at `run` in
`js/native.js`.

A page of your own around a whole-window app needs the `viewport` line of `index.html`: without `viewport-fit=cover`
phones do not say what a notch takes, and without `maximum-scale=1` an iPhone zooms in on small fields.

The page may hide the app, or show it scaled (`transform: scale`): it keeps its size and its state. An element holds one
app at a time. `app.close()` takes it away, and `signal` does so even while it loads, which suits parts of a page that
come and go:

```js
const stop = new AbortController()
run('app.wasm', element, { signal: stop.signal }).catch((error) => { if (!stop.signal.aborted) throw error })
return () => stop.abort()
```

The page that `build.sh` writes takes those options from a module of yours, `web/build.sh --module page.js my_app out`:

```js
export default (base) => ({
  functions: { 'user.name': async (id) => (await fetch(`${base}api/users/${id}`)).text() },
  onStart: (app) => addEventListener('storage', () => app.send('changed')),
})
```

`web.call("name", "user.name", id)` calls such a function, and what it returns or throws comes back as a message. Data
for the first picture comes with the page, in `<script type="application/json" id="bn-data">` before the element of the
app or as `data` in the options, and `web.start_data()` has it at once.

## Fingers, keys and fields

All buttons of the mouse, pens and any number of fingers reach the app, and the wheel with Ctrl or two fingers on a touchpad
are a pinch. The browser scrolls lists with a finger. Where a row in one can be dragged, the way that the finger goes first decides
whose it is, and it stays with that: a sheet that a list scrolls in does not come along once the list is at its
end, but with the next finger.

`v.on_scrolling`, `v.on_pull`, `sticky`, `snap` and zoom in a scroll view work as [Scrolling](../docs/guide/scrolling.md) says.
Fields bring the keyboard, the return key and the offers of the browser that `native.Field` asks for. A page has no part in
these: what the browser's own gesture for going back does, the menu over selected text, the keyboard following a finger, and the color
of the keyboard.

What hovers over the app says how many files of which kinds it are; names, sizes and contents come once it is let go.
At most 100 files of one drop are taken, and folders are left out. `v.carry` gives a text or an address to other
programs, but no files.

An editor that draws its text itself and tells it with `Access.text` has that text in the field that it is typed into, so a
screen reader finds text, selection and caret there. On a phone the text stands beside that field.

## Your own JavaScript

What the browser can do and `web` does not offer, an app calls itself:

```blood
extern service Mine {
    fn vibrate(ms: f64) = "my_vibrate"
    fn say(text: [u8]) = "my_say"
}
```

```js
run('app.wasm', element, {
  imports: (app) => ({
    my_vibrate: (ms) => navigator.vibrate(ms),
    my_say: (at, len) => speechSynthesis.speak(new SpeechSynthesisUtterance(app.textAt(at, len))),
  }),
})
```

Its package lists `my_*` under `ffi.symbols`, with `--allow-undefined` for the linker, as `web/checks/package.blood` does.
A `u64` or `i64` is a `BigInt` in JavaScript, and one of 2^63 and more comes in negative (`BigInt.asUintN(64, x)`
puts it right); a `bool` is 1 or 0. Text and bytes come as an address and a length: `textAt`, `bytesAt` and `writeAt` of the app read and write them. An
answer that takes time goes back with `app.send(name, data)`, which `step_with` and `v.post(name)` hear. The other way
round, `cx.post(name, bytes)` and `web.post` reach `onMessage`.

## Browsers

The oldest are Safari 16.4, Chrome and Edge 111, and Firefox 113. An older one says on the page that it is too old.

`web/checks/check.sh` drives two apps in Chromium with real clicks and keys and compares every place on the page with the
core's; `BROWSER=firefox` and `BROWSER=webkit` do the same in Playwright's builds of those. In them input methods,
fingers and notches are left out, as only Chromium lets a script do them. Of the oldest versions only parts of the checks
were run, once and with an older Playwright: they passed in Firefox 113, and stopped or failed in places in Chromium 111
and WebKit 16.4, where the checks themselves use what those lack. Never run so far: Safari itself, keyboards on the
screens of phones, and screen readers.

`web/checks/services` checks what the browser does for an app: its history, a server, files, the clipboard. It was
run in Chromium 159, Firefox 155 and WebKit 26.6. That WebKit lets no page read the clipboard, and that Firefox gives no
pictures back, so both are left out there. The color of the screen, notifications, the number on an icon and the keys
for music are checked against stand-ins, as only a user can work them. How older Safaris write files is checked by
taking the newer way from the browser.

## Content policy

The page that `build.sh` writes has no script and no style in itself. It works under

```text
default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' blob: data:;
connect-src 'self' blob:; base-uri 'none'
```

Add the servers that the app asks to `connect-src`, and those of its pictures to `img-src`. With
`web/build.sh --connect https://api.example.com` the page says so itself, and the browser refuses all other servers.
