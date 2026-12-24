// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What the page does for an app besides showing it: it keeps values, asks servers and passes
// messages on (see web/page.blood).

import { Ev } from './wire.js'
import { boxOf, selected } from './select.js'

const toUtf8 = new TextEncoder()
const utf8 = new TextDecoder('utf-8', { ignoreBOM: true })

const bytesOf = (data) => {
  if (data == null) return new Uint8Array()
  if (typeof data === 'string') return toUtf8.encode(data)
  return ArrayBuffer.isView(data) ? new Uint8Array(data.buffer, data.byteOffset, data.byteLength) : new Uint8Array(data)
}

/** `parts`, each behind its length in four bytes. */
function pack(parts) {
  const all = parts.map((p) => toUtf8.encode(p))
  const out = new Uint8Array(all.reduce((n, p) => n + 4 + p.length, 0))
  const view = new DataView(out.buffer)
  let at = 0
  for (const p of all) {
    view.setUint32(at, p.length, true)
    out.set(p, at + 4)
    at += 4 + p.length
  }
  return out
}

function unpack(bytes) {
  const out = []
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.length)
  for (let at = 0; at < bytes.length;) {
    const end = at + 4 + view.getUint32(at, true)
    out.push(utf8.decode(bytes.subarray(at + 4, end)))
    at = end
  }
  return out
}

/** Runs `f` on the browser's store, or gives `otherwise` where that is forbidden or full. */
function stored(f, otherwise) {
  try {
    return f(localStorage)
  } catch (error) {
    console.warn(`native: ${error.message}`)
    return otherwise
  }
}

/** The folder of the page, or `/` for a page without an address. */
function folder() {
  try { return new URL('.', document.baseURI).pathname } catch { return '/' }
}

export class Page {
  constructor(host) {
    this.host = host
    // All pages of a server share one store, so apps in different folders are kept apart.
    this.prefix = `native:${host.options.id ?? folder()}:`
    this.running = new Set()
    this.stop = new AbortController()
    window.addEventListener('storage', (e) => {
      if (e.storageArea !== stored((s) => s)) return
      if (e.key === null) this.send('web.saved')
      else if (e.key.startsWith(this.prefix)) this.send('web.saved', e.key.slice(this.prefix.length))
    }, { signal: this.stop.signal })
  }

  /** The functions that `Page` in web/page.blood names. */
  get imports() {
    const { host } = this
    const bytes = (at, len) => new Uint8Array(host.exports.memory.buffer, at >>> 0, len >>> 0)
    const text = (at, len) => utf8.decode(bytes(at, len))
    const answer = (found, out, cap) => {
      if (found === null) return -1n
      const all = bytesOf(found)
      if (all.length <= cap >>> 0) bytes(out, all.length).set(all)
      return BigInt(all.length)
    }
    return {
      bn_saved: (key, n, out, cap) => answer(stored((s) => s.getItem(this.prefix + text(key, n)), null), out, cap),
      bn_saved_keys: (out, cap) => answer(pack(stored((s) => Object.keys(s), []).filter((k) => k.startsWith(this.prefix)).map((k) => k.slice(this.prefix.length))), out, cap),
      bn_save: (key, n, value, len) => stored((s) => { s.setItem(this.prefix + text(key, n), text(value, len)); return 1 }, 0),
      bn_erase: (key, n) => stored((s) => s.removeItem(this.prefix + text(key, n))),
      bn_request: (name, nn, method, mn, url, un, headers, hn, body, bn) => {
        const list = unpack(bytes(headers, hn))
        const pairs = []
        for (let i = 0; i + 1 < list.length; i += 2) pairs.push([list[i], list[i + 1]])
        // Copied, as the bytes are the app's again when this returns.
        this.request(text(name, nn), text(method, mn), text(url, un), pairs, bn >>> 0 ? bytes(body, bn).slice() : undefined)
      },
      bn_cancel: (name, n) => {
        const gone = text(name, n)
        for (const r of this.running) if (r.name === gone) this.end(r)
      },
      bn_focus_link: (id, from, back) => (host.input.focusLink(BigInt.asUintN(64, id), from >>> 0, back !== 0) ? 1 : 0),
      bn_leave: (back) => host.input.leave(back !== 0),
      bn_watch_selection: (on) => { this.watching = on !== 0 },
      bn_selection: (out, cap) => answer(this.selection() && pack(this.selection()), out, cap),
      bn_post: (name, n, body, len) => {
        const [what, data] = [text(name, n), bytes(body, len).slice()]
        // Once the app is done with its step, so that the page can answer.
        queueMicrotask(() => host.options.onMessage?.(what, utf8.decode(data), data))
      },
    }
  }

  /** The text the user has selected in the app and the box around it, as web/page.blood reads them, or null. */
  selection() {
    const { stage } = this.host.views
    const s = selected(stage)
    return s && [s.text, boxOf(stage, s.found, this.host.scale()).map((x) => Math.round(x * 100) / 100).join(' ')]
  }

  /** Tells an app that wants to know of it that something else is selected now, once for each frame. */
  selectionChanged() {
    if (!this.watching || this.looking) return
    this.looking = requestAnimationFrame(() => {
      this.looking = 0
      const now = this.selection()?.join('\n') ?? ''
      if (now === (this.told ?? '')) return
      this.told = now
      this.send('web.selected')
    })
  }

  async request(name, method, url, headers, body) {
    const r = { name, stop: new AbortController() }
    this.running.add(r)
    let status = 0
    let data
    try {
      const answer = await fetch(url, { method, headers, body, signal: r.stop.signal })
      data = await answer.arrayBuffer()
      status = answer.status
    } catch (error) {
      data = error.message
    }
    if (!this.running.delete(r)) return
    this.send(name, data, status)
  }

  end(r) {
    this.running.delete(r)
    r.stop.abort()
  }

  /** Hands the app a message, which it gets as a `web.Message`. */
  send(name, data, status = 0) {
    this.host.post({ kind: Ev.MESSAGE, text: name, body: bytesOf(data), code: status })
  }

  close() {
    this.stop.abort()
    cancelAnimationFrame(this.looking)
    for (const r of this.running) this.end(r)
  }
}
