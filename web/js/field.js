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

const INPUT_MODES = ['', '', 'email', 'url', 'tel', 'numeric', 'decimal', 'text', 'search', 'none']
const CAPITALS = ['', 'off', 'sentences', 'words', 'characters']
const LABELS = ['', 'enter', 'done', 'go', 'next', 'search', 'send']
const FILLS = [
  '', 'off', 'name', 'given-name', 'family-name', 'nickname', 'username', 'current-password', 'new-password', 'one-time-code', 'email', 'tel', 'organization',
  'organization-title', 'street-address', 'address-level2', 'address-level1', 'postal-code', 'country-name', 'cc-name', 'cc-number', 'cc-exp', 'cc-csc', 'bday', 'url',
]

const put = (el, name, value) => { if (value) el.setAttribute(name, value); else el.removeAttribute(name) }

/** Has the element `el`, which is typed into, bring the keyboard, the corrections and the offers that `t` says (see `readTyping`). */
export function setKeyboard(el, t) {
  const yes = (x) => ['', 'false', 'true'][x ?? 0]
  put(el, 'inputmode', INPUT_MODES[t?.keyboard ?? 0])
  put(el, 'autocapitalize', CAPITALS[t?.capitals ?? 0])
  // Android's keyboard goes by the first, and what is marked as a mistake by the second.
  put(el, 'autocorrect', ['', 'off', 'on'][t?.correct ?? 0])
  put(el, 'spellcheck', yes(t?.spelling || t?.correct))
  put(el, 'enterkeyhint', LABELS[t?.label ?? 0])
  put(el, 'autocomplete', FILLS[t?.autofill ?? 0])
  el.style.caretColor = t?.hidesCaret ? 'transparent' : t?.caret || el.bnInk || ''
  el.classList.toggle('bn-colored', !!t?.selection)
  if (t?.selection) el.style.setProperty('--bn-selected', t.selection)
  else el.style.removeProperty('--bn-selected')
}

/** Selects from `from` to `to` in `el`, where the browser lets that be done. */
export function setSelection(el, from, to) {
  // Some fields, as those for numbers, have no selection.
  try { el.setSelectionRange(from, to) } catch { /* So nothing of it shows. */ }
}

/** The caret of the field `el`, or the end of what is selected in it, as `[x, y, w, h]` in the element. No browser tells, so a hidden copy of the text up to there is measured. */
export function caretBox(el) {
  const cs = getComputedStyle(el)
  const several = el.localName === 'textarea'
  const copy = document.createElement('div')
  copy.className = 'bn-caret-copy'
  for (const name of ['fontFamily', 'fontSize', 'fontWeight', 'fontStyle', 'fontStretch', 'fontVariant', 'fontFeatureSettings', 'fontVariationSettings', 'letterSpacing', 'wordSpacing', 'lineHeight', 'textIndent', 'textTransform', 'textAlign', 'tabSize', 'padding', 'boxSizing', 'direction']) copy.style[name] = cs[name]
  copy.style.width = several ? `${el.clientWidth}px` : 'max-content'
  copy.style.whiteSpace = several ? 'pre-wrap' : 'pre'
  const end = el.selectionEnd ?? el.value.length
  const shown = (text) => (el.type === 'password' ? '\u2022'.repeat(text.length) : text)
  copy.textContent = shown(el.value.slice(0, end))
  const mark = document.createElement('span')
  // Something to measure, which breaks lines as what follows does.
  mark.textContent = shown(el.value.slice(end)) || '.'
  copy.append(mark)
  el.parentNode.append(copy)
  const line = parseFloat(cs.lineHeight) || parseFloat(cs.fontSize) * 1.2
  // Exact, on a page that may show it larger or smaller. Of a word that goes on in the next line the first part counts.
  const [all, first] = [copy.getBoundingClientRect(), mark.getClientRects()[0]]
  const k = all.width / copy.offsetWidth || 1
  let x = (first.left - all.left) / k
  let y = mark.offsetTop
  if (!several) {
    // One line stands in the middle, and shorter ones where the field aligns them.
    const pads = parseFloat(cs.paddingLeft) + parseFloat(cs.paddingRight)
    const free = el.clientWidth - pads - (copy.offsetWidth - pads - (el.value.length > end ? 0 : mark.offsetWidth))
    const align = { center: 0.5, right: 1, end: 1 }[cs.textAlign] ?? 0
    x += Math.max(0, free) * align
    y = (el.clientHeight - line) / 2
  }
  copy.remove()
  return [x - el.scrollLeft, y - (several ? el.scrollTop : 0), 1, line]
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
  // What no key was told of: keyboards on the screen often name none.
  el.addEventListener('beforeinput', (e) => {
    const told = el.bnKey
    el.bnKey = ''
    const breaks = e.inputType === 'insertLineBreak' || e.inputType === 'insertParagraph'
    if (v.typed?.tellsTyping && !told) {
      const what = e.inputType?.startsWith('deleteContent') ? (e.inputType.endsWith('Forward') ? 'Delete' : 'Backspace') : breaks ? 'Enter' : e.inputType === 'insertText' ? e.data : ''
      if (what) send({ kind: Ev.TYPING, id: v.id, text: what })
    }
    if (breaks && v.typed?.sends && !el.bnBreaks && !el.bnComposing) {
      e.preventDefault()
      send({ kind: Ev.SUBMIT, id: v.id })
    }
    el.bnBreaks = false
  })
  const composing = (text) => { if (v.typed?.tellsComposing) send({ kind: Ev.COMPOSING, id: v.id, text }) }
  el.addEventListener('compositionupdate', (e) => composing(e.data ?? ''))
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
    composing('')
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
