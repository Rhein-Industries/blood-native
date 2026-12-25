// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Scrolling: the wheel, what the browser may scroll with a finger and what the app keeps, pulling past an edge, places
// to rest at, and telling the app how something scrolls.

import { Wants, Ev, Scroll, Way, modsOf } from './wire.js'
import { owns } from './fingers.js'

/** How long after its last event a wheel still turns what it began to turn. */
const TURN = 200
/** How long after its last step something has come to rest, for browsers that do not say so. */
const REST = 200
/** What scrolled so shortly before a finger was lifted goes on by itself. */
const FLING = 60
/** A finger that went less far has not chosen a way yet. */
const WAY = 3
/** Over how long speed is measured. */
const SPEED = 100
/** How long it takes until something that was pulled past its edge is back. */
const BACK = 250
/** No more places to rest at than this are laid out at once. */
const PLACES = 1000

const OPPOSITE = { [Way.LEFT]: Way.RIGHT, [Way.RIGHT]: Way.LEFT, [Way.UP]: Way.DOWN, [Way.DOWN]: Way.UP }
const isAcross = (way) => (way & (Way.LEFT | Way.RIGHT)) !== 0

/** The way that a finger goes with the step `x`, `y`. */
const wayOf = (x, y) => (Math.abs(x) > Math.abs(y) ? (x < 0 ? Way.LEFT : Way.RIGHT) : y < 0 ? Way.UP : Way.DOWN)

/** Whether the user still moves `v` with a finger that goes `way`. */
export function canScroll(v, way) {
  const s = v.scroller
  const across = isAcross(way)
  if (!s || !v.goes(across)) return false
  const at = across ? s.scrollLeft : s.scrollTop
  const end = across ? s.scrollWidth - s.clientWidth : s.scrollHeight - s.clientHeight
  return way === Way.RIGHT || way === Way.DOWN ? at > 0.5 : at < end - 1
}

export class Scrolls {
  constructor(input) {
    this.input = input
    this.host = input.host
    this.views = input.views
    /** The scrolling view that the wheel turns, how, and since when. */
    this.turning = null
    /** The fingers on the screen: where the first one went down, whose it became, what it scrolls or pulls, and two that zoom. */
    this.touch = null
  }

  start() {
    const { input } = this
    const { root } = input
    input.listen(root, 'wheel', (e) => this.wheel(e), { passive: false })
    // These run on where a pointer is taken away, as the browser scrolls with it.
    input.listen(root, 'touchstart', (e) => this.touchStart(e), { passive: true })
    input.listen(root, 'touchmove', (e) => this.touchMove(e), { passive: false })
    input.listen(root, 'touchend touchcancel', (e) => this.touchEnd(e), { passive: true })
  }

  watch(v) {
    const { scroller } = v
    v.motion = { phase: Scroll.REST, past: [0, 0], speed: [0, 0], samples: [], timer: 0, frame: 0 }
    scroller.addEventListener('scroll', () => { v.bars.show(); this.scrolled(v) }, { passive: true })
    scroller.addEventListener('scrollend', () => this.ended(v))
    v.el.addEventListener('pointerenter', (e) => { if (e.pointerType === 'mouse') v.bars.show() })
    // Also from inside of it, so that a bar that has faded can be taken hold of.
    v.el.addEventListener('pointermove', (e) => { if (e.pointerType === 'mouse' && v.bars.near(e)) v.bars.show() })
    v.bars.onHold = (on) => { v.motion.barred = on; this.tell(v, on ? Scroll.DRAG : Scroll.REST) }
  }

  forget(v) {
    if (v.motion) { clearTimeout(v.motion.timer); cancelAnimationFrame(v.motion.frame) }
    if (this.touch) {
      if (this.touch.moves === v) this.touch.moves = null
      if (this.touch.pulls === v) { this.touch.pulls = null; this.touch.route = 'app' }
      if (this.touch.zooms?.view === v) this.touch.zooms = null
    }
  }

  // ---- the wheel ----

  wheel(e) {
    const [dx, dy] = e.shiftKey && !e.deltaX ? [e.deltaY, 0] : [e.deltaX, e.deltaY]
    // Two fingers on a touchpad come as a wheel with Ctrl.
    if (e.ctrlKey) { this.wheelZooms(e); return }
    const now = performance.now()
    // A wheel that goes on moves the content the other way than a finger would.
    const goes = (x, y) => wayOf(-x, -y)
    let t = this.turning
    if (!t || now - t.at > TURN || t.view.gone || !t.view.el.isConnected) {
      t = this.turning = null
      const around = []
      for (const v of this.views.up(this.views.of(e.target))) {
        if (v.wants & Wants.WHEEL && !v.disabled) {
          // Whatever scrolls further in has reached its end.
          if (around.some((u) => canScroll(u, goes(dx, dy)))) break
          this.turned(v, e)
          return
        }
        if (v.scroller && v.axes?.byUser) around.push(v)
      }
      const down = Math.abs(dy) >= Math.abs(dx)
      const along = (v) => v.goes(!down)
      const view = around.find((v) => along(v) && canScroll(v, goes(dx, dy))) ?? (down ? around.find((v) => v.goes(true) && !v.goes(false) && canScroll(v, goes(dy, 0))) : undefined)
      if (!view) return
      // The browser moves the innermost one that goes this way, with its own ease.
      t = this.turning = { view, sideways: down && !view.goes(false), own: view === around.find(along) && !view.axes.wheel }
    }
    t.at = now
    if (t.own) return
    e.preventDefault()
    // Of what turns sideways or stands further out, or has steps of its own, the browser would not take care.
    const { axes, scroller } = t.view
    const [x, y] = t.sideways ? [dx || dy, 0] : [dx, dy]
    const steps = this.stepsOf(e)
    const unit = steps && axes.wheel ? axes.wheel : e.deltaMode === 1 ? 40 : e.deltaMode === 2 ? scroller.clientHeight : 1
    const by = (d) => (steps && axes.wheel ? steps(d) : d) * unit
    const glides = axes.wheel ? axes.smooth && !this.host.env.still : e.deltaMode !== 0
    scroller.scrollBy({ left: by(x), top: by(y), behavior: glides ? 'smooth' : 'instant' })
  }

  /** For a wheel that turns in steps what makes them of the browser's distances, and null for a touchpad. Browsers report steps as multiples of 120 besides their own pixels, or as three lines or one page. */
  stepsOf(e) {
    const turned = e.wheelDeltaY || e.wheelDeltaX
    if (e.deltaMode === 0 && Math.abs(turned || 1) % 120 !== 0) return null
    const far = e.deltaY || e.deltaX
    if (turned && far) { const one = Math.abs(far / (turned / 120)); return (d) => d / one }
    return (d) => d / (e.deltaMode === 1 ? 3 : 1)
  }

  /** A turn of the wheel that the view `v` wants itself. */
  turned(v, e) {
    e.preventDefault()
    const steps = this.stepsOf(e)
    const [dx, dy] = steps ? [steps(e.deltaX), steps(e.deltaY)] : [e.deltaX, e.deltaY]
    this.input.send({ kind: Ev.WHEEL, id: v.id, a: dx, b: dy, c: !steps, mods: modsOf(e), text: [...this.input.local(v, e), ...this.input.fingers.window(e)].join('\x1f') })
  }

  wheelZooms(e) {
    for (const v of this.views.up(this.views.of(e.target))) {
      if (v.disabled) continue
      if (v.zoom && !(v.wants & Wants.PINCH)) { e.preventDefault(); v.zoom.wheel(e); return }
      if (v.wants & (Wants.PINCH | Wants.WHEEL)) { this.turned(v, e); return }
    }
    // It would zoom an app that is the whole page.
    if (this.host.full) e.preventDefault()
  }

  // ---- fingers ----

  touchStart(e) {
    const [a, b] = e.touches
    if (e.touches.length === 1) {
      this.touch = { x: a.clientX, y: a.clientY, path: [...this.views.up(this.views.of(e.target))], route: '', moves: null, pulls: null, zooms: null }
      for (const v of this.touch.path) if (v.scroller) this.layPlaces(v)
      return
    }
    const t = this.touch
    if (!t || e.touches.length !== 2 || t.route === 'app' || t.route === 'pull') return
    for (const v of t.path) {
      if (v.wants & Wants.PINCH && !v.disabled) { t.route = 'app'; return }
      if (v.zoom && v.axes.byUser && v.el.contains(b.target)) {
        t.zooms = v.zoom.start(a, b)
        t.route = 'zoom'
        return
      }
    }
  }

  touchMove(e) {
    const t = this.touch
    if (!t) return
    if (t.route === 'zoom') {
      if (e.cancelable) e.preventDefault()
      if (t.zooms && e.touches.length > 1) t.zooms.move(e.touches[0], e.touches[1])
      return
    }
    // Once the browser scrolls, nobody can stop it.
    if (!e.cancelable) { t.route = 'browser'; return }
    if (this.input.fingers.isTaken || t.route === 'app') { e.preventDefault(); return }
    if (e.touches.length > 1) return
    const [{ clientX, clientY }] = e.touches
    const [dx, dy] = [clientX - t.x, clientY - t.y]
    if (t.route === 'pull') { e.preventDefault(); this.pull(t, dx, dy); return }
    if (t.route === 'browser') return
    if (Math.hypot(dx, dy) < WAY) return
    const way = wayOf(dx, dy)
    const [route, view] = this.routeOf(t.path, way)
    // While others share it the core has still to say whose it is.
    if (route === 'wait') { e.preventDefault(); return }
    t.route = route
    t.way = way
    t.pulls = route === 'pull' ? view : null
    if (route !== 'browser') e.preventDefault()
    if (route === 'pull') this.pull(t, dx, dy)
  }

  /** Whose a finger is that began to go `way` on the views of `path`, innermost first: 'app', 'wait' until the core knows, 'pull' of a view past its edge, or 'browser', which scrolls if there is something. */
  routeOf(path, way) {
    const f = this.input.fingers.single
    const wants = (v) => v.wants & Wants.POINTER && !v.disabled && !owns(v) && (v.touch.ways & way) !== 0 && f && !f.free
    if (path.some((v) => wants(v) && v.touch.first)) return ['wait']
    for (const v of path) {
      if (canScroll(v, way)) return ['browser']
      // What always gives way at its edges does so before anything around it scrolls.
      if (v.scroller && v.axes?.bounce === 1 && v.goes(isAcross(way))) return ['pull', v]
      if (wants(v)) return ['wait']
      if (v.wants & Wants.POINTER && !v.disabled && owns(v) && !((v.touch?.leaves ?? 0) & way)) return ['app']
    }
    return ['browser']
  }

  touchEnd(e) {
    const t = this.touch
    if (!t) return
    if (t.zooms && e.touches.length < 2) { t.zooms.end(); t.zooms = null; t.route = 'app' }
    if (e.touches.length > 0) return
    this.touch = null
    if (t.pulls) this.letGo(t.pulls)
    // What was only touched has no place to go to.
    for (const u of t.path) if (u.places && !u.gone && u !== t.moves) this.restSoon(u, REST)
    const v = t.moves
    if (!v || v.gone) return
    // It goes on by itself, or stays.
    const glides = performance.now() - (v.motion.samples.at(-1)?.[0] ?? -Infinity) < FLING && Math.hypot(...this.speed(v)) > 10
    this.tell(v, glides ? Scroll.GLIDE : Scroll.REST)
    this.restSoon(v, REST)
  }

  /** The browser took the finger `f` away: it scrolls with it. */
  lost(f) {
    const t = this.touch
    if (!t || t.moves) return
    const way = wayOf(f.last.clientX - f.x, f.last.clientY - f.y)
    const v = f.path.find((u) => canScroll(u, way))
    if (v) this.dragged(v)
  }

  dragged(v) {
    this.touch.moves = v
    this.tell(v, Scroll.DRAG)
    // A keyboard on the screen cannot come along with a finger here, so it goes.
    if (v.axes.dragKeyboard === 2 && this.host.keyboard > 0) this.views.blur()
  }

  // ---- past the edge ----

  /** A finger pulls `t.pulls` past its edge, by half as far as it goes. */
  pull(t, dx, dy) {
    const v = t.pulls
    if (!v) return
    const across = isAcross(t.way)
    const far = across ? dx : dy
    const from = t.way === Way.RIGHT || t.way === Way.DOWN ? Math.max(0, far) : Math.min(0, far)
    const k = this.host.scale()
    const by = from / 2 / k
    cancelAnimationFrame(v.motion.frame)
    this.putPast(v, across ? [-by, 0] : [0, -by], Scroll.DRAG)
  }

  /** Shows `v` as far past its edge as `past` says: below 0 past the left and the top. */
  putPast(v, past, phase) {
    const [x, y] = past
    v.el.classList.toggle('bn-pulled', x !== 0 || y !== 0)
    v.scroller.style.transform = x || y ? `translate(${-x}px,${-y}px)` : ''
    this.tell(v, phase, past)
  }

  /** What was pulled goes back. */
  letGo(v) {
    if (v.gone) return
    const from = v.motion.past
    const began = performance.now()
    const step = () => {
      const k = this.host.env.still ? 1 : Math.min(1, (performance.now() - began) / BACK)
      const left = (1 - k) ** 3
      if (k < 1) v.motion.frame = requestAnimationFrame(step)
      this.putPast(v, from.map((x) => x * left), k < 1 ? Scroll.GLIDE : Scroll.REST)
    }
    step()
  }

  // ---- places to rest at ----

  /** Has the browser let `v` rest only where it snaps to, as long as a finger scrolls it. A wheel and the app go anywhere. */
  layPlaces(v) {
    const { snap: kind, snapBy, snapFrom, x, y, byUser } = v.axes ?? {}
    const across = x && !y
    const s = v.scroller
    const snap = kind === 1 ? (across ? s.clientWidth : s.clientHeight) : kind === 2 ? snapBy : 0
    if (!(snap >= 1) || !byUser) return
    const most = across ? s.scrollWidth - s.clientWidth : s.scrollHeight - s.clientHeight
    const at = across ? s.scrollLeft : s.scrollTop
    if (most < 1) return
    if (!v.places) {
      v.places = document.createElement('div')
      v.places.className = 'bn-places'
      s.append(v.places)
    }
    const first = Math.max(Math.floor((0 - snapFrom) / snap), Math.round((at - snapFrom) / snap) - PLACES / 2)
    const all = new Set()
    for (let i = first; i < first + PLACES; i++) {
      const place = snapFrom + i * snap
      all.add(Math.min(most, Math.max(0, place)))
      if (place >= most) break
    }
    // A fling goes by one page only, but over as many rows as it is fast.
    v.places.classList.toggle('bn-pages', kind === 1)
    v.places.replaceChildren(...Array.from(all, (place) => {
      const el = document.createElement('i')
      el.style[across ? 'left' : 'top'] = `${place}px`
      return el
    }))
    s.style.scrollSnapType = `${across ? 'x' : 'y'} mandatory`
  }

  clearPlaces(v) {
    if (!v.places) return
    v.places.remove()
    v.places = null
    v.scroller.style.scrollSnapType = ''
  }

  // ---- what the app hears ----

  /** `v` moved, by whomever. */
  scrolled(v) {
    if (v.gone) return
    const at = [v.scroller.scrollLeft, v.scroller.scrollTop]
    const moved = at[0] !== v.sent[0] || at[1] !== v.sent[1]
    v.sent = at
    if (!moved) return
    this.views.stuckIn(v)
    const m = v.motion
    const now = performance.now()
    m.samples = [...m.samples.filter(([t]) => now - t < SPEED), [now, ...at]]
    if (v.wants & Wants.SCROLL) this.input.send({ kind: Ev.SCROLL, id: v.id, a: at[0], b: at[1] })
    // Safari pulls by itself and tells it with places beyond the ends.
    const over = (x, room) => (x < 0 ? x : Math.max(0, x - Math.max(0, room)))
    const s = v.scroller
    const past = m.past.some(Boolean) && v.el.classList.contains('bn-pulled') ? m.past : [over(at[0], s.scrollWidth - s.clientWidth), over(at[1], s.scrollHeight - s.clientHeight)].map((x) => (Math.abs(x) < 1.5 ? 0 : x))
    if (this.touch?.moves === v || m.barred) { this.tell(v, Scroll.DRAG, past); return }
    if (this.touch?.route === 'browser' && !this.touch.moves && this.touch.path.includes(v)) { this.dragged(v); return }
    this.tell(v, Scroll.GLIDE, past)
    this.restSoon(v, REST)
  }

  /** The browser says that `v` came to rest. */
  ended(v) {
    if (v.gone || this.touch?.moves === v || v.motion.barred || v.el.classList.contains('bn-pulled')) return
    // Each step of a wheel ends, and the next may be on its way.
    if (this.turning?.view === v && performance.now() - this.turning.at < TURN) this.restSoon(v, TURN)
    else this.rests(v)
  }

  restSoon(v, delay) {
    clearTimeout(v.motion.timer)
    v.motion.timer = setTimeout(() => this.ended(v), delay)
  }

  rests(v) {
    clearTimeout(v.motion.timer)
    this.clearPlaces(v)
    this.tell(v, Scroll.REST)
  }

  /** The app has `v` glide somewhere. */
  commanded(v) {
    this.clearPlaces(v)
    this.tell(v, Scroll.GLIDE)
    this.restSoon(v, REST)
  }

  /** How fast `v` goes, in points a second. */
  speed(v) {
    const { samples } = v.motion
    const now = performance.now()
    const last = samples.at(-1)
    const first = samples.find(([t]) => now - t < SPEED)
    if (!first || first === last) return [0, 0]
    const time = Math.max(1, now - first[0]) / 1000
    return [(last[1] - first[1]) / time, (last[2] - first[2]) / time]
  }

  tell(v, phase, past = [0, 0]) {
    const m = v.motion
    if (m.phase === phase && past.every((x, i) => x === m.past[i])) return
    if (m.phase !== phase && phase !== Scroll.GLIDE) clearTimeout(m.timer)
    m.phase = phase
    m.past = past
    if (v.gone || !(v.wants & Wants.SCROLL_STATE || v.axes?.dragKeyboard === 1)) return
    const speed = phase === Scroll.REST ? [0, 0] : this.speed(v)
    this.input.send({ kind: Ev.SCROLLING, id: v.id, code: phase, a: past[0], b: past[1], c: speed[0], d: speed[1] })
  }
}
