// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// The elements behind the nodes, and the changes an update brings.

import { Kind, Wants, Ev, Reader, WIRE_VERSION, readLook, readText, readImage, readField, readControl, readAccess, readTyping, readTouch, readScroll, readStick, indexOfByte } from './wire.js'
import { borderUsed, borderWithin, lookCss } from './look.js'
import { fillText, textSlack, textCss, openableUrl } from './text.js'
import { makeControl, setControl } from './control.js'
import { clearAccess, describe, setAccess, setHidden } from './access.js'
import { replay } from './canvas.js'
import { Bars } from './bars.js'
import { limit, setKeyboard, setSelection } from './field.js'
import { touchAction } from './fingers.js'
import { stickCss, moveStuck } from './stick.js'
import { Zoom } from './zoom.js'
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

  /** The element that stands among its siblings: the view, or the box it is held in sight in. */
  get outer() { return this.track ?? this.el }
  get disabled() { return (this.wants & Wants.DISABLED) !== 0 }
  /** The events it gets, which are none while it is disabled. */
  get told() { return this.disabled ? 0 : this.wants }
  /** The element that shows the focus. The field to type into cannot be seen. */
  get shown() { return this.typing ? this.el : this.target }
  /** Whether the user scrolls it sideways, or up and down. What is shown larger than it is goes both ways. */
  goes(across) {
    const { x, y, byUser } = this.axes ?? {}
    return !!byUser && ((across ? x : y) || (!!this.zoom && this.zoom.now > 1))
  }
  /** A part that handles presses and keys by itself. */
  get own() { return !!(this.field || this.control) }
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
    /** Views that are held in sight. */
    this.stuck = new Set()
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
    if (op <= 11 || op === 13 || op === 20 || (op >= 22 && op <= 24) || op === 32 || op === 33 || op === 39 || op === 49 || op === 50 || op === 54) {
      const v = this.find(r.u64())
      switch (op) {
        case 2: if (v) this.remove(v); return
        case 3: { const after = r.u64(); if (v) this.move(v, after); return }
        case 4: { const f = r.floats(8), stick = readStick(r); if (v) this.setFrame(v, f, stick); return }
        case 5: { const l = readLook(r); if (v) this.setLook(v, l); return }
        case 6: { const part = r.part(r.u32()); if (v) this.setContent(v, part); return }
        case 7: { const w = r.u32(); if (v) this.setWants(v, w); return }
        case 8: { const a = readAccess(r); if (v) { v.access = a; this.setAccess(v) } return }
        case 9: { const e = r.floats(2); if (v) this.setExtent(v, e); return }
        case 10: { const t = readTouch(r); if (v) this.setTouch(v, t); return }
        case 11: { const t = readTyping(r); if (v) { v.typed = t; this.setKeyboard(v) } return }
        case 13: { const n = r.u16(); for (let i = 0; i < n; i++) r.text(); const text = r.text(); if (v) this.setCarry(v, n > 0 || !!text, text); return }
        case 20: if (v) this.focus(v); return
        case 22: if (v) this.reveal(v); return
        case 23: { const x = r.f32(), y = r.f32(), smooth = r.flag(); if (v) this.scrollTo(v, x, y, smooth); return }
        case 32: if (v) this.host.input.paste(v); return
        case 39: if (v) this.readFrom(v); return
        case 33: { const at = r.floats(4); v?.typing?.place(at); return }
        case 49: { const text = r.text(); if (v) this.host.input.keyboard.insert(v, text); return }
        case 50: if (v) this.host.input.keyboard.endComposing(v); return
        case 54: { const z = r.f32(), x = r.f32(), y = r.f32(), smooth = r.flag(); v?.zoom?.to(z, x, y, smooth && !this.host.env.still); return }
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
      case 47: { const finger = r.u32(); this.host.input.fingers.given(finger, r.u64()); return }
      case 48: this.host.input.drops.may = r.flag(); return
      case 51: { const what = r.u8(); this.host.input.keyboard.edit(what, this.find(r.u64())); return }
      case 52: this.host.input.keyboard.takeKeys(r); return
      case 53: this.host.input.keyboard.into = r.u64(); return
      case 55: this.host.input.keyboard.passed(r.flag()); return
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
    if (kind === Kind.SCROLL) this.host.input.scrolls.watch(v)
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
    holder.insertBefore(v.outer, sibling ? sibling.outer.nextSibling : holder.firstChild)
  }

  remove(v) {
    this.forget(v)
    v.parent?.children.delete(v)
    if (!v.parent) this.layered = true
    v.outer.remove()
  }

  forget(v) {
    for (const c of v.children) this.forget(c)
    this.byId.delete(v.id)
    this.canvases.delete(v)
    v.bars?.close()
    v.zoom?.close()
    this.stuck.delete(v)
    this.host.input.forget(v)
    v.gone = true
  }

  /** Taking an element out and putting it back would end its focus and its scrolling. */
  move(v, after) {
    if (!v.parent) this.layered = true
    const holder = v.parent ? v.parent.holder : this.stage
    const sibling = after ? this.find(after) : null
    const before = sibling ? sibling.outer.nextSibling : holder.firstChild
    if (before === v.outer || v.outer.nextSibling === before) return
    if (holder.moveBefore && v.el.isConnected) { holder.moveBefore(v.outer, before); return }
    const held = v.el.contains(this.focused()) ? this.focused() : null
    const range = held?.matches('.bn-field') ? [held.selectionStart, held.selectionEnd, held.selectionDirection] : null
    const scrolled = [...v.el.querySelectorAll('.bn-scroller, textarea')].filter((s) => s.scrollTop || s.scrollLeft).map((s) => [s, s.scrollLeft, s.scrollTop])
    this.host.input.quietly(() => {
      holder.insertBefore(v.outer, before)
      for (const [s, x, y] of scrolled) { s.scrollLeft = x; s.scrollTop = y }
      if (held) held.focus({ preventScroll: true })
      if (range) held.setSelectionRange(...range)
    })
  }

  // ---- what a view is like ----

  setFrame(v, [x, y, w, h, ...pad], stick) {
    const sized = w !== v.frame[2] || h !== v.frame[3] || pad.some((p, i) => p !== v.pad[i])
    v.frame = [x, y, w, h]
    v.pad = pad
    this.setStick(v, stick)
    this.style(v)
    if (!sized) return
    this.styleStuck(v)
    this.fit(v)
    if (v.scroller) this.setBars(v)
  }

  /** Holds `v` in sight at the distances `stick` from what scrolls, or no longer. */
  setStick(v, stick) {
    v.stick = v.parent ? stick : null
    if (!v.stick === !v.track) return
    const was = v.outer
    const held = v.el.contains(this.focused()) ? this.focused() : null
    this.host.input.quietly(() => {
      if (v.stick) {
        v.track = div('bn-track')
        was.before(v.track)
        v.track.append(v.el)
        this.stuck.add(v)
      } else {
        was.replaceWith(v.el)
        v.track = null
        v.held = null
        v.el.style.translate = ''
        this.stuck.delete(v)
      }
      if (held) held.focus({ preventScroll: true })
    })
  }

  /** Finds the room anew of what is held in sight in `v`, whose size or content changed. */
  styleStuck(v) { for (const c of this.stuck) if (c.parent === v || c.held?.around === v) this.style(c) }

  /** Moves what the browser cannot hold in sight by itself, as `v` that scrolls is zoomed. */
  stuckIn(v) { if (v.zoom) for (const c of this.stuck) if (c.held?.around === v) moveStuck(c) }

  setTouch(v, t) {
    v.touch = t
    const far = t.slop.some((x) => x > 0)
    v.el.classList.toggle('bn-slop', far)
    for (const [i, name] of [[1, 'bn-finds-in'], [2, 'bn-finds-self'], [3, 'bn-finds-all']]) v.el.classList.toggle(name, t.finds === i)
    this.style(v)
  }

  /** Has `v` take `text` along when it is dragged out of the app. A page cannot give away files by their paths. */
  setCarry(v, on, text) {
    v.carry = on ? text : null
    v.el.draggable = !!v.carry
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
    let place = `left:${x - left}px;top:${y - top}px;`
    if (v.track) {
      const { box, own } = stickCss(v)
      v.track.style.cssText = box
      place = own
    }
    let css = `${place}width:${Math.max(0, w)}px;height:${Math.max(0, h)}px;${v.lookCss}`
    if (v.line && border.some((b, i) => b !== borderUsed(v.line[i]))) css += `border-width:${border.map((b) => `${b}px`).join(' ')};`
    if (v.wants & Wants.POINTER) css += touchAction(v, this.host.full)
    if (v.wants & Wants.NO_POINTER) css += 'pointer-events:none;'
    if (v.touch?.slop.some((d) => d > 0)) css += `--bn-slop:${v.touch.slop.map((d) => `${-Math.max(0, d)}px`).join(' ')};`
    v.el.style.cssText = css
    if (v.track) moveStuck(v)
    if (border.every((b, i) => b === v.border[i])) return
    v.border = border
    // Children are placed from inside the border, but the layout counts from its outer edge.
    for (const c of v.children) this.style(c)
    this.styleStuck(v)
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
      case Kind.SCROLL: this.setScroll(v, readScroll(r)); break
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
      const type = f.purpose === 1 ? 'password' : 'text'
      if (el.type !== type) el.type = type
    }
    el.readOnly = f.readOnly
    el.placeholder = f.hint
    // The letters go by what is written, and the side by what is around the field.
    el.dir = 'auto'
    el.style.cssText = `${textCss(f.style)}${f.hintColor ? `--bn-hint:${f.hintColor};` : ''}text-align:${['var(--bn-start)', 'center', 'var(--bn-end)', 'justify'][f.align]};`
    el.bnInk = f.style.color
    this.setKeyboard(v)
    this.fit(v)
    el.bnMax = f.maxLen
    this.setValue(v, f.text)
  }

  /** What the keyboard on the screen, the return key and the system do for a field or an editor. */
  setKeyboard(v) {
    if (v.field) setKeyboard(v.field, v.typed)
    if (v.typing) v.typing.setKeyboard(v.typed)
    this.host.input.keyboard.tellCaret(v)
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
      if (active) setSelection(el, place(from), place(to))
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
      if (v.typed) v.typing?.setKeyboard(v.typed)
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
    v.typing?.setText(v.access.text)
    if (v.access.value) this.valued.add(v)
    // What is read as one has nothing in it for a reader.
    if (v.one !== v.access.one) {
      v.one = v.access.one
      for (const c of v.children) if (c.access) this.setAccess(c); else setHidden(c, v.one)
    }
  }

  // ---- scrolling ----

  setScroll(v, axes) {
    v.axes = axes
    if (axes.zooms && !v.zoom) {
      this.host.input.quietly(() => { v.zoom = new Zoom(this.host, v) })
      if (v.extent) this.setExtent(v, v.extent)
    }
    if (!axes.snap) this.host.input.scrolls.clearPlaces(v)
    this.setBars(v)
    this.styleStuck(v)
  }

  setBars(v) {
    if (!v.axes) return
    const { bars, inset } = v.axes
    v.bars.set(v.goes(true), v.goes(false), bars && v.frame[2] >= 60 && v.frame[3] >= 60, inset)
    this.setEdges(v)
  }

  /** Where it scrolls, what it cannot take stays with it and does not go to what is around: along the other way and where all fits it does. */
  setEdges(v) {
    const bounce = v.axes?.bounce
    const [, , w, h] = v.frame
    const [top, right, bottom, left] = v.border
    const z = v.zoom?.now ?? 1
    const [ew, eh] = v.extent ?? [0, 0]
    const way = (on, more) => (!on || !more || v.zoom ? 'auto' : bounce === 2 ? 'none' : this.host.full ? 'contain' : 'auto')
    v.scroller.style.overscrollBehavior = `${way(v.goes(true), (ew - left) * z > w - left - right + 1)} ${way(v.goes(false), (eh - top) * z > h - top - bottom + 1)}`
  }

  setExtent(v, extent) {
    v.extent = extent
    if (!v.scroller) return
    const [top, , , left] = v.border
    this.styleStuck(v)
    this.setEdges(v)
    if (v.zoom) {
      v.zoom.size(extent[0] - left, extent[1] - top)
      v.bars.place()
      return
    }
    v.holder.style.width = `max(100%,${v.axes?.x === false ? 0 : extent[0] - left}px)`
    v.holder.style.height = `max(100%,${extent[1] - top}px)`
    v.bars.place()
  }

  scrollTo(v, x, y, smooth) {
    if (!v.scroller) return
    const { scrolls } = this.host.input
    const glides = smooth && !this.host.env.still
    const { scrollLeft, scrollTop } = v.scroller
    scrolls.clearPlaces(v)
    v.zoom?.stop()
    v.scroller.scrollTo({ left: x, top: y, behavior: glides ? 'smooth' : 'instant' })
    if (!glides) scrolls.scrolled(v)
    else if (Math.abs(x - scrollLeft) > 1 || Math.abs(y - scrollTop) > 1) scrolls.commanded(v)
  }

  /** Scrolls everything around the view as little as shows it. */
  reveal(v) {
    let x = 0
    let y = 0
    let [, , w, h] = v.frame
    for (const at of this.up(v)) {
      if (at.scroller && at !== v) {
        const s = at.scroller
        const z = at.zoom?.now ?? 1
        const [bt, , , bl] = at.border
        const near = (from, size, was, page) => (from < was ? from : from + size > was + page ? Math.min(from, from + size - page) : was)
        x = (x - bl) * z
        y = (y - bt) * z
        w *= z
        h *= z
        this.scrollTo(at, near(x, w, s.scrollLeft, s.clientWidth), near(y, h, s.scrollTop, s.clientHeight), false)
        x += bl - s.scrollLeft
        y += bt - s.scrollTop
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
    setSelection(v.field, indexOfByte(text, from), indexOfByte(text, to))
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

  /** Draws all of it again, or what is in the view `inside`. */
  redraw(inside = null) { for (const v of this.canvases) if (!inside || inside.el.contains(v.el)) this.drawSoon(v) }

  /** How many times its size a view is shown by the scroll views around it. */
  zoomOf(v) {
    let z = 1
    for (let u = v.parent; u; u = u.parent) if (u.zoom) z *= u.zoom.now
    return z
  }

  draw(v) {
    v.stale = false
    const { w, h } = this.room(v)
    // Browsers have a largest canvas, and a page has not that much memory.
    const scale = Math.min((window.devicePixelRatio || 1) * this.zoomOf(v), Math.max(window.devicePixelRatio || 1, 4096 / Math.max(1, w, h)))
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
