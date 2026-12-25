// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Replays a drawing (`Out.drawing` in native/wire.blood) onto a 2D context.

import { fontFamily } from './text.js'

const CAPS = ['butt', 'round', 'square']
const JOINS = ['miter', 'round', 'bevel']
const BLENDS = [
  'source-over', 'source-in', 'source-out', 'source-atop', 'destination-over', 'destination-in', 'destination-out', 'destination-atop',
  'lighter', 'copy', 'xor', 'multiply', 'screen', 'overlay', 'darken', 'lighten', 'color-dodge', 'color-burn', 'hard-light', 'soft-light',
  'difference', 'exclusion', 'hue', 'saturation', 'color', 'luminosity',
]
const rule = (r) => (r.u8() ? 'evenodd' : 'nonzero')

function stops(gradient, list) {
  let last = 0
  for (const s of list) {
    last = Math.min(1, Math.max(last, s.at))
    gradient.addColorStop(last, s.color)
  }
  return gradient
}

function readPaint(r, cx) {
  const kind = r.u8()
  if (kind === 0) return r.color() || 'transparent'
  const [n, make] = [[4, 'createLinearGradient'], [6, 'createRadialGradient'], [3, 'createConicGradient']][kind - 1]
  const at = r.floats(n)
  return stops(cx[make](...at), r.stops())
}

/**
 * Draws what `r` reads. `at` tells the transform of points to pixels, the scale of the screen, the
 * color of the ink and the system's font. `image` gives a loaded image by its address, or null.
 */
export function replay(cx, r, at, image) {
  const { scale, ink, font } = at
  cx.save()
  cx.scale(scale, scale)
  cx.fillStyle = ink
  cx.strokeStyle = ink
  let state = { size: 0, spacing: 0, x: 0, y: 0 }
  const saved = []
  const setFont = (s) => {
    const family = fontFamily(s.family).replace('var(--bn-font)', font.family)
    cx.font = `${s.italic ? 'italic ' : ''}${s.weight || 400} ${s.size > 0 ? s.size : font.size}px ${family}`
    if ('letterSpacing' in cx) cx.letterSpacing = `${s.spacing}px`
  }
  // `Path2D` keeps the current path away from rectangles and clears, but transforms between the
  // parts of a path would be lost, so the context's own path is used.
  cx.beginPath()
  setFont({ family: '', italic: false, weight: 0, size: 0, spacing: 0 })
  for (let n = r.u32(); n > 0; n--) {
    const op = r.u8()
    switch (op) {
      case 1: cx.save(); saved.push({ ...state }); break
      case 2: if (saved.length) { cx.restore(); state = saved.pop() } break
      case 3: cx.translate(r.f32(), r.f32()); break
      case 4: cx.scale(r.f32(), r.f32()); break
      case 5: cx.rotate(r.f32()); break
      case 6: cx.transform(...r.floats(6)); break
      case 7: cx.beginPath(); break
      case 8: cx.fill(rule(r)); break
      case 9: cx.stroke(); break
      case 10: cx.clip(rule(r)); break
      case 11: cx.fillRect(...r.floats(4)); break
      case 12: cx.strokeRect(...r.floats(4)); break
      case 13: cx.clearRect(...r.floats(4)); break
      case 14: cx.fillStyle = readPaint(r, cx); break
      case 15: cx.strokeStyle = readPaint(r, cx); break
      case 16: cx.lineWidth = r.f32(); break
      case 17: cx.lineCap = CAPS[r.u8()]; break
      case 18: cx.lineJoin = JOINS[r.u8()]; break
      case 19: cx.miterLimit = r.f32(); break
      case 20: {
        cx.lineDashOffset = r.f32()
        // As with a canvas of the page, a list with a length below zero is left out.
        const dash = r.floats(r.u16())
        cx.setLineDash(dash.every((d) => d === 0) ? [] : dash)
        break
      }
      case 21: cx.globalAlpha = r.f32(); break
      case 22: cx.globalCompositeOperation = BLENDS[r.u8()] ?? 'source-over'; break
      case 23: {
        // The canvas leaves its transform out of shadows.
        cx.shadowOffsetX = r.f32() * scale
        cx.shadowOffsetY = r.f32() * scale
        cx.shadowBlur = r.f32() * scale
        cx.shadowColor = r.color() || 'transparent'
        break
      }
      case 24: setFont(r.textStyle()); break
      case 25: state.x = r.u8(); state.y = r.u8(); break
      case 26: {
        const [x, y, max] = r.floats(3)
        const stroke = r.flag()
        const text = r.text()
        const m = cx.measureText(text)
        const up = m.fontBoundingBoxAscent
        const down = m.fontBoundingBoxDescent
        const dy = state.y === 1 ? up : state.y === 2 ? (up - down) / 2 : state.y === 3 ? -down : 0
        cx.textAlign = ['left', 'center', 'right'][state.x]
        cx.textBaseline = 'alphabetic'
        const args = max > 0 ? [text, x, y + dy, max] : [text, x, y + dy]
        if (stroke) cx.strokeText(...args)
        else cx.fillText(...args)
        break
      }
      case 27: {
        const src = r.floats(4)
        const dst = r.floats(4)
        const img = image(r.text())
        if (!img) break
        if (src[2] > 0 && src[3] > 0) cx.drawImage(img, ...src, ...dst)
        else cx.drawImage(img, ...dst)
        break
      }
      case 40: cx.moveTo(...r.floats(2)); break
      case 41: cx.lineTo(...r.floats(2)); break
      case 42: cx.quadraticCurveTo(...r.floats(4)); break
      case 43: cx.bezierCurveTo(...r.floats(6)); break
      case 44: { const v = r.floats(5); v[2] = Math.max(0, v[2]); cx.arc(...v, r.flag()); break }
      case 45: { const v = r.floats(5); v[4] = Math.max(0, v[4]); cx.arcTo(...v); break }
      case 46: { const v = r.floats(7); const ccw = r.flag(); if (v[2] > 0 && v[3] > 0) cx.ellipse(...v, ccw); break }
      case 47: cx.rect(...r.floats(4)); break
      case 48: { const v = r.floats(8); cx.roundRect(...v.slice(0, 4), v.slice(4).map((x) => Math.max(0, x))); break }
      case 49: cx.closePath(); break
      default: throw new RangeError(`no drawing operation ${op}`)
    }
  }
  while (saved.pop()) cx.restore()
  cx.restore()
}
