// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Scroll views whose content the user makes larger and smaller: with two fingers, a touchpad, or Ctrl and the wheel. The
// content keeps its layout and is drawn larger. Offsets count in points as they are shown.

import { Ev, Pinch } from './wire.js'

/** How long it takes to come back between the limits, or to where the app wants it. */
const EASE = 250
/** How long the wheel has to rest until the drawings are drawn anew for their size. */
const SETTLE = 200
/** Past a limit it gives way less and less. */
const GIVE = 0.3

export class Zoom {
  constructor(host, view) {
    this.host = host
    this.view = view
    this.now = 1
    this.frame = 0
    this.timer = 0
    // Has the size that is shown, so that the browser knows how far there is to scroll.
    this.box = document.createElement('div')
    this.box.className = 'bn-zoom'
    const { holder, scroller } = view
    if (holder.moveBefore && holder.isConnected) { scroller.append(this.box); this.box.moveBefore(holder, null) } else { this.box.append(holder); scroller.append(this.box) }
    scroller.classList.add('bn-zooms')
  }

  get limits() {
    const { least, most } = this.view.axes
    const low = Math.max(0.01, least)
    return [low, Math.max(low, most)]
  }

  within(z) { const [low, high] = this.limits; return Math.min(high, Math.max(low, z)) }

  /** `z`, or a little of what it is past the limits. */
  giving(z) {
    const near = this.within(z)
    return z === near || !(z > 0) ? near : near * (z / near) ** GIVE
  }

  /** Gives the content of `w` by `h` points its place. */
  size(w, h) {
    this.content = [w, h]
    this.place()
  }

  place() {
    const [w, h] = this.content ?? [0, 0]
    this.view.holder.style.cssText = `width:${w}px;height:${h}px;transform:${this.now === 1 ? 'none' : `scale(${this.now})`};`
    this.box.style.width = `${w * this.now}px`
    this.box.style.height = `${h * this.now}px`
  }

  /** The point of the content at `x`, `y` in the view. */
  at(x, y) { const s = this.view.scroller; return [(s.scrollLeft + x) / this.now, (s.scrollTop + y) / this.now] }

  /** Shows the content `z` times its size, with its point `c` at `p` in the view. */
  show(z, [cx, cy], [x, y]) {
    const { view, host } = this
    const s = view.scroller
    const changed = z !== this.now
    const both = (this.now > 1) !== (z > 1)
    this.now = z
    this.place()
    if (both) host.views.setBars(view)
    s.scrollLeft = cx * z - x
    s.scrollTop = cy * z - y
    view.bars.place()
    if (changed) host.input.send({ kind: Ev.ZOOMED, id: view.id, a: z })
    host.input.scrolls.scrolled(view)
    host.views.stuckIn(view)
  }

  /** Eases to `z`, with the point `c` of the content at `p` in the end. */
  ease(z, c, p) {
    this.stop()
    const z0 = this.now
    const c0 = this.at(...p)
    const began = performance.now()
    const step = () => {
      const t = this.host.env.still ? 1 : Math.min(1, (performance.now() - began) / EASE)
      const k = 1 - (1 - t) ** 3
      this.frame = t < 1 ? requestAnimationFrame(step) : 0
      this.show(t < 1 ? z0 + (z - z0) * k : z, c0.map((x, i) => x + (c[i] - x) * k), p)
      if (t === 1) this.settle()
    }
    step()
  }

  stop() {
    cancelAnimationFrame(this.frame)
    clearTimeout(this.timer)
    this.frame = 0
  }

  /** Drawings get as many pixels as they are large now. */
  settle() { this.host.views.redraw(this.view) }

  /** The app wants it so large, scrolled to `x`, `y`. */
  to(z, x, y, smooth) {
    const s = this.view.scroller
    const p = [s.clientWidth / 2, s.clientHeight / 2]
    const c = [(x + p[0]) / z, (y + p[1]) / z]
    if (smooth) { this.ease(z, c, p); return }
    this.stop()
    this.show(z, c, p)
    this.settle()
  }

  /** Where in the view something on the page is. */
  local(e) {
    const r = this.view.scroller.getBoundingClientRect()
    const k = this.host.scale()
    return [(e.clientX - r.left) / k, (e.clientY - r.top) / k]
  }

  wheel(e) {
    const p = this.local(e)
    // The steps of a wheel are large, those of two fingers on a touchpad small.
    const d = e.deltaMode === 1 ? e.deltaY * 33 : e.deltaY
    const by = Math.abs(d) >= 50 ? 1.25 ** -Math.sign(d) : Math.exp(-d * 0.01)
    const c = this.at(...p)
    this.stop()
    this.show(this.within(this.now * by), c, p)
    this.timer = setTimeout(() => this.settle(), SETTLE)
  }

  /** A gesture of a touchpad that Safari tells of. */
  gesture(phase, e) {
    if (phase === Pinch.START) { this.stop(); this.from = { z: this.now, p: this.local(e) }; this.from.c = this.at(...this.from.p); return }
    if (!this.from) return
    const { z, c, p } = this.from
    if (phase === Pinch.MOVE) this.show(this.giving(z * e.scale), c, p)
    else { this.from = null; this.back(p) }
  }

  back(p) {
    const z = this.within(this.now)
    if (Math.abs(z - this.now) > 1e-3) this.ease(z, this.at(...p), p)
    else this.settle()
  }

  /** Two fingers went down on it. Returns what follows them. */
  start(a, b) {
    this.stop()
    const middle = (a, b) => this.local({ clientX: (a.clientX + b.clientX) / 2, clientY: (a.clientY + b.clientY) / 2 })
    const apart = (a, b) => Math.max(1, Math.hypot(a.clientX - b.clientX, a.clientY - b.clientY))
    const { view } = this
    const span = apart(a, b)
    const z = this.now
    let p = middle(a, b)
    const c = this.at(...p)
    // The browser may scroll it with the first finger already. It cannot do that where nothing scrolls by hand.
    view.scroller.classList.add('bn-held')
    return {
      view,
      move: (a, b) => { p = middle(a, b); this.show(this.giving((z * apart(a, b)) / span), c, p) },
      end: () => { view.scroller.classList.remove('bn-held'); this.back(p) },
    }
  }

  close() { this.stop() }
}
