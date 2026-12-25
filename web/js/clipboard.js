// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// The clipboard with HTML, pictures and files: see web/around.blood.

/** Copies in the event of a copy command, which needs no permission but a key or a press just before. Returns whether it did. */
function command(text, html) {
  let done = false
  const allow = (e) => e.preventDefault()
  const fill = (e) => {
    if (!e.clipboardData) return
    e.clipboardData.setData('text/plain', text)
    if (html !== null) e.clipboardData.setData('text/html', html)
    e.preventDefault()
    // Not what the user has selected as well.
    e.stopImmediatePropagation()
    done = true
  }
  // Without this nothing is copied where nothing is selected.
  document.addEventListener('beforecopy', allow, true)
  document.addEventListener('copy', fill, true)
  try { document.execCommand('copy') } catch { /* The other way is still there. */ } finally {
    document.removeEventListener('beforecopy', allow, true)
    document.removeEventListener('copy', fill, true)
  }
  return done
}

/** Copies `text`, and `html` with it unless that is null. What moves the focus for a moment runs in `quietly`. */
export async function copy(text, html, quietly) {
  if (command(text, html)) return
  const part = (type, data) => new Blob([data], { type })
  try {
    if (!navigator.clipboard) throw new Error('this page may not use the clipboard')
    if (html === null) await navigator.clipboard.writeText(text)
    else await navigator.clipboard.write([new ClipboardItem({ 'text/plain': part('text/plain', text), 'text/html': part('text/html', html) })])
  } catch (error) {
    // Safari copies in the old way only what is selected.
    if (!quietly(() => selected(text, html))) throw error
  }
}

/** The same with a text selected for it. */
function selected(text, html) {
  const was = document.activeElement
  const area = Object.assign(document.createElement('textarea'), { value: text, readOnly: true })
  area.style.cssText = 'position:fixed;opacity:0'
  document.body.append(area)
  area.select()
  const done = command(text, html)
  area.remove()
  if (was !== document.body) was?.focus({ preventScroll: true })
  return done
}

const dataUrl = (blob) => new Promise((done, fail) => {
  const reader = new FileReader()
  reader.onload = () => done(reader.result)
  reader.onerror = () => fail(reader.error)
  reader.readAsDataURL(blob)
})

async function png(blob) {
  const picture = await createImageBitmap(blob, { imageOrientation: 'from-image' })
  try {
    const canvas = new OffscreenCanvas(picture.width, picture.height)
    canvas.getContext('2d').drawImage(picture, 0, 0)
    return await canvas.convertToBlob({ type: 'image/png' })
  } finally { picture.close() }
}

/** Copies a picture. The clipboard takes only PNG, so others are drawn anew, and where it can it keeps the first one beside that. */
export function copyImage(type, bytes) {
  if (!navigator.clipboard?.write) return Promise.reject(new Error('this page may not write to the clipboard'))
  if (!type) return Promise.reject(new Error('this is no picture that a browser reads'))
  const blob = new Blob([bytes], { type })
  // Safari writes only as long as the press lasts, so what takes time comes as a promise.
  const parts = { 'image/png': type === 'image/png' ? blob : png(blob) }
  if (type !== 'image/png') {
    // A PNG has no more than the first picture of a GIF, so the whole of it goes along for those who take HTML.
    parts['text/html'] = dataUrl(blob).then((url) => new Blob([`<img src="${url}">`], { type: 'text/html' }))
    if (ClipboardItem.supports?.(`web ${type}`)) parts[`web ${type}`] = blob
  }
  return navigator.clipboard.write([new ClipboardItem(parts)])
}

/** What is in the clipboard: `{ text, html, files }`. */
export async function readClipboard() {
  const { clipboard } = navigator
  if (!clipboard?.read && !clipboard?.readText) throw new Error('this page may not read the clipboard')
  const out = { text: '', html: '', files: [] }
  if (!clipboard.read) { out.text = await clipboard.readText(); return out }
  for (const item of await clipboard.read()) {
    const text = async (type) => (item.types.includes(type) ? (await item.getType(type)).text() : '')
    out.text ||= await text('text/plain')
    out.html ||= await text('text/html')
    // The picture as it was, if whoever copied it kept that beside the PNG.
    const type = item.types.find((t) => t.startsWith('web image/')) ?? item.types.find((t) => t.startsWith('image/'))
    if (!type) continue
    const plain = type.replace(/^web /, '')
    out.files.push(new File([await item.getType(type)], `image.${plain.slice(6).replace(/\+.*/, '')}`, { type: plain }))
  }
  return out
}
