// Scroll bars that lie over the content, for browsers whose own would take room from it. The
// layout does not know about them, so they must not.

let thick = null

/** Whether the browser's own bars take room. */
function takesRoom() {
  if (thick === null) {
    const probe = document.createElement('div')
    probe.style.cssText = 'position:absolute;top:-99px;width:50px;height:50px;overflow:scroll'
    document.body.append(probe)
    thick = probe.offsetWidth > probe.clientWidth
    probe.remove()
  }
  return thick
}

const LEAST = 28
const REST = 900

export class Bars {
  /** Draws the bars of `scroller` in the view around it, where a point is `scale()` pixels of the page. */
  constructor(scroller, scale) {
    this.scale = scale
    this.scroller = scroller
    this.own = takesRoom()
    this.bars = []
    this.timer = 0
    this.now = ''
    scroller.classList.toggle('bn-hide-bars', this.own)
  }

  /** Whether the user scrolls each way, whether bars show, and how far they stay from the edges: top, right, bottom, left. */
  set(x, y, shown, inset = [0, 0, 0, 0]) {
    this.inset = inset
    const now = `${x} ${y} ${shown}`
    if (now === this.now) return this.place()
    this.now = now
    this.scroller.style.overflowX = x ? 'auto' : 'hidden'
    this.scroller.style.overflowY = y ? 'auto' : 'hidden'
    this.scroller.classList.toggle('bn-hide-bars', this.own || !shown)
    for (const b of this.bars) b.el.remove()
    this.bars = []
    if (!this.own || !shown) return
    if (y) this.bars.push(this.make(true))
    if (x) this.bars.push(this.make(false))
    this.place()
  }

  make(down) {
    const el = document.createElement('div')
    el.className = `bn-bar ${down ? 'bn-bar-y' : 'bn-bar-x'}`
    el.setAttribute('aria-hidden', 'true')
    this.scroller.parentNode.append(el)
    const bar = { el, down, ratio: 1 }
    el.addEventListener('pointerdown', (e) => {
      if (e.button !== 0) return
      e.preventDefault()
      e.stopPropagation()
      el.setPointerCapture(e.pointerId)
      el.classList.add('bn-held')
      this.onHold?.(true)
      const from = down ? e.clientY : e.clientX
      const was = down ? this.scroller.scrollTop : this.scroller.scrollLeft
      const move = (m) => {
        const to = was + ((down ? m.clientY : m.clientX) - from) / this.scale() * bar.ratio
        this.scroller.scrollTo({ [down ? 'top' : 'left']: to, behavior: 'instant' })
      }
      const end = () => {
        el.classList.remove('bn-held')
        el.removeEventListener('pointermove', move)
        this.onHold?.(false)
        this.show()
      }
      el.addEventListener('pointermove', move)
      el.addEventListener('lostpointercapture', end, { once: true })
    })
    return bar
  }

  /** Puts the bars where the scrolled part says. */
  place() {
    const s = this.scroller
    const [top, right, bottom, left] = this.inset
    for (const b of this.bars) {
      const page = b.down ? s.clientHeight : s.clientWidth
      const all = b.down ? s.scrollHeight : s.scrollWidth
      const need = all > page + 1
      b.el.style.display = need ? '' : 'none'
      if (!need) continue
      const room = Math.max(LEAST, page - (b.down ? top + bottom : left + right))
      const length = Math.max(LEAST, (room * page) / all)
      const at = b.down ? s.scrollTop : s.scrollLeft
      b.ratio = (all - page) / Math.max(1, room - length)
      b.el.style.margin = `${b.down ? top : 0}px ${b.down ? right : 0}px ${b.down ? 0 : bottom}px ${b.down ? 0 : left}px`
      b.el.style[b.down ? 'height' : 'width'] = `${length}px`
      b.el.style.transform = `translate${b.down ? 'Y' : 'X'}(${at / b.ratio}px)`
    }
  }

  /** Whether the mouse at `e` is by one of the bars, shown or not. */
  near(e) {
    const grab = 12 * this.scale()
    return this.bars.some((b) => {
      if (b.el.style.display === 'none') return false
      const r = b.el.getBoundingClientRect()
      const [along, across, from, to, edge] = b.down ? [e.clientY, e.clientX, r.top, r.bottom, r.right] : [e.clientX, e.clientY, r.left, r.right, r.bottom]
      return across >= edge - grab && across <= edge && along >= from - 4 && along <= to + 4
    })
  }

  /** Shows them for a moment. */
  show() {
    if (!this.bars.length) return
    this.place()
    for (const b of this.bars) b.el.classList.add('bn-shown')
    clearTimeout(this.timer)
    this.timer = setTimeout(() => {
      if (this.bars.some((b) => b.el.matches(':hover, .bn-held'))) return this.show()
      for (const b of this.bars) b.el.classList.remove('bn-shown')
    }, REST)
  }

  close() { clearTimeout(this.timer) }
}
