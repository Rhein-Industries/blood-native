// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// The elements behind the nodes, and the changes an update brings.

import { Kind, Wants, Ev, Reader, WIRE_VERSION, readLook, readText, readImage, readField, readControl, readAccess, readTyping, indexOfByte } from './wire.js'
import { borderUsed, borderWithin, lookCss } from './look.js'
import { fillText, textSlack, textCss, openableUrl } from './text.js'
import { makeControl, setControl } from './control.js'
import { clearAccess, describe, setAccess, setHidden } from './access.js'
import { replay } from './canvas.js'
import { Bars } from './bars.js'
import { limit } from './field.js'
import { Typing } from './typing.js'

const NONE = [0, 0, 0, 0]
const FITS = ['contain', 'cover', 'fill', 'none', 'scale-down']

const make = (tag, name) => Object.assign(document.createElement(tag), { className: name })
const div = (name) => make('div', name)

/** The elements for roles that HTML has a word for, so that a reader and a search engine find the parts of the page. */
const TAGS = { 11: 'h2', 12: 'ul', 13: 'li', 41: 'section', 42: 'nav', 45: 'article', 46: 'code', 47: 'figure' }
/** Roles whose texts are the name or the value of one thing, and no paragraphs. */
const NAMED = new Set([1, 2, 3, 4, 5, 10, 11, 15, 16, 19, 20, 21, 22, 27, 32, 33, 34, 37, 50, 51, 52])

/** One node on screen. */
class View {
  constructor(id, parent, kind, layer, tag, scale) {
    this.id = id
    this.parent = parent
    this.kind = kind
    this.layer = layer
    this.el = make(tag, 'bn')
    this.el.bnView = this
    /** The element that takes the focus and that ARIA attributes go on. */
    this.target = this.el
    /** Holds the children. */
    this.holder = this.el
    this.children = new Set()
    this.wants = 0
    this.frame = NONE
    this.pad = NONE
    /** Widths of the border: as asked for, and as drawn. */
    this.line = null
    this.border = NONE
    this.lookCss = ''
    this.access = null
    /** Read as one thing, with nothing in it. */
    this.one = false
    if (kind === Kind.SCROLL) {
      this.scroller = div('bn-scroller')
      this.scroller.tabIndex = -1
      this.holder = div('bn-holder')
      this.scroller.append(this.holder)
      this.el.append(this.scroller)
      this.bars = new Bars(this.scroller, scale)
      this.sent = [0, 0]
    }
  }

  get disabled() { return (this.wants & Wants.DISABLED) !== 0 }
  /** The events it gets, which are none while it is disabled. */
  get told() { return this.disabled ? 0 : this.wants }
  /** The element that shows the focus. The field to type into cannot be seen. */
  get shown() { return this.typing ? this.el : this.target }
  /** A part that handles presses and keys by itself. */
  get own() { return !!(this.field || this.control) }
}

/** What the browser may still do with a finger on a view that hears of it: see BN_OP_TOUCH. A way of a finger (1 left, 2 right,
 * 4 up, 8 down) is named by CSS for where it scrolls to, which is the other side. */
function touchAction(t) {
  // One that did not say has its fingers for itself. Otherwise it leaves them all the ways it is not dragged.
  const free = !t ? 0 : t.own ? t.leaves : 15 & ~t.ways
  if (free === 15) return ''
  const x = ['', 'pan-right', 'pan-left', 'pan-x'][free & 3]
  const y = ['', 'pan-down', 'pan-up', 'pan-y'][free >> 2]
  return `touch-action:${`${x} ${y}`.trim() || 'none'};`
}

export class Views {
  constructor(host) {
    this.host = host
    this.stage = div('bn-stage')
    this.byId = new Map()
    this.canvases = new Set()
    this.drawn = 0
    /** Views that others name in ARIA, which takes an `id` on their elements. One that goes may come back, as the rows of long lists do. */
    this.named = new Set()
    this.valued = new Set()
    /** An overlay came, went, or keeps the rest of the page out now. */
    this.layered = false
  }

  find(id) { return this.byId.get(id) ?? null }

  /** The view that `node` belongs to. */
  of(node) {
    for (let n = node; n && n !== this.stage; n = n.parentNode ?? n.host) if (n.bnView) return n.bnView
    return null
  }

  /** `view` and everything around it, innermost first. */
  *up(view) { for (let v = view; v; v = v.parent) yield v }

  /** The open overlays that a press or a key can close, topmost first. */
  overlays() {
    const out = []
    for (let el = this.stage.lastElementChild; el; el = el.previousElementSibling) {
      const v = el.bnView
      if (v.layer > 0 && !(v.wants & Wants.PASSIVE)) out.push(v)
    }
    return out
  }

  /** Carries out an update. Throws if it is of another version or cannot be read. */
  apply(buffer, at, len) {
    const r = new Reader(buffer, at, len)
    const version = r.u32()
    if (version !== WIRE_VERSION) throw new Error(`the app writes version ${version} of the format, this page reads ${WIRE_VERSION}`)
    for (;;) {
      const op = r.op()
      // What was behind a dialog has to be there again before it gets the focus.
      if ((op === 0 || op >= 20) && this.layered) this.shutOut()
      // What is in a view may have come or gone since it was described.
      if (op === 0) { this.describeAgain(); return }
      this.change(op, r)
      r.next()
    }
  }

  /** Looks again which of the values are said by what their views show. */
  describeAgain() {
    for (const v of this.valued) {
      if (v.gone || !v.access.value) this.valued.delete(v)
      else describe(v, v.access)
    }
  }

  /** Keeps the focus, searching in the page and screen readers out of what is behind the front modal overlay. */
  shutOut() {
    this.layered = false
    let behind = false
    for (let el = this.stage.lastElementChild; el; el = el.previousElementSibling) {
      if (el.inert !== behind) el.inert = behind
      if (el.bnView.layer > 0 && el.bnView.wants & Wants.MODAL) behind = true
    }
  }

  /** The front modal overlay, or null. */
  modal() { return this.overlays().find((v) => v.wants & Wants.MODAL) ?? null }

  /** The `id` of the element of the view `id`, which may be made later. */
  nameOf(id) {
    if (!this.named.has(id)) {
      this.named.add(id)
      const v = this.find(id)
      if (v) v.el.id = this.elementId(id)
    }
    return this.elementId(id)
  }

  elementId(id) { return `${this.host.name}-${id}` }

  change(op, r) {
    // The operations up to 19 change views, the ones from 20 are commands.
    if (op === 1) return this.create(r)
    if (op <= 11 || op === 20 || (op >= 22 && op <= 24) || op === 32 || op === 33 || op === 39) {
      const v = this.find(r.u64())
      switch (op) {
        case 2: if (v) this.remove(v); return
        case 3: { const after = r.u64(); if (v) this.move(v, after); return }
        case 4: { const f = r.floats(8); if (v) this.setFrame(v, f); return }
        case 5: { const l = readLook(r); if (v) this.setLook(v, l); return }
        case 6: { const part = r.part(r.u32()); if (v) this.setContent(v, part); return }
        case 7: { const w = r.u32(); if (v) this.setWants(v, w); return }
        case 8: { const a = readAccess(r); if (v) { v.access = a; this.setAccess(v) } return }
        case 9: { const e = r.floats(2); if (v) this.setExtent(v, e); return }
        case 10: {
          r.floats(4)
          const ways = r.u8(), own = r.flag()
          if (v) { v.touch = { ways: ways & 15, leaves: ways >> 4, own }; this.style(v) }
          return
        }
        case 11: { const t = readTyping(r); if (v) v.typed = t; return }
        case 20: if (v) this.focus(v); return
        case 22: if (v) this.reveal(v); return
        case 23: { const x = r.f32(), y = r.f32(), smooth = r.flag(); if (v) this.scrollTo(v, x, y, smooth); return }
        case 32: if (v) this.host.input.paste(v); return
        case 39: if (v) this.readFrom(v); return
        case 33: { const at = r.floats(4); v?.typing?.place(at); return }
        case 24: { const from = Number(r.u64()), to = Number(r.u64()); if (v) this.select(v, from, to); return }
      }
    }
    switch (op) {
      case 21: this.blur(); return
      case 25: this.host.setTitle(r.text()); return
      case 26: this.host.copy(r.text()); return
      case 27: { const url = openableUrl(this.host.site.asset(r.text())); if (url) window.open(url, '_blank', 'noopener'); return }
      case 28: this.host.resize(r.f32(), r.f32()); return
      // A page has no say over the browser's window.
      case 29: case 30: return
      case 31: this.host.fullscreen(r.flag()); return
      case 37: this.host.setAppearance(r.u8()); return
      case 58: { const rtl = r.flag(); this.host.setLanguage(r.text(), rtl); return }
      case 38: { const now = r.flag(); this.host.announce(r.text(), now); return }
      // A node has a finger to itself now, or gives it back.
      case 47: { r.u32(); if (r.u64()) this.host.input.keptFinger = true; return }
      // The others are for what a page has not, or for later hosts.
    }
  }

  // ---- the tree ----

  create(r) {
    const id = r.u64(), parentId = r.u64(), after = r.u64(), kind = r.u8(), layer = r.u32()
    const role = r.u8()
    const parent = parentId ? this.find(parentId) : null
    if ((parentId && !parent) || this.byId.has(id)) return
    const v = new View(id, parent, kind, layer, this.tagFor(kind, role, parent), () => this.host.scale())
    v.role = role
    if (this.named.has(id)) v.el.id = this.elementId(id)
    if (!parent) this.layered = true
    if (parent?.one) setHidden(v, true)
    this.byId.set(id, v)
    parent?.children.add(v)
    this.insert(v, after)
    if (kind === Kind.SCROLL) this.host.input.watchScroll(v)
  }

  tagFor(kind, role, parent) {
    if (kind !== Kind.VIEW && kind !== Kind.TEXT) return 'div'
    if (TAGS[role]) return TAGS[role]
    if (kind !== Kind.TEXT || role || parent?.el.localName === 'ul') return 'div'
    for (const v of this.up(parent)) if (v.wants & Wants.PRESS || NAMED.has(v.role)) return 'div'
    return 'p'
  }

  /** Puts another element in place of the one of `v`: only its level says which heading it is. */
  retag(v, tag) {
    const was = v.el
    if (was.localName === tag) return
    const el = make(tag, was.className)
    for (const { name, value } of was.attributes) if (name !== 'style' && name !== 'class') el.setAttribute(name, value)
    el.style.cssText = was.style.cssText
    el.bnView = v
    el.inert = was.inert
    const held = was.contains(this.focused()) ? this.focused() : null
    this.host.input.quietly(() => {
      el.append(...was.childNodes)
      was.replaceWith(el)
      if (v.target === was) v.target = el
      if (v.holder === was) v.holder = el
      v.el = el
      if (held) (held === was ? el : held).focus({ preventScroll: true })
    })
  }

  insert(v, after) {
    const holder = v.parent ? v.parent.holder : this.stage
    const sibling = after ? this.find(after) : null
    // Bars and controls of the view itself stay where they are, before and after the children.
    holder.insertBefore(v.el, sibling ? sibling.el.nextSibling : holder.firstChild)
  }

  remove(v) {
    this.forget(v)
    v.parent?.children.delete(v)
    if (!v.parent) this.layered = true
    v.el.remove()
  }

  forget(v) {
    for (const c of v.children) this.forget(c)
    this.byId.delete(v.id)
    this.canvases.delete(v)
    v.bars?.close()
    this.host.input.forget(v)
    v.gone = true
  }

  /** Taking an element out and putting it back would end its focus and its scrolling. */
  move(v, after) {
    if (!v.parent) this.layered = true
    const holder = v.parent ? v.parent.holder : this.stage
    const sibling = after ? this.find(after) : null
    const before = sibling ? sibling.el.nextSibling : holder.firstChild
    if (before === v.el || v.el.nextSibling === before) return
    if (holder.moveBefore && v.el.isConnected) { holder.moveBefore(v.el, before); return }
    const held = v.el.contains(this.focused()) ? this.focused() : null
    const range = held?.matches('.bn-field') ? [held.selectionStart, held.selectionEnd, held.selectionDirection] : null
    const scrolled = [...v.el.querySelectorAll('.bn-scroller, textarea')].filter((s) => s.scrollTop || s.scrollLeft).map((s) => [s, s.scrollLeft, s.scrollTop])
    this.host.input.quietly(() => {
      holder.insertBefore(v.el, before)
      for (const [s, x, y] of scrolled) { s.scrollLeft = x; s.scrollTop = y }
      if (held) held.focus({ preventScroll: true })
      if (range) held.setSelectionRange(...range)
    })
  }

  // ---- what a view is like ----

  setFrame(v, [x, y, w, h, ...pad]) {
    const sized = w !== v.frame[2] || h !== v.frame[3] || pad.some((p, i) => p !== v.pad[i])
    v.frame = [x, y, w, h]
    v.pad = pad
    this.style(v)
    if (!sized) return
    this.fit(v)
    if (v.scroller) this.setBars(v)
  }

  setLook(v, look) {
    v.lookCss = lookCss(look)
    v.line = look.border?.widths ?? null
    this.style(v)
  }

  style(v) {
    const [x, y, w, h] = v.frame
    const [top, , , left] = v.parent?.border ?? NONE
    const border = v.line ? this.squeeze(v.line, w, h) : NONE
    let css = `left:${x - left}px;top:${y - top}px;width:${Math.max(0, w)}px;height:${Math.max(0, h)}px;${v.lookCss}`
    if (v.line && border.some((b, i) => b !== borderUsed(v.line[i]))) css += `border-width:${border.map((b) => `${b}px`).join(' ')};`
    if (v.wants & Wants.POINTER) css += touchAction(v.touch)
    if (v.wants & Wants.NO_POINTER) css += 'pointer-events:none;'
    v.el.style.cssText = css
    if (border.every((b, i) => b === v.border[i])) return
    v.border = border
    // Children are placed from inside the border, but the layout counts from its outer edge.
    for (const c of v.children) this.style(c)
    this.fit(v)
    if (v.extent) this.setExtent(v, v.extent)
  }

  /** The widths of a border as the browser draws them. It would let a box that is smaller than its border grow. */
  squeeze([top, right, bottom, left], w, h) {
    const t = borderWithin(top, h)
    const l = borderWithin(left, w)
    return [t, borderWithin(right, w - l), borderWithin(bottom, h - t), l]
  }

  /** The room inside border and padding, from the inner edge of the border. */
  room(v) {
    const [, , w, h] = v.frame
    const [bt, br, bb, bl] = v.border
    const [pt, pr, pb, pl] = v.pad
    return { x: pl, y: pt, w: Math.max(0, w - bl - br - pl - pr), h: Math.max(0, h - bt - bb - pt - pb) }
  }

  /** Puts the parts a view is made of in the room it has. */
  fit(v) {
    const at = v.inside
    if (v.field) {
      v.field.style.padding = v.pad.map((p) => `${p}px`).join(' ')
      return
    }
    if (!at) return
    const { x, y, w, h } = this.room(v)
    at.style.left = `${x}px`
    at.style.top = `${y}px`
    at.style.width = `${w}px`
    if (v.kind === Kind.CONTROL) {
      // A control that needs more height than it gets stays centered.
      at.style.height = `${h}px`
    } else if (v.kind !== Kind.TEXT) at.style.height = `${h}px`
    if (v.kind === Kind.CANVAS) this.drawSoon(v)
  }

  part(v, name, tag = 'div') {
    v.inside = make(tag, name)
    v.el.append(v.inside)
    this.fit(v)
    return v.inside
  }

  setContent(v, bytes) {
    const r = new Reader(bytes.buffer, bytes.byteOffset, bytes.length)
    switch (v.kind) {
      case Kind.TEXT: this.setText(v, readText(r)); break
      case Kind.IMAGE: this.setImage(v, readImage(r)); break
      case Kind.INPUT: this.setField(v, readField(r)); break
      case Kind.CONTROL: this.setControl(v, readControl(r)); break
      case Kind.SCROLL: v.axes = { x: r.flag(), y: r.flag(), bars: r.flag() }; this.setBars(v); break
      // Read when it is drawn, which happens at most once for each frame.
      case Kind.CANVAS: v.drawing = bytes.slice(); v.fresh = true; if (!v.inside) this.setCanvas(v); this.drawSoon(v); break
    }
  }

  setText(v, t) {
    // Spans, as headings and paragraphs may hold nothing else.
    const box = v.inside ?? this.part(v, 'bn-inside', 'span')
    const copy = box.firstChild ?? box.appendChild(make('span', 'bn-copy'))
    // A selection in text that stays the same outlives an update.
    fillText(copy, t, (link) => this.host.site.asset(link))
    copy.style.cssText += textSlack(t)
    v.selectable = t.selectable
    this.setHands(v)
  }

  setImage(v, i) {
    const uri = v.image?.uri
    const tinted = !!i.tint
    if (!v.inside || tinted !== !!v.image?.tint) {
      v.inside?.remove()
      const box = this.part(v, 'bn-inside')
      const el = box.appendChild(tinted ? div('bn-image') : Object.assign(new Image(), { className: 'bn-image', alt: '', draggable: false }))
      v.picture = el
    }
    v.image = i
    const el = v.picture
    if (tinted) {
      const size = ['contain', 'cover', '100% 100%', 'auto', 'contain'][i.fit]
      const mask = `url(${JSON.stringify(this.host.resolve(i.uri))}) center / ${size} no-repeat`
      el.style.cssText = `background:${i.tint};-webkit-mask:${mask};mask:${mask};`
    } else {
      el.style.objectFit = FITS[i.fit] ?? 'contain'
      if (uri !== i.uri || !el.src) el.src = this.host.resolve(i.uri)
    }
    if (uri !== i.uri) this.host.images.retry(i.uri)
    this.sizeImage(v)
    if (uri !== i.uri) this.tellLoaded(v)
  }

  /** Tells an app that wants to know once the picture of `v` can be shown or cannot be read. */
  tellLoaded(v) {
    if (!(v.wants & Wants.LOAD) || !v.image) return
    const { uri } = v.image
    this.host.images.whenDone(uri, (ok) => {
      if (!v.gone && v.image.uri === uri && v.wants & Wants.LOAD) this.host.post({ kind: Ev.LOADED, id: v.id, a: ok })
    })
  }

  /** `none` and `scale-down` count the points of an image, not its pixels. */
  sizeImage(v) {
    const i = v.image
    const free = (i.fit === 3 || i.fit === 4) && (i.density !== 1 || i.tint)
    if (!free) return
    const known = this.host.images.get(i.uri)
    if (!known.ready) { known.el.addEventListener('load', () => !v.gone && v.image === i && this.sizeImage(v), { once: true }); return }
    const w = known.el.naturalWidth / i.density
    const h = known.el.naturalHeight / i.density
    if (i.tint) {
      const { w: rw, h: rh } = this.room(v)
      const k = i.fit === 4 ? Math.min(1, rw / w, rh / h) : 1
      const size = `${w * k}px ${h * k}px`
      v.picture.style.webkitMaskSize = size
      v.picture.style.maskSize = size
    } else {
      const css = `width:${w}px;height:${h}px;left:50%;top:50%;transform:translate(-50%,-50%);object-fit:${i.fit === 4 ? 'contain' : 'fill'};`
      v.picture.style.cssText = i.fit === 4 ? `${css}max-width:100%;max-height:100%;` : css
      v.inside.style.overflow = 'clip'
    }
  }

  setField(v, f) {
    const tag = f.multiline ? 'textarea' : 'input'
    if (v.field?.localName !== tag) {
      v.field?.remove()
      v.field = Object.assign(document.createElement(tag), { className: 'bn-field' })
      v.target = v.field
      v.el.append(v.field)
      this.host.input.watchField(v)
      this.setTarget(v)
      this.fit(v)
      if (v.access) this.setAccess(v)
    }
    const el = v.field
    if (!f.multiline) {
      el.type = ['text', 'password', 'text', 'text', 'tel', 'url', 'search'][f.purpose] ?? 'text'
      el.enterKeyHint = f.purpose === 6 ? 'search' : ''
    }
    el.inputMode = ['', '', 'email', 'decimal', 'tel', 'url', 'search'][f.purpose] ?? ''
    // A name or an address is no word to correct.
    const words = f.purpose === 0 || f.purpose === 6
    el.autocapitalize = words ? '' : 'off'
    el.spellcheck = words
    el.autocomplete = ['', 'current-password', 'email', 'off', 'tel', 'url', 'off'][f.purpose] ?? ''
    el.readOnly = f.readOnly
    el.placeholder = f.hint
    // The letters go by what is written, and the side by what is around the field.
    el.dir = 'auto'
    el.style.cssText = `${textCss(f.style)}${f.hintColor ? `--bn-hint:${f.hintColor};` : ''}${f.style.color ? `caret-color:${f.style.color};` : ''}text-align:${['var(--bn-start)', 'center', 'var(--bn-end)', 'justify'][f.align]};`
    this.fit(v)
    el.bnMax = f.maxLen
    this.setValue(v, f.text)
  }

  /** Shows the app's text and keeps the cursor in its place. */
  setValue(v, given) {
    const el = v.field
    // As the element will give it back, so that the same text is not set again and again.
    const text = el.localName === 'input' ? given.replace(/[\r\n]+/g, '') : given.replace(/\r\n?/g, '\n')
    // While an input method writes, setting the text would end it halfway.
    if (el.bnComposing) { el.bnPending = text; return }
    const was = el.value
    if (was !== text) {
      const active = this.focused() === el
      const from = el.selectionStart ?? was.length
      const to = el.selectionEnd ?? from
      el.value = text
      // Text after the cursor that is still there keeps its distance from it.
      const place = (i) => {
        const rest = was.slice(i)
        return text.endsWith(rest) ? text.length - rest.length : Math.min(i, text.length)
      }
      // Some browsers move the focus to a field whose cursor is set.
      if (active) el.setSelectionRange(place(from), place(to))
    }
    el.bnKnown = el.value
    limit(el)
  }

  setControl(v, c) {
    if (v.control?.kind !== c.kind) {
      v.inside?.remove()
      v.control = makeControl(c.kind)
      v.target = v.control.input ?? v.control.el
      const box = this.part(v, 'bn-inside')
      box.append(v.control.el)
      this.setTarget(v)
      this.setAccess(v)
    }
    setControl(v.control, c)
  }

  setWants(v, wants) {
    const changed = wants ^ v.wants
    v.wants = wants
    if (changed & (Wants.POINTER | Wants.NO_POINTER)) this.style(v)
    if (changed & Wants.MODAL) { this.setAccess(v); this.layered = true }
    if (changed & Wants.TEXT && !v.own) this.setTyping(v)
    if (changed & wants & Wants.LOAD) this.tellLoaded(v)
    this.setHands(v)
    this.setTarget(v)
    this.host.input.rewanted(v)
    v.el.classList.toggle('bn-drag', (wants & Wants.WINDOW_DRAG) !== 0)
    if (v.gone || !v.disabled) return
    if (this.focused() === v.target) v.target.blur()
  }

  /** Text in what takes the pointer is not selected with it. Of a text with links only those take it. */
  setHands(v) {
    const taken = v.wants & (Wants.PRESS | Wants.POINTER | Wants.WINDOW_DRAG | Wants.TEXT)
    v.el.classList.toggle('bn-hands', !!taken && !(v.kind === Kind.TEXT && v.el.querySelector('a')))
  }

  /** Gives a view that text is typed into its field, or takes it away again. */
  setTyping(v) {
    const on = (v.wants & Wants.TEXT) !== 0
    if (on === !!v.typing) return
    const held = this.focused() === v.target
    this.host.input.quietly(() => {
      const was = v.typing
      v.typing = on ? new Typing(this.host, v) : null
      v.target = on ? v.typing.el : v.el
      if (on) v.el.removeAttribute('tabindex')
      this.setTarget(v)
      if (held) v.target.focus({ preventScroll: true })
      was?.close()
    })
    if (on) clearAccess(v.el)
    this.setAccess(v)
  }

  /** Whether and how the focus gets to a view. */
  setTarget(v) {
    if (v.typing) {
      v.typing.el.disabled = v.disabled
      v.typing.el.tabIndex = v.wants & Wants.TAB_STOP ? 0 : -1
      return
    }
    if (v.field || v.control) {
      if (v.field) v.field.disabled = v.disabled
      if (v.control?.input) v.control.input.disabled = v.disabled
      return
    }
    if (v.wants & Wants.FOCUSABLE && !v.disabled) v.el.tabIndex = v.wants & Wants.TAB_STOP ? 0 : -1
    // An overlay that holds the focus itself (see `focus`) keeps it.
    else if (!(v.layer > 0 && this.focused() === v.el)) v.el.removeAttribute('tabindex')
  }

  setAccess(v) {
    if (!v.access) return
    if (v.role === 11) this.retag(v, `h${Math.min(6, v.access.level || 2)}`)
    setAccess(v, v.access, this)
    if (v.access.value) this.valued.add(v)
    // What is read as one has nothing in it for a reader.
    if (v.one !== v.access.one) {
      v.one = v.access.one
      for (const c of v.children) if (c.access) this.setAccess(c); else setHidden(c, v.one)
    }
  }

  // ---- scrolling ----

  setBars(v) {
    if (!v.axes) return
    const { x, y, bars } = v.axes
    v.bars.set(x, y, bars && v.frame[2] >= 60 && v.frame[3] >= 60)
  }

  setExtent(v, extent) {
    v.extent = extent
    if (!v.scroller) return
    const [top, , , left] = v.border
    v.holder.style.width = `max(100%,${v.axes?.x === false ? 0 : extent[0] - left}px)`
    v.holder.style.height = `max(100%,${extent[1] - top}px)`
    v.bars.place()
  }

  scrollTo(v, x, y, smooth) {
    if (!v.scroller) return
    v.scroller.scrollTo({ left: x, top: y, behavior: smooth && !this.host.env.still ? 'smooth' : 'instant' })
    if (!smooth) this.host.input.scrolled(v)
  }

  /** Scrolls everything around the view as little as shows it. */
  reveal(v) {
    let x = 0
    let y = 0
    const [, , w, h] = v.frame
    for (const at of this.up(v)) {
      if (at.scroller && at !== v) {
        const s = at.scroller
        const [bt, , , bl] = at.border
        const near = (from, size, was, page) => (from < was ? from : from + size > was + page ? Math.min(from, from + size - page) : was)
        const left = near(x - bl, w, s.scrollLeft, s.clientWidth)
        const top = near(y - bt, h, s.scrollTop, s.clientHeight)
        this.scrollTo(at, left, top, false)
        x -= s.scrollLeft
        y -= s.scrollTop
      }
      x += at.frame[0]
      y += at.frame[1]
    }
  }

  // ---- focus and selection ----

  /** The focused element, also inside a shadow root. */
  focused() { return this.stage.getRootNode().activeElement ?? null }

  focus(v) {
    // An overlay without anything to focus takes the keys itself, so that they do not go to the page below.
    if (v.layer > 0 && !v.typing && !v.el.hasAttribute('tabindex')) v.el.tabIndex = -1
    v.target.focus(v.typing ? { preventScroll: true } : undefined)
    // As on every page, Tab into a field selects what is in it.
    if (this.host.input.lastKey === 'Tab' && v.field?.localName === 'input') v.field.select()
  }

  /** Moves the place of a screen reader to a view, which for that has to have the focus. */
  readFrom(v) {
    const el = v.target
    const now = this.focused()
    // A page can move a reader only along with the focus. Whoever is typing keeps that and hears instead what is there.
    if (now?.matches('input:not([type=checkbox], [type=radio], [type=range]), textarea') && now !== el && !v.el.contains(now)) {
      const said = (el.getAttribute('aria-label') || el.textContent).trim()
      if (said) this.host.announce(said, false)
      return
    }
    if (el.tabIndex < 0 && !el.hasAttribute('tabindex')) {
      el.tabIndex = -1
      el.addEventListener('blur', () => this.setTarget(v), { once: true })
    }
    el.focus({ preventScroll: true })
  }

  blur() {
    const el = this.focused()
    if (el && this.stage.contains(el)) el.blur()
  }

  select(v, from, to) {
    if (!v.field) return
    const text = v.field.value
    v.field.setSelectionRange(indexOfByte(text, from), indexOfByte(text, to))
  }

  // ---- drawings ----

  setCanvas(v) {
    this.part(v, 'bn-inside')
    v.canvas = v.inside.appendChild(Object.assign(document.createElement('canvas'), { className: 'bn-image' }))
    this.canvases.add(v)
  }

  /** Draws once before the next paint, however many updates come until then. */
  drawSoon(v) {
    if (!v.canvas) return
    v.stale = true
    if (this.drawn) return
    this.drawn = requestAnimationFrame(() => this.drawAll())
  }

  drawAll() {
    this.drawn = 0
    for (const v of this.canvases) if (v.stale) this.draw(v)
  }

  redraw() { for (const v of this.canvases) this.drawSoon(v) }

  draw(v) {
    v.stale = false
    const { w, h } = this.room(v)
    const scale = window.devicePixelRatio || 1
    const pw = Math.max(1, Math.round(w * scale))
    const ph = Math.max(1, Math.round(h * scale))
    // Setting the size clears it.
    v.canvas.width = pw
    v.canvas.height = ph
    if (!(w > 0 && h > 0)) return
    const cs = getComputedStyle(this.host.root)
    const d = v.drawing
    // What a new drawing shows that could not be loaded is tried once more.
    const fresh = v.fresh
    v.fresh = false
    const at = { scale, ink: cs.color, font: { size: parseFloat(cs.fontSize), family: cs.fontFamily } }
    replay(v.canvas.getContext('2d'), new Reader(d.buffer, d.byteOffset, d.length), at, (uri) => {
      if (fresh) this.host.images.retry(uri)
      const i = this.host.images.get(uri)
      if (i.ready) return i.el
      if (i.failed) return null
      i.el.addEventListener('load', () => !v.gone && this.drawSoon(v), { once: true })
      return null
    })
  }
}
