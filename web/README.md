# Native apps in the browser

`web` runs an app of `native` as WebAssembly, with real elements: text is text, fields are the browser's fields,
headings, lists, paragraphs and navigation are the HTML elements for them, and everything else says in ARIA what
it is. The layout, the order of Tab, shortcuts and overlays are the same core as on the desktop.

```sh
web/build.sh my_app out     # out/ is a folder for any web server
```

`host.blood` says what the package of such an app looks like. `page.blood` has what the page does for it: keeping
values, asking servers, talking to scripts, and the text the user has selected.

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

Its package lists `my_*` under `ffi.symbols`, with `--allow-undefined` for the linker, as `checks/package.blood` does.
A `u64` or `i64` is a `BigInt` in JavaScript, and one of 2^63 and more comes in negative (`BigInt.asUintN(64, x)`
puts it right); a `bool` is 1 or 0. Text and bytes come as an address and a length: `textAt`, `bytesAt` and `writeAt` of the app read and write them. An
answer that takes time goes back with `app.send(name, data)`, which `step_with` and `v.post(name)` hear. The other way
round, `cx.post(name, bytes)` and `web.post` reach `onMessage`.

## Browsers

The oldest are Safari 16.4, Chrome and Edge 111, and Firefox 113. An older one says on the page that it is too old.

`web/checks/check.sh` drives an app in Chromium with real clicks and keys and compares every place on the page with the
core's; `BROWSER=firefox` and `BROWSER=webkit` do the same in Playwright's builds of those. In them input methods,
swipes and notches are left out, as only Chromium lets a script do them. Of the oldest versions only parts of the checks
were run, once and with an older Playwright: they passed in Firefox 113, and stopped or failed in places in Chromium 111
and WebKit 16.4, where the checks themselves use what those lack. Never run so far: Safari itself, keyboards on the
screens of phones, and screen readers.

## Content policy

The page that `build.sh` writes has no script and no style in itself. It works under

```text
default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' blob: data:;
connect-src 'self' blob:; base-uri 'none'
```

Add the servers that the app asks to `connect-src`, and those of its pictures to `img-src`.
