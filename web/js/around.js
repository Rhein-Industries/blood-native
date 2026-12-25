// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What surrounds the app besides its window, as BN_EV_FACTS in desktop/host/bn_wire.h names it.

const CONNECTIONS = { wifi: 'wifi', wimax: 'wifi', cellular: 'cellular', ethernet: 'wired', none: 'none' }

/** Runs `f` on an element with the style `css` in `root`. */
function probe(root, css, f) {
  const el = document.createElement('span')
  el.style.cssText = `position:absolute;visibility:hidden;${css}`
  root.append(el)
  try { return f(getComputedStyle(el)) } finally { el.remove() }
}

/** How many times the usual size the user wants texts, as set in the browser. A page's own sizes do not count. */
const textScale = (root) => probe(root, 'font-size:medium', (s) => Math.round((parseFloat(s.fontSize) / 16) * 100) / 100 || 1)

/** The system's color for what stands out as 8 hexadecimal digits, or nothing where the browser keeps it to itself. */
function accent(root) {
  if (!CSS.supports('color', 'AccentColor')) return ''
  const color = probe(root, 'color:AccentColor', (s) => /^rgba?\((\d+), (\d+), (\d+)/.exec(s.color))
  return color ? `${color.slice(1, 4).map((c) => Number(c).toString(16).padStart(2, '0')).join('')}ff` : ''
}

function network() {
  const { onLine, connection: c } = navigator
  // `none` would keep an app from trying, so only a browser that is sure of it may say so.
  const kind = onLine === false ? 'none' : CONNECTIONS[c?.type] ?? 'other'
  return [kind, ...(kind === 'cellular' ? ['expensive'] : []), ...(c?.saveData ? ['constrained'] : [])].join(' ')
}

/** What the app runs on: with a mouse a desktop however narrow its window is, else by the size of the screen. */
export function device() {
  if (matchMedia('(pointer: fine) and (hover: hover)').matches) return 'desktop'
  return Math.min(screen.width, screen.height) >= 600 ? 'tablet' : 'phone'
}

/** All that the page knows now. */
export function facts(root, more) {
  return {
    languages: navigator.languages?.join(',') || navigator.language || 'en', time_zone: Intl.DateTimeFormat().resolvedOptions().timeZone ?? '',
    network: network(), text_scale: textScale(root), accent: accent(root),
    // Told again whenever the page is looked at again, as the user may have travelled.
    clock: `${Date.now()} ${-new Date().getTimezoneOffset()}`,
    ...more,
  }
}
