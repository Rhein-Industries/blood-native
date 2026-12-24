// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What assistive technologies are told, as ARIA attributes.

import { Kind, Wants } from './wire.js'

const ROLES = [
  '', 'button', 'link', 'checkbox', 'switch', 'radio', 'radiogroup', 'slider', 'progressbar', 'textbox', 'img', 'heading', 'list', 'listitem',
  'listbox', 'option', 'combobox', 'menu', 'menubar', 'menuitem', 'menuitemcheckbox', 'menuitemradio', 'tab', 'tablist', 'tabpanel', 'dialog',
  'alertdialog', 'tooltip', 'status', 'alert', 'table', 'row', 'cell', 'columnheader', 'rowheader', 'grid', 'tree', 'treeitem', 'toolbar',
  'separator', 'group', 'region', 'navigation', 'search', 'form', 'document', 'code', 'figure',
]
const CHECKABLE = new Set(['checkbox', 'switch', 'radio', 'menuitemcheckbox', 'menuitemradio', 'option', 'treeitem'])
const SELECTABLE = new Set(['option', 'tab', 'row', 'cell', 'columnheader', 'rowheader', 'treeitem'])
const RANGES = new Set(['slider', 'progressbar', 'separator'])
const STATES = [null, 'false', 'true', 'mixed']

function set(el, name, value) {
  if (value) el.setAttribute(name, value)
  else el.removeAttribute(name)
}

/** The role the element itself needs. The browser's own controls and images bring theirs. */
function roleOf(v, a) {
  const role = ROLES[a.role] ?? ''
  if (v.field) return role === 'textbox' ? '' : role
  if (v.control) return v.control.el.getAttribute('role') ?? ''
  // A name on a plain box is ignored, unless the box says that it is something.
  if (!role && a.label) return v.kind === Kind.TEXT ? 'img' : 'group'
  return role
}

/** Tells about the view `v`, on the element that takes the focus, what `a` (see `readAccess`) says. */
export function setAccess(v, a) {
  const el = v.target
  const role = roleOf(v, a)
  const known = role || (v.control ? ROLES[a.role] : '')
  set(el, 'role', role)
  if (v.kind === Kind.IMAGE && role === 'img' && !a.label) el.removeAttribute('role')
  set(el, 'aria-label', a.label)
  // Only ranges can say their value in words. Elsewhere it goes with the hint.
  const range = RANGES.has(known)
  set(el, 'aria-valuetext', range ? a.value : '')
  set(el, 'aria-description', [a.hint, range ? '' : a.value].filter(Boolean).join(', '))
  set(el, 'aria-level', a.level ? String(a.level) : '')
  set(el, 'aria-hidden', a.hidden ? 'true' : '')
  set(el, 'aria-expanded', a.expanded ? STATES[Math.min(a.expanded, 2)] : '')
  set(el, 'aria-modal', v.wants & Wants.MODAL ? 'true' : '')
  if (v.control?.input) {
    if (v.control.input.type === 'checkbox') v.control.input.indeterminate = a.checked === 3
  } else {
    set(el, 'aria-disabled', a.disabled ? 'true' : '')
    set(el, 'aria-checked', CHECKABLE.has(role) ? STATES[a.checked] : '')
    // ARIA selects no buttons. One that is selected is pressed, but not while it opens something.
    const button = role === 'button'
    set(el, 'aria-pressed', button ? STATES[a.checked || (a.expanded ? 0 : Math.min(a.selected, 2))] : '')
    set(el, 'aria-selected', SELECTABLE.has(role) && a.selected ? STATES[Math.min(a.selected, 2)] : '')
    set(el, 'aria-current', !button && !SELECTABLE.has(role) && a.selected === 2 ? 'true' : '')
  }
}
