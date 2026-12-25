// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What assistive technologies are told, as ARIA attributes.

import { Kind, Wants } from './wire.js'

const ROLES = [
  '', 'button', 'link', 'checkbox', 'switch', 'radio', 'radiogroup', 'slider', 'progressbar', 'textbox', 'img', 'heading', 'list', 'listitem',
  'listbox', 'option', 'combobox', 'menu', 'menubar', 'menuitem', 'menuitemcheckbox', 'menuitemradio', 'tab', 'tablist', 'tabpanel', 'dialog',
  'alertdialog', 'tooltip', 'status', 'alert', 'table', 'row', 'cell', 'columnheader', 'rowheader', 'grid', 'tree', 'treeitem', 'toolbar',
  'separator', 'group', 'region', 'navigation', 'search', 'form', 'document', 'code', 'figure', 'meter', 'spinbutton',
  'button', 'button', '', 'status', 'scrollbar', 'timer', 'rowgroup',
]
const roles = (names) => new Set(names.split(' '))
const CHECKABLE = roles('checkbox switch radio menuitemcheckbox menuitemradio option treeitem')
const SELECTABLE = roles('option tab row cell columnheader rowheader treeitem gridcell')
const RANGES = roles('slider progressbar separator meter spinbutton scrollbar')
// ARIA says nothing by these on other roles, or refuses them.
const PLACED = roles('option listitem menuitem menuitemcheckbox menuitemradio radio tab treeitem row')
const ORIENTED = roles('slider separator scrollbar listbox menu menubar radiogroup tablist toolbar tree')
const READ_ONLY = roles('textbox combobox spinbutton slider listbox radiogroup checkbox switch grid cell columnheader rowheader')
const REQUIRED = roles('textbox combobox spinbutton listbox radiogroup checkbox switch tree')
const POPUPS = roles('menu listbox tree grid dialog')
const EXPANDING = roles('button link combobox menuitem menuitemcheckbox menuitemradio treeitem row tab checkbox switch gridcell columnheader rowheader listbox')
/** Roles whose elements say them already, see `TAGS` in view.js. Lists keep theirs, as Safari takes it from those without marks. */
const SAID = roles('heading navigation document code figure')
const CURRENT = ['', 'true', 'page', 'step', 'location', 'date', 'time']
const OPENS = ['', 'menu', 'listbox', 'tree', 'grid', 'dialog']
const STATES = [null, 'false', 'true', 'mixed']

function set(el, name, value) {
  if (value) el.setAttribute(name, value)
  else el.removeAttribute(name)
}

/** The role the element itself needs. The browser's own controls and images bring theirs. */
function roleOf(v, a) {
  const role = ROLES[a.role] ?? ''
  if (v.field || v.typing) return role === 'textbox' ? '' : role
  if (v.control) return v.control.el.getAttribute('role') ?? ''
  if (a.skipped) return 'none'
  if (v.target.localName !== 'div' && SAID.has(role)) return ''
  // A name on a plain box is ignored, unless the box says that it is something.
  if (!role && a.label) return v.kind === Kind.TEXT ? 'img' : 'group'
  return role
}

/** Takes away what `setAccess` said on `el`, whose view now has another element for it. */
export function clearAccess(el) {
  for (const { name } of [...el.attributes]) if (name === 'role' || (name.startsWith('aria-') && name !== 'aria-hidden')) el.removeAttribute(name)
}

/** Leaves a view out of what is read, with everything in it. */
export function setHidden(v, on) { set(v.el ?? v.target, 'aria-hidden', on ? 'true' : '') }

/** What a view opens, as far as that is known: the role of what it controls, or the menu of a menu item. */
function popupOf(a, role, views) {
  if (a.popup || !a.expanded) return OPENS[a.popup] ?? ''
  const opened = ROLES[views?.find(a.controls)?.access?.role] ?? ''
  if (POPUPS.has(opened)) return opened
  if (opened === 'alertdialog') return 'dialog'
  return role.startsWith('menuitem') ? 'menu' : ''
}

/** Whether the name of `v` or what stands in it says `value` already. */
function says(v, value) {
  const words = (text) => ` ${text.toLowerCase().replace(/[^\p{L}\p{N}]+/gu, ' ').trim()} `
  const sought = words(value)
  if (sought === '  ') return false
  const label = v.target.getAttribute('aria-label')
  const read = [label ?? '']
  if (label == null || v.target.getAttribute('role') === 'combobox') for (const e of v.el.querySelectorAll('.bn-copy, button, label')) read.push(e.textContent)
  return words(read.join(' ')).includes(sought)
}

/** The hint, description and value of `v` in words, those of them that nothing else says. */
export function describe(v, a) {
  const value = v.ranged || !a.value || says(v, a.value) ? '' : a.value
  set(v.target, 'aria-description', [a.hint, a.description, value].filter(Boolean).join(', '))
}

const number = (x) => (Number.isFinite(x) ? String(x) : '')

/** Tells about the view `v`, on the element that takes the focus, what `a` (see `readAccess`) says. `views` finds the views it names. */
export function setAccess(v, a, views) {
  const el = v.target
  const role = roleOf(v, a)
  const known = role || ROLES[a.role] || (v.field || v.typing ? 'textbox' : '')
  const box = v.control?.input?.type === 'checkbox'
  set(el, 'role', role)
  if (v.kind === Kind.IMAGE && role === 'img' && !a.label) el.removeAttribute('role')
  set(el, 'aria-label', a.label)
  // Only ranges can say their value in words. Elsewhere it goes with the hint.
  const range = RANGES.has(known)
  const [now, min, max] = range && !v.control && a.range ? a.range : [NaN, NaN, NaN]
  set(el, 'aria-valuetext', range ? a.value : '')
  set(el, 'aria-valuenow', number(now))
  set(el, 'aria-valuemin', number(min))
  set(el, 'aria-valuemax', number(max))
  v.ranged = range
  describe(v, a)
  set(el, 'aria-level', a.level && known !== 'heading' ? String(a.level) : '')
  set(el, 'aria-posinset', a.position && PLACED.has(known) ? String(a.position) : '')
  set(el, 'aria-setsize', a.count && PLACED.has(known) ? String(a.count) : '')
  set(el, 'aria-orientation', ORIENTED.has(known) ? a.orientation : '')
  // On the view itself, so that what is in it goes as well.
  setHidden(v, a.hidden || !!v.parent?.one)
  set(el, 'aria-live', a.live === 2 ? 'assertive' : a.live ? 'polite' : '')
  set(el, 'data-testid', a.testId)
  set(el, 'aria-expanded', a.expanded && EXPANDING.has(known) ? STATES[Math.min(a.expanded, 2)] : '')
  set(el, 'aria-haspopup', popupOf(a, known, views))
  set(el, 'aria-modal', v.wants & Wants.MODAL ? 'true' : '')
  set(el, 'aria-busy', a.busy ? 'true' : '')
  set(el, 'aria-invalid', a.invalid ? 'true' : '')
  set(el, 'aria-required', a.required && REQUIRED.has(known) ? 'true' : '')
  set(el, 'aria-readonly', a.readOnly && READ_ONLY.has(known) ? 'true' : '')
  for (const [name, id] of [['aria-describedby', a.describedBy], ['aria-controls', a.controls], ['aria-activedescendant', a.active]]) set(el, name, id ? views.nameOf(id) : '')
  if (v.control?.input) {
    if (box) v.control.input.indeterminate = a.checked === 3
    return
  }
  set(el, 'aria-disabled', a.disabled ? 'true' : '')
  set(el, 'aria-checked', CHECKABLE.has(role) ? STATES[a.checked] : '')
  // ARIA selects no buttons. One that is selected is pressed, but not while it opens something.
  const button = role === 'button'
  set(el, 'aria-pressed', button ? STATES[a.pressed || a.checked || (a.expanded ? 0 : Math.min(a.selected, 2))] : '')
  set(el, 'aria-selected', SELECTABLE.has(role) && a.selected ? STATES[Math.min(a.selected, 2)] : '')
  set(el, 'aria-current', CURRENT[a.current] || (!button && !SELECTABLE.has(role) && a.selected === 2 ? 'true' : ''))
}
