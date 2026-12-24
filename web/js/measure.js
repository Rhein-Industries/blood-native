// Sizes for the layout, taken from elements like those the views are made of. They stand in a
// hidden box inside the app's root, so that they get the same fonts and the same colors.

import { Kind, Control, Reader, readText, readImage, readField, readControl } from './wire.js'
import { fillText, fontCss, fontFamily } from './text.js'
import { makeControl, setLabel } from './control.js'

const ANY = 1e8
/** How many texts are remembered. */
const MOST = 5000

/** Bytes as a string of as many letters, to look something up by. */
function letters(bytes) {
  let out = ''
  for (let i = 0; i < bytes.length; i += 4096) out += String.fromCharCode.apply(null, bytes.subarray(i, i + 4096))
  return out
}

export class Measurer {
  /** `fontCame` is called when a font has come in that was asked for before. */
  constructor(root, images, fontCame) {
    this.fontCame = fontCame
    this.fonts = new Set()
    this.images = images
    this.box = document.createElement('div')
    this.box.className = 'bn-measure'
    this.box.setAttribute('aria-hidden', 'true')
    this.copy = this.box.appendChild(document.createElement('div'))
    this.edge = this.box.appendChild(document.createElement('div'))
    this.edge.append(Object.assign(document.createElement('span'), { textContent: 'x' }), document.createElement('i'))
    this.edge.lastChild.style.display = 'inline-block'
    this.controls = []
    this.lines = new Map()
    /** Sizes of texts by their bytes. */
    this.sizes = new Map()
    root.append(this.box)
  }

  /** Fonts came in or changed: what is known about them no longer holds. */
  forget() {
    this.lines.clear()
    this.sizes.clear()
  }

  /** Has a font of the page loaded that `style` names, and says when it is there: Safari sends no event for it. */
  awaitFont(style) {
    const font = `${style.italic ? 'italic ' : ''}${style.weight || 400} 14px ${fontFamily(style.family).replace(',var(--bn-font)', '')}`
    if (this.fonts.has(font)) return
    this.fonts.add(font)
    try {
      if (!document.fonts || document.fonts.check(font)) return
      document.fonts.load(font).then((found) => { if (found.length) this.fontCame() }, () => {})
    } catch { /* A name that CSS cannot read is no font of the page. */ }
  }

  /** Leaves no text behind that a search of the page or a test would find twice. */
  rest() {
    if (!this.used) return
    this.used = false
    this.copy.textContent = ''
    for (const c of this.controls) if (c?.label) setLabel(c, '')
  }

  /** Where the first line of text in this style has its baseline, and how far letters rise above it. */
  line(style) {
    const css = fontCss(style)
    let l = this.lines.get(css)
    if (!l) {
      this.edge.style.cssText = `white-space:pre;${css}`
      const top = this.edge.getBoundingClientRect()
      const base = this.edge.lastChild.getBoundingClientRect().bottom
      l = { height: top.height, baseline: base - top.top, ascent: base - this.edge.firstChild.getBoundingClientRect().top }
      this.lines.set(css, l)
    }
    return l
  }

  /** Writes width, height and baseline of a content to `out`. A `w` or `h` below 0 is not known. */
  size(kind, buffer, at, len, w, h, room, out) {
    this.used = true
    const r = new Reader(buffer, at, len)
    let size = { w: 0, h: 0, baseline: 0 }
    if (kind === Kind.TEXT) size = this.textIn(r, w >= 0 ? w : room)
    else if (kind === Kind.INPUT) size = this.field(readField(r), w >= 0 ? w : room)
    else if (kind === Kind.IMAGE) size = this.image(readImage(r), w, h)
    else if (kind === Kind.CONTROL) size = this.control(readControl(r))
    // Whole pixels, so that the layout does not round them down again.
    const scale = window.devicePixelRatio || 1
    out[0] = w >= 0 ? w : Math.ceil(size.w * scale) / scale
    out[1] = h >= 0 ? h : Math.ceil(size.h * scale) / scale
    out[2] = size.baseline
  }

  /** The size of the text in `r`. The layout asks for one in several widths, and more than once. All widths that leave it as it is on its own have one answer. */
  textIn(r, room) {
    const key = letters(r.bytes)
    let had = this.sizes.get(key)
    if (!had) {
      // Not worth more care: what is on screen comes in again at once.
      if (this.sizes.size > MOST) this.sizes.clear()
      this.sizes.set(key, had = { free: null, at: new Map() })
    }
    if (had.free && room >= had.free.w) return had.free
    let size = had.at.get(room)
    if (!size) {
      size = this.text(readText(r), room)
      if (room >= ANY) had.free = size
      else had.at.set(room, size)
    }
    return size
  }

  text(t, room) {
    const copy = this.copy
    for (const s of t.spans) if (s.style.family) this.awaitFont(s.style)
    if (!t.spans.some((s) => s.text)) {
      const l = this.line(t.spans[0]?.style ?? {})
      return { w: 0, h: l.height, baseline: l.baseline }
    }
    fillText(copy, t)
    copy.style.width = 'max-content'
    if (room < ANY) copy.style.maxWidth = `${room}px`
    const box = copy.getBoundingClientRect()
    let w = box.width
    if (t.wrap && w >= room - 0.02) {
      // Lines were broken, which leaves the box as wide as the room. Give the widest line.
      const range = document.createRange()
      range.selectNodeContents(copy)
      let left = Infinity
      let right = -Infinity
      for (const line of range.getClientRects()) {
        left = Math.min(left, line.left)
        right = Math.max(right, line.right)
      }
      if (right > left) w = Math.min(w, right - left)
    }
    let baseline = this.line(t.spans[0].style).baseline
    if (copy.firstElementChild) {
      const at = t.spans.findIndex((s) => s.text)
      const first = copy.children[at].getClientRects()[0]
      if (first) baseline = first.top - box.top + this.line(t.spans[at].style).ascent
    }
    return { w, h: box.height, baseline }
  }

  field(f, room) {
    const l = this.line(f.style)
    if (!f.multiline || !f.text) return { w: 160, h: l.height, baseline: l.baseline }
    const copy = this.copy
    copy.className = 'bn-copy'
    copy.style.cssText = `width:${room < ANY ? `${room}px` : 'max-content'};${fontCss(f.style)}`
    // A line break at the end starts a line, which `pre-wrap` shows only if something follows.
    copy.textContent = `${f.text}\u200b`
    return { w: 160, h: copy.getBoundingClientRect().height, baseline: l.baseline }
  }

  image(i, w, h) {
    const img = this.images.get(i.uri)
    if (!img.ready) return { w: 0, h: 0, baseline: 0 }
    let iw = img.el.naturalWidth / i.density
    let ih = img.el.naturalHeight / i.density
    if (w >= 0 && h < 0 && iw > 0) ih = (ih * w) / iw
    else if (h >= 0 && w < 0 && ih > 0) iw = (iw * h) / ih
    return { w: iw, h: ih, baseline: 0 }
  }

  control(c) {
    if (c.kind === Control.SLIDER || c.kind === Control.PROGRESS) return { w: 120, h: 20, baseline: 20 }
    let s = this.controls[c.kind]
    if (!s) {
      s = this.controls[c.kind] = makeControl(c.kind)
      this.box.append(s.el)
    }
    setLabel(s, c.label)
    const box = s.el.getBoundingClientRect()
    let baseline = box.height
    if (s.label && c.label) {
      const mark = s.label.appendChild(document.createElement('i'))
      mark.style.display = 'inline-block'
      baseline = mark.getBoundingClientRect().bottom - box.top
      mark.remove()
    }
    return { w: box.width, h: box.height, baseline }
  }
}
