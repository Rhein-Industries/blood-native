// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What the app does with the field that has the focus: it has some keys first, types into it, undoes and copies, and
// hears where the caret is.

import { Ev } from './wire.js'
import { caretBox } from './field.js'
import { selectAll } from './select.js'

/** What an Edit menu does, in the order of BN_EDIT_*, as browsers call it. */
const EDITS = ['undo', 'redo', 'cut', 'copy', 'paste', 'selectAll']

export class Keyboard {
  constructor(input) {
    this.input = input
    this.host = input.host
    this.views = input.views
    /** The keys that the app has before the field with the focus, each with its modifiers. `*` stands for all. */
    this.first = []
    /** The field that gets what is typed while none has the focus, or 0. */
    this.into = 0n
    this.answer = null
  }

  takeKeys(r) {
    this.first = []
    for (let n = r.u16(); n > 0; n--) this.first.push({ mods: r.u32(), key: r.text() })
  }

  /** Has the app look at a key before the field of `v` has it. Returns null if the app does not want it first, whether it used it, and otherwise false. */
  ask(v, key, mods, event) {
    if (!(v?.field || v?.typing || v?.control) || v.typed?.secret) return null
    const same = (a, b) => a === b || (Array.from(a).length === 1 && a.toLowerCase() === b.toLowerCase())
    if (!this.first.some((k) => k.key === '*' || (k.mods === mods && same(k.key, key)))) return null
    this.answer = null
    this.host.post({ ...event, c: 4 })
    // It answers at once, unless the app is in the middle of something.
    return this.answer === false
  }

  /** The app's answer to the key at hand: whether it goes on to the field. */
  passed(on) { this.answer = on }

  /** Tells the app of a key that goes to the field of `v`. */
  tellKey(v, key) {
    if (!v?.field || !v.typed?.tellsTyping) return
    v.field.bnKey = key
    this.input.send({ kind: Ev.TYPING, id: v.id, text: key })
  }

  /** Types `text` where the caret of `v` stands, so that it can be undone. */
  insert(v, text) {
    if (v.typing) { this.input.send({ kind: Ev.TYPED, id: v.id, text }); return }
    const el = v.field
    if (!el || el.readOnly || v.disabled) return
    this.endComposing(v)
    const was = el.value
    if (this.views.focused() === el) {
      // Safari puts in no line break as a text.
      const done = text === '\n' ? document.execCommand('insertLineBreak') : document.execCommand(text ? 'insertText' : 'delete', false, text)
      if (done && (el.value !== was || !text)) return
    }
    // Without the focus the browser has no step to undo.
    el.setRangeText(text, el.selectionStart ?? el.value.length, el.selectionEnd ?? el.value.length, 'end')
    el.dispatchEvent(new Event('input', { bubbles: true }))
  }

  /** Has the input method take what it has so far. Only losing the focus does that. */
  endComposing(v) {
    const el = v.field ?? v.typing?.el
    if (!el || !(el.bnComposing || v.typing?.composing)) return
    // What it leaves is an edit like any other, but the focus was never away.
    this.input.refocusing = true
    el.blur()
    el.focus({ preventScroll: true })
    this.input.refocusing = false
  }

  /** Undoes, copies and so on in the field `v`, or without one what is selected on the page. */
  edit(what, v) {
    const name = EDITS[what]
    const el = v?.field
    if (!el) {
      if (name === 'copy') document.execCommand('copy')
      if (name === 'selectAll') selectAll(this.views.modal()?.el ?? this.views.stage)
      return
    }
    if (this.views.focused() !== el) el.focus({ preventScroll: true })
    if (name === 'selectAll') { el.select(); return }
    if (name !== 'paste') { document.execCommand(name); return }
    // Browsers ask the user, or refuse.
    navigator.clipboard?.readText?.().then((text) => { if (text && !v.gone) this.insert(v, text) }, (error) => console.warn(`native: ${error.message}`))
  }

  /** Tells the app that asked for it where the caret of `v` stands, once it moved. */
  tellCaret(v) {
    if (!v?.field || !v.typed?.tellsCaret || v.gone || this.views.focused() !== v.field) return
    const at = caretBox(v.field)
    if (v.caret?.every((x, i) => x === at[i])) return
    v.caret = at
    this.input.send({ kind: Ev.CARET, id: v.id, a: at[0], b: at[1], c: at[2], d: at[3] })
  }
}
