// Runs an app of `web` (web/host.blood) in an element of a page:
//
//     import { run } from './native.js'
//     await run('app.wasm', document.getElementById('app'))

import { Env, Ev, Phase, encodeEvent } from './wire.js'
import { Images } from './images.js'
import { Measurer } from './measure.js'
import { Views } from './view.js'
import { Input } from './input.js'
import { Page } from './page.js'
import { addSheet } from './sheet.js'

/** Only the last of these matters while the app has not looked yet. */
function replaces(a, b) {
  if (a.kind !== b.kind || a.id !== b.id) return false
  if (a.kind === Ev.POINTER) return a.code === b.code && (a.code === Phase.MOVE || a.code === Phase.HOVER)
  return a.kind === Ev.SCROLL || a.kind === Ev.ENV || a.kind === Ev.FRAME || a.kind === Ev.TEXT || a.kind === Ev.NUMBER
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
    this.env = { still: false, rtl: false }
    this.stop = new AbortController()
    root.classList.add('bn-root')
    addSheet(root)
    this.images = new Images(() => this.resized())
    this.views = new Views(this)
    root.replaceChildren(this.views.stage)
    this.measurer = new Measurer(root, this.images)
    this.input = new Input(this)
    this.page = new Page(this)
  }

  /** What the app calls (`Page` in web/page.blood). */
  get imports() {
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
        if (frame !== 0) this.wantFrame()
      },
      ...this.page.imports,
    }
  }

  start(exports) {
    this.exports = exports
    try {
      exports.__wasm_call_ctors?.()
      this.handle = exports.bn_start()
    } catch (error) {
      this.close()
      throw trapped(exports, error)
    }
    this.input.start()
    this.watchPage()
    this.tellLocale()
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
      while (this.queue.length && !this.over) {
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
    if (this.over) { this.close(); this.options.onQuit?.(); return }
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

  fail(error) {
    this.close(true)
    if (this.options.onError) this.options.onError(error)
    else console.error(error)
  }

  /** Ends the app. Its elements go away unless `keep` is set. */
  close(keep = false) {
    if (this.closed) return
    this.closed = true
    this.input.close()
    this.page.close()
    this.stop.abort()
    this.sizes?.disconnect()
    clearTimeout(this.timer)
    cancelAnimationFrame(this.frame)
    for (const url of this.files.keys()) URL.revokeObjectURL(url)
    if (keep) { this.views.stage.inert = true; return }
    this.root.replaceChildren()
    this.root.classList.remove('bn-root', 'bn-light', 'bn-dark')
    for (const name of ['--bn-dir', '--bn-pixel']) this.root.style.removeProperty(name)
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
    document.addEventListener('visibilitychange', tell, { signal })
    window.addEventListener('languagechange', () => this.tellLocale(), { signal })
    // A keyboard on screen covers part of the page without changing its size.
    window.visualViewport?.addEventListener('resize', tell, { signal })
    document.fonts?.addEventListener('loadingdone', () => { this.measurer.forget(); this.resized(); this.views.redraw() }, { signal })
    const density = () => {
      matchMedia(`(resolution: ${window.devicePixelRatio}dppx)`).addEventListener('change', () => { tell(); this.views.redraw(); density() }, { signal, once: true })
    }
    density()
  }

  /** Keeps the app 'light' or 'dark'. Without a name it follows the system. */
  setTheme(name) {
    this.root.classList.toggle('bn-light', name === 'light')
    this.root.classList.toggle('bn-dark', name === 'dark')
    if (this.exports) this.tellEnv()
  }

  tellLocale() { this.post({ kind: Ev.LOCALE, text: navigator.language || 'en' }) }

  /** What notches, home bars and a keyboard on screen take of the app: top, right, bottom, left, keyboard. */
  insets() {
    const r = this.root.getBoundingClientRect()
    const { innerWidth: w, innerHeight: h, visualViewport: seen } = window
    const beside = [r.top, w - r.right, h - r.bottom, r.left]
    const safe = getComputedStyle(this.views.stage).getPropertyValue('--bn-safe').trim().split(/\s+/).map((x) => parseFloat(x) || 0)
    const out = safe.map((x, i) => (x > 0 ? Math.max(0, x - beside[i]) : 0))
    // Bars of the browser that come and go take less than any keyboard, and zooming in is none.
    const keyboard = !!seen && seen.scale === 1 && h - seen.height > 80
    out.push(keyboard ? Math.max(0, r.bottom - seen.offsetTop - seen.height) : 0)
    return out.some(Boolean) ? out.join('\x1f') : ''
  }

  /** Sends the app a message (`web.Message`): `data` is text, bytes or nothing. */
  send(name, data) { this.page.send(name, data) }

  /** Tells the app about its surroundings. Call it after changing the direction of the page. */
  tellEnv() {
    const box = this.views.stage
    const width = box.clientWidth
    const height = box.clientHeight
    const [dark, still, contrast, touch] = this.media.map((m) => m.matches)
    const theme = this.root.classList.contains('bn-dark') || (dark && !this.root.classList.contains('bn-light'))
    const rtl = getComputedStyle(this.root).direction === 'rtl'
    if (this.env.dark !== undefined && this.env.dark !== theme) this.views.redraw()
    this.env = { still, rtl, dark: theme }
    this.root.style.setProperty('--bn-dir', rtl ? 'rtl' : 'ltr')
    this.root.style.setProperty('--bn-pixel', `${Math.max(0.6, 1 / (window.devicePixelRatio || 1))}px`)
    const active = document.hasFocus() && !document.hidden
    const apple = /Mac|iPhone|iPad|iPod/.test(navigator.userAgentData?.platform || navigator.platform)
    const mods = (theme ? Env.DARK : 0) | (still ? Env.LESS_MOTION : 0) | (contrast ? Env.CONTRAST : 0) | (rtl ? Env.RTL : 0)
      | (active ? Env.ACTIVE : 0) | (touch ? Env.TOUCH : 0) | (apple ? Env.APPLE : 0)
    this.post({ kind: Ev.ENV, a: width, b: height, c: window.devicePixelRatio || 1, d: this.changes, mods, code: Env.OS_WEB, text: this.insets() })
  }

  /** Lays out anew, as an image or a font came in. */
  resized() {
    if (this.waiting || this.closed) return
    this.waiting = true
    this.changes++
    queueMicrotask(() => {
      this.waiting = false
      this.tellEnv()
      this.post({ kind: Ev.RESIZED })
    })
  }

  // ---- commands ----

  setTitle(text) {
    if (this.options.onTitle) this.options.onTitle(text)
    else document.title = text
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

  /** Files dropped on the app get an address it can show an image from. The name is behind the `#`. */
  keepFile(file) {
    const url = URL.createObjectURL(file)
    this.files.set(url, file)
    return `${url}#${encodeURIComponent(file.name)}`
  }

  /** The file behind an address the app got from a drop. */
  file(url) { return this.files.get(url.split('#')[0]) ?? null }
}

/**
 * Starts the app in `source` (an address, a response, bytes or a compiled module) inside `root`.
 *
 * Options: `onQuit()` when the app ended itself, `onError(error)` when it stopped with a fault,
 * `onTitle(text)` instead of setting the title of the page, `onResize(width, height)` when the app
 * asks for another size, which otherwise does nothing, `onMessage(name, text, bytes)` for what the
 * app tells the page (`web.post`), `theme`, 'light' or 'dark', to keep it, and `id`, a name to keep
 * the app's saved values under instead of the folder of the page.
 */
export async function run(source, root, options = {}) {
  if (!root?.isConnected) throw new Error('native: the element to run in is not part of the page')
  let module = source
  if (!(module instanceof WebAssembly.Module)) {
    if (typeof module === 'string' || module instanceof URL) module = await fetch(module)
    if (module instanceof Response) {
      if (!module.ok) throw new Error(`${module.url}: ${module.status} ${module.statusText}`)
      // Compiling while loading needs the right type, which not every server sends.
      module = module.headers.get('content-type')?.startsWith('application/wasm') ? await WebAssembly.compileStreaming(module) : await module.arrayBuffer()
    }
    if (!(module instanceof WebAssembly.Module)) module = await WebAssembly.compile(module)
  }
  const app = new App(root, options)
  if (options.theme) app.setTheme(options.theme)
  const instance = await WebAssembly.instantiate(module, { env: app.imports })
  app.start(instance.exports)
  return app
}
