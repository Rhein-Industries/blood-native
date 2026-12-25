// Ported from nsh crates/nsh-platform-web/web/nsh.js and web/browser/page.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What the app is as a part of the web: its address, the browser's back and forward, and the head of the
// document. The package `site` (web/site) declares all of it.
//
// An entry of the browser's history stands for what the app shows: an address, how many pages of the app are below
// it (`depth`), and how many dialogs are open over it (`over`). The entries of this app are numbered, and what
// `entries` says of each counts more than what the browser has, which can only be changed for the current one.

import { Ev } from './wire.js'

const utf8 = new TextDecoder()

/** How long the browser may take to go somewhere. It says nothing if there is no such entry any more. */
const TRAVEL = 1000

/** The texts in what the package declares, by its kind: see web/site/address.blood. */
function read(bytes) {
  const all = { 1: [], 2: [] }
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.length)
  for (let at = 0; at < bytes.length;) {
    const kind = bytes[at]
    const end = at + 5 + view.getUint32(at + 1, true)
    const texts = []
    for (at += 5; at < end;) {
      const stop = at + 4 + view.getUint32(at, true)
      texts.push(utf8.decode(bytes.subarray(at + 4, stop)))
      at = stop
    }
    all[kind]?.push(texts)
  }
  return { addresses: all[1], heads: all[2] }
}

/** The folder of the site as an address: `base`, or the folder of the page, or null for a page without an address. */
export function siteBase(base) {
  try { return new URL('.', new URL(base ?? '.', document.baseURI)) } catch { return null }
}

export class Site {
  constructor(host) {
    this.host = host
    this.base = host.base
    // In a frame the history is that of the page around it.
    this.on = (host.options.history ?? (host.full && window.top === window)) && !!this.base
    this.declared = { url: null, depth: 0, replace: false }
    this.ways = { overlays: 0, page: false }
    this.first = { title: document.title, language: document.documentElement.lang }
    this.titles = { head: '', app: '' }
    this.travels = 0
    // Other apps of the same server have entries of their own.
    this.store = `native-history:${this.base?.pathname}`
    if (!this.on) return
    this.restore()
    window.addEventListener('popstate', (e) => this.moved(e), { signal: host.stop.signal })
  }

  // ---- addresses ----

  /** An address of the app as the browser wants it, or null for one of another server. A leading `/` is the folder of the site. */
  resolve(url) {
    try {
      const u = new URL(/^\/(?!\/)/.test(url) ? url.slice(1) || '.' : url, this.base)
      return u.origin === location.origin ? u.href : null
    } catch { return null }
  }

  /** Where the page is, as the app sees it. */
  get here() { return this.within(location.href) }

  within(href) {
    const base = this.base?.href
    if (!base) return '/'
    const rest = href.startsWith(base) ? href.slice(base.length) : `${href}/` === base ? '' : new URL(href).pathname.slice(1) + new URL(href).search + new URL(href).hash
    return `/${rest.replace(/^index\.html(?=$|[?#])/, '')}`
  }

  /** Takes in what the app declares now. */
  declare(bytes) {
    const { addresses, heads } = read(bytes)
    this.setHead(heads)
    const last = addresses.at(-1)
    const url = last ? this.resolve(last[0]) : null
    if (last && !url) console.warn(`native: ${last[0]} is no address of this site`)
    this.declared = { url, depth: url ? Number(last[1]) || 0 : 0, replace: !!last?.[2] }
    this.later()
  }

  setWays(overlays, page) {
    this.ways = { overlays, page }
    this.later()
  }

  /** How many entries lie over that of the page. Without addresses the way back of a page has one, too. */
  get over() { return this.ways.overlays + (this.ways.page && this.declared.url === null ? 1 : 0) }

  /** Once the app has said everything about this moment. */
  later() {
    if (!this.on || this.due) return
    this.due = true
    queueMicrotask(() => { this.due = false; this.sync() })
  }

  // ---- entries ----

  restore() {
    const mark = history.state?.bn
    let kept = null
    try { kept = JSON.parse(sessionStorage.getItem(this.store)) } catch { /* Forbidden, or not ours. */ }
    // The page was loaded again, or the user came back from another site.
    if (mark && kept?.id === mark.id && kept.entries[mark.i]) {
      this.id = kept.id
      this.entries = kept.entries
      this.index = mark.i
      this.entries[mark.i].url = location.href
    } else {
      this.id = Math.random().toString(36).slice(2)
      this.entries = [{ url: location.href, depth: 0, over: 0 }]
      this.index = 0
    }
  }

  get now() { return this.entries[this.index] }

  /** Has the browser do `what`, 'pushState' or 'replaceState', for the entry with the number `i`. */
  write(what, i) {
    try {
      history[what]({ ...(what === 'replaceState' ? history.state : null), bn: { id: this.id, i } }, '', this.entries[i].url)
      this.index = i
    } catch (error) {
      // Some allow only so many in half a minute.
      console.warn(`native: ${error.message}`)
      return false
    }
    try { sessionStorage.setItem(this.store, JSON.stringify({ id: this.id, entries: this.entries })) } catch { /* It only matters after a reload. */ }
    return true
  }

  push(entry) {
    const gone = this.entries.splice(this.index + 1)
    this.entries.push(entry)
    if (this.write('pushState', this.index + 1)) return
    this.entries.splice(this.index + 1, 1, ...gone)
  }

  replace(entry) {
    this.entries[this.index] = entry
    this.write('replaceState', this.index)
  }

  /** Goes to the entry `i`, which the browser does later. */
  travel(i) {
    if (i === this.index) { this.land(i); return }
    this.travels = setTimeout(() => {
      // That entry is no more: this one takes its part.
      this.travels = 0
      this.entries.splice(i, this.index - i)
      this.land(Math.min(i, this.entries.length - 1))
    }, TRAVEL)
    history.go(i - this.index)
  }

  /** The browser is at the entry `i` now, which may have to say something else than it did. */
  land(i) {
    clearTimeout(this.travels)
    this.travels = 0
    this.index = i
    if (this.now.url !== location.href || history.state?.bn?.i !== i) this.write('replaceState', i)
    this.showTitle()
    this.sync()
  }

  /** Makes the browser's entries say what the app shows. */
  sync() {
    if (!this.on || this.travels || this.moving || this.host.closed) return
    const { depth, replace } = this.declared
    const { over, now } = this
    const url = this.declared.url ?? now.url
    // An app starts where the page is, whatever it calls that.
    const start = !this.started
    this.started = true
    // An entry without a number could not be told from one that the user wrote.
    if (start && !history.state?.bn) this.write('replaceState', this.index)
    if (url !== now.url || depth !== now.depth) {
      const page = { url, depth, over: 0 }
      if (start || (replace && depth === now.depth)) {
        // The entries of the dialogs over it are at the same address.
        for (let i = this.index; i >= 0; i--) {
          this.entries[i] = { ...this.entries[i], url, depth }
          if (!this.entries[i].over) break
        }
        this.write('replaceState', this.index)
      } else if (depth >= now.depth) {
        // From a dialog that goes with this: its entry becomes that of the page.
        if (now.over > 1) return this.travel(this.index - now.over + 1)
        if (now.over) this.replace(page)
        else this.push(page)
      } else {
        // Back to the last entry of that depth, or to where it would be.
        let to = this.index
        while (to >= 0 && (this.entries[to].depth > depth || this.entries[to].over)) to--
        if (to < 0 || this.entries[to].depth < depth) to++
        this.entries[to] = page
        return this.travel(to)
      }
    }
    for (let i = this.now.over + 1; i <= over; i++) this.push({ url, depth, over: i })
    if (over < this.now.over) {
      const to = this.index - this.now.over + over
      if (this.entries[to]?.over === over) return this.travel(to)
      this.replace({ url, depth, over })
    }
    this.showTitle()
  }

  /** The browser went to another entry. */
  moved(e) {
    const mark = e.state?.bn
    const known = mark?.id === this.id
    if (this.travels) {
      if (known && this.entries[mark.i]) this.land(mark.i)
      return
    }
    const from = this.index
    let reason = 'address'
    if (known) {
      if (mark.i === from) return
      reason = mark.i < from ? 'back' : 'forward'
      this.index = mark.i
      this.entries[mark.i] ??= { url: location.href, depth: this.declared.depth, over: 0 }
      // The app may have changed its address while the browser was at another entry.
      if (this.now.url !== location.href) this.write('replaceState', mark.i)
    } else {
      // The user wrote another address, or followed a link to a place on this page.
      this.entries.splice(from + 1, Infinity, { url: location.href, depth: this.declared.depth, over: 0 })
      this.write('replaceState', from + 1)
    }
    const to = this.now
    const page = () => `${this.declared.url} ${this.declared.depth}`
    const [before, over] = [page(), this.over]
    let blocked = false
    this.moving = true
    if (reason === 'back') {
      // One step for each dialog and page that lies between, as if the user had gone back so many times.
      while (!blocked && (this.over > to.over || (this.declared.depth > to.depth && this.ways.page))) {
        const last = [this.declared.depth, this.over]
        this.host.post({ kind: Ev.BACK, code: 3, a: 1 })
        // An app may ask first whether it should, or do something else with it.
        blocked = this.host.closed || this.declared.depth > last[0] || (this.declared.depth === last[0] && this.over >= last[1])
      }
    }
    if (!blocked && (this.declared.url ?? this.entries[from]?.url) !== to.url) this.host.page.send('site', `${reason}\n${this.within(to.url)}`)
    this.moving = false
    if (this.host.closed) return
    const stays = page() === before && (blocked || (this.declared.url !== null && this.declared.url !== to.url) || (this.over === over && over !== to.over))
    if (!stays) { this.sync(); return }
    // The app does not go there, so the browser comes back to it.
    if (reason !== 'address') { this.travel(from); return }
    this.replace({ url: this.declared.url ?? to.url, depth: this.declared.depth, over: 0 })
    this.sync()
  }

  // ---- the head ----

  setTitle(text) {
    this.titles.app = text
    if (this.on) this.later()
    else this.showTitle()
  }

  /** A browser remembers the title that a page had when it left an entry, so this comes after the entry. */
  showTitle() {
    const title = this.titles.head || this.titles.app || this.first.title
    if (title === (this.title ?? this.first.title)) return
    this.title = title
    if (this.host.options.onTitle) this.host.options.onTitle(title)
    else document.title = title
  }

  /** `heads` are the parts of each `site.Head`, of which later ones win for what they set. */
  setHead(heads) {
    const said = JSON.stringify(heads)
    if (said === (this.said ?? '[]')) return
    this.said = said
    const [title, description, canonical, language, image, data] = [0, 1, 2, 3, 4, 5].map((i) => heads.findLast((h) => h[i])?.[i] ?? '')
    const more = new Map()
    for (const h of heads) {
      const own = new Map()
      for (let i = 6; i + 2 < h.length; i += 3) {
        const key = `${h[i]}\n${h[i + 1]}`
        own.set(key, [...(own.get(key) ?? []), h.slice(i, i + 3)])
      }
      for (const [key, all] of own) more.set(key, all)
    }
    // Those that a server wrote for the first picture are marked in the same way, but with no name of an app.
    for (const el of document.head.querySelectorAll('[data-bn-head]')) if (['', this.host.name].includes(el.dataset.bnHead)) el.remove()
    const add = (tag, attributes, text = '') => {
      const el = document.createElement(tag)
      for (const [name, value] of Object.entries(attributes)) el.setAttribute(name, value)
      el.setAttribute('data-bn-head', this.host.name)
      el.textContent = text
      document.head.append(el)
    }
    const own = (property, content) => { if (content && !more.has(`\n${property}`)) add('meta', { property, content }) }
    if (description) add('meta', { name: 'description', content: description })
    if (canonical) add('link', { rel: 'canonical', href: this.asset(canonical) })
    own('og:title', title)
    own('og:description', description)
    own('og:image', image && this.asset(image))
    for (const [name, property, content] of [...more.values()].flat()) add('meta', property ? { property, content } : { name, content })
    if (data) add('script', { type: 'application/ld+json' }, data)
    document.documentElement.lang = language || this.first.language
    this.titles.head = title
    if (!this.on) this.showTitle()
  }

  asset(url) { try { return new URL(/^\/(?!\/)/.test(url) ? url.slice(1) || '.' : url, this.base).href } catch { return url } }

  /** The page says what it said before the app. */
  close() {
    clearTimeout(this.travels)
    this.titles.app = ''
    this.setHead([])
    this.showTitle()
  }
}
