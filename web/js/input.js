// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What the user does, as events of the core. All listeners sit on the app's root or the window;
// which view an event is for is looked up when it comes.

import { Wants, Mod, Ev, Phase, Control, bytesBefore } from './wire.js'
import { composes, fieldTakes, watchField } from './field.js'
import { slideBy } from './control.js'

const HOLD = 500
const SLOP = 10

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
    this.hovered = new Set()
    /** The view held down, and the one that follows the pointer. */
    this.press = null
    this.drag = null
    this.pressed = null
    this.swallowed = false
    this.clicks = { n: 0, at: -Infinity, x: 0, y: 0 }
    this.dropping = null
    this.stop = new AbortController()
    latest = this
  }

  listen(target, names, on, options = {}) {
    for (const name of names.split(' ')) target.addEventListener(name, on, { ...options, signal: this.stop.signal })
  }

  start() {
    const { root } = this
    this.listen(root, 'pointerdown focusin', () => { latest = this }, { capture: true })
    this.listen(root, 'pointerdown', (e) => this.pressOutside(e), { capture: true })
    this.listen(root, 'mousedown click dblclick auxclick', (e) => this.swallow(e), { capture: true })
    this.listen(root, 'pointerdown', (e) => this.pointerDown(e))
    this.listen(root, 'pointermove', (e) => this.pointerMove(e))
    this.listen(window, 'pointerup', (e) => this.pointerUp(e, false))
    this.listen(window, 'pointercancel', (e) => this.pointerUp(e, true))
    this.listen(window, 'blur', () => this.pointerUp(null, true))
    this.listen(root, 'mousedown', (e) => this.mouseDown(e))
    this.listen(root, 'click', (e) => this.click(e))
    this.listen(root, 'pointerover', (e) => this.hover(e))
    this.listen(root, 'pointerleave', () => this.setHovered([]))
    this.listen(root, 'contextmenu', (e) => this.contextMenu(e))
    this.listen(root, 'wheel', (e) => this.wheel(e), { passive: false })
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
    try { f() } finally { this.quiet-- }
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
    const chain = [...this.views.up(v)].reverse()
    if (!chain.some((u) => u.lookCss.includes('transform:'))) {
      const box = v.el.getBoundingClientRect()
      return [e.clientX - box.left, e.clientY - box.top]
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
    const p = m.inverse().transformPoint(new DOMPoint(e.clientX - box.left, e.clientY - box.top))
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
    if (p.view.wants & Wants.ACTIVE && !p.view.gone) this.send({ kind: Ev.ACTIVE, id: p.view.id, a: on })
  }

  pointerDown(e) {
    if (!e.isPrimary || e.target.closest?.('.bn-bar')) return
    const at = this.views.of(e.target)
    this.pressed = null
    this.holdStart(e, at)
    if (e.button !== 0) return
    const v = this.wanting(at, Wants.PRESS | Wants.POINTER)
    if (!v || v.disabled || v.own) return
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
    for (const v of this.views.up(this.views.of(e.target))) if (v.wants & Wants.POINTER && !v.disabled) this.sendPointer(v, Phase.HOVER, e)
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

  /** The focus stays where it is if what is pressed does not take it, as a button of a text editor. */
  mouseDown(e) {
    const at = this.views.of(e.target)
    const v = this.wanting(at, Wants.PRESS | Wants.POINTER)
    if (v && !v.own && ![...this.views.up(at)].some((u) => u.wants & Wants.FOCUSABLE)) {
      if (!at.selectable) e.preventDefault()
      return
    }
    // The room around a field's text is the field's, too.
    if (at?.field && e.target !== at.field && e.button === 0) {
      e.preventDefault()
      at.field.focus()
    }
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
    if (pointer && at?.selectable && !getSelection().isCollapsed) return
    this.send({ kind: Ev.PRESS, id: v.id, a: Math.max(1, e.detail), mods: modsOf(e) })
  }

  // ---- hover ----

  hover(e) {
    if (e.pointerType === 'touch' || this.drag) return
    this.setHovered([...this.views.up(this.views.of(e.target))])
  }

  setHovered(views) {
    const now = new Set(views)
    const was = this.hovered
    this.hovered = now
    this.host.batch(() => {
      for (const v of was) if (!now.has(v) && !v.gone && v.wants & Wants.HOVER) this.send({ kind: Ev.HOVER, id: v.id, a: 0 })
      for (const v of now) if (!was.has(v) && v.wants & Wants.HOVER) this.send({ kind: Ev.HOVER, id: v.id, a: 1 })
    })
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
    let v = this.views.of(e.target)
    for (; v; v = v.parent) {
      if (v.wants & Wants.WHEEL && !v.disabled) break
      if (v.scroller && canScroll(v, e)) return
    }
    if (!v) return
    e.preventDefault()
    // A wheel comes in steps, which browsers report as multiples of 120 besides their own pixels.
    const steps = e.deltaMode !== 0 || (Math.abs(e.wheelDeltaY || e.wheelDeltaX || 1) % 120 === 0)
    const [dx, dy] = steps ? [0 - (e.wheelDeltaX ?? 0) / 120, 0 - (e.wheelDeltaY ?? 0) / 120] : [e.deltaX, e.deltaY]
    this.send({ kind: Ev.WHEEL, id: v.id, a: dx, b: dy, c: !steps, mods: modsOf(e) })
  }

  watchScroll(v) {
    v.scroller.addEventListener('scroll', () => { v.bars.show(); this.scrolled(v) }, { passive: true })
    v.el.addEventListener('pointerenter', (e) => { if (e.pointerType === 'mouse') v.bars.show() })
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
    watchField(v, (e) => this.send(e), (text) => this.views.setValue(v, text))
  }

  /** Something in one of the browser's own controls changed. */
  changed(e) {
    const v = this.views.of(e.target)
    if (!v?.control || !v.control.input) return
    if (v.control.kind === Control.SLIDER) this.send({ kind: Ev.NUMBER, id: v.id, a: v.control.input.valueAsNumber })
    else this.send({ kind: Ev.TOGGLE, id: v.id, a: v.control.input.checked })
  }

  /** Tells the app where the cursor of its field stands, if it asked. */
  selected() {
    const v = this.views.of(this.views.focused())
    if (!v?.field || !(v.wants & Wants.SELECT)) return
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
    const on = e.type === 'focusin'
    v.target.classList.toggle('bn-ring', on && !v.own && !(v.wants & Wants.FOCUS))
    if (!(v.wants & Wants.FOCUS)) return
    this.host.post({ kind: Ev.FOCUS, id: v.id, a: on, b: on && v.target.matches(':focus-visible') }, (drawn) => {
      // An app that shows nothing for the focus gets the browser's ring.
      if (on && !drawn && !v.own) v.target.classList.add('bn-ring')
    })
  }

  // ---- keys ----

  key(e, down) {
    const focused = this.views.focused()
    const inside = !!focused && this.root.contains(focused)
    // Keys pressed in another part of the page are that part's.
    if (!inside && (latest !== this || (focused && focused !== document.body))) return
    this.swallowed = false
    if (composes(e) || !e.key || e.key === 'Dead' || e.key === 'Unidentified' || e.key === 'Process') return
    const v = inside ? this.views.of(focused) : null
    const mods = modsOf(e)
    const enter = e.key === 'Enter' || e.key === ' '
    if (down && !mods && e.key === 'Escape') {
      const top = this.views.overlays()[0]
      if (top) {
        e.preventDefault()
        this.send({ kind: Ev.DISMISS, id: top.id })
        return
      }
    }
    if (v?.field) {
      if (e.key === 'Enter' && !mods && v.field.localName === 'input') {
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
      } else if (enter && !mods) return
    } else if (enter && focused?.matches('a[href]')) return
    else if (v && (v.wants & (Wants.PRESS | Wants.KEYS)) === Wants.PRESS && !v.disabled && enter && !mods) {
      e.preventDefault()
      if (down && !e.repeat) this.send({ kind: Ev.PRESS, id: v.id, a: 1 })
      return
    }
    if (down && (e.key === 'ContextMenu' || (e.key === 'F10' && mods === Mod.SHIFT))) {
      const at = v && this.wanting(v, Wants.CONTEXT)
      if (at && !at.disabled) {
        e.preventDefault()
        // The browser reports the same key once more, as a menu event.
        this.menuKey = performance.now() + 1000
        this.send({ kind: Ev.CONTEXT, id: at.id, a: at.frame[2] / 2, b: at.frame[3] / 2 })
        return
      }
    }
    const types = !(mods & ~Mod.SHIFT) && Array.from(e.key).length === 1
    this.host.post({ kind: Ev.KEY, id: v?.id ?? 1n, a: down, b: e.repeat, mods, text: `${e.key}\x1f${types ? e.key : ''}` }, (_, used) => {
      if (used) e.preventDefault()
    })
    if (down && e.key === 'Tab' && !e.defaultPrevented && !(mods & ~Mod.SHIFT)) this.tab(e)
  }

  /** An open overlay keeps the focus inside: past its end it starts again. */
  tab(e) {
    // While a modal overlay is open the app itself moves the focus.
    if (this.views.overlays().some((v) => v.wants & Wants.MODAL)) { e.preventDefault(); return }
    const focused = this.views.focused()
    const around = [...this.views.up(this.views.of(focused))].at(-1)
    if (!around || !(around.layer > 0)) return
    const stops = [...around.el.querySelectorAll('a[href], button, input, textarea, [tabindex]')]
      .filter((el) => el.tabIndex >= 0 && !el.disabled && el.getClientRects().length > 0 && getComputedStyle(el).visibility !== 'hidden')
    if (!stops.length) return
    const last = e.shiftKey ? stops[0] : stops.at(-1)
    if (focused !== last && stops.includes(focused)) return
    e.preventDefault()
    ;(e.shiftKey ? stops.at(-1) : stops[0]).focus()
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
    if (files) this.send({ kind: Ev.DROP_FILES, id: v.id, text: [...e.dataTransfer.files].map((f) => this.host.keepFile(f)).join('\x1f') })
    else this.send({ kind: Ev.DROP_TEXT, id: v.id, text: e.dataTransfer.getData('text/plain') || e.dataTransfer.getData('text/uri-list') })
  }

  setDropping(v) {
    const was = this.dropping
    if (was === v) return
    this.dropping = v
    if (was && !was.gone) this.send({ kind: Ev.DRAG_OVER, id: was.id, a: 0 })
    if (v) this.send({ kind: Ev.DRAG_OVER, id: v.id, a: 1 })
  }
}

function canScroll(v, e) {
  const s = v.scroller
  const [dx, dy] = e.shiftKey && !e.deltaX ? [e.deltaY, 0] : [e.deltaX, e.deltaY]
  const down = Math.abs(dy) >= Math.abs(dx)
  if (down ? !v.axes?.y : !v.axes?.x) return false
  const at = down ? s.scrollTop : s.scrollLeft
  const end = down ? s.scrollHeight - s.clientHeight : s.scrollWidth - s.clientWidth
  return (down ? dy : dx) < 0 ? at > 0 : at < end - 1
}

