// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Text of the page that the user selects over several views: copying it line by line, selecting all of it,
// and telling the app.

/** The selection of the page, or of the shadow root around `el` where that has its own. */
const selectionAt = (el) => el.getRootNode().getSelection?.() ?? getSelection()

/** What the user selected around or in `el`, or null. */
function rangeAt(el) {
  const s = selectionAt(el)
  if (!s?.rangeCount || s.isCollapsed) return null
  // Firefox takes text that cannot be selected out of the range, which leaves several.
  const range = document.createRange()
  try {
    range.setStart(s.getRangeAt(0).startContainer, s.getRangeAt(0).startOffset)
    const last = s.getRangeAt(s.rangeCount - 1)
    range.setEnd(last.endContainer, last.endOffset)
  } catch { return null }
  return range.intersectsNode(el) ? range : null
}

/** The parts of texts in `range`: `{ copy, range }` with the range inside of each. */
function parts(stage, range) {
  const out = []
  for (const copy of stage.querySelectorAll('.bn-copy')) {
    if (!range.intersectsNode(copy)) continue
    const cs = getComputedStyle(copy)
    if ((cs.userSelect || cs.webkitUserSelect) === 'none' || cs.visibility === 'hidden') continue
    const own = document.createRange()
    own.selectNodeContents(copy)
    if (copy.contains(range.startContainer)) own.setStart(range.startContainer, range.startOffset)
    if (copy.contains(range.endContainer)) own.setEnd(range.endContainer, range.endOffset)
    if (!own.collapsed) out.push({ copy, range: own })
  }
  return out
}

/** The selected text in `stage`, one line for each on the screen, and the parts it is made of. Null if there is none. */
export function selected(stage) {
  const range = rangeAt(stage)
  if (!range) return null
  const found = parts(stage, range)
  let text = ''
  let line = null
  for (const p of found) {
    const r = p.copy.getBoundingClientRect()
    if (line) {
      // Beside the one before, as the columns of a table are.
      const beside = Math.min(r.bottom, line.bottom) - Math.max(r.top, line.top) > Math.min(r.height, line.height) / 2
      text += !beside ? '\n' : p.copy.closest('[role=cell],[role=gridcell],[role=columnheader],[role=rowheader]') ? '\t' : ' '
    }
    text += p.range.toString()
    line = r
  }
  return text ? { text, found } : null
}

/** The box around the selected parts, from the corner of `stage`, on a page that shows a point as `scale` pixels. */
export function boxOf(stage, found, scale) {
  let [l, t, r, b] = [Infinity, Infinity, -Infinity, -Infinity]
  for (const p of found) {
    for (const q of p.range.getClientRects()) {
      if (!(q.width > 0 && q.height > 0)) continue
      l = Math.min(l, q.left); t = Math.min(t, q.top); r = Math.max(r, q.right); b = Math.max(b, q.bottom)
    }
  }
  const at = stage.getBoundingClientRect()
  return l > r ? [0, 0, 0, 0] : [l - at.left, t - at.top, r - l, b - t].map((x) => x / scale)
}

/** The element around the start of what is selected in `el`, or null. */
export function selectionIn(el) {
  const from = rangeAt(el) && selectionAt(el).anchorNode
  if (!from || !el.contains(from)) return null
  return from.nodeType === 1 ? from : from.parentElement
}

/** Selects all text in `el`. */
export function selectAll(el) { selectionAt(el).selectAllChildren(el) }

/** Ends a selection that is in `el`. */
export function deselect(el) {
  if (rangeAt(el)) selectionAt(el).removeAllRanges()
}
