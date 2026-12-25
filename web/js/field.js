// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Text fields: which edits go to the app, and input methods that write in several steps.

import { Ev } from './wire.js'

const parts = typeof Intl.Segmenter === 'function' ? new Intl.Segmenter(undefined, { granularity: 'grapheme' }) : null

/** Characters as the core counts them: an emoji of one code point is one. */
export function charCount(text) {
  let n = 0
  for (const _ of text) n++
  return n
}

/** As much of `text` as fits in `room` characters, without cutting through what reads as one. */
function clip(text, room) {
  if (charCount(text) <= room) return text
  let out = ''
  let left = room
  for (const p of parts ? parts.segment(text) : Array.from(text, (segment) => ({ segment }))) {
    left -= charCount(p.segment)
    if (left < 0) break
    out += p.segment
  }
  return out
}

/** Keeps `el` within about `el.bnMax` characters. `maxlength` counts UTF-16 units, of which one has up to two, so `beforeinput` counts again. */
export function limit(el) {
  if (el.bnMax) el.maxLength = 2 * el.bnMax
  else el.removeAttribute('maxlength')
}

/** Whether an input method is at work on this key. Safari says so only by the code 229. */
export const composes = (e) => e.isComposing || (e.keyCode === 229 && (e.key === 'Enter' || e.key === 'Escape' || e.key === 'Process'))

/** Sends the edits of the view `v`'s field to `send` and keeps them within its length. */
export function watchField(v, send, show) {
  const el = v.field
  // What the user put in beyond the limit goes. A longer text of the app's is never cut.
  const within = () => {
    if (!el.bnMax) return
    const most = Math.max(el.bnMax, charCount(el.bnKnown ?? ''))
    if (charCount(el.value) > most) el.value = clip(el.value, most)
  }
  const changed = () => {
    // What could not be stopped below.
    if (!el.bnComposing) within()
    if (el.value === el.bnKnown) return
    el.bnKnown = el.value
    send({ kind: Ev.TEXT, id: v.id, text: el.value })
  }
  el.addEventListener('beforeinput', (e) => {
    if (!el.bnMax || !e.inputType?.startsWith('insert') || e.inputType === 'insertCompositionText') return
    const text = e.data ?? e.dataTransfer?.getData('text/plain')
    if (text == null) return
    const kept = el.value.slice(0, el.selectionStart) + el.value.slice(el.selectionEnd)
    const room = Math.max(0, el.bnMax - charCount(kept))
    if (!e.cancelable || charCount(text) <= room) return
    e.preventDefault()
    // As much as fits goes in, in a way that can be undone.
    const part = clip(text, room)
    if (part) document.execCommand('insertText', false, part)
  })
  el.addEventListener('input', changed)
  el.addEventListener('compositionstart', () => { el.bnComposing = true })
  el.addEventListener('compositionend', () => {
    el.bnComposing = false
    within()
    // The text the app held back for as long as this took.
    const held = el.bnPending
    el.bnPending = undefined
    if (held !== undefined && held !== el.value && el.value === el.bnKnown) show(held)
    else changed()
  })
}

const MOVES = new Set(['ArrowLeft', 'ArrowRight', 'Home', 'End', 'Backspace', 'Delete'])
const LINES = new Set(['ArrowUp', 'ArrowDown', 'PageUp', 'PageDown', 'Enter'])
const EDITS = new Set(['a', 'c', 'v', 'x', 'y', 'z'])

/** Whether a field uses the key `e` itself, so that the app does not hear of it. */
export function fieldTakes(el, e) {
  if (MOVES.has(e.key)) return true
  if (e.ctrlKey || e.metaKey) {
    // A letter of another script stands for the one that is on the same key.
    const latin = e.key > '\x7f' && /^Key([A-Z])$/.exec(e.code)
    return EDITS.has((latin ? latin[1] : e.key).toLowerCase()) && !e.altKey
  }
  if (el.localName === 'textarea' && LINES.has(e.key)) return true
  return Array.from(e.key).length === 1
}
