// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Typing into a view that draws its text itself, such as an editor. Browsers let input methods, dead keys and
// keyboards on screen work only in a field of their own, so the view gets one that nobody sees. It has the
// focus in place of the view and stands where the view says that its caret is.

import { Ev, Mod, bytesBefore, indexOfByte } from './wire.js'
import { setKeyboard } from './field.js'

/** What stands in the field, with the caret in the middle: a keyboard on screen deletes only where there is something. Where nobody types on
 * the screen and the app says what its text is, that stands there instead, as readers follow the text and the caret of a field. */
const REST = '\u00a0\u00a0'

/** What an edit does that comes without its key, as those of a keyboard on screen. */
const EDITS = {
  deleteContentBackward: ['Backspace', ''], deleteWordBackward: ['Backspace', 'word'], deleteSoftLineBackward: ['Backspace', 'line'], deleteHardLineBackward: ['Backspace', 'line'],
  deleteContentForward: ['Delete', ''], deleteWordForward: ['Delete', 'word'], deleteSoftLineForward: ['Delete', 'line'], deleteHardLineForward: ['Delete', 'line'],
  insertLineBreak: ['Enter', ''], insertParagraph: ['Enter', ''],
}

/** What is held down with the key to delete that much, on Apple's systems and on the others. */
const FAR = { '': [0, 0], word: [Mod.ALT, Mod.CTRL], line: [Mod.SUPER, Mod.CTRL | Mod.SHIFT] }

export class Typing {
  constructor(host, view) {
    this.host = host
    this.view = view
    this.composing = false
    this.el = Object.assign(document.createElement('textarea'), { className: 'bn-typing', rows: 1, autocomplete: 'off', autocapitalize: 'off', spellcheck: false })
    this.el.setAttribute('autocorrect', 'off')
    this.el.setAttribute('aria-multiline', 'true')
    view.el.append(this.el)
    /** The text for readers (see `AccessText` in native/node.blood), and the element that has it on a phone: a keyboard there would work on the words around the caret. */
    this.text = null
    this.aside = null
    this.rest()
    this.el.addEventListener('beforeinput', (e) => this.edit(e))
    this.el.addEventListener('input', () => this.changed())
    this.el.addEventListener('compositionstart', () => { this.composing = true })
    this.el.addEventListener('compositionend', (e) => this.end(e.data))
    this.el.addEventListener('focus', () => this.rest())
  }

  send(e) { if (!this.view.gone) this.host.input.send({ id: this.view.id, ...e }) }

  /** As it stands between two edits. */
  rest() {
    if (this.composing) return
    const { el, text: t } = this
    const text = t && !this.aside ? t.text : REST
    const [from, to] = t && !this.aside ? [indexOfByte(text, t.from), indexOfByte(text, t.to)] : [1, 1]
    if (el.value !== text) el.value = text
    /** What stands before and behind what is typed now. */
    this.before = text.slice(0, from)
    this.after = text.slice(to)
    // Some browsers move the focus to a field whose cursor is set.
    if (this.host.views.focused() === el && (el.selectionStart !== from || el.selectionEnd !== to)) el.setSelectionRange(from, to)
  }

  setKeyboard(t) {
    setKeyboard(this.el, t)
    // The app draws the text, so nothing here may change it behind its back.
    this.el.setAttribute('autocomplete', 'off')
    this.el.spellcheck = false
    this.el.style.caretColor = ''
  }

  /** What readers are told that the text is, as `readAccess` has it, or null for an app that does not say. */
  setText(t) {
    this.text = t
    const aside = !!t && this.host.touch
    if (aside && !this.aside) {
      this.aside = Object.assign(document.createElement('div'), { className: 'bn-said' })
      this.view.el.append(this.aside)
    } else if (!aside && this.aside) {
      this.aside.remove()
      this.aside = null
    }
    if (this.aside && this.aside.textContent !== t.text) this.aside.textContent = t.text
    this.rest()
  }

  /** A reader put the caret somewhere else in the text. */
  selected() {
    const { el } = this
    if (!this.text || this.aside || this.composing || this.view.gone) return
    const [from, to] = [el.selectionStart, el.selectionEnd]
    if (el.value !== this.text.text || (from === this.before.length && to === el.value.length - this.after.length)) return
    this.before = el.value.slice(0, from)
    this.after = el.value.slice(to)
    this.send({ kind: Ev.SELECT, a: bytesBefore(el.value, from), b: bytesBefore(el.value, to) })
  }

  /** Puts the field at the caret `[x, y, w, h]` in the view, for the windows of input methods. */
  place([x, y, , h]) {
    const { el } = this
    el.style.transform = `translate(${x}px,${y}px)`
    el.style.height = `${Math.max(1, h)}px`
    el.style.lineHeight = `${Math.max(1, h)}px`
  }

  edit(e) {
    if (this.composing || e.isComposing || !e.cancelable) return
    const type = e.inputType ?? ''
    e.preventDefault()
    const text = e.data ?? e.dataTransfer?.getData('text/plain') ?? ''
    if (type === 'insertFromPaste' || type === 'insertFromDrop') { if (text) this.send({ kind: Ev.PASTE, text }) } else if (EDITS[type]) {
      // With a keyboard the key was there first, and what the app left of it does nothing here.
      const [key, much] = EDITS[type]
      const mods = FAR[much][this.host.env.apple ? 0 : 1]
      if (this.host.input.lastKey !== key) this.host.input.strike(this.view, key, mods)
    } else if (type.startsWith('insert') && text) this.type(text)
  }

  type(text) {
    // Some keyboards send a line break as text.
    if (text === '\n') this.host.input.strike(this.view, 'Enter', 0)
    else this.send({ kind: Ev.TYPED, text })
  }

  /** The field has other text than it should: what is composed now, or an edit that could not be stopped. */
  changed() {
    const { el, before, after } = this
    const from = el.value.startsWith(before) ? before.length : 0
    const to = Math.max(from, el.value.length - (el.value.endsWith(after) ? after.length : 0))
    const text = el.value.slice(from, to)
    if (this.composing) {
      const at = (i) => bytesBefore(text, Math.min(Math.max(i - from, 0), text.length))
      this.send({ kind: Ev.COMPOSE, text, a: at(el.selectionStart), b: at(el.selectionEnd) })
      return
    }
    if (el.value === before + (this.text && !this.aside ? this.text.text.slice(before.length, this.text.text.length - after.length) : '') + after) return
    this.rest()
    if (text) this.type(text)
    else this.host.input.strike(this.view, 'Backspace', 0)
  }

  /** An input method is done, with `text` or with nothing. */
  end(text) {
    if (!this.composing) return
    this.composing = false
    this.rest()
    this.host.batch(() => {
      this.send({ kind: Ev.COMPOSE, text: '' })
      if (text) this.type(text)
    })
  }

  close() {
    this.el.remove()
    this.aside?.remove()
  }
}
