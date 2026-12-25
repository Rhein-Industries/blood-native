// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Views that stay in sight while what is around them scrolls: the browser holds them, `position: sticky`, in a box as
// long as the way they may go. native/stick.blood works out the same places for whoever asks the core.

/** The way along one axis: the view is at `from` and `size` long, and has the room between `low` and `high`. */
function way(from, size, near, far, low, high) {
  if (near !== null) return [from, Math.max(from + size, high) - from, 'flex-start']
  if (far !== null) return [Math.min(from, low), from + size - Math.min(from, low), 'flex-end']
  return [from, size, 'flex-start']
}

/** Finds the room of `v` and notes it in `v.held`. Returns the styles of the box around it and of `v` itself, both without the size of `v`. */
export function stickCss(v) {
  const { parent, stick } = v
  let around = parent
  while (around && !around.scroller) around = around.parent
  const [x, y, w, h] = v.frame
  const [bt, br, bb, bl] = parent.border
  const [pt, pr, pb, pl] = parent.pad
  // What scrolls has room for all that it holds.
  const [pw, ph] = parent.scroller && parent.extent ? [Math.max(parent.extent[0], parent.frame[2] - br), Math.max(parent.extent[1], parent.frame[3] - bb)] : [parent.frame[2] - br, parent.frame[3] - bb]
  const [top, right, bottom, left] = [around?.axes?.y, around?.axes?.x, around?.axes?.y, around?.axes?.x].map((on, i) => (on ? stick[i] : null))
  v.held = { around, across: [x - bl, w, left, right, pl, pw - pr - bl], down: [y - bt, h, top, bottom, pt, ph - pb - bt] }
  const across = way(...v.held.across)
  const down = way(...v.held.down)
  const px = (d) => (d === null ? 'auto' : `${d}px`)
  return {
    box: `left:${across[0]}px;top:${down[0]}px;width:${across[1]}px;height:${down[1]}px;align-items:${across[2]};justify-content:${down[2]};`,
    // The first of two sides wins, as in the core.
    own: `position:sticky;top:${px(top)};right:${px(left === null ? right : null)};bottom:${px(top === null ? bottom : null)};left:${px(left)};`,
  }
}

/** Moves `v` in a scroll view that is zoomed. The browser counts there as if nothing were larger. */
export function moveStuck(v) {
  const { around, across, down } = v.held
  const { style } = v.el
  const z = around?.zoom?.now ?? 1
  if (z === 1) {
    if (style.translate) { style.translate = ''; style.position = 'sticky' }
    return
  }
  // Where the inside of the parent begins in the content.
  let [cx, cy] = [0, 0]
  for (let u = v.parent; u !== around; u = u.parent) {
    cx += u.frame[0] - u.parent.border[3] + u.border[3]
    cy += u.frame[1] - u.parent.border[0] + u.border[0]
  }
  const go = ([from, size, near, far, low, high], start, end) => {
    if (near !== null) return Math.min(Math.max(0, start + near - from), Math.max(0, high - size - from))
    if (far !== null) return Math.max(Math.min(0, end - far - size - from), Math.min(0, low - from))
    return 0
  }
  const s = around.scroller
  // `relative` would go by the same distances, so it stands as if it had none.
  style.position = 'static'
  style.translate = `${go(across, s.scrollLeft / z - cx, (s.scrollLeft + s.clientWidth) / z - cx)}px ${go(down, s.scrollTop / z - cy, (s.scrollTop + s.clientHeight) / z - cy)}px`
}
