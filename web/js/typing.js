// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Typing into a view that draws its text itself, such as an editor. Browsers let input methods, dead keys and
// keyboards on screen work only in a field of their own, so the view gets one that nobody sees. It has the
// focus in place of the view and stands where the view says that its caret is.

import { Ev, Mod, bytesBefore } from './wire.js'

/** What stands in the field, with the caret in the middle: a keyboard on screen deletes only where there is something. */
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
    this.el.value = REST
    // Some browsers move the focus to a field whose cursor is set.
    if (this.host.views.focused() === this.el) this.el.setSelectionRange(1, 1)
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
    const { el } = this
    const from = el.value.startsWith(REST[0]) ? 1 : 0
    const to = el.value.length - (el.value.length > from && el.value.endsWith(REST[1]) ? 1 : 0)
    const text = el.value.slice(from, to)
    if (this.composing) {
      const at = (i) => bytesBefore(text, Math.min(Math.max(i - from, 0), text.length))
      this.send({ kind: Ev.COMPOSE, text, a: at(el.selectionStart), b: at(el.selectionEnd) })
      return
    }
    if (el.value === REST) return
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

  close() { this.el.remove() }
}
