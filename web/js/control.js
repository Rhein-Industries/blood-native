// The browser's own controls.

import { Control } from './wire.js'

function make(tag, name, type) {
  const el = document.createElement(tag)
  el.className = `bn-control ${name}`
  if (type) el.type = type
  return el
}

/** Makes a control: `el` is what goes in the view, `input` takes the focus and holds the value. */
export function makeControl(kind) {
  if (kind === Control.CHECKBOX) {
    const el = document.createElement('label')
    el.className = 'bn-tick'
    const input = make('input', 'bn-check', 'checkbox')
    const label = document.createElement('span')
    el.append(input, label)
    return { kind, el, input, label }
  }
  if (kind === Control.SWITCH) {
    const el = make('input', 'bn-switch', 'checkbox')
    el.setAttribute('role', 'switch')
    return { kind, el, input: el, label: null }
  }
  if (kind === Control.SLIDER) {
    const el = make('input', 'bn-slider', 'range')
    // Any position, as the app decides about steps.
    el.step = 'any'
    return { kind, el, input: el, label: null }
  }
  if (kind === Control.PROGRESS) {
    const el = make('progress', 'bn-progress')
    el.max = 1
    return { kind, el, input: null, label: null }
  }
  if (kind === Control.SPINNER) {
    const el = make('div', 'bn-spinner')
    el.setAttribute('role', 'progressbar')
    return { kind, el, input: null, label: null }
  }
  const el = make('button', 'bn-button', 'button')
  return { kind, el, input: el, label: el }
}

export function setLabel(c, text) {
  if (c.label && c.label.textContent !== text) c.label.textContent = text
}

/** Shows the state `s` (see `readControl`) without the browser taking it for the user's doing. */
export function setControl(c, s) {
  setLabel(c, s.label)
  if (c.kind === Control.CHECKBOX || c.kind === Control.SWITCH) c.input.checked = s.value !== 0
  if (c.kind === Control.SLIDER) {
    c.input.min = s.lo
    c.input.max = Math.max(s.hi, s.lo)
    if (c.input.valueAsNumber !== s.value) c.input.valueAsNumber = s.value
  }
  if (c.kind === Control.PROGRESS) {
    if (s.value < 0) c.el.removeAttribute('value')
    else c.el.value = Math.min(1, s.value)
  }
}

const STEPS = { ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1, PageUp: 10, PageDown: -10 }

/** Where the key `e` moves a slider, or null if it does not. Browsers disagree about how far. */
export function slideBy(input, e, rtl) {
  if (e.ctrlKey || e.altKey || e.metaKey) return null
  const lo = Number(input.min)
  const hi = Number(input.max)
  if (e.key === 'Home') return lo
  if (e.key === 'End') return hi
  let n = STEPS[e.key]
  if (!n) return null
  if (rtl && (e.key === 'ArrowLeft' || e.key === 'ArrowRight')) n = -n
  return Math.min(hi, Math.max(lo, input.valueAsNumber + (n * (hi - lo)) / 100))
}
