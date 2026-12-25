// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Fingers, pens and the buttons of the mouse: what they press, and who hears of them. What a drag, a long press or a
// pinch is, the core finds out from that (native/touch.blood). What the browser scrolls with them is in scroll.js.

import { Wants, Ev, Phase, Points, Pinch, Way, Control, modsOf } from './wire.js'
import { canScroll } from './scroll.js'

/** How long a finger stays before it opens the menu, and how far it may move until then. */
const HOLD = 500
const SLOP = 10
/** How long a finger in something that scrolls does not show that it presses, as it may be about to scroll. */
const SHOWS = 130
/** A press counts together with the one before if it comes within this time and place: of a mouse, and of a finger. */
const AGAIN = 500
const NEAR = { [Points.MOUSE]: 5, [Points.PEN]: 5, [Points.ERASER]: 5, [Points.TOUCH]: 24 }

/** The buttons that are down, numbered as `PointerEvent.button` is: the browser has the secondary one before the middle one here. */
const heldOf = (e) => (e.buttons & ~6) | (e.buttons & 2 ? 4 : 0) | (e.buttons & 4 ? 2 : 0)

function kindOf(e) {
  if (e.pointerType === 'touch') return Points.TOUCH
  return e.pointerType !== 'pen' ? Points.MOUSE : e.buttons & 32 || e.button === 5 ? Points.ERASER : Points.PEN
}

/** Whether a view has all fingers on it for itself, instead of sharing them with what is in it and around it. */
export const owns = (v) => (v.wants & Wants.POINTER) !== 0 && (!v.touch || v.touch.own)

/** What `touch-action` lets the browser do on a view that hears of fingers. CSS names a way for where things scroll to, which is the other side than the finger goes. */
export function touchAction(v, full) {
  const t = v.touch
  const free = !t ? 0 : t.own ? t.leaves : 15 & ~t.ways
  if (free === 15) return ''
  const [left, right] = [free & Way.LEFT, free & Way.RIGHT]
  const [up, down] = [free & Way.UP, free & Way.DOWN]
  // On a page around the app two fingers make that larger, if the view has no use for them.
  const zoom = !full && t && !t.own && !(v.wants & Wants.PINCH) ? 'pinch-zoom' : ''
  const say = (x, y) => `touch-action:${[x, y, zoom].filter(Boolean).join(' ') || 'none'};`
  const plain = say(left && right ? 'pan-x' : '', up && down ? 'pan-y' : '')
  const whole = say(left && right ? 'pan-x' : left ? 'pan-right' : right ? 'pan-left' : '', up && down ? 'pan-y' : up ? 'pan-down' : down ? 'pan-up' : '')
  // Safari knows no single ways, and goes by the first of the two.
  return plain === whole ? plain : plain + whole
}

export class Fingers {
  constructor(input) {
    this.input = input
    this.host = input.host
    this.views = input.views
    /** What is down, by the browser's numbers. A finger is `{ id, pointer, kind, x, y, last, path, view, press, clicks, alone, taken, free }`. */
    this.all = new Map()
    this.count = 0
    /** The view that a click now belongs to, and the finger that pressed it. */
    this.pressed = null
    /** The last press, to count the ones that come together. */
    this.before = { n: 0, at: -Infinity, x: 0, y: 0, view: null, kind: 0 }
    /** The finger that may open a menu by staying, and the view whose menu it opened. */
    this.hold = null
    this.held = null
    this.pinching = null
    /** What the user pointed with last, 'touch' or 'pointer', once that is known. */
    this.hand = ''
  }

  start() {
    const { input } = this
    const { root } = input
    input.listen(root, 'pointerdown', (e) => this.down(e))
    input.listen(root, 'pointermove', (e) => { this.seen = e; this.move(e) })
    // Without a capture the mouse leaves the app with its button held.
    input.listen(window, 'pointermove', (e) => { if (e !== this.seen && this.all.has(e.pointerId)) this.move(e) })
    input.listen(window, 'pointerup', (e) => this.up(e, false))
    input.listen(window, 'pointercancel', (e) => this.up(e, true))
    input.listen(root, 'pointerover', (e) => this.over(e))
    // Safari has events of its own for two fingers on a touchpad.
    input.listen(root, 'gesturestart gesturechange gestureend', (e) => this.gesture(e), { passive: false })
  }

  // ---- places ----

  /** Where on the app's stage a pointer is. */
  window(e) {
    const box = this.views.stage.getBoundingClientRect()
    const k = this.host.scale()
    return [(e.clientX - box.left) / k, (e.clientY - box.top) / k]
  }

  /** The innermost view from `at` up that hears of fingers. A slider keeps its own, and so does text that a mouse selects. */
  listener(at, kind) {
    for (const v of this.views.up(at)) {
      if (v.wants & Wants.POINTER && !v.disabled) return v
      if (v.control?.kind === Control.SLIDER || (v.own && kind === Points.MOUSE)) return null
    }
    return null
  }

  // ---- down, moves and up ----

  down(e) {
    if (e.target.closest?.('.bn-bar')) return
    const { input, views } = this
    const at = views.of(e.target)
    const kind = kindOf(e)
    const main = e.button === 0
    // A computer with a mouse may have a screen for fingers, too.
    const hand = kind === Points.MOUSE ? 'pointer' : 'touch'
    if (hand !== this.hand) this.host.post({ kind: Ev.FACTS, text: `last_input\x1f${this.hand = hand}` })
    // Two fingers neither hold nor count.
    for (const f of this.all.values()) f.alone = false
    if (e.isPrimary) this.pressed = null
    // An end that never came.
    if (this.all.has(e.pointerId)) this.end(this.all.get(e.pointerId), e, true)
    const path = [...views.up(at)]
    const f = {
      id: kind === Points.MOUSE ? 0 : ++this.count, pointer: e.pointerId, kind, x: e.clientX, y: e.clientY, last: e, path, view: this.listener(at, kind),
      press: null, clicks: 1, button: e.button, alone: this.all.size === 0, taken: false, free: false,
    }
    this.all.set(e.pointerId, f)
    if (f.alone) this.holdStart(f, at)
    else this.holdEnd()
    if (main) {
      // The focus moves first. A finger moves it only once it has pressed, as it may be about to scroll.
      input.byTouch = kind !== Points.MOUSE
      if (!input.byTouch) {
        const to = input.focusing(at)
        if (to && !to.own && views.focused() !== to.target) to.target.focus({ preventScroll: true })
      }
    }
    // The app may have taken away what was pressed as it heard of the focus.
    const to = main ? this.pressing(at) : null
    f.clicks = this.countClicks(e, kind, to ?? f.view)
    if (to) this.pressStart(f, to)
    // The buttons at the side go back and forward, in the app if that leads somewhere, or else in the browser.
    if (e.button > 2) this.input.wentBack = input.takesMiddle(at)
    if (!f.view && e.button < 3) return
    // The browser gives a click to what has the pointer for itself, so a button further in has to be left without that.
    if (f.view && owns(f.view) && (!to || to === f.view)) this.capture(f.view, f)
    this.tell(f, Phase.DOWN, e, e.button)
  }

  /** The view that is pressed at `at`. What has all fingers for itself keeps them from what is around it. */
  pressing(at) {
    for (const v of this.views.up(at)) {
      if (v.wants & Wants.PRESS || v.own) return v.disabled || v.own || v.gone ? null : v
      if (owns(v)) return null
    }
    return null
  }

  pressStart(f, view) {
    const p = f.press = { view, active: false, timer: 0 }
    const waits = f.kind === Points.TOUCH && f.path.some((v) => v.scroller && [Way.LEFT, Way.RIGHT, Way.UP, Way.DOWN].some((way) => canScroll(v, way)))
    if (waits) p.timer = setTimeout(() => { p.timer = 0; this.input.setActive(p, true) }, SHOWS)
    else this.input.setActive(p, true)
  }

  /** A press is over: `short` if it was one, but too short to have been seen yet. */
  pressEnd(p, short) {
    if (p.timer) {
      clearTimeout(p.timer)
      p.timer = 0
      if (short) this.input.setActive(p, true)
    }
    this.input.setActive(p, false)
  }

  capture(v, f) {
    // One that is already up cannot be held.
    try { v.el.setPointerCapture(f.pointer) } catch { /* So its end comes, too. */ }
  }

  countClicks(e, kind, view) {
    const b = this.before
    const near = NEAR[kind]
    const again = kind === b.kind && e.button === b.button && e.timeStamp - b.at <= AGAIN && Math.abs(e.clientX - b.x) <= near && Math.abs(e.clientY - b.y) <= near && (kind !== Points.TOUCH || (view === b.view && this.all.size === 1))
    this.before = { n: again ? b.n + 1 : 1, at: e.timeStamp, x: e.clientX, y: e.clientY, view, kind, button: e.button }
    return this.before.n
  }

  /** Tells of `f` whoever hears of it. If that is gone, what was around it still has to know. */
  tell(f, phase, e, button = 0) {
    const to = f.view && !f.view.gone ? f.view : f.view ? f.path.find((v) => !v.gone && v.wants & Wants.POINTER) ?? null : null
    if (!to && !f.view && button < 3) return
    this.send(to, phase, e, { button, clicks: f.clicks, kind: f.kind, id: f.id })
  }

  /** Sends a POINTER event to `v`, or to the app itself. */
  send(v, phase, e, { button = 0, clicks = 1, kind = Points.MOUSE, id = 0 } = {}) {
    const place = this.window(e)
    const [x, y] = v ? this.input.local(v, e) : place
    this.host.post({
      kind: Ev.POINTER, id: v?.id ?? 1n, a: x, b: y, c: clicks, d: id, mods: modsOf(e),
      // As a number without a sign.
      code: (phase | (button << 8) | (kind << 16) | ((phase === Phase.CANCEL ? 0 : heldOf(e)) << 24)) >>> 0,
      text: [...place, kind === Points.MOUSE ? 0.5 : e.pressure ?? 0.5, e.tiltX ?? 0, e.tiltY ?? 0].join('\x1f'),
    }, phase === Phase.DOWN && button > 2 ? (_, used) => { if (used) this.input.wentBack = true } : undefined)
  }

  move(e) {
    const f = this.all.get(e.pointerId)
    if (!f) {
      if (e.buttons || e.pointerType === 'touch') return
      // A view that came to want this while the pointer was on it was never entered.
      this.over(e)
      const v = this.listener(this.views.of(e.target), Points.MOUSE)
      if (v) this.send(v, Phase.HOVER, e, { kind: kindOf(e) })
      return
    }
    f.last = e
    // Another button of a mouse that has one down goes down or up.
    if (e.button >= 0 && f.kind !== Points.TOUCH) {
      if ((heldOf(e) & (1 << e.button)) === 0) { this.letGo(f, e); return }
      const to = e.button === 0 ? this.pressing(this.views.of(e.target)) : null
      if (to) this.pressStart(f, to)
      this.tell(f, Phase.DOWN, e, e.button)
      return
    }
    if (Math.hypot(e.clientX - f.x, e.clientY - f.y) > SLOP) {
      if (this.hold?.finger === f) this.holdEnd()
      f.strays = true
      if (this.before.view === (f.press?.view ?? f.view)) this.before.at = -Infinity
    }
    this.tell(f, Phase.MOVE, e)
  }

  up(e, cancelled) {
    const f = this.all.get(e.pointerId)
    // Safari says so of each button of a mouse, the others of the last.
    if (f && !cancelled && f.kind === Points.MOUSE && e.buttons) this.letGo(f, e)
    else if (f) this.end(f, e, cancelled)
  }

  /** One button of the mouse went up while others are down. */
  letGo(f, e) {
    this.tell(f, Phase.UP, e, e.button)
    if (e.button !== 0 || !f.press) return
    this.pressEnd(f.press, true)
    if (!f.taken) this.pressed = { view: f.press.view, finger: f }
    f.press = null
  }

  /** `f` was lifted, or taken away by the browser, which may scroll with it. */
  end(f, e, cancelled) {
    this.all.delete(f.pointer)
    if (this.hold?.finger === f) this.holdEnd()
    if (cancelled) this.before.at = -Infinity
    const press = f.press
    f.press = null
    this.tell(f, cancelled ? Phase.CANCEL : Phase.UP, cancelled ? f.last : e, cancelled ? f.button : Math.max(0, e.button))
    if (press) this.pressEnd(press, !cancelled)
    if (cancelled || f.taken || !press) return
    if (f.alone) {
      // The click that follows says whether the pointer was still inside.
      this.pressed = { view: press.view, finger: f }
      return
    }
    // Browsers make no click of fingers that were down together, as on the keys of a piano.
    if (f.kind !== Points.TOUCH || f.strays) return
    const under = this.input.root.getRootNode().elementFromPoint(e.clientX, e.clientY)
    if (under && press.view.el.contains(under)) this.sendPress(press.view, e, 1, f)
  }

  /** The window lost all that is down. */
  endAll() {
    for (const f of [...this.all.values()]) this.end(f, f.last, true)
    this.holdEnd()
  }

  /** A press on `v` by the pointer at `e`, which was `f`. */
  sendPress(v, e, clicks, f) {
    const [x, y] = this.input.local(v, e)
    this.input.send({ kind: Ev.PRESS, id: v.id, a: clicks, b: x, c: y, d: f ? f.id + 1 : 0, mods: modsOf(e), text: this.window(e).join('\x1f') })
  }

  /** The core knows whose the finger with the number `id` is: that of the view `node` alone, or with 0 nobody's, so that the browser may scroll with it. */
  given(id, node) {
    const f = [...this.all.values()].find((x) => x.id === id)
    if (!f) return
    f.free = node === 0n
    f.taken = !f.free
    if (f.free) return
    if (this.hold?.finger === f) this.holdEnd()
    if (f.press) this.pressEnd(f.press, false)
    f.press = null
    this.pressed = null
    const v = this.views.find(node)
    if (v) this.capture(v, f)
  }

  /** Whether some finger is a view's alone, so that nothing scrolls with it. */
  get isTaken() {
    for (const f of this.all.values()) if (f.taken && f.kind !== Points.MOUSE) return true
    return false
  }

  /** The one finger on the screen, or null. */
  get single() {
    const all = [...this.all.values()].filter((f) => f.kind === Points.TOUCH)
    return all.length === 1 ? all[0] : null
  }

  forget(v) { if (this.pinching === v) this.pinching = null }

  // ---- hover ----

  over(e) {
    const f = this.all.get(e.pointerId)
    // What drags has the pointer, wherever that is.
    if (e.pointerType === 'touch' || (f && (f.taken || (f.view && owns(f.view))))) return
    this.input.setHovered([...this.views.up(this.views.of(e.target))])
  }

  // ---- the menu gesture ----

  /** Holding a finger still opens the menu on systems that do not say so themselves. */
  holdStart(f, at) {
    this.holdEnd()
    this.held = null
    if (f.kind === Points.MOUSE) return
    const v = this.menuFor(at)
    if (!v || v.disabled) return
    this.hold = { finger: f, timer: setTimeout(() => {
      this.hold = null
      this.menu(v, f.last)
      this.held = v
    }, HOLD) }
  }

  /** The view whose menu a finger that stays at `at` opens. Null if that is a long press for something further in. */
  menuFor(at) {
    for (const v of this.views.up(at)) {
      if (v.touch?.long) return null
      if (v.wants & Wants.CONTEXT) return v
      if (v.own) return null
    }
    return null
  }

  holdEnd() {
    clearTimeout(this.hold?.timer)
    this.hold = null
  }

  menu(v, e) {
    // The press that opened the menu presses nothing.
    for (const f of this.all.values()) if (f.press) { this.pressEnd(f.press, false); f.press = null }
    this.pressed = null
    if (v.gone) return
    const [x, y] = this.input.local(v, e)
    this.input.send({ kind: Ev.CONTEXT, id: v.id, a: x, b: y })
  }

  // ---- two fingers on a touchpad, in Safari ----

  gesture(e) {
    // On a touch screen it tells the same of fingers that are heard of one by one.
    if (this.all.size > 0) { if (this.host.full || this.pinching) e.preventDefault(); return }
    if (e.type === 'gesturestart') {
      this.pinching = null
      for (const v of this.views.up(this.views.of(e.target))) if ((v.wants & Wants.PINCH || v.zoom) && !v.disabled) { this.pinching = v; break }
    }
    const v = this.pinching
    if (this.host.full || v) e.preventDefault()
    if (!v) return
    const phase = e.type === 'gesturestart' ? Pinch.START : e.type === 'gesturechange' ? Pinch.MOVE : Pinch.END
    if (phase === Pinch.END) this.pinching = null
    if (v.zoom && !(v.wants & Wants.PINCH)) { v.zoom.gesture(phase, e); return }
    const [x, y] = this.input.local(v, e)
    this.input.send({ kind: Ev.PINCH, id: v.id, code: phase, a: e.scale, b: e.rotation, c: x, d: y, mods: modsOf(e), text: this.window(e).join('\x1f') })
  }
}
