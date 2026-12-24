// Ported from nsh crates/nsh-platform-web/src/encode.rs (Apache-2.0, Copyright 2026 Longbridge), changed.
// A view's look as CSS. web/html/html.blood writes the same declarations.

const CURSORS = [
  '', 'default', 'pointer', 'text', 'move', 'grab', 'grabbing', 'not-allowed', 'wait', 'progress', 'crosshair', 'help',
  'ew-resize', 'ns-resize', 'nwse-resize', 'nesw-resize', 'col-resize', 'row-resize', 'zoom-in', 'zoom-out', 'none',
]

function gradient(g) {
  const stops = g.stops.map((s) => `${s.color} ${s.at * 100}%`)
  // CSS wants two.
  if (stops.length === 1) stops.push(stops[0])
  const at = `at ${g.x * 100}% ${g.y * 100}%`
  const shape = g.kind === 0 ? `linear-gradient(${g.angle}deg`
    : g.kind === 1 ? `radial-gradient(${g.angle ? 'circle' : 'ellipse'} farthest-corner ${at}`
      : `conic-gradient(from ${g.angle}deg ${at}`
  return `${g.repeating ? 'repeating-' : ''}${shape},${stops.join(',')})`
}

const used = new Map()

/** The width the browser gives a border, which it rounds to pixels in a way of its own. */
export function borderUsed(width) {
  if (!(width > 0)) return 0
  const key = `${width}/${window.devicePixelRatio}`
  let w = used.get(key)
  if (w === undefined) {
    const probe = document.createElement('div')
    probe.style.cssText = `position:absolute;visibility:hidden;border-left:${width}px solid`
    document.body.append(probe)
    w = parseFloat(getComputedStyle(probe).borderLeftWidth)
    probe.remove()
    used.set(key, w)
  }
  return w
}

/** As much of a border as fits in `room`. */
export function borderWithin(width, room) {
  for (const w of [borderUsed(width), borderUsed(room)]) if (w <= room + 0.01) return w
  return 0
}

const MOVES = [
  [1, ['background-color', 'border-color', 'outline-color']],
  [2, ['opacity']],
  [4, ['transform', 'transform-origin']],
  [8, ['left', 'top', 'width', 'height']],
  [16, ['box-shadow']],
]

/** The declarations for a look as `readLook` gives it. */
export function lookCss(l) {
  let css = ''
  if (l.bg) css += `background-color:${l.bg};`
  if (l.gradients.length) css += `background-image:${l.gradients.filter((g) => g.stops.length).map(gradient).join(',')};`
  if (l.radius) css += `border-radius:${l.radius.map((r) => `${r}px`).join(' ')};`
  if (l.border) {
    const b = l.border
    const line = b.style === 'none' ? 'solid' : b.style
    const colors = b.colors.map((c) => (b.style === 'none' || !c ? 'transparent' : c))
    css += `border-style:${line};border-width:${b.widths.map((w) => `${w}px`).join(' ')};border-color:${colors.join(' ')};`
    if (l.gradients.length) css += 'background-origin:border-box;'
  }
  if (l.shadows.length) {
    css += `box-shadow:${l.shadows.map((s) => `${s.inset ? 'inset ' : ''}${s.x}px ${s.y}px ${s.blur}px ${s.spread}px ${s.color || 'transparent'}`).join(',')};`
  }
  if (l.outline) css += `outline:${l.outline.width}px ${l.outline.style} ${l.outline.color || 'transparent'};outline-offset:${l.outline.offset}px;`
  if (l.opacity !== 1) css += `opacity:${l.opacity};`
  if (l.clip) css += 'overflow:clip;'
  if (l.transform) {
    const t = l.transform
    // Always every part, as CSS eases part by part only between lists that are alike.
    css += `transform-origin:${t.originX * 100}% ${t.originY * 100}%;`
    css += `transform:translate(${t.x}px,${t.y}px) rotate(${t.rotate}deg) skew(${t.skewX}deg,${t.skewY}deg) scale(${t.scaleX},${t.scaleY});`
  }
  if (l.blur > 0) css += `filter:blur(${l.blur}px);`
  if (CURSORS[l.cursor]) css += `cursor:${CURSORS[l.cursor]};`
  if (l.hidden) css += 'visibility:hidden;'
  if (l.inert) css += 'pointer-events:none;'
  if (l.transition && l.transition.ms > 0) {
    const t = l.transition
    const names = MOVES.filter(([bit]) => t.props & bit).flatMap(([, n]) => n)
    if (names.length) css += `transition:${names.map((n) => `${n} ${t.ms}ms cubic-bezier(${t.easing.join(',')}) ${t.delay}ms`).join(',')};`
  }
  return css
}
