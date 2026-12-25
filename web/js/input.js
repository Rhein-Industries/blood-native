// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What the user does, as events of the core. All listeners sit on the app's root or the window;
// which view an event is for is looked up when it comes.

import { Kind, Wants, Mod, Ev, Phase, Control, bytesBefore } from './wire.js'
import { composes, fieldTakes, watchField } from './field.js'
import { slideBy } from './control.js'
import { deselect, selected, selectAll, selectionIn } from './select.js'

const HOLD = 500
const SLOP = 10
/** How long after its last event a wheel still turns what it began to turn. */
const TURN = 200
/** How long a paste may take from its key to the browser's own event. */
const PASTE = 150

/** Pressed alone, these leave open whether the user is at the keyboard. */
const MODIFIERS = new Set(['Shift', 'Control', 'Alt', 'AltGraph', 'Meta', 'CapsLock', 'Fn', 'Hyper', 'Super', 'OS'])

/** The letters of the keys, for keyboards of another script: Ctrl and the key with C on it is Ctrl+C everywhere. */
function latin(code) {
  const [, letter, digit] = /^(?:Key([A-Z])|Digit(\d))$/.exec(code) ?? []
  return letter?.toLowerCase() ?? digit ?? ''
}

/** The app used last hears the keys pressed while nothing on the page has the focus. */
let latest = null

export function modsOf(e) {
  // AltGr types letters. It is no shortcut, though Windows reports it as Ctrl and Alt.
  const types = e.getModifierState?.('AltGraph')
  return (e.shiftKey ? Mod.SHIFT : 0) | (e.ctrlKey && !types ? Mod.CTRL : 0) | (e.altKey && !types ? Mod.ALT : 0) | (e.metaKey ? Mod.SUPER : 0)
}

export class Input {
  constructor(host) {
    this.host = host
    this.root = host.root
    this.views = host.views
    this.quiet = 0
    /** Whether the user is at the keyboard, and the focus has to be seen. */
    this.byKey = false
    this.hovered = new Set()
    /** The view held down by the pointer or by the space bar, and the one that follows the pointer. */
    this.press = null
    this.space = null
    this.drag = null
    this.pressed = null
    this.swallowed = false
    this.clicks = { n: 0, at: -Infinity, x: 0, y: 0 }
    this.dropping = null
    this.byTouch = false
    /** Whether the user went into the app, by pressing or by Tab, and not on to the page around it. */
    this.entered = false
    /** Where the mouse is, or null. */
    this.mouse = null
    /** The scrolling view that the wheel turns, how, and since when. */
    this.turning = null
    /** The last key that went down, or null when text came without one. */
    this.lastKey = null
    /** What each key types without modifiers, as far as the browser or the user has shown. */
    this.bases = new Map()
    this.stop = new AbortController()
  }

  listen(target, names, on, options = {}) {
    for (const name of names.split(' ')) target.addEventListener(name, on, { ...options, signal: this.stop.signal })
  }

  start() {
    const { root } = this
    latest = this
    this.listen(root, 'pointerdown focusin', () => { latest = this }, { capture: true })
    this.listen(document, 'pointerdown focusin', (e) => { this.entered = e.composedPath().includes(root) }, { capture: true })
    this.listen(root, 'pointermove pointerover', (e) => { if (e.pointerType === 'mouse') this.mouse = [e.clientX, e.clientY] }, { passive: true })
    this.listen(root, 'pointerleave', () => { this.mouse = null })
    this.listen(root, 'copy cut', (e) => this.copied(e))
    this.listen(document, 'paste', (e) => this.pasted(e))
    navigator.keyboard?.getLayoutMap?.().then((map) => { for (const [code, key] of map) this.bases.set(code, key) }, () => {})
    for (const guard of this.host.guards) guard.addEventListener('focus', () => { if (!this.leaving) this.host.post({ kind: Ev.ENTER, a: guard === this.host.guards[1] }) })
    this.listen(root, 'pointerdown', () => this.inputWith(false), { capture: true })
    this.listen(window, 'keydown', (e) => { if (!MODIFIERS.has(e.key) && !(modsOf(e) & ~Mod.SHIFT)) this.inputWith(true) }, { capture: true })
    this.listen(root, 'pointerdown', (e) => this.pressOutside(e), { capture: true })
    this.listen(root, 'mousedown click dblclick auxclick contextmenu', (e) => this.swallow(e), { capture: true })
    // A click moves the focus, which is then none that Tab brought.
    this.listen(root, 'pointerdown', () => { this.lastKey = null }, { capture: true })
    // Where a node has taken a finger to itself, the browser scrolls nothing with it.
    this.listen(root, 'touchstart', (e) => { if (e.touches.length === 1) this.keptFinger = false }, { passive: true })
    this.listen(root, 'touchmove', (e) => { if (this.keptFinger && e.cancelable) e.preventDefault() }, { passive: false })
    this.listen(root, 'pointerdown', (e) => this.pointerDown(e))
    this.listen(root, 'pointermove', (e) => this.pointerMove(e))
    this.listen(window, 'pointerup', (e) => this.pointerUp(e, false))
    this.listen(window, 'pointercancel', (e) => this.pointerUp(e, true))
    this.listen(window, 'blur', () => { this.pointerUp(null, true); this.spaceUp(false) })
    this.listen(root, 'mousedown', (e) => this.mouseDown(e))
    this.listen(root, 'click', (e) => this.click(e))
    this.listen(root, 'pointerover', (e) => this.hover(e))
    this.listen(root, 'pointerleave', () => this.setHovered([]))
    this.listen(root, 'contextmenu', (e) => this.contextMenu(e))
    this.listen(root, 'wheel', (e) => this.wheel(e), { passive: false })
    // Safari has events of its own for a pinch on a touchpad.
    this.listen(root, 'gesturestart gesturechange', (e) => { if (this.host.full) e.preventDefault() }, { passive: false })
    this.listen(root, 'input', (e) => this.changed(e))
    this.listen(root, 'focusin focusout', (e) => this.focusChanged(e))
    this.listen(document, 'selectionchange', () => this.selected())
    this.listen(root, 'dragstart', (e) => { if (!this.views.of(e.target)?.selectable && !e.target.matches?.('.bn-field, a')) e.preventDefault() })
    this.listen(root, 'dragenter dragover dragleave drop', (e) => this.dropEvent(e))
    this.listen(window, 'keydown', (e) => this.key(e, true))
    this.listen(window, 'keyup', (e) => this.key(e, false))
  }

  close() {
    this.stop.abort()
    if (latest === this) latest = null
  }

  /** Runs `f`, and does not take what the elements report meanwhile for the user's doing. */
  quietly(f) {
    this.quiet++
    try { return f() } finally { this.quiet-- }
  }

  send(e) { if (!this.quiet) this.host.post(e) }

  /** The innermost view from `view` up that wants one of `bits`. Parts that act by themselves keep what is theirs. */
  wanting(view, bits) {
    for (const v of this.views.up(view)) {
      if (v.wants & bits) return v
      if (v.own) return null
    }
    return null
  }

  // ---- pointer ----

  /** Where a pointer is inside `v`, with everything around it turned and scaled. */
  local(v, e) {
    const k = this.host.scale()
    const chain = [...this.views.up(v)].reverse()
    if (!chain.some((u) => u.lookCss.includes('transform:'))) {
      const box = v.el.getBoundingClientRect()
      return [(e.clientX - box.left) / k, (e.clientY - box.top) / k]
    }
    let m = new DOMMatrix()
    for (const u of chain) {
      const s = u.parent?.scroller
      m = m.translate(u.frame[0] - (s?.scrollLeft ?? 0), u.frame[1] - (s?.scrollTop ?? 0))
      const cs = getComputedStyle(u.el)
      if (cs.transform === 'none') continue
      const [x, y] = cs.transformOrigin.split(' ').map(parseFloat)
      m = m.translate(x, y).multiply(new DOMMatrix(cs.transform)).translate(-x, -y)
    }
    const box = this.views.stage.getBoundingClientRect()
    const p = m.inverse().transformPoint(new DOMPoint((e.clientX - box.left) / k, (e.clientY - box.top) / k))
    return [p.x, p.y]
  }

  /** A press beside the open overlays closes those above what was pressed, and does nothing else. */
  pressOutside(e) {
    this.swallowed = false
    let inside = null
    for (const v of this.views.up(this.views.of(e.target))) if (!v.parent && v.layer > 0) inside = v
    const above = this.views.overlays().filter((v) => v !== inside && v.layer > (inside?.layer ?? 0))
    if (!above.length) return
    this.swallowed = above.some((v) => !(v.wants & Wants.PRESS_THROUGH))
    if (this.swallowed) e.stopImmediatePropagation()
    const on = String(this.views.of(e.target)?.id ?? 0)
    this.host.batch(() => { for (const v of above) this.send({ kind: Ev.DISMISS, id: v.id, a: 1, text: on }) })
  }

  /** Keeps what the browser makes of a swallowed press from the views. */
  swallow(e) {
    if (!this.swallowed || !e.isTrusted) return
    if (e.type === 'click') this.swallowed = false
    e.preventDefault()
    e.stopImmediatePropagation()
  }

  setActive(p, on) {
    if (p.active === on) return
    p.active = on
    if (p.view.told & Wants.ACTIVE && !p.view.gone) this.send({ kind: Ev.ACTIVE, id: p.view.id, a: on })
  }

  /** The view that a press at `at` gives the focus to. Null if something in front of it takes presses only, as a button of a text editor. */
  focusing(at) {
    for (const v of this.views.up(at)) {
      if (v.disabled) return null
      if (v.own || v.wants & Wants.FOCUSABLE) return v
      if (v.wants & Wants.PRESS) return null
      // The page of an editor follows the pointer, and the editor around it takes the text.
      if (v.wants & Wants.POINTER) return [...this.views.up(v)].find((u) => u.typing && !u.disabled) ?? null
    }
    return undefined
  }

  pointerDown(e) {
    if (!e.isPrimary || e.target.closest?.('.bn-bar')) return
    const at = this.views.of(e.target)
    this.pressed = null
    this.holdStart(e, at)
    if (e.button !== 0) return
    // The focus moves first. A finger moves it only once it has pressed, as it may be about to scroll.
    this.byTouch = e.pointerType !== 'mouse'
    if (!this.byTouch) {
      const to = this.focusing(at)
      if (to && !to.own && this.views.focused() !== to.target) to.target.focus({ preventScroll: true })
    }
    const v = this.wanting(at, Wants.PRESS | Wants.POINTER)
    if (!v || v.disabled || v.own || v.gone) return
    if (v.wants & Wants.PRESS) {
      this.press = { view: v, pointer: e.pointerId, x: e.clientX, y: e.clientY, active: false }
      this.setActive(this.press, true)
    }
    if (v.wants & Wants.POINTER && !v.gone) {
      this.drag = { view: v, pointer: e.pointerId }
      v.el.setPointerCapture(e.pointerId)
      this.sendPointer(v, Phase.DOWN, e, this.countClicks(e))
    }
  }

  countClicks(e) {
    const c = this.clicks
    const again = e.timeStamp - c.at < 400 && Math.abs(e.clientX - c.x) < 5 && Math.abs(e.clientY - c.y) < 5
    this.clicks = { n: again ? c.n + 1 : 1, at: e.timeStamp, x: e.clientX, y: e.clientY }
    return this.clicks.n
  }

  sendPointer(v, phase, e, clicks = 1) {
    if (v.gone) return
    const [x, y] = this.local(v, e)
    this.send({ kind: Ev.POINTER, id: v.id, a: x, b: y, c: clicks, mods: modsOf(e), code: phase })
  }

  pointerMove(e) {
    if (this.hold && Math.hypot(e.clientX - this.hold.x, e.clientY - this.hold.y) > SLOP) this.holdEnd()
    if (this.drag) {
      if (e.pointerId === this.drag.pointer) this.sendPointer(this.drag.view, Phase.MOVE, e)
      return
    }
    if (e.buttons || e.pointerType === 'touch') return
    // A view that came to want this while the pointer was on it was never entered.
    this.hover(e)
    for (const v of this.views.up(this.views.of(e.target))) if (v.told & Wants.POINTER) this.sendPointer(v, Phase.HOVER, e)
  }

  /** The pointer went up or was taken away. Without an event, whatever is held ends. */
  pointerUp(e, cancelled) {
    if (!e || e.pointerId === this.hold?.pointer) this.holdEnd()
    const { press, drag } = this
    if (drag && (!e || e.pointerId === drag.pointer)) {
      this.drag = null
      if (cancelled) this.send({ kind: Ev.POINTER, id: drag.view.id, code: Phase.CANCEL })
      else this.sendPointer(drag.view, Phase.UP, e)
    }
    if (press && (!e || e.pointerId === press.pointer)) {
      this.press = null
      this.setActive(press, false)
      // The click that follows says whether the pointer was still inside.
      if (!cancelled) this.pressed = press.view
    }
  }

  /** The focus stays where it is if what is pressed does not take it. */
  mouseDown(e) {
    const at = this.views.of(e.target)
    const to = this.focusing(at)
    // What selects all as it gets the focus is not to have the cursor placed by the same click.
    if (at?.field && at.typed?.selects && this.views.focused() !== at.field) {
      e.preventDefault()
      at.field.focus()
      return
    }
    if (to?.typing) {
      // The field cannot be pressed itself. The keyboard on screen comes only with a focus given now.
      e.preventDefault()
      if (this.byTouch) this.showKeyboard(to)
      return
    }
    // The browser would also take the focus back that the app has just moved on.
    if (to === null || (to && !to.own && this.views.focused() !== to.el && !this.byTouch)) {
      if (!this.selects(at)) e.preventDefault()
      return
    }
    // A press beside all text ends what is selected. One on a button does not, as that may be about it.
    if (to === undefined && at && !this.selects(at) && e.button === 0) deselect(this.views.stage)
    // The room around a field's text is the field's, too.
    if (at?.field && e.target !== at.field && e.button === 0) {
      e.preventDefault()
      at.field.focus()
    }
  }

  /** Whether the pointer selects the text in `v`. */
  selects(v) {
    if (v?.selectable) return true
    return v?.kind === Kind.TEXT && this.root.classList.contains('bn-choose') && !v.el.closest('.bn-hands')
  }

  /** Gives the focus to a view to type into, and the keyboard on screen back if the user has put it away. */
  showKeyboard(v) {
    if (this.views.focused() !== v.target) v.target.focus({ preventScroll: true })
    else if (navigator.virtualKeyboard) navigator.virtualKeyboard.show()
    else if (!Number(this.host.insets().split('\x1f')[4])) this.quietly(() => { v.target.blur(); v.target.focus({ preventScroll: true }) })
  }

  click(e) {
    const at = this.views.of(e.target)
    const link = e.target.closest?.('a')
    if (link && this.root.contains(link)) {
      // The app may want to follow its links itself, but how to open one elsewhere is the browser's business.
      const own = at.wants & Wants.PRESS && !at.disabled && !(e.ctrlKey || e.metaKey || e.shiftKey || e.altKey)
      if (own) {
        e.preventDefault()
        this.send({ kind: Ev.LINK, id: at.id, text: link.bnLink })
      }
      if (own || link.hasAttribute('href')) return
    }
    const v = this.wanting(at, Wants.PRESS)
    if (!v || v.disabled || v.gone) return
    // A key or an assistive technology clicks without a pointer.
    const pointer = e.detail > 0 && e.pointerType !== ''
    if (!v.own && pointer && this.pressed !== v) return
    this.pressed = null
    if (pointer && this.selects(at) && selected(this.views.stage)) return
    this.send({ kind: Ev.PRESS, id: v.id, a: Math.max(1, e.detail), mods: modsOf(e) })
  }

  // ---- hover ----

  hover(e) {
    if (e.pointerType === 'touch' || this.drag) return
    this.setHovered([...this.views.up(this.views.of(e.target))])
  }

  /** `hovered` holds the views that heard of the pointer on them. */
  setHovered(views) {
    const now = new Set(views.filter((v) => v.told & Wants.HOVER))
    const was = this.hovered
    if (now.size === was.size && views.every((v) => now.has(v) === was.has(v))) return
    this.hovered = now
    this.host.batch(() => {
      for (const v of was) if (!now.has(v) && !v.gone) this.send({ kind: Ev.HOVER, id: v.id, a: 0 })
      for (const v of now) if (!was.has(v)) this.send({ kind: Ev.HOVER, id: v.id, a: 1 })
    })
  }

  /** A view wants other events. The core forgets what it no longer wants as well, so nobody waits for the end. */
  rewanted(v) {
    if (!(v.told & Wants.HOVER)) this.hovered.delete(v)
    if (!(v.told & Wants.ACTIVE)) for (const p of [this.press, this.space]) if (p?.view === v) p.active = false
  }

  forget(v) {
    this.hovered.delete(v)
    if (this.dropping === v) this.dropping = null
  }

  // ---- the menu gesture ----

  /** Holding a finger still opens the menu on systems that do not say so themselves. */
  holdStart(e, at) {
    this.holdEnd()
    this.held = null
    if (e.pointerType === 'mouse') return
    const v = this.wanting(at, Wants.CONTEXT)
    if (!v || v.disabled) return
    const { clientX, clientY } = e
    this.hold = { pointer: e.pointerId, x: clientX, y: clientY, timer: setTimeout(() => {
      this.hold = null
      this.menu(v, { clientX, clientY })
      this.held = v
    }, HOLD) }
  }

  holdEnd() {
    clearTimeout(this.hold?.timer)
    this.hold = null
  }

  menu(v, e) {
    // The press that opened the menu presses nothing.
    if (this.press) { this.setActive(this.press, false); this.press = null }
    this.pressed = null
    if (v.gone) return
    const [x, y] = this.local(v, e)
    this.send({ kind: Ev.CONTEXT, id: v.id, a: x, b: y })
  }

  contextMenu(e) {
    // Fields, links and selectable text keep the browser's menu.
    const at = this.views.of(e.target)
    if (at?.field || at?.selectable || e.target.closest?.('a[href]')) return
    const v = this.wanting(at, Wants.CONTEXT) ?? (at?.control ? this.wanting(at.parent, Wants.CONTEXT) : null)
    if (!v || v.disabled) return
    e.preventDefault()
    const done = this.held === v || this.menuKey > performance.now()
    this.held = null
    this.menuKey = 0
    this.holdEnd()
    if (!done) this.menu(v, e)
  }

  // ---- wheel and scrolling ----

  wheel(e) {
    // A pinch on a touchpad comes as this, and would zoom an app that is the whole page.
    if (e.ctrlKey && this.host.full) e.preventDefault()
    const [dx, dy] = e.shiftKey && !e.deltaX ? [e.deltaY, 0] : [e.deltaX, e.deltaY]
    const now = performance.now()
    let t = this.turning
    if (!t || now - t.at > TURN || t.view.gone || !t.view.el.isConnected) {
      t = this.turning = null
      const around = []
      for (const v of this.views.up(this.views.of(e.target))) {
        if (v.wants & Wants.WHEEL && !v.disabled) {
          // Whatever scrolls further in has reached its end.
          if (!e.ctrlKey && around.some((u) => canScroll(u, dx, dy))) break
          this.turned(v, e)
          return
        }
        if (v.scroller && v.axes) around.push(v)
      }
      if (e.ctrlKey) return
      const down = Math.abs(dy) >= Math.abs(dx)
      const along = (v) => (down ? v.axes.y : v.axes.x)
      const view = around.find((v) => along(v) && canScroll(v, dx, dy)) ?? (down ? around.find((v) => v.axes.x && !v.axes.y && canScroll(v, dy, 0)) : undefined)
      if (!view) return
      // The browser moves the innermost one that goes this way, with its own ease.
      t = this.turning = { view, sideways: down && !view.axes.y, own: view === around.find(along) }
    }
    t.at = now
    if (t.own) return
    e.preventDefault()
    // Of what turns sideways or stands further out the browser would not take care.
    const unit = e.deltaMode === 1 ? 40 : e.deltaMode === 2 ? t.view.scroller.clientHeight : 1
    const [x, y] = t.sideways ? [dx || dy, 0] : [dx, dy]
    t.view.scroller.scrollBy({ left: x * unit, top: y * unit, behavior: e.deltaMode === 0 ? 'instant' : 'auto' })
  }

  /** A turn of the wheel that the view `v` wants itself. */
  turned(v, e) {
    e.preventDefault()
    // A wheel comes in steps, which browsers report as multiples of 120 besides their own pixels.
    const steps = e.deltaMode !== 0 || (Math.abs(e.wheelDeltaY || e.wheelDeltaX || 1) % 120 === 0)
    // Without those multiples a step is three lines or one page.
    const step = e.deltaMode === 1 ? 3 : 1
    const count = (d, turned) => (turned === undefined ? d / step : 0 - turned / 120)
    const [dx, dy] = steps ? [count(e.deltaX, e.wheelDeltaX), count(e.deltaY, e.wheelDeltaY)] : [e.deltaX, e.deltaY]
    this.send({ kind: Ev.WHEEL, id: v.id, a: dx, b: dy, c: !steps, mods: modsOf(e) })
  }

  watchScroll(v) {
    v.scroller.addEventListener('scroll', () => { v.bars.show(); this.scrolled(v) }, { passive: true })
    v.el.addEventListener('pointerenter', (e) => { if (e.pointerType === 'mouse') v.bars.show() })
    // Also from inside of it, so that a bar that has faded can be taken hold of.
    v.el.addEventListener('pointermove', (e) => { if (e.pointerType === 'mouse' && v.bars.near(e)) v.bars.show() })
  }

  /** Tells the app how far a view is scrolled, by whomever. */
  scrolled(v) {
    if (v.gone || !(v.wants & Wants.SCROLL)) return
    const at = [v.scroller.scrollLeft, v.scroller.scrollTop]
    if (at[0] === v.sent[0] && at[1] === v.sent[1]) return
    v.sent = at
    this.send({ kind: Ev.SCROLL, id: v.id, a: at[0], b: at[1] })
  }

  // ---- controls and fields ----

  watchField(v) {
    watchField(v, (e) => { if (!v.gone) this.send(e) }, (text) => this.views.setValue(v, text))
  }

  /** Something in one of the browser's own controls changed. */
  changed(e) {
    const v = this.views.of(e.target)
    if (!v?.control?.input || v.gone) return
    if (v.control.kind === Control.SLIDER) this.send({ kind: Ev.NUMBER, id: v.id, a: v.control.input.valueAsNumber })
    else this.send({ kind: Ev.TOGGLE, id: v.id, a: v.control.input.checked })
  }

  /** Tells the app where the cursor of its field stands, if it asked. */
  selected() {
    this.host.selectionChanged()
    const v = this.views.of(this.views.focused())
    if (!v?.field || !this.root.contains(v.el) || !(v.wants & Wants.SELECT)) return
    const { value, selectionStart, selectionEnd } = v.field
    if (selectionStart === null) return
    const at = [bytesBefore(value, selectionStart), bytesBefore(value, selectionEnd)]
    if (v.selection?.[0] === at[0] && v.selection[1] === at[1]) return
    v.selection = at
    this.send({ kind: Ev.SELECT, id: v.id, a: at[0], b: at[1] })
  }

  // ---- focus ----

  focusChanged(e) {
    const v = this.views.of(e.target)
    if (this.quiet || !v || v.gone || e.target !== v.target) return
    if (e.type === 'focusin' && v.field && v.typed?.selects) v.field.select()
    this.tellFocus(v, e.type === 'focusin')
  }

  /** The user went to the keyboard or to the pointer. The focused view shows the focus for one of them only. */
  inputWith(byKey) {
    if (this.byKey === byKey) return
    this.byKey = byKey
    const el = this.views.focused()
    const v = this.root.contains(el) ? this.views.of(el) : null
    if (v && el === v.target && !v.field) this.tellFocus(v, true)
  }

  tellFocus(v, on) {
    if (!on && this.space?.view === v) this.spaceUp(false)
    // A field always shows where one types.
    const seen = on && (this.byKey || !!v.field)
    const ring = seen && !v.own
    v.shown.classList.toggle('bn-ring', ring && !(v.told & Wants.FOCUS))
    if (!(v.told & Wants.FOCUS)) return
    this.host.post({ kind: Ev.FOCUS, id: v.id, a: on, b: seen }, (drawn) => {
      // An app that shows nothing for the focus gets the page's ring.
      if (ring && !drawn && this.byKey && this.views.focused() === v.target) v.shown.classList.add('bn-ring')
    })
  }

  // ---- keys ----

  /** The space bar holds a view down like the pointer does, and presses it when it comes up. */
  spaceUp(presses) {
    const p = this.space
    if (!p) return
    this.space = null
    this.setActive(p, false)
    if (presses && p.view.told & Wants.PRESS && !p.view.gone) this.send({ kind: Ev.PRESS, id: p.view.id, a: 1 })
  }

  /** What the key of `e` types without modifiers, or '' as long as nobody knows. Notes it when that shows. */
  baseOf(e) {
    if (Array.from(e.key).length === 1 && !e.shiftKey && !e.altKey && !e.ctrlKey && !e.metaKey && !e.getModifierState?.('AltGraph')) this.bases.set(e.code, e.key.toLowerCase())
    return this.bases.get(e.code) ?? ''
  }

  /** A key that comes from no keyboard, such as from one on the screen. */
  strike(v, key, mods) {
    if (v.gone) return
    this.lastKey = null
    for (const a of [1, 0]) this.host.post({ kind: Ev.KEY, id: v.id, a, mods, text: key })
  }

  key(e, down) {
    if (down) this.lastKey = null
    const focused = this.views.focused()
    const inside = !!focused && this.root.contains(focused)
    // Keys pressed in another part of the page are that part's.
    if (!inside && (latest !== this || (focused && focused !== document.body && focused !== document.documentElement))) return
    this.swallowed = false
    if (composes(e) || !e.key || e.key === 'Unidentified' || e.key === 'Process') return
    // A press beside everything gives the focus to what scrolls there, which is nothing to the app.
    const v = inside && !focused.matches('.bn-scroller') ? this.views.of(focused) : null
    const mods = modsOf(e)
    const command = mods & ~Mod.SHIFT
    // An accent that waits for its letter. With a command key it waits for nothing, and is the key it stands on.
    const dead = e.key === 'Dead'
    if (dead && (!command || ((v?.typing || v?.field) && command === Mod.ALT))) return
    const letter = dead || Array.from(e.key).length === 1
    const enter = (e.key === 'Enter' || e.key === ' ') && !command
    const base = this.baseOf(e)
    if (!down && e.key === ' ' && this.space) {
      e.preventDefault()
      this.spaceUp(true)
      return
    }
    if (down && !mods && e.key === 'Escape') {
      const top = this.views.overlays()[0]
      if (top) {
        e.preventDefault()
        this.send({ kind: Ev.DISMISS, id: top.id })
        return
      }
    }
    // Text for a view comes from its field, letter by letter or as an input method puts it together. On a Mac
    // the Option key types, too.
    if (v?.typing && letter && !(this.host.env.apple ? command & ~Mod.ALT : command)) return
    if (v?.field) {
      if (e.key === 'Enter' && !mods && (v.field.localName === 'input' || v.typed?.sends)) {
        e.preventDefault()
        if (down && !e.repeat) this.send({ kind: Ev.SUBMIT, id: v.id })
        return
      }
      if (fieldTakes(v.field, e)) return
    } else if (v?.control) {
      if (v.control.kind === Control.SLIDER) {
        const x = slideBy(v.control.input, e, this.host.env.rtl)
        if (x !== null) {
          e.preventDefault()
          if (down && x !== v.control.input.valueAsNumber) {
            v.control.input.valueAsNumber = x
            this.send({ kind: Ev.NUMBER, id: v.id, a: x })
          }
          return
        }
      } else if (enter) return
    } else if (enter && focused?.matches('a')) {
      if (focused.hasAttribute('href') || !down || e.repeat) return
      e.preventDefault()
      if (e.key === 'Enter') focused.click()
      return
    } else if (v && (v.wants & (Wants.PRESS | Wants.KEYS)) === Wants.PRESS && !v.disabled && enter) {
      e.preventDefault()
      if (!down || e.repeat) return
      if (e.key === 'Enter') { this.send({ kind: Ev.PRESS, id: v.id, a: 1 }); return }
      this.space = { view: v, active: false }
      this.setActive(this.space, true)
      return
    }
    if (down && (e.key === 'ContextMenu' || (e.key === 'F10' && mods === Mod.SHIFT))) {
      const at = v && this.wanting(v, Wants.CONTEXT)
      if (at && !at.disabled) {
        e.preventDefault()
        // The browser reports the same key once more, as a menu event.
        this.menuKey = performance.now() + 1000
        // At the lower corner, so that the menu leaves in sight what it is about.
        this.send({ kind: Ev.CONTEXT, id: at.id, a: this.host.env.rtl ? at.frame[2] : 0, b: at.frame[3] })
        return
      }
    }
    const tab = e.key === 'Tab' && !command
    // Tab goes through the page as ever until it comes to the app.
    if (tab && !inside && !this.entered) return
    if (down) this.lastKey = e.key
    // With a command key a letter of another script stands for the one that is on the same key.
    const key = command && letter && (dead || e.key > '\x7f') ? (base && base <= '~' ? base : latin(e.code) || e.key) : e.key
    // A paste that the app asks for now is the browser's own, for which nobody has to allow anything.
    this.pastes = down && (command === Mod.CTRL || command === Mod.SUPER) && key.toLowerCase() === 'v' ? {} : null
    this.host.post({
      kind: Ev.KEY, id: v?.id ?? 1n, a: down, b: e.repeat, mods, text: `${key}\x1f${letter && !command ? e.key : ''}\x1f${e.code}\x1f${base}`,
      over: v ? 0n : this.under(), code: tab && focused?.matches('.bn-copy a') ? linksOf(v).indexOf(focused) + 1 : 0,
    }, (_, used) => {
      if (this.pastes?.view) return
      if (used) e.preventDefault()
      // Escape that nobody wants ends typing in a field, or takes back what is selected.
      else if (down && !mods && e.key === 'Escape') { if (v?.field) v.field.blur(); else deselect(this.views.stage) }
      else if (down && command && !(mods & (Mod.SHIFT | Mod.ALT)) && key.toLowerCase() === 'a') this.takeAll(e, v, inside)
    })
    this.pastes = null
  }

  /** The view under the mouse, whose surroundings the keys scroll while nothing has the focus. */
  under() {
    const el = this.mouse && this.root.getRootNode().elementFromPoint(...this.mouse)
    return (el && this.root.contains(el) && this.views.of(el)?.id) || 0n
  }

  /** Ctrl+A that the app has no use for selects its text, in the dialog in front if there is one, and nothing of the page around it. */
  takeAll(e, v, inside) {
    if (v?.typing) { e.preventDefault(); return }
    if (!this.host.full && !inside && !this.entered) return
    e.preventDefault()
    // With a selection in text that is there to be selected, all of that text.
    const text = selectionIn(this.views.stage)?.closest('.bn-copy.bn-selectable')
    if (text) { selectAll(text); return }
    selectAll(this.views.modal()?.el ?? this.views.stage)
  }

  /** Moves the focus to the next link of the view `id`, behind the one with the number `from` or before it. */
  focusLink(id, from, back) {
    const v = this.views.find(id)
    if (!v || v.told !== v.wants) return false
    const links = linksOf(v)
    const next = links[back ? Math.min(from - 1, links.length) - 1 : from]
    if (!next) return false
    next.focus()
    return true
  }

  /** Lets the Tab at hand go on from the edge of the app, whatever of it the browser would find next. */
  leave(back) {
    this.leaving = true
    this.host.guards[back ? 0 : 1].focus({ preventScroll: true })
    this.leaving = false
    this.entered = false
  }

  // ---- the clipboard ----

  /** The app asks for what is in the clipboard, for the view `v`. */
  paste(v) {
    const tell = (text) => { if (!v.gone) this.send({ kind: Ev.PASTE, id: v.id, text }) }
    const read = () => {
      const text = navigator.clipboard?.readText?.()
      if (!text) { tell(''); return }
      // Browsers ask the user, or refuse.
      text.then(tell, () => tell(''))
    }
    if (!this.pastes) { read(); return }
    this.pastes.view = v
    // The browser's own event is not far, but comes only where it thinks that something could be pasted.
    const waiting = { tell, timer: setTimeout(() => { this.pasting = null; read() }, PASTE) }
    this.pasting = waiting
  }

  pasted(e) {
    const text = e.clipboardData?.getData('text/plain') ?? ''
    if (this.pasting) {
      e.preventDefault()
      clearTimeout(this.pasting.timer)
      const { tell } = this.pasting
      this.pasting = null
      tell(text)
      return
    }
    // From the menu of the browser, or from its key where the app had no use for it.
    const v = this.views.of(this.views.focused())
    if (!v?.typing || !this.root.contains(v.el)) return
    e.preventDefault()
    this.send({ kind: Ev.PASTE, id: v.id, text })
  }

  /** Copies text of the page line by line. Fields and what the app copies itself are not concerned. */
  copied(e) {
    if (e.target?.matches?.('input, textarea')) return
    const found = selected(this.views.stage)
    if (!found || !e.clipboardData) return
    e.preventDefault()
    e.clipboardData.setData('text/plain', found.text)
  }

  // ---- drag and drop ----

  dropEvent(e) {
    const types = [...(e.dataTransfer?.types ?? [])]
    const files = types.includes('Files')
    if (!files && !types.includes('text/plain') && !types.includes('text/uri-list')) return
    const at = this.views.of(e.target)
    // Text dropped on a field is the field's.
    if (at?.field && !files) return
    const v = this.wanting(at, Wants.DROP)
    if (e.type === 'dragleave') {
      // Going on to a view further in or out comes with its own `dragenter`, before this.
      if (!this.root.contains(e.relatedTarget)) this.setDropping(null)
      return
    }
    // A file dropped beside its target would otherwise take the place of the whole app.
    if (files || v) e.preventDefault()
    if (e.type !== 'drop') {
      e.dataTransfer.dropEffect = v ? 'copy' : 'none'
      this.setDropping(v)
      return
    }
    this.dropping = null
    if (!v) return
    const [x, y] = this.local(v, e)
    if (files) {
      const all = droppedFiles(e.dataTransfer)
      if (all.length) this.send({ kind: Ev.DROP_FILES, id: v.id, a: x, b: y, text: all.map((f) => this.host.keepFile(f)).join('\x1f') })
    } else this.send({ kind: Ev.DROP_TEXT, id: v.id, a: x, b: y, text: e.dataTransfer.getData('text/plain') || e.dataTransfer.getData('text/uri-list') })
  }

  setDropping(v) {
    const was = this.dropping
    if (was === v) return
    this.dropping = v
    if (was && !was.gone) this.send({ kind: Ev.DRAG_OVER, id: was.id, a: 0 })
    if (v) this.send({ kind: Ev.DRAG_OVER, id: v.id, a: 1 })
  }
}

/** The files of a drop. A folder cannot be read as one and is left out. */
function droppedFiles(data) {
  const items = [...(data.items ?? [])].filter((i) => i.kind === 'file')
  if (!items.length) return [...data.files]
  return items.filter((i) => !i.webkitGetAsEntry?.()?.isDirectory).map((i) => i.getAsFile()).filter(Boolean)
}

/** The links in the text of `v` that can be followed: by the browser, or by the app. */
const linksOf = (v) => [...v.el.querySelectorAll('.bn-copy a')].filter((a) => a.hasAttribute('href') || v.told & Wants.PRESS)

/** Whether a wheel that turns by `dx` and `dy` still moves `v`. */
function canScroll(v, dx, dy) {
  const s = v.scroller
  const down = Math.abs(dy) >= Math.abs(dx)
  if (down ? !v.axes?.y : !v.axes?.x) return false
  const at = down ? s.scrollTop : s.scrollLeft
  const end = down ? s.scrollHeight - s.clientHeight : s.scrollWidth - s.clientWidth
  return (down ? dy : dx) < 0 ? at > 0.5 : at < end - 1
}
