// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What is dragged into the app and out of it.

import { Wants, Ev } from './wire.js'

/** More files than this are not taken from one drop. */
const MOST = 100
/** A way on to a view further in or out comes as a leave and an enter, one soon after the other. */
const LEAVE = 50

/** A text without the signs that keep the parts of a drop apart, see BN_GOODS_* in desktop/host/bn_wire.h. */
const plain = (text) => text.replace(/[\x1e\x1f]/g, '')

/** The addresses in a list of them, which may have remarks. */
const addresses = (list) => list.split(/\r?\n/).map((l) => l.trim()).filter((l) => l && !l.startsWith('#'))

/** The files of a drop. A folder cannot be read as one and is left out. */
function filesOf(data) {
  const items = [...(data.items ?? [])].filter((i) => i.kind === 'file')
  if (!items.length) return [...data.files].slice(0, MOST)
  return items.filter((i) => !i.webkitGetAsEntry?.()?.isDirectory).map((i) => i.getAsFile()).filter(Boolean).slice(0, MOST)
}

export class Drops {
  constructor(input) {
    this.input = input
    this.host = input.host
    this.views = input.views
    /** The view that something is dragged over, and where, as it was told last. */
    this.over = null
    this.place = ''
    /** What the app said to it: whether it can be let go there. */
    this.may = true
    this.timer = 0
  }

  start() {
    const { input } = this
    const { root } = input
    input.listen(root, 'dragenter dragover drop', (e) => this.event(e))
    input.listen(root, 'dragleave', (e) => {
      // Text goes on over a field without a word of the views around it.
      if (e.relatedTarget && !root.contains(e.relatedTarget)) this.leave()
      else { clearTimeout(this.timer); this.timer = setTimeout(() => this.leave(), LEAVE) }
    })
    input.listen(root, 'dragstart', (e) => this.begins(e))
    input.listen(root, 'dragend', (e) => {
      const v = this.views.of(e.target)
      if (v && v.carry != null && e.target === v.el) input.send({ kind: Ev.CARRIED, id: v.id, a: e.dataTransfer?.dropEffect !== 'none' })
    })
  }

  forget(v) { if (this.over === v) this.over = null }

  /** What a page may know of it before it is let go: how many files of which kinds, and which kinds of text. */
  offered(data) {
    const files = [...(data.items ?? [])].filter((i) => i.kind === 'file')
    const texts = [...data.types].filter((t) => t !== 'Files')
    return [...(files.length ? files.map((i) => `f\x1f\x1f${plain(i.type)}`) : data.types.includes('Files') ? ['f'] : []), ...texts.map((t) => `k${plain(t)}`)].join('\x1e')
  }

  event(e) {
    const data = e.dataTransfer
    if (!data) return
    clearTimeout(this.timer)
    const types = [...data.types]
    const files = types.includes('Files')
    const at = this.views.of(e.target)
    // Text dropped on a field is the field's.
    const takes = files || types.includes('text/plain') || types.includes('text/uri-list') || types.includes('text/html')
    const v = takes && !(at?.field && !files) ? this.input.wanting(at, Wants.DROP) : null
    // A file dropped beside its target would otherwise take the place of the whole app.
    if (files || v) e.preventDefault()
    if (e.type !== 'drop') {
      this.offer(v, e, data)
      if (files || v) data.dropEffect = v && this.may ? 'copy' : 'none'
      return
    }
    const was = this.over
    this.over = null
    if (was && was !== v) this.left(was)
    if (!v) return
    const goods = this.goods(data)
    if (!goods) { this.left(v); return }
    const [x, y] = this.input.local(v, e)
    this.input.send({ kind: Ev.DROP, id: v.id, a: x, b: y, text: goods })
  }

  /** Tells what is dragged over `v` now, or that nothing is any more. */
  offer(v, e, data) {
    const was = this.over
    if (was !== v) {
      this.over = v
      this.place = ''
      if (was) this.left(was)
      this.may = true
      if (v) this.input.send({ kind: Ev.DRAG_OVER, id: v.id, a: 1 })
    }
    if (!v) return
    const [x, y] = this.input.local(v, e)
    const place = `${x} ${y}`
    if (place === this.place) return
    this.place = place
    this.input.send({ kind: Ev.OFFER, id: v.id, a: x, b: y, text: this.offered(data) })
  }

  leave() {
    const v = this.over
    this.over = null
    if (v) this.left(v)
  }

  left(v) { if (!v.gone) this.input.send({ kind: Ev.DRAG_OVER, id: v.id, a: 0 }) }

  /** All that was let go, the files first: whoever wrote a text could make one up in it. Files can be read only from now on, by an address. */
  goods(data) {
    const out = filesOf(data).map((f) => `f${[plain(f.name), '', plain(f.type), f.size, this.host.keepFile(f)].join('\x1f')}`)
    const links = addresses(data.getData('text/uri-list'))
    if (links.length) out.push(`l${plain(links[0])}`)
    const html = data.getData('text/html')
    if (html) out.push(`h${plain(html)}`)
    const text = data.getData('text/plain')
    if (text) out.push(`t${plain(text)}`)
    return out.join('\x1e')
  }

  /** Something in the app is dragged. Only what gives something away, links and selected text can be. */
  begins(e) {
    const v = this.views.of(e.target)
    if (v && v.carry != null && e.target === v.el) {
      e.dataTransfer.effectAllowed = 'copyLink'
      e.dataTransfer.setData('text/plain', v.carry)
      if (/^https?:\/\/\S+$/.test(v.carry)) e.dataTransfer.setData('text/uri-list', v.carry)
      return
    }
    if (!v?.selectable && !e.target.matches?.('.bn-field, a')) e.preventDefault()
  }
}
