// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// What the browser does for the app when it asks with `Page.ask` and `Page.tell` in web/page.blood. Each function has
// the page, the texts and the bytes that came along, and for `asks` a ticket `t` whose `answer` goes to the app.

import { request } from './request.js'
import { copy, copyImage, readClipboard } from './clipboard.js'

const text = new TextDecoder('utf-8', { ignoreBOM: true })

/** What an app may get in one message. It has 4 GB at most, and a few copies of the message as well. */
export const LARGEST = 512 * 1024 * 1024

/** Browsers do some things only while the user presses something, and stay silent otherwise. */
function pressed() {
  if (navigator.userActivation?.isActive === false) throw new Error('browsers allow this only right after the user pressed something')
}

/** Lets the user pick files of the types in `accept`. */
function choose(accept, several) {
  pressed()
  return new Promise((done) => {
    const input = Object.assign(document.createElement('input'), { type: 'file', accept, multiple: several })
    input.style.display = 'none'
    const end = () => { input.remove(); done([...input.files ?? []]) }
    input.addEventListener('change', end)
    input.addEventListener('cancel', end)
    document.body.append(input)
    input.click()
  })
}

/** Reads `files` for the app: what `files_of` in web/files.blood takes. */
export async function readFiles(host, files, most, sizes = []) {
  const head = []
  const parts = []
  let all = 0
  for (const [i, file] of files.entries()) {
    // Many that are not too large may be so together.
    const large = file.size > most || all + file.size > LARGEST
    let bytes = new ArrayBuffer(0)
    // A folder, or a file that went meanwhile.
    try { if (!large) bytes = await file.arrayBuffer() } catch { continue }
    head.push(host.keepFile(file), file.name, file.type, String(file.size), String(file.lastModified), String(sizes[i]?.[0] ?? 0), String(sizes[i]?.[1] ?? 0), large ? 'large' : '', String(bytes.byteLength))
    parts.push(bytes)
    all += bytes.byteLength
  }
  return { head, body: parts.length === 1 ? parts[0] : await new Blob(parts).arrayBuffer() }
}

const COMMON = ['image/jpeg', 'image/png', 'image/gif', 'image/webp']

/** A picture as the app wants it, with its size. One that already is so stays as it is. */
async function fitted(file, current, longest, quality) {
  let picture = null
  try { picture = await createImageBitmap(file, { imageOrientation: 'from-image' }) } catch { return [file, [0, 0]] }
  const size = [picture.width, picture.height]
  const scale = longest > 0 ? Math.min(1, longest / Math.max(...size)) : 1
  try {
    if (scale === 1 && !(quality >= 0 && file.type === 'image/jpeg') && (current || COMMON.includes(file.type))) return [file, size]
    const [w, h] = size.map((x) => Math.max(1, Math.round(x * scale)))
    const canvas = new OffscreenCanvas(w, h)
    canvas.getContext('2d').drawImage(picture, 0, 0, w, h)
    const type = file.type === 'image/png' ? 'image/png' : 'image/jpeg'
    const blob = await canvas.convertToBlob({ type, quality: quality >= 0 ? quality : 0.9 })
    const name = type === file.type ? file.name : file.name.replace(/(\.[^.]*)?$/, '.jpg')
    return [new File([blob], name, { type: blob.type, lastModified: file.lastModified }), [w, h]]
  } finally { picture.close() }
}

function download(href, name) {
  const link = Object.assign(document.createElement('a'), { href, download: name })
  document.body.append(link)
  link.click()
  link.remove()
}

/** As JSON unless it is text or bytes already, which a message takes. */
export const plain = (value) => (value === undefined ? '' : typeof value === 'string' || value instanceof ArrayBuffer || ArrayBuffer.isView(value) ? value : JSON.stringify(value))

/** What takes its time. A function that throws or rejects makes an answer with the status 0. */
export const asks = {
  request(page, t, args, bytes) {
    t.lasts = !!args[8]
    return request(page.host, t.stop, args, bytes, t.answer)
  },
  cancel(page, t) { page.cancel(t.name) },
  async call(page, t, [name, args]) {
    const { functions } = page.host.options
    if (!functions || !Object.hasOwn(functions, name)) throw new Error(`the page has no function ${name}`)
    t.answer(200, plain(await functions[name](args, page.host)))
  },
  connect(page, t, [url, ...protocols]) { page.sockets.connect(t.name, url, protocols) },
  disconnect(page, t, [code, reason]) { page.sockets.disconnect(t.name, Number(code), reason) },
  go(page, t, [by]) { history.go(Number(by)) },

  async pick(page, t, [accept, limit, most]) {
    const files = await choose(accept, Number(limit) > 1)
    const { head, body } = await readFiles(page.host, files.slice(0, Number(limit)), Number(most))
    t.answer(200, body, ['files', ...head])
  },
  async pickImages(page, t, [current, limit, longest, quality]) {
    const files = await choose(current ? 'image/*' : COMMON.join(','), Number(limit) > 1)
    const all = []
    for (const file of files.slice(0, Number(limit))) all.push(await fitted(file, current, Number(longest), Number(quality)))
    const { head, body } = await readFiles(page.host, all.map(([file]) => file), Infinity, all.map(([, size]) => size))
    t.answer(200, body, ['files', ...head])
  },
  download(page, t, [name, type], bytes) {
    const url = URL.createObjectURL(new Blob([bytes], { type }))
    download(url, name)
    // Nobody tells when it is saved.
    setTimeout(() => URL.revokeObjectURL(url), 60000)
  },
  downloadFrom(page, t, [url, name]) { download(page.host.file(url) ? url.split('#')[0] : page.host.resolve(url), name) },
  dropFile(page, t, [url]) { page.host.dropFile(url) },
  async disk(page, t, [what, path, more], bytes) {
    try {
      const { head = [], body = null } = await page.disk.ask(what, path, more, bytes)
      t.answer(200, body, head)
    } catch (error) { t.answer(error.status, error.message) }
  },

  async copy(page, t, [plainText, has, html]) {
    await copy(plainText, has ? html : null, (f) => page.host.input.quietly(f))
    t.answer(200, '')
  },
  async copyImage(page, t, [type], bytes) { await copyImage(type, bytes); t.answer(200, '') },
  async readClipboard(page, t, [most]) {
    const clip = await readClipboard()
    const { head, body } = await readFiles(page.host, clip.files, Number(most))
    t.answer(200, body, ['clip', clip.text, clip.html, '0', ...head])
  },
  watchPastes(page, t, [how, most]) { page.pastes = how && { held: how === 'held', most: Number(most) } },

  notify(page, t, [id, title, body, silent]) {
    // The answers of this one are presses, of which there may be many.
    try {
      const shown = new Notification(title, { body, tag: id, silent: !!silent })
      shown.onclick = () => { window.focus(); shown.close(); page.send('web.notice', id, 200) }
      // The browser itself puts it in the place of the one before with this id.
      page.notices.set(id, shown)
      shown.onclose = () => { if (page.notices.get(id) === shown) page.notices.delete(id) }
      if (Notification.permission === 'granted') return
    } catch (error) { console.warn(`native: ${error.message}`) }
    page.send('web.notice', id, 0)
  },
  closeNotice(page, t, [id]) { page.notices.get(id)?.close() },
  async mayNotify(page, t, [ask]) {
    if (typeof Notification !== 'function') { t.answer(200, 'unavailable'); return }
    if (ask && Notification.permission === 'default') await Notification.requestPermission()
    t.answer(200, Notification.permission)
  },
  badge(page, t, [count]) {
    const done = Number(count) > 0 ? navigator.setAppBadge?.(Number(count)) : navigator.clearAppBadge?.()
    done?.catch((error) => console.warn(`native: ${error.message}`))
  },
  media(page, t, [has, title, artist, album, playback, ...may]) {
    const { mediaSession: m } = navigator
    if (!m) return
    page.plays = true
    m.metadata = has ? new MediaMetadata({ title, artist, album }) : null
    m.playbackState = playback === 'stopped' ? 'none' : playback
    for (const [i, action] of ['play', 'pause', 'stop'].entries()) {
      try { m.setActionHandler(action, may[i] ? () => page.send('web.media', action, 200) : null) } catch { /* This browser has no such key. */ }
    }
  },
  async pickColor(page, t) {
    if (!window.EyeDropper) throw new Error('this browser cannot pick colors')
    try { t.answer(200, (await new EyeDropper().open()).sRGBHex) } catch (error) { t.answer(0, error.name === 'AbortError' ? '' : error.message) }
  },
}

const offers = {
  color: () => !!window.EyeDropper,
  notify: () => typeof Notification === 'function',
  badge: () => !!navigator.setAppBadge,
  media: () => !!navigator.mediaSession,
  disk: () => !!navigator.storage?.getDirectory,
  clipboard: () => !!(navigator.clipboard?.read ?? navigator.clipboard?.readText),
}

/** What the browser says at once: a text, or null. */
export const tells = {
  location: (page) => page.host.site.here,
  data: (page) => page.data,
  log: (page, [level, line]) => { console[level](line) },
  offers: (page, [what]) => (offers[what]?.() ? '1' : ''),
  say: (page, [name, isText], bytes) => (page.sockets.send(name, isText ? text.decode(bytes) : bytes) ? '1' : ''),
  unsent: (page, [name]) => String(page.sockets.unsent(name)),
  // The address says only the end of a long name, as an answer that is longer than the app thought is asked for again.
  keep: (page, [name, type], bytes) => page.host.keepFile(new File([bytes], name, { type }), name.slice(-80)),
}
