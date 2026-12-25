// Runs an app of `web` (web/host.blood) in an element of a page:
//
//     import { run } from './native.js'
//     await run('app.wasm', document.getElementById('app'))
//
// Needs Safari 16.4, Chrome or Edge 111, or Firefox 113 and newer ones.

import { Env, Ev, Phase, encodeEvent } from './wire.js'
import { Images } from './images.js'
import { Measurer } from './measure.js'
import { Views } from './view.js'
import { Input } from './input.js'
import { Page } from './page.js'
import { Site, siteBase } from './site.js'
import { device, facts } from './around.js'
import { addSheet } from './sheet.js'
import { Notice } from './notice.js'

/** Only the last of these matters while the app has not looked yet. */
function replaces(a, b) {
  if (a.kind !== b.kind || a.id !== b.id) return false
  if (a.kind === Ev.POINTER) return a.code === b.code && a.d === b.d && ((a.code & 0xff) === Phase.MOVE || (a.code & 0xff) === Phase.HOVER)
  if (a.kind === Ev.SCROLLING) return a.code === b.code
  return a.kind === Ev.SCROLL || a.kind === Ev.ZOOMED || a.kind === Ev.OFFER || a.kind === Ev.CARET || a.kind === Ev.ENV || a.kind === Ev.FRAME || a.kind === Ev.TEXT || a.kind === Ev.NUMBER
}

// What Blood calls its traps, from 1 on.
const TRAPS = [
  'integer_overflow', 'division_by_zero', 'shift_out_of_bounds', 'bounds_check', 'requires_violation', 'ensures_violation',
  'arena_out_of_memory', 'step_budget_exceeded', 'assertion_failed', 'utf8_boundary', 'heap_budget_exceeded', 'callback_off_thread',
  'host_memory_limit', 'host_depth_limit', 'buffer_copy_budget_exceeded', 'host_step_limit', 'empty_read', 'use_after_free', 'double_free',
  'change_under_view', 'deadlock',
]

/** The error for a trap, with what the app left behind about it. */
function trapped(exports, error) {
  const at = exports?.__blood_last_trap_ptr?.() >>> 0
  if (!at) return error
  const [kind, expr, fn, len] = new Uint32Array(exports.memory.buffer, at, 4)
  if (!kind) return error
  // A release build knows its functions by number only.
  const name = len ? new TextDecoder().decode(new Uint8Array(exports.memory.buffer, fn, len)) : `function #${fn}`
  return new Error(`the app stopped: ${TRAPS[kind - 1] ?? `trap ${kind}`} in ${name}, expression ${expr}`, { cause: error })
}

const LONGEST = 2 ** 31 - 1

/** The elements in which an app runs or loads, each with a mark of that run. */
const taken = new WeakMap()

/** Throws in a browser that lacks what everything here needs, instead of leaving the page empty. */
function checkBrowser() {
  let old = !CSS.supports('color', 'color-mix(in srgb, red 50%, blue)')
  try { new CSSStyleSheet() } catch { old = true }
  if (old) throw new Error('This browser is too old. The app needs Safari 16.4, Chrome or Edge 111, Firefox 113 or a newer one.')
}

/** How many apps this page has had, for names that differ. */
let apps = 0

export class App {
  /** Use `run`. */
  constructor(root, options) {
    this.root = root
    this.options = options
    this.started = performance.now()
    this.queue = []
    this.busy = false
    this.held = 0
    this.timer = 0
    this.frame = 0
    this.files = new Map()
    /** Goes up when sizes measured before no longer hold. */
    this.changes = 0
    this.keyboard = 0
    this.touch = false
    this.env = { still: false, rtl: false }
    this.name = `bn${++apps}`
    this.notice = new Notice(root, options.words)
    /** The app is the whole page, which then neither scrolls nor zooms by itself. */
    this.full = !(options.embedded ?? !fills(root))
    this.stop = new AbortController()
    root.classList.add('bn-root')
    root.classList.toggle('bn-full', this.full)
    if (this.full) document.documentElement.classList.add('bn-page')
    addSheet(root)
    this.base = siteBase(options.base)
    this.images = new Images(() => this.resized(), (uri) => this.resolve(uri))
    this.views = new Views(this)
    // Tab comes in here from the page around the app, and goes out here, see `Input.leave`.
    this.guards = [0, 1].map(() => {
      const el = document.createElement('span')
      el.className = 'bn-guard'
      el.tabIndex = 0
      el.setAttribute('aria-hidden', 'true')
      return el
    })
    // Outside of the stage, as a dialog keeps readers out of what is behind it.
    this.sayings = ['polite', 'assertive'].map((when) => {
      const el = document.createElement('div')
      el.className = 'bn-said'
      el.setAttribute('aria-live', when)
      return el
    })
    root.replaceChildren(this.guards[0], this.views.stage, this.guards[1], ...this.sayings)
    this.measurer = new Measurer(root, this.images, () => this.fontCame())
    this.input = new Input(this)
    this.site = new Site(this)
    this.page = new Page(this)
    /** What the app runs on stays the same while it runs, whatever becomes of its window. */
    this.device = options.device ?? device()
  }

  /** An address that the app gives, from the folder of the site and not from wherever the page is by now. */
  resolve(url) {
    if (/^[a-z][a-z0-9+.-]*:/i.test(url) || !this.base) return url
    try { return new URL(url, this.base).href } catch { return url }
  }

  /** How many pixels of the page a point of the app takes, where the page shows it scaled. */
  scale() {
    this.measurer.factor = 0
    return this.measurer.scale() || 1
  }

  /** What the app calls: `Page` in web/page.blood, and what the page brings along itself. */
  get imports() {
    const own = this.options.imports
    const theirs = (typeof own === 'function' ? own(this) : own) ?? {}
    for (const name of Object.keys(theirs)) if (name.startsWith('bn_')) throw new Error(`native: imports may not be named ${name}, as names from bn_ on are taken`)
    return { ...theirs, ...this.calls }
  }

  // For the functions of the page: Blood hands over text and bytes as an address and a length.

  /** The text at `at` in the app's memory. */
  textAt(at, len) { return new TextDecoder('utf-8', { ignoreBOM: true }).decode(this.bytesAt(at, len)) }

  /** The bytes at `at` themselves, which are the app's again when the function returns. */
  bytesAt(at, len) { return new Uint8Array(this.exports.memory.buffer, at >>> 0, len >>> 0) }

  /** Writes text or bytes to the `cap` bytes at `at`, or nothing if that is more. Returns how many there are. */
  writeAt(at, cap, data) {
    const bytes = typeof data === 'string' ? new TextEncoder().encode(data) : data
    if (bytes.length <= cap >>> 0) this.bytesAt(at, bytes.length).set(bytes)
    return bytes.length
  }

  get calls() {
    const guard = (f) => (...a) => { try { return f(...a) } catch (error) { this.failure ??= error; throw error } }
    return {
      bn_apply: guard((at, len) => {
        this.drawn = true
        this.views.apply(this.exports.memory.buffer, at >>> 0, len >>> 0)
      }),
      bn_measure: guard((kind, at, len, w, h, room, out, cap) => {
        const { buffer } = this.exports.memory
        const size = new Float64Array(3)
        this.measurer.size(kind, buffer, at >>> 0, len >>> 0, w, h, room, size)
        // Copied last, as nothing before this may make the memory grow under the view.
        new Float64Array(buffer, out >>> 0, Math.min(3, cap >>> 0)).set(size)
      }),
      bn_settle: (wait, used, frame, quit) => {
        this.wait = wait
        this.used = used !== 0
        this.over = quit !== 0
        this.again = quit === 2
        if (frame !== 0) this.wantFrame()
      },
      ...this.page.imports,
      // As in C: random bytes for an app that asks `std.sys.Random`, up to 256 at once.
      getentropy: (at, len) => {
        if (len >>> 0 > 256) return -1
        crypto.getRandomValues(this.bytesAt(at, len))
        return 0
      },
    }
  }

  start(exports) {
    this.exports = exports
    try {
      exports.__wasm_call_ctors?.()
      // What it asks for already may be answered at once, and has to wait until there is an app to hear it.
      this.busy = true
      this.handle = exports.bn_start()
      this.busy = false
    } catch (error) {
      this.close()
      throw trapped(exports, error)
    }
    this.notice.close()
    this.input.start()
    this.watchPage()
    this.tellLocale()
    this.tellFacts()
    this.tellEnv()
  }

  // ---- events ----

  /** Hands an event to the app, now or after the one it is working on. `done(drawn, used)` hears whether it changed the views and whether a key was used. */
  post(event, done) {
    if (this.closed) return
    event.view = event.id && this.views.find(event.id)
    const last = this.queue.at(-1)
    if (last && !done && !last.done && replaces(last.event, event)) last.event = event
    else this.queue.push({ event, done })
    this.pump()
  }

  /** Lets `f` post several events before the app sees the first, so that they are all of one moment. */
  batch(f) {
    this.held++
    try { f() } finally { this.held-- }
    this.pump()
  }

  pump() {
    if (this.busy || this.held || this.closed || !this.exports) return
    this.busy = true
    try {
      while (this.queue.length && !this.over && !this.closed) {
        const { event, done } = this.queue.shift()
        // Another view may have got the number of one that went meanwhile.
        if (event.view?.gone) continue
        this.step(event)
        done?.(this.drawn, this.used)
      }
    } catch (error) {
      this.fail(this.failure ?? trapped(this.exports, error))
      return
    } finally {
      this.busy = false
    }
    this.measurer.rest()
    // The page may have closed it, in a function that it called.
    if (this.closed) return
    // The page ends with it anyway, or comes back whole.
    if (this.over && !this.gone) {
      this.close()
      // Starting again is loading the page again, with all that is new on the server.
      if (this.again) location.reload()
      else this.options.onQuit?.()
      return
    }
    if (this.gone) return
    clearTimeout(this.timer)
    if (this.wait >= 0) this.timer = setTimeout(() => this.post({ kind: Ev.IDLE }), Math.min(Math.ceil(this.wait), LONGEST))
  }

  step(event) {
    const { exports } = this
    const now = performance.now() - this.started
    const bytes = encodeEvent(event, now)
    const at = exports.blood_alloc(bytes.length, 16) >>> 0
    if (!at) throw new Error('the app is out of memory')
    new Uint8Array(exports.memory.buffer, at, bytes.length).set(bytes)
    this.drawn = false
    this.used = false
    exports.bn_step(this.handle, at, bytes.length, now)
    exports.blood_free(at, bytes.length)
  }

  wantFrame() {
    this.frame ||= requestAnimationFrame(() => {
      this.frame = 0
      this.post({ kind: Ev.FRAME })
    })
  }

  /** Has the browser ask the user before the page goes, unless the app says that it may end. Only while the app wants that, as such a page is not kept for the way back. */
  askToLeave(on) {
    if (on === !!this.leaving) return
    this.leaving?.abort()
    this.leaving = on ? new AbortController() : null
    if (!on) return
    window.addEventListener('beforeunload', (e) => {
      // An app that cannot be asked, as it is in the middle of something, has not said that it may.
      this.mayEnd = false
      this.post({ kind: Ev.LEAVING })
      if (this.mayEnd) return
      e.preventDefault()
      // What browsers want that do not know the line above.
      e.returnValue = ''
    }, { signal: this.leaving.signal })
  }

  fail(error) {
    this.close(true)
    if (this.options.notices !== false) this.notice.failed(error, this.views.byId.size > 0)
    if (this.options.onError) this.options.onError(error)
    else console.error(error)
  }

  /** Ends the app. Its elements go away unless `keep` is set. */
  close(keep = false) {
    if (this.closed) {
      // What is left of an app that failed, unless another one took its place.
      if (this.kept && !keep && !taken.has(this.root)) this.clear()
      return
    }
    this.closed = true
    taken.delete(this.root)
    this.input.close()
    this.askToLeave(false)
    this.site.close()
    this.page.close()
    this.stop.abort()
    this.sizes?.disconnect()
    this.sides?.disconnect()
    clearTimeout(this.timer)
    cancelAnimationFrame(this.frame)
    cancelAnimationFrame(this.look)
    for (const url of this.files.keys()) URL.revokeObjectURL(url)
    if (this.full) document.documentElement.classList.remove('bn-page')
    this.kept = keep
    if (keep) this.views.stage.inert = true
    else this.clear()
  }

  clear() {
    this.kept = false
    this.root.replaceChildren()
    this.root.classList.remove('bn-root', 'bn-full', 'bn-choose', 'bn-light', 'bn-dark')
    for (const name of ['--bn-dir', '--bn-start', '--bn-end', '--bn-pixel']) this.root.style.removeProperty(name)
    if (this.outer) for (const [name, value] of Object.entries(this.outer)) { if (value) this.root[name] = value; else this.root.removeAttribute(name) }
    this.outer = null
  }

  // ---- surroundings ----

  watchPage() {
    const signal = this.stop.signal
    const tell = () => this.tellEnv()
    this.sizes = new ResizeObserver(tell)
    this.sizes.observe(this.root)
    this.media = ['(prefers-color-scheme: dark)', '(prefers-reduced-motion: reduce)', '(prefers-contrast: more)', '(pointer: coarse)'].map((q) => matchMedia(q))
    for (const m of this.media) m.addEventListener('change', tell, { signal })
    window.addEventListener('focus', tell, { signal })
    window.addEventListener('blur', tell, { signal })
    document.addEventListener('visibilitychange', () => { tell(); this.tellFacts() }, { signal })
    for (const name of ['online', 'offline']) window.addEventListener(name, () => this.tellFacts(), { signal })
    navigator.connection?.addEventListener?.('change', () => this.tellFacts(), { signal })
    window.addEventListener('focus', () => this.tellFacts(), { signal })
    // The browser may keep the page as it is for the way back, or stop it to save power. Otherwise it is over.
    window.addEventListener('pagehide', (e) => {
      if (e.persisted) { this.rest(true); return }
      this.post({ kind: Ev.GONE })
      this.gone = true
    }, { signal })
    window.addEventListener('pageshow', (e) => { if (e.persisted) this.rest(false) }, { signal })
    document.addEventListener('freeze', () => this.rest(true), { signal })
    document.addEventListener('resume', () => this.rest(false), { signal })
    document.addEventListener('fullscreenchange', tell, { signal })
    window.addEventListener('languagechange', () => { this.tellLocale(); this.tellFacts(); this.tellEnv() }, { signal })
    // A keyboard on screen covers part of the page without changing its size.
    window.visualViewport?.addEventListener('resize', tell, { signal })
    window.visualViewport?.addEventListener('scroll', () => { if (this.insets() !== this.inset) tell() }, { signal })
    this.sides = new MutationObserver(tell)
    this.sides.observe(document.documentElement, { attributes: true, attributeFilter: ['dir'] })
    document.fonts?.addEventListener('loadingdone', () => this.fontCame(), { signal })
    const density = () => {
      matchMedia(`(resolution: ${window.devicePixelRatio}dppx)`).addEventListener('change', () => { this.measurer.forget(); tell(); this.views.redraw(); density() }, { signal, once: true })
    }
    density()
  }

  /** Keeps the app 'light' or 'dark'. Without a name it follows the system. */
  setTheme(name) {
    this.root.classList.toggle('bn-light', name === 'light')
    this.root.classList.toggle('bn-dark', name === 'dark')
    if (this.exports) this.tellEnv()
  }

  /**
   * The language that the app is in: for the forms of letters, where lines break and the voice of a screen reader, and `rtl` for
   * the side on which its texts start. Without a `tag` those of the page are back.
   */
  setLanguage(tag, rtl) {
    const { root } = this
    this.outer ??= { lang: root.lang, dir: root.dir }
    const lang = tag || this.outer.lang, dir = tag ? (rtl ? 'rtl' : 'ltr') : this.outer.dir
    if (!tag) this.outer = null
    if (root.lang === lang && root.dir === dir) return
    root.lang = lang
    root.dir = dir
    if (!lang) root.removeAttribute('lang')
    if (!dir) root.removeAttribute('dir')
    this.fontCame()
  }

  /** Whether the page around the app is written from right to left, whatever the app is. */
  pageRtl() {
    const own = this.outer ? this.outer.dir : ''
    const at = this.outer ? this.root.parentElement ?? document.documentElement : this.root
    const styled = own ? own === 'rtl' : getComputedStyle(at).direction === 'rtl'
    // A page that says nothing about its direction leaves it to the user's language.
    return styled || (!own && !saysDirection(at) && rightToLeft(navigator.language || 'en'))
  }

  tellLocale() { this.post({ kind: Ev.LOCALE, text: navigator.language || 'en' }) }

  /** Tells the app what surrounds it besides the window: see BN_EV_FACTS in desktop/host/bn_wire.h. */
  tellFacts(more = {}) {
    const all = facts(this.root, { background: document.hidden || this.resting ? 1 : 0, device: this.device, can: `announce restart language${this.site.on ? ' back' : ''} stick`, ...more })
    this.post({ kind: Ev.FACTS, text: Object.entries(all).flat().join('\x1f') })
  }

  /** The page stands still from now on, or goes on after that, which is like waking from sleep. */
  rest(on) {
    if (on === !!this.resting) return
    this.resting = on
    this.tellFacts(on ? {} : { woke: 1 })
  }

  /** What notches, home bars and a keyboard on screen take of the app: top, right, bottom, left, keyboard. */
  insets() {
    const r = this.root.getBoundingClientRect()
    const { innerWidth: w, innerHeight: h, visualViewport: seen } = window
    const beside = [r.top, w - r.right, h - r.bottom, r.left]
    const safe = getComputedStyle(this.views.stage).getPropertyValue('--bn-safe').trim().split(/\s+/).map((x) => parseFloat(x) || 0)
    const out = safe.map((x, i) => (x > 0 ? Math.max(0, x - beside[i]) : 0))
    // Bars of the browser that come and go take less than any keyboard, and zooming in is none.
    const keyboard = !!seen && seen.scale === 1 && h - seen.height > 80
    // How much of the app the keyboard on the screen covers.
    this.keyboard = keyboard ? Math.max(0, r.bottom - seen.offsetTop - seen.height) : 0
    out.push(this.keyboard)
    return out.some(Boolean) ? out.join('\x1f') : ''
  }

  /** Sends the app a message (`web.Message`): `data` is text, bytes or nothing. */
  send(name, data) { this.page.send(name, data) }

  /** Tells the app about its surroundings. Call it after changing the direction of an element around it. */
  tellEnv() {
    if (this.closed) return
    const box = this.views.stage
    // An app that the page does not show keeps its size, and with it all that depends on one.
    const shown = box.getClientRects().length > 0
    if (shown || !this.size) this.size = [box.clientWidth, box.clientHeight]
    const [width, height] = this.size
    this.lookAgain(shown)
    const [dark, still, contrast, touch] = this.media.map((m) => m.matches)
    const theme = this.root.classList.contains('bn-dark') || (dark && !this.root.classList.contains('bn-light'))
    const page = this.pageRtl()
    const styled = getComputedStyle(this.root).direction === 'rtl'
    const rtl = styled || (!this.outer && page)
    box.dir = rtl && !styled ? 'rtl' : ''
    if (this.env.dark !== undefined && this.env.dark !== theme) this.views.redraw()
    // As on every page, with a mouse all text can be selected.
    this.root.classList.toggle('bn-choose', !touch && this.options.selection !== false)
    for (const [name, value] of [['dir', rtl ? 'rtl' : 'ltr'], ['start', rtl ? 'right' : 'left'], ['end', rtl ? 'left' : 'right']]) this.root.style.setProperty(`--bn-${name}`, value)
    this.root.style.setProperty('--bn-pixel', `${Math.max(0.6, 1 / (window.devicePixelRatio || 1))}px`)
    const active = document.hasFocus() && !document.hidden
    const apple = /Mac|iPhone|iPad|iPod/.test(navigator.userAgentData?.platform || navigator.platform)
    this.env = { still, rtl, dark: theme, apple }
    this.touch = touch
    const mods = Env.CORE_KEYS | (document.fullscreenElement ? Env.FULLSCREEN : 0) | (theme ? Env.DARK : 0) | (still ? Env.LESS_MOTION : 0) | (contrast ? Env.CONTRAST : 0) | (page ? Env.RTL : 0)
      | (active ? Env.ACTIVE : 0) | (touch ? Env.TOUCH : 0) | (apple ? Env.APPLE : 0)
    this.post({ kind: Ev.ENV, a: width, b: height, c: window.devicePixelRatio || 1, d: this.changes, mods, code: Env.OS_WEB, text: (this.inset = this.insets()) })
  }

  /** Has what was measured while the app was not `shown` measured again as soon as it can be. */
  lookAgain(shown) {
    if (!this.measurer.blind) return
    this.measurer.factor = 0
    if (this.measurer.scale()) {
      this.measurer.blind = false
      this.measurer.forget()
      this.changes++
    } else if (shown) {
      // Something around it grows from nothing, which nobody tells.
      cancelAnimationFrame(this.look)
      this.look = requestAnimationFrame(() => this.tellEnv())
    }
  }

  /** Measures and draws all text anew. */
  fontCame() {
    if (this.closed) return
    this.measurer.forget()
    this.resized()
    this.views.redraw()
  }

  /** Lays out anew, as an image or a font came in. */
  resized() {
    if (this.waiting || this.closed) return
    this.waiting = true
    this.changes++
    queueMicrotask(() => {
      this.waiting = false
      this.tellEnv()
    })
  }

  selectionChanged() { this.page.selectionChanged() }

  // ---- commands ----

  setTitle(text) { this.site.setTitle(text) }

  /** What the app itself chose: 0 as the system or the page has it, 1 light, 2 dark. */
  setAppearance(which) { this.setTheme(['', 'light', 'dark'][which] || this.options.theme) }

  /** Has a screen reader say `text`, which stands nowhere on the page. */
  announce(text, now) {
    const place = this.sayings[now ? 1 : 0]
    const first = !place.bnSaid
    place.bnSaid = first ? text : `${place.bnSaid}\n${text}`
    // Several at one moment are all said, and the same words again are news only behind something else.
    if (first) {
      queueMicrotask(() => {
        place.textContent = place.textContent === place.bnSaid ? `${place.bnSaid}\u00a0` : place.bnSaid
        place.bnSaid = ''
        // Whoever reads the page later does not come upon it.
        clearTimeout(place.bnClear)
        place.bnClear = setTimeout(() => { place.textContent = '' }, ANNOUNCE_CLEAR)
      })
    }
  }

  copy(text) {
    // The old way needs no secure page, but it takes the focus for a moment.
    const old = () => this.input.quietly(() => {
      const was = this.views.focused()
      const area = Object.assign(document.createElement('textarea'), { value: text, readOnly: true })
      area.style.cssText = 'position:fixed;opacity:0'
      document.body.append(area)
      area.select()
      document.execCommand('copy')
      area.remove()
      was?.focus({ preventScroll: true })
    })
    if (navigator.clipboard) navigator.clipboard.writeText(text).catch(old)
    else old()
  }

  resize(width, height) { this.options.onResize?.(width, height) }

  fullscreen(on) {
    const done = on ? this.root.requestFullscreen?.() : document.fullscreenElement ? document.exitFullscreen() : null
    // The browser refuses unless the user just did something.
    done?.catch((error) => console.warn(`native: ${error.message}`))
  }

  /** Files dropped on the app get an address it can show an image from. The `name` is behind the `#`. */
  keepFile(file, name = file.name) {
    const url = URL.createObjectURL(file)
    this.files.set(url, file)
    return `${url}#${encodeURIComponent(name.toWellFormed?.() ?? name.replace(/\p{Surrogate}/gu, '\ufffd'))}`
  }

  /** The file behind an address the app got from `keepFile`. */
  file(url) { return this.files.get(url.split('#')[0]) ?? null }

  dropFile(url) {
    const address = url.split('#')[0]
    if (this.files.delete(address)) URL.revokeObjectURL(address)
  }
}

/** How long what was announced stays on the page, in milliseconds. */
const ANNOUNCE_CLEAR = 7000

/** Whether something around `el`, or `el` itself, has a `dir`. */
function saysDirection(el) {
  for (; el; el = el.parentElement ?? el.getRootNode().host) if (el.hasAttribute('dir')) return true
  return false
}

/** Whether the script of `locale` is written from right to left. */
function rightToLeft(locale) {
  try {
    const l = new Intl.Locale(locale)
    const info = l.getTextInfo?.() ?? l.textInfo
    if (info?.direction) return info.direction === 'rtl'
    const { script } = l.maximize()
    if (script) return ['Arab', 'Hebr', 'Thaa', 'Syrc', 'Nkoo', 'Adlm', 'Rohg'].includes(script)
  } catch {
    // No such tag.
  }
  return /^(ar|he|iw|fa|ur|ps|sd|ug|yi|dv|ckb|syr)(-|$)/i.test(locale)
}

/**
 * Starts the app in `source` (an address, a response, bytes or a compiled module) inside `root`.
 *
 * Options: `onStart(app)` when it runs, for a page that sends it messages (`app.send`), `onQuit()` when the app ended itself, `onError(error)` when it stopped with a fault,
 * `onTitle(text)` instead of setting the title of the page, `onResize(width, height)` when the app
 * asks for another size, which otherwise does nothing, `onMessage(name, text, bytes)` for what the
 * app tells the page (`web.post`), `theme`, 'light' or 'dark', to keep it, and `id`, a name to keep
 * the app's saved values and files under instead of the folder of the site.
 *
 * `imports` has functions of your own that the app calls, by the names its `extern service` gives them, or is
 * a function that makes them from the app: `(app) => ({ my_say: (at, len) => alert(app.textAt(at, len)) })`.
 * For an answer that takes time, call `app.send(name, data)` later.
 *
 * `functions` has those that the app calls with `web.call` and waits for: `{ 'user.name': async (text, app) => 'Ada' }`.
 * They get a text and return text, bytes, a promise, or anything that JSON can hold. `data`, of the same kinds, is what
 * the app has before its first picture (`web.start_data`).
 *
 * `base` is the address of the folder that the site is in, for a page that is opened at deeper addresses; without it,
 * that is the folder of the page. `history` says whether the app has the address and the back and forward of the
 * browser (see the package `site`), which it otherwise has only if it is the whole page and not in a frame. `device` is
 * 'phone', 'tablet' or 'desktop' in place of what the browser looks like.
 *
 * `embedded` says that the app is only a part of the page, which goes on scrolling and zooming under it.
 * Without it that is so in a frame, and wherever the element does not fill the window. `selection: false`
 * leaves only text that the app marks as such to be selected. `notices: false` keeps the page from saying
 * that it loads or failed, and `words` has other words for that: `loading`, `failed`, `stopped` and `again`.
 *
 * `signal`, of an `AbortController`, takes the app off the page again, also while it still loads; `app.close()`
 * does so once it runs. An element holds one app at a time.
 */
export async function run(source, root, options = {}) {
  if (!root?.isConnected) throw new Error('native: the element to run in is not part of the page')
  const { signal } = options
  signal?.throwIfAborted()
  if (taken.has(root)) throw new Error('native: another app runs in this element. Close that one first')
  const mark = {}
  taken.set(root, mark)
  const notice = options.notices === false ? null : new Notice(root, options.words)
  let app = null
  const end = () => {
    app?.close()
    if (taken.get(root) !== mark) return
    taken.delete(root)
    notice?.close()
    root.classList.remove('bn-root')
  }
  signal?.addEventListener('abort', end, { once: true })
  try {
    checkBrowser()
    root.classList.add('bn-root')
    addSheet(root)
    notice?.loading()
    const module = await load(source, signal)
    signal?.throwIfAborted()
    app = new App(root, options)
    if (options.theme) app.setTheme(options.theme)
    const offers = WebAssembly.Module.exports(module).map((e) => e.name)
    const lost = ['bn_start', 'bn_step'].filter((name) => !offers.includes(name))
    if (lost.length) throw new Error(`the app exports no ${lost.join(' and no ')}. Its package has to name what it exports under ffi.symbols`)
    const env = app.imports
    const missing = WebAssembly.Module.imports(module).filter((i) => i.module === 'env' && i.kind === 'function' && typeof env[i.name] !== 'function')
    if (missing.length) throw new Error(`the app calls ${missing.map((i) => i.name).join(', ')}, which \`imports\` of run() does not have`)
    const { exports } = await WebAssembly.instantiate(module, { env })
    signal?.throwIfAborted()
    app.start(exports)
    options.onStart?.(app)
    return app
  } catch (error) {
    end()
    if (signal?.aborted) throw error
    root.classList.toggle('bn-root', !!notice)
    notice?.failed(error, false)
    throw error
  }
}

async function load(source, signal) {
  let module = source
  if (typeof module === 'string' || module instanceof URL) {
    const from = module
    // The browser says what went wrong, but not with what.
    module = await fetch(from, { signal }).catch((error) => { throw signal?.aborted ? error : new Error(`${from}: ${error.message}`, { cause: error }) })
  }
  if (module instanceof Response) {
    if (!module.ok) throw new Error(`${module.url}: ${module.status} ${module.statusText}`)
    // Compiling while loading needs the right type, which not every server sends.
    module = module.headers.get('content-type')?.startsWith('application/wasm') ? await WebAssembly.compileStreaming(module) : await module.arrayBuffer()
  }
  return module instanceof WebAssembly.Module ? module : WebAssembly.compile(module)
}

/** Whether `root` is all there is in the window, and that no part of another page. */
function fills(root) {
  const r = root.getBoundingClientRect()
  return window.top === window && r.left <= 0 && r.top <= 0 && r.right >= document.documentElement.clientWidth && r.bottom >= document.documentElement.clientHeight
}
