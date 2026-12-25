// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What the page does for an app besides showing it: it keeps values, passes messages on, and has the browser do
// what the app asks for (see web/page.blood, and `asks` in services.js).

import { Ev } from './wire.js'
import { boxOf, selected } from './select.js'
import { Disk } from './disk.js'
import { Sockets } from './request.js'
import { LARGEST, asks, tells, plain, readFiles } from './services.js'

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

export class Page {
  constructor(host) {
    this.host = host
    // All pages of a server share one store, so apps in different folders are kept apart.
    const name = host.options.id ?? host.base?.pathname ?? '/'
    this.prefix = `native:${name}:`
    this.disk = new Disk(name)
    this.running = new Set()
    this.sockets = new Sockets(host, (from, body, head) => this.send(from, body, 0, { head }))
    this.notices = new Map()
    const { data } = host.options
    this.data = data == null ? null : plain(data)
    this.stop = new AbortController()
    window.addEventListener('storage', (e) => {
      if (e.storageArea !== stored((s) => s)) return
      if (e.key === null) this.send('web.saved')
      else if (e.key.startsWith(this.prefix)) this.send('web.saved', e.key.slice(this.prefix.length))
    }, { signal: this.stop.signal })
    document.addEventListener('paste', (e) => this.pasted(e), { signal: this.stop.signal, capture: true })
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
      bn_ask: (what, wn, name, nn, args, an, data, dn) => this.ask(text(what, wn), text(name, nn), unpack(bytes(args, an)), bytes(data, dn).slice()),
      bn_tell: (what, wn, args, an, data, dn, out, cap) => answer(tells[text(what, wn)](this, unpack(bytes(args, an)), bytes(data, dn)), out, cap),
      bn_time: (what, at) => (what === 0 ? performance.now() : what === 1 ? Date.now() : -new Date(at).getTimezoneOffset() || 0),
      bn_site: (at, len) => host.site.declare(bytes(at, len).slice()),
      bn_ways: (overlays, page, asked) => { host.site.setWays(overlays >>> 0, page !== 0); host.askToLeave(asked !== 0) },
      bn_may_end: (may) => { host.mayEnd = may !== 0 },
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

  /** Starts what the app asks for. Copies all that it gives, as that is the app's again when this returns. */
  ask(what, name, args, bytes) {
    const ticket = {
      name,
      stop: new AbortController(),
      answer: (status, body, head, stage = 0, done = 0, total = 0) => {
        if (!this.running.has(ticket)) return
        if (!stage) this.running.delete(ticket)
        if ((body?.byteLength ?? body?.length) > LARGEST) [status, body, head] = [0, 'the answer is too large for an app: more than 512 MB', []]
        if (name) this.send(name, body, status, { head, stage, done, total })
      },
    }
    this.running.add(ticket)
    const failed = (error) => {
      // A function of the page may throw anything.
      const why = error?.message || String(error)
      if (name) ticket.answer(0, why)
      else console.warn(`native: ${why}`)
    }
    // At once, as browsers allow some of it only while a press is being worked on.
    try {
      const done = asks[what](this, ticket, args, bytes)
      if (done) done.catch(failed).finally(() => this.running.delete(ticket))
      else this.running.delete(ticket)
    } catch (error) { failed(error) }
  }

  /** Ends whatever was asked with this name. */
  cancel(name) { for (const t of this.running) if (t.name === name) this.end(t) }

  end(t) {
    this.running.delete(t)
    t.stop.abort()
  }

  /** The user pasted something. A field that asked for it is told, and an app that watches, whatever takes the text. */
  async pasted(e) {
    const { host } = this
    const inside = host.root.contains(e.target)
    const field = inside && e.clipboardData && host.views.of(e.target)
    if (field?.typed?.pastes) {
      const { held, most } = field.typed
      // Files first, as the core takes none behind a text: whoever wrote that could make one up in it.
      const plain = (text) => text.replace(/[\x1e\x1f]/g, '')
      const all = [...e.clipboardData.files].map((f) => `f${[plain(f.name), '', f.type, f.size, host.keepFile(f), f.size > most ? 'b' : ''].join('\x1f')}`)
      for (const [mark, type] of [['t', 'text/plain'], ['h', 'text/html']]) {
        const text = e.clipboardData.getData(type)
        if (text) all.push(mark + plain(text))
      }
      host.post({ kind: Ev.PASTED, id: field.id, text: all.join('\x1e') })
      if (held) { e.preventDefault(); e.stopImmediatePropagation() }
    }
    if (!this.pastes || !e.clipboardData || (!inside && !(host.full && e.target === document.body))) return
    const { held, most } = this.pastes
    const view = inside ? host.views.of(e.target) : null
    const [text, html] = ['text/plain', 'text/html'].map((type) => e.clipboardData.getData(type))
    // Only good while the event lasts.
    const files = [...e.clipboardData.files]
    if (held && !host.input.pasting) { e.preventDefault(); e.stopImmediatePropagation() }
    const { head, body } = await readFiles(host, files, most)
    this.send('web.pasted', body, 0, { head: ['clip', text, html, String(view && (view.field || view.typing) ? view.id : 0), ...head] })
  }

  /** Hands the app a message, which it gets as a `web.Message`: `data` is text, bytes or nothing, and `head` a list of texts. */
  send(name, data, status = 0, { head = [], stage = 0, done = 0, total = 0 } = {}) {
    this.host.post({ kind: Ev.MESSAGE, text: name, body: bytesOf(data), head: head.length ? pack(head) : null, code: status, a: stage, b: done, c: total })
  }

  close() {
    this.stop.abort()
    cancelAnimationFrame(this.looking)
    for (const t of this.running) if (!t.lasts) this.end(t)
    this.sockets.close()
    this.disk.close()
    for (const n of this.notices.values()) n.close()
    if (this.plays) asks.media(this, null, ['', '', '', '', 'stopped'])
  }
}
