// Reads the bytes that native/wire.blood writes and writes the events native/signal.blood reads.
// Both are little-endian; change them together.

export const WIRE_VERSION = 4

export const Kind = { VIEW: 0, TEXT: 1, IMAGE: 2, SCROLL: 3, INPUT: 4, CANVAS: 5, CONTROL: 6 }
export const Control = { BUTTON: 0, CHECKBOX: 1, SWITCH: 2, SLIDER: 3, PROGRESS: 4, SPINNER: 5 }

export const Wants = {
  PRESS: 1, HOVER: 2, ACTIVE: 4, FOCUS: 8, KEYS: 16, POINTER: 32, WHEEL: 64, CONTEXT: 128,
  DROP: 256, SCROLL: 512, FOCUSABLE: 1024, TAB_STOP: 2048, DISABLED: 4096, WINDOW_DRAG: 8192, SELECT: 0x80000,
  LOAD: 0x100000, TEXT: 0x200000, PINCH: 0x2000000, SCROLL_STATE: 0x4000000,
  // How an overlay behaves. Without any, a press outside closes it and does nothing else.
  MODAL: 0x4000, TAKES_FOCUS: 0x8000, PASSIVE: 0x10000, PRESS_THROUGH: 0x20000, NO_POINTER: 0x40000,
}

export const Mod = { SHIFT: 1, CTRL: 2, ALT: 4, SUPER: 8 }

/** The modifiers that are held down with the event `e`. */
export function modsOf(e) {
  // AltGr types letters. It is no shortcut, though Windows reports it as Ctrl and Alt.
  const types = e.getModifierState?.('AltGraph')
  return (e.shiftKey ? Mod.SHIFT : 0) | (e.ctrlKey && !types ? Mod.CTRL : 0) | (e.altKey && !types ? Mod.ALT : 0) | (e.metaKey ? Mod.SUPER : 0)
}

export const Ev = {
  IDLE: 0, PRESS: 1, CONTEXT: 2, HOVER: 3, ACTIVE: 4, FOCUS: 5, KEY: 6, POINTER: 7, WHEEL: 8,
  TEXT: 9, SELECT: 10, SUBMIT: 11, NUMBER: 12, TOGGLE: 13, SCROLL: 14, DRAG_OVER: 15, DROP_FILES: 16,
  DROP_TEXT: 17, DISMISS: 18, ENV: 19, FRAME: 20, CLOSE: 21, TYPED: 22, LINK: 23, LOCALE: 24, COMPOSE: 25, PASTE: 26, LOADED: 27, FACTS: 28, BACK: 29,
  OFFER: 32, DROP: 33, PINCH: 34, SCROLLING: 35, PASTED: 36, CARET: 37, COMPOSING: 38, TYPING: 39, ZOOMED: 41, CARRIED: 42,
  // Only between this page and web/host.blood. A message for the app: `text` is its name, `head` texts that belong to
  // its `body`, `code` a status, and `a`, `b` and `c` how far it is. Tab came into the app from the page around it, from
  // behind it if `a` is set. The user may be about to leave the page, and the page is gone.
  MESSAGE: 101, ENTER: 102, LEAVING: 103, GONE: 104,
}

/** Bits of an ENV event, which also has the system in `code`. */
export const Env = { DARK: 1, LESS_MOTION: 2, CONTRAST: 4, RTL: 8, ACTIVE: 16, TOUCH: 32, APPLE: 64, CORE_KEYS: 128, FULLSCREEN: 512, OS_WEB: 5 }

export const Phase = { DOWN: 0, MOVE: 1, UP: 2, CANCEL: 3, HOVER: 4 }
/** What points, in the code of a POINTER event. */
export const Points = { MOUSE: 0, TOUCH: 1, PEN: 2, ERASER: 3 }
/** The phases of a PINCH and of a SCROLLING event. */
export const Pinch = { START: 0, MOVE: 1, END: 2, CANCEL: 3 }
export const Scroll = { REST: 0, DRAG: 1, GLIDE: 2 }
/** The ways of a finger. What it scrolls goes the other way. */
export const Way = { LEFT: 1, RIGHT: 2, UP: 4, DOWN: 8 }

// A byte order mark is a character of the text here.
const utf8 = new TextDecoder('utf-8', { ignoreBOM: true })
const toUtf8 = new TextEncoder()

export class Reader {
  /** Reads `len` bytes of `buffer` from `at`. */
  constructor(buffer, at, len) {
    this.bytes = new Uint8Array(buffer, at, len)
    this.view = new DataView(buffer, at, len)
    this.at = 0
  }

  get left() { return this.bytes.length - this.at }
  u8() { return this.view.getUint8(this.at++) }
  flag() { return this.u8() !== 0 }
  u16() { this.at += 2; return this.view.getUint16(this.at - 2, true) }
  u32() { this.at += 4; return this.view.getUint32(this.at - 4, true) }
  u64() { this.at += 8; return this.view.getBigUint64(this.at - 8, true) }
  /** A length, a factor or an angle. No browser places things further out, and what is not a number would leave out a whole rule. */
  f32() { this.at += 4; const x = this.view.getFloat32(this.at - 4, true); return x > -1e7 ? Math.min(x, 1e7) : x < 0 ? -1e7 : 0 }
  f64() { this.at += 8; return this.view.getFloat64(this.at - 8, true) }
  floats(n) { const out = []; for (let i = 0; i < n; i++) out.push(this.f32()); return out }

  /** A view of the next `n` bytes, valid only until the call that brought them returns. */
  part(n) {
    if (n > this.left) throw new RangeError('the update ends too early')
    this.at += n
    return this.bytes.subarray(this.at - n, this.at)
  }

  /** The next operation: its code, or 0 behind the last one, and where it ends. Reading it goes no further than `check` allows. */
  op() {
    const code = this.u8()
    const size = code ? this.u32() : 0
    if (size > this.left) throw new RangeError('the update ends too early')
    this.end = this.at + size
    return code
  }

  /** Goes to the end of the operation, past what this host does not know of it. */
  next() {
    if (this.at > this.end) throw new RangeError('an operation is shorter than it says')
    this.at = this.end
  }

  text() { return utf8.decode(this.part(this.u32())) }

  /** A CSS color, or '' for one that is fully clear. */
  color() {
    const c = this.u32()
    return c & 0xff ? '#' + c.toString(16).padStart(8, '0') : ''
  }

  stops() {
    const out = []
    for (let n = this.u16(); n > 0; n--) out.push({ color: this.color() || '#00000000', at: this.f32() })
    return out
  }

  textStyle() {
    return {
      color: this.color(), size: this.f32(), weight: this.u16(), italic: this.flag(), lineHeight: this.f32(),
      spacing: this.f32(), decoration: this.u8(), case: this.u8(), bg: this.color(), family: this.text(),
    }
  }
}

const LINES = ['solid', 'dashed', 'dotted', 'none']

/** Everything a view's look says, with what the update leaves out at its default. */
export function readLook(r) {
  const f = r.u32()
  const look = { bg: '', gradients: [], radius: null, border: null, shadows: [], outline: null, opacity: 1, clip: false, transform: null, blur: 0, cursor: 0, hidden: false, inert: false, transition: null }
  if (f & 1) look.bg = r.color()
  if (f & 2) {
    for (let n = r.u16(); n > 0; n--) look.gradients.push({ kind: r.u8(), angle: r.f32(), x: r.f32(), y: r.f32(), repeating: r.flag(), stops: r.stops() })
  }
  if (f & 4) look.radius = r.floats(4)
  if (f & 8) look.border = { style: LINES[r.u8()], widths: r.floats(4), colors: [r.color(), r.color(), r.color(), r.color()] }
  if (f & 16) {
    for (let n = r.u16(); n > 0; n--) look.shadows.push({ x: r.f32(), y: r.f32(), blur: r.f32(), spread: r.f32(), color: r.color(), inset: r.flag() })
  }
  if (f & 32) look.outline = { style: LINES[r.u8()], width: r.f32(), offset: r.f32(), color: r.color() }
  if (f & 64) look.opacity = r.f32()
  look.clip = (f & 128) !== 0
  if (f & 256) {
    look.transform = { x: r.f32(), y: r.f32(), scaleX: r.f32(), scaleY: r.f32(), rotate: r.f32(), skewX: r.f32(), skewY: r.f32(), originX: r.f32(), originY: r.f32() }
  }
  if (f & 512) look.blur = r.f32()
  if (f & 1024) look.cursor = r.u8()
  look.hidden = (f & 2048) !== 0
  look.inert = (f & 4096) !== 0
  if (f & 8192) look.transition = { ms: r.f32(), delay: r.f32(), props: r.u32(), easing: r.floats(4) }
  return look
}

export function readText(r) {
  const t = { align: r.u8(), lines: r.u32(), selectable: r.flag(), wrap: r.flag(), spans: [] }
  for (let n = r.u32(); n > 0; n--) t.spans.push({ text: r.text(), link: r.text(), style: r.textStyle() })
  return t
}

export function readImage(r) {
  return { fit: r.u8(), tint: r.color(), density: r.f32() || 1, uri: r.text() }
}

export function readField(r) {
  return { purpose: r.u8(), align: r.u8(), multiline: r.flag(), readOnly: r.flag(), maxLen: r.u32(), hintColor: r.color(), style: r.textStyle(), hint: r.text(), text: r.text() }
}

export function readControl(r) {
  return { kind: r.u8(), value: r.f64(), lo: r.f64(), hi: r.f64(), label: r.text() }
}

/** What `Access` in native/node.blood says. States are 0 not told, 1 no, 2 yes and 3 mixed; `range` is the number now, the least and the greatest. */
export function readAccess(r) {
  const role = r.u8()
  const f = r.u32()
  const a = {
    role, checked: r.u8(), selected: r.u8(), expanded: r.u8(), pressed: r.u8(), label: r.text(), hint: r.text(), value: r.text(),
    disabled: !!(f & 1), hidden: !!(f & 2), readOnly: !!(f & 4), required: !!(f & 8), invalid: !!(f & 16), busy: !!(f & 32),
    orientation: f & 64 ? 'horizontal' : f & 128 ? 'vertical' : '', level: 0, position: 0, count: 0, range: null, describedBy: 0n, controls: 0n, active: 0n,
  }
  if (f & 256) a.level = r.u32()
  if (f & 512) { a.position = r.u32(); a.count = r.u32() }
  if (f & 1024) a.range = [r.f64(), r.f64(), r.f64()]
  if (f & 2048) { a.describedBy = r.u64(); a.controls = r.u64(); a.active = r.u64() }
  a.skipped = !!(f & 0x1000)
  a.one = !!(f & 0x2000)
  a.live = f & 0x4000 ? r.u8() : 0
  a.current = f & 0x8000 ? r.u8() : 0
  a.popup = f & 0x10000 ? r.u8() : 0
  a.description = f & 0x20000 ? r.text() : ''
  // What a screen reader could offer to do. No browser has a way to offer it yet.
  if (f & 0x40000) for (let n = r.u16(); n > 0; n--) { r.text(); r.text() }
  a.testId = f & 0x80000 ? r.text() : ''
  // A text that the view draws itself. What each of its lines covers is for readers that go by places, which no browser asks for.
  a.text = null
  if (f & 0x100000) {
    a.text = { text: r.text(), skipped: Number(r.u64()), from: Number(r.u64()), to: Number(r.u64()), caret: r.floats(4) }
    r.part(r.u32() * 32)
  }
  return a
}

/** What the keyboard and the system do for what is typed into: see `Typing` in native/node.blood. The core has filled in what the app left open. */
export function readTyping(r) {
  const t = { keyboard: r.u8(), capitals: r.u8(), correct: r.u8(), spelling: r.u8(), label: r.u8(), look: r.u8(), autofill: r.u8(), onReturn: r.u8(), caret: r.color(), selection: r.color() }
  const flags = r.u8()
  const tells = r.u32()
  return {
    ...t, sends: t.onReturn === 1 || t.onReturn === 2, hidesCaret: (flags & 1) !== 0, selects: (flags & 2) !== 0, secret: (flags & 4) !== 0,
    tellsCaret: (tells & 1) !== 0, tellsComposing: (tells & 2) !== 0, tellsTyping: (tells & 4) !== 0, pastes: (tells & 8) !== 0, held: (tells & 16) !== 0, most: r.f64() || Infinity,
  }
}

/** What a view does with fingers: `slop` is how far beyond its edges it takes them, `ways` where it may be dragged, `own` that all fingers on it are its alone but those that go one of the `leaves`, and `first` that it goes before what scrolls in it. `long` is how long a long press takes, or 0. `finds` is 0 as usual, 1 what is in it, 2 itself, 3 all of it. */
export function readTouch(r) {
  const slop = r.floats(4)
  const ways = r.u8()
  return { slop, ways: ways & 15, leaves: ways >> 4, own: r.flag(), long: r.f32(), finds: r.u8(), first: r.at < r.end && r.flag() }
}

/** How a view scrolls: see `ScrollAxes` in native/node.blood. */
export function readScroll(r) {
  const s = {
    x: r.flag(), y: r.flag(), bars: r.flag(), byUser: r.flag(), bounce: r.u8(), smooth: r.flag(), wheel: r.f32(), fling: r.f32(), inset: r.floats(4),
    least: r.f32(), most: r.f32(), dragKeyboard: r.u8(), tapKeyboard: r.u8(), snap: 0, snapBy: 0, snapFrom: 0,
  }
  // Where a finger leaves it: 0 anywhere, 1 at multiples of its size, 2 at multiples of a length, so much farther.
  if (r.left >= 9) { s.snap = r.u8(); s.snapBy = r.f32(); s.snapFrom = r.f32() }
  s.zooms = s.least !== 1 || s.most !== 1
  return s
}

/** The sides that a view keeps from the edges of what scrolls around it, top, right, bottom and left, with null for those it does not care about. Null if it is not held in sight. */
export function readStick(r) {
  if (r.at >= r.end) return null
  const sides = r.u8()
  const at = r.floats(4)
  return sides ? at.map((x, i) => (sides & (1 << i) ? x : null)) : null
}

const HEAD = 61

/** The bytes of an event: `{ kind, id, a, b, c, d, mods, code, text }`, all but `kind` optional. A message has its `head` and its `body` behind the text, a key the view `over` which the pointer is. */
export function encodeEvent(e, now) {
  const text = e.text ? toUtf8.encode(e.text) : null
  const named = text ? text.length : 0
  const split = named + (e.head ? e.head.length : 0)
  const size = split + (e.body ? e.body.length : 0)
  const out = new Uint8Array(HEAD + size)
  const v = new DataView(out.buffer)
  v.setUint8(0, e.kind)
  v.setBigUint64(1, e.id ?? 0n, true)
  v.setFloat64(9, now, true)
  v.setFloat64(17, Number(e.a ?? 0), true)
  v.setFloat64(25, Number(e.b ?? 0), true)
  v.setFloat64(33, Number(e.c ?? 0), true)
  if (e.over !== undefined) v.setBigUint64(41, e.over, true)
  else v.setFloat64(41, e.head ? e.head.length : Number(e.d ?? 0), true)
  v.setUint32(49, e.body ? named : e.mods ?? 0, true)
  v.setUint32(53, e.code ?? 0, true)
  v.setUint32(57, size, true)
  if (text) out.set(text, HEAD)
  if (e.head) out.set(e.head, HEAD + named)
  if (e.body) out.set(e.body, HEAD + split)
  return out
}

/** How many bytes the UTF-8 form of `text` takes up to `end`. */
export const bytesBefore = (text, end) => toUtf8.encode(text.slice(0, end)).length

/** Where byte `n` of the UTF-8 form of `text` falls in `text` itself. */
export function indexOfByte(text, n) {
  let bytes = 0
  let i = 0
  for (const c of text) {
    if (bytes >= n) break
    const code = c.codePointAt(0)
    bytes += code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4
    i += c.length
  }
  return i
}
