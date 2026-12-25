// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// Requests and sockets for the app: see web/request.blood.

/** The stages of a `web.Message`. */
export const Stage = { DONE: 0, BEGAN: 1, PIECE: 2, SENT: 3, GOT: 4 }

/** Gives `take` the lines of a text that comes in pieces, and at the end what is left. */
function lines(take) {
  let rest = ''
  return {
    add(text) {
      rest += text
      // A line may end with \r\n, of which only half is there.
      const all = rest.split(/\r\n|\n|\r(?!$)/)
      rest = all.pop()
      for (const line of all) take(line)
    },
    end() {
      if (rest) take(rest.replace(/\r$/, ''))
      rest = ''
    },
  }
}

/** Puts lines together to the events of a server and gives them to `take(data, event, id)`. */
function events(take) {
  let data = []
  let event = ''
  let id = ''
  return (line) => {
    if (!line) {
      if (data.length) take(data.join('\n'), event || 'message', id)
      data = []
      event = ''
      return
    }
    const [, name, value] = /^([^:]*)(?:: ?(.*))?$/s.exec(line)
    if (name === 'data') data.push(value ?? '')
    else if (name === 'event') event = value ?? ''
    else if (name === 'id') id = value ?? ''
  }
}

/** Splits the bytes of an answer as `how` wants them and gives each piece to `take(body, head)`. */
function cutter(how, take) {
  if (how === 'bytes') return { add: (bytes) => take(bytes), end() {} }
  const text = new TextDecoder()
  let sink = { add: (t) => { if (t) take(t) }, end() {} }
  if (how === 'lines') sink = lines((line) => take(line))
  if (how === 'events') sink = lines(events((data, event, id) => take(data, ['', 'event', event, 'id', id])))
  return { add: (bytes) => sink.add(text.decode(bytes, { stream: true })), end() { sink.add(text.decode()); sink.end() } }
}

/** What to send: a form, a file, or the bytes that the app gave. */
async function bodyOf(host, file, form, bytes) {
  // Looked for at once, as the app may let go of a file as soon as it has asked for this.
  const blob = async (url) => host.file(url) ?? (await fetch(url)).blob()
  if (form.length) {
    const out = new FormData()
    const fields = []
    for (let i = 0; i + 3 < form.length; i += 4) fields.push(form.slice(i, i + 4))
    const parts = await Promise.all(fields.map(([, , from]) => from && blob(from)))
    fields.forEach(([name, value, , called], i) => {
      if (parts[i]) out.append(name, parts[i], called || parts[i].name || 'file')
      else out.append(name, value)
    })
    return out
  }
  if (file) return blob(file)
  return bytes.length ? bytes : undefined
}

const NOBODY = 'the server cannot be reached, or does not allow this page to ask it'

/** What went wrong with a `fetch`. Of the network every browser says something else, and none what it is. */
const told = ({ message }) => (/^(Failed to fetch|NetworkError|Load failed|network error)/i.test(message) ? NOBODY : message)

/** Asks a server. `say(status, body, head, stage, done, total)` tells the app, and `stop` ends it. */
export async function request(host, stop, args, bytes, say) {
  const [method, url, credentials, redirect, cache, stream, progress, limit, outlives, file, count] = args
  const headers = []
  let at = 11
  for (let i = 0; i < Number(count); i++, at += 2) headers.push([args[at], args[at + 1]])
  let late = 0
  // A browser takes no longer one, and would call at once.
  if (Number(limit) > 0) late = setTimeout(() => stop.abort(new Error(`no answer within ${Number(limit)} milliseconds`)), Math.min(Number(limit), 2 ** 31 - 1))
  try {
    const target = host.resolve(url)
    const body = await bodyOf(host, file, args.slice(at), bytes)
    if (progress) return await watched(target, { method, credentials, redirect, headers, body }, stop.signal, say)
    const answer = await fetch(target, { method, headers, body, credentials, redirect, cache, keepalive: !!outlives, signal: stop.signal })
    const head = [answer.url, ...[...answer.headers].flat()]
    if (!stream) { say(answer.status, await answer.arrayBuffer(), head, Stage.DONE); return }
    say(answer.status, null, head, Stage.BEGAN)
    const cut = cutter(stream, (piece, more) => say(answer.status, piece, more ?? head, Stage.PIECE))
    const reader = answer.body?.getReader()
    for (;;) {
      const { done, value } = await reader?.read() ?? { done: true }
      if (done) break
      cut.add(value)
      if (stop.signal.aborted) return
    }
    cut.end()
    say(answer.status, null, head, Stage.DONE)
  } catch (error) {
    // A limit has a reason of its own; what the app itself gave up nobody hears.
    say(0, (stop.signal.reason instanceof DOMException ? null : stop.signal.reason?.message) ?? told(error), [], Stage.DONE)
  } finally {
    clearTimeout(late)
  }
}

/** The same with what is known of the way: `fetch` does not tell how much of a body it has sent. */
function watched(url, { method, credentials, redirect, headers, body }, signal, say) {
  return new Promise((done) => {
    const x = new XMLHttpRequest()
    const end = (...what) => { say(...what); done() }
    x.open(method, url)
    x.responseType = 'arraybuffer'
    x.withCredentials = credentials === 'include'
    for (const [name, value] of headers) x.setRequestHeader(name, value)
    if (body !== undefined) x.upload.onprogress = (e) => say(0, null, [], Stage.SENT, e.loaded, e.lengthComputable ? e.total : 0)
    const head = () => [x.responseURL, ...x.getAllResponseHeaders().trim().split('\r\n').filter(Boolean).flatMap((line) => { const i = line.indexOf(':'); return [line.slice(0, i).toLowerCase(), line.slice(i + 1).trim()] })]
    x.onprogress = (e) => say(x.status, null, head(), Stage.GOT, e.loaded, e.lengthComputable ? e.total : 0)
    x.onload = () => {
      if (redirect === 'error' && x.responseURL !== new URL(url, location.href).href.split('#')[0]) end(0, 'the server sent the request on', [], Stage.DONE)
      else end(x.status, x.response, head(), Stage.DONE)
    }
    x.onerror = () => end(0, NOBODY, [], Stage.DONE)
    x.onabort = () => end(0, signal.reason?.message ?? 'given up', [], Stage.DONE)
    if (signal.aborted) { x.onabort(); return }
    signal.addEventListener('abort', () => x.abort())
    x.send(body ?? null)
  })
}

/** A message this large would not fit into the app. */
const LARGEST = 64 * 1024 * 1024

export class Sockets {
  /** `say(name, body, head)` tells the app. */
  constructor(host, say) {
    this.host = host
    this.say = say
    this.open = new Map()
  }

  connect(name, url, protocols) {
    this.drop(name)
    let socket
    const closed = (code, reason) => {
      if (this.open.get(name) !== socket) return
      this.open.delete(name)
      this.say(name, null, ['socket.closed', reason, String(code)])
    }
    try {
      socket = new WebSocket(this.host.resolve(url).replace(/^http/, 'ws'), protocols)
    } catch (error) {
      this.open.set(name, socket)
      closed(1006, error.message)
      return
    }
    this.open.set(name, socket)
    socket.binaryType = 'arraybuffer'
    const say = (body, ...head) => { if (this.open.get(name) === socket) this.say(name, body, head) }
    socket.onopen = () => say(null, 'socket.opened', socket.protocol, '')
    socket.onmessage = ({ data }) => {
      if ((data.length ?? data.byteLength) > LARGEST) { closed(1009, 'a message was too large'); socket.close(); return }
      say(data, typeof data === 'string' ? 'socket.text' : 'socket.bytes', '', '')
    }
    socket.onclose = (e) => closed(e.code, e.reason)
  }

  /** Whether the connection is open and took `data`. */
  send(name, data) {
    const socket = this.open.get(name)
    if (socket?.readyState !== WebSocket.OPEN) return false
    socket.send(data)
    return true
  }

  unsent(name) { return this.open.get(name)?.bufferedAmount ?? 0 }

  disconnect(name, code, reason) {
    const socket = this.open.get(name)
    // The browser takes only these codes from a page, and a reason of 123 bytes.
    const short = new TextDecoder().decode(new TextEncoder().encode(reason).subarray(0, 123)).replace(/\ufffd+$/, '')
    socket?.close(code === 1000 || (code >= 3000 && code < 5000) ? code : 1000, short)
  }

  /** Ends a connection of which nobody wants to hear any more. */
  drop(name) {
    const socket = this.open.get(name)
    this.open.delete(name)
    socket?.close()
  }

  close() { for (const name of [...this.open.keys()]) this.drop(name) }
}
