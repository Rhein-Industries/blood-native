// Drives the app of main.blood in a browser: its address and the browser's back, servers, files, the clipboard and all
// else that the page does for an app. Exits 1 if anything is not as it should be.
//
//     [BROWSER=firefox] [ONLY=history,files] node run.cjs DIR
//
// DIR is what check.sh has web/build.sh write, for a site at /app/. Needs Playwright. BROWSER is chromium, firefox or webkit.

const crypto = require('crypto')
const fs = require('fs')
const http = require('http')
const os = require('os')
const path = require('path')
const playwright = require('playwright')

const name = process.env.BROWSER || 'chromium'
const engine = playwright[name]
const [dir] = process.argv.slice(2)
if (!engine || !dir) { console.error('usage: [BROWSER=chromium] node run.cjs DIR'); process.exit(2) }
const isChromium = name === 'chromium'

const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.css': 'text/css', '.svg': 'image/svg+xml' }
const POLICY = "default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' blob: data:; connect-src 'self' blob: ws: http://localhost:*; base-uri 'none'"
/** What the server was asked, and how. */
const asked = []
/** Written into the page as its start data. */
let startData = null
/** Sent as the whole page instead. */
let written = null

const server = http.createServer((q, s) => {
  const url = new URL(q.url, 'http://x')
  const parts = []
  q.on('data', (p) => parts.push(p)).on('end', () => {
    const body = Buffer.concat(parts).toString()
    if (url.pathname.startsWith('/app/api/')) { asked.push({ url: q.url, method: q.method, headers: q.headers, body }); api(url.pathname.slice(9), url, q, s, body); return }
    if (url.pathname.startsWith('/open/')) { s.writeHead(200, { 'access-control-allow-origin': q.headers.origin ?? '*', 'access-control-allow-credentials': 'true', 'x-hidden': '1' }).end('open'); return }
    if (url.pathname === '/other') { s.writeHead(200, { 'content-type': 'text/html' }).end('<title>Other</title><p>Another site'); return }
    if (!url.pathname.startsWith('/app/')) { s.writeHead(404).end(); return }
    // Whatever is no file is an address of the app.
    const rest = url.pathname.slice(5)
    const file = path.join(dir, path.normalize(rest || 'index.html'))
    const found = fs.existsSync(file) && fs.statSync(file).isFile() ? file : path.extname(rest) ? null : path.join(dir, 'index.html')
    if (rest === 'dot.svg') { s.writeHead(200, { 'content-type': TYPES['.svg'] }).end('<svg xmlns="http://www.w3.org/2000/svg" width="30" height="20"><rect width="30" height="20" fill="red"/></svg>'); return }
    if (!found) { s.writeHead(404).end(); return }
    let text = fs.readFileSync(found)
    if (found.endsWith('index.html')) {
      if (written) text = written
      else if (startData) text = String(text).replace('<div id="app">', () => `<script type="application/json" id="bn-data">${startData}</script>\n<div id="app">`)
    }
    s.writeHead(200, { 'content-type': TYPES[path.extname(found)] ?? 'application/octet-stream', ...(written ? {} : { 'content-security-policy': POLICY }) }).end(text)
  })
})

function api(what, url, q, s, body) {
  const wait = (ms) => new Promise((done) => setTimeout(done, ms))
  const pieces = async (type, all) => { s.writeHead(200, { 'content-type': type }); for (const p of all) { s.write(p); await wait(30) } s.end() }
  const e = Buffer.from('\u00fc')
  if (what === 'seen') s.writeHead(200, { 'X-Seen': 'yes', 'set-cookie': 'a=1' }).end('all right')
  else if (what === 'missing') s.writeHead(404).end('not here')
  else if (what === 'moved') s.writeHead(302, { location: '/app/api/seen' }).end()
  else if (what === 'slow') setTimeout(() => s.end('late'), 2000)
  else if (what === 'text') pieces('text/plain', ['one ', Buffer.concat([Buffer.from('t'), e.subarray(0, 1)]), Buffer.concat([e.subarray(1), Buffer.from('o')])])
  else if (what === 'lines') pieces('text/plain', ['a\nb', 'c\r', '\nd\r\n', '\nend'])
  else if (what === 'events') pieces('text/event-stream', [': hello\n\ndata: one\n', 'data: more\n\n', 'event: note\r\nid: 7\r\ndata:two\r\n\r\n', 'data: never'])
  else if (what === 'large') s.writeHead(200, { 'content-length': 200000 }).end('y'.repeat(200000))
  else s.writeHead(201).end(`${q.method} ${body.length}`)
}

/** As little of a WebSocket as it takes: short messages, which it says again. */
server.on('upgrade', (q, socket) => {
  if (q.url !== '/app/chat') { socket.destroy(); return }
  const key = crypto.createHash('sha1').update(`${q.headers['sec-websocket-key']}258EAFA5-E914-47DA-95CA-C5AB0DC85B11`).digest('base64')
  const offered = q.headers['sec-websocket-protocol']?.split(', ')
  socket.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${key}\r\n${offered ? `Sec-WebSocket-Protocol: ${offered.at(-1)}\r\n` : ''}\r\n`)
  let rest = Buffer.alloc(0)
  socket.on('error', () => {})
  socket.on('data', (more) => {
    rest = Buffer.concat([rest, more])
    while (rest.length >= 6) {
      const size = rest[1] & 127
      if (rest.length < 6 + size) return
      const body = rest.subarray(6, 6 + size).map((b, i) => b ^ rest[2 + (i % 4)])
      const frame = Buffer.concat([Buffer.from([rest[0], size]), body])
      const text = String(body)
      rest = rest.subarray(6 + size)
      // "break" ends the connection as a lost network does.
      if (text === 'break') { socket.destroy(); return }
      socket.write(frame)
      if ((frame[0] & 15) === 8) { socket.end(); return }
    }
  })
})

let failed = 0
let passed = 0
function check(what, got, want) {
  const [a, b] = [got, want].map((x) => (typeof x === 'string' ? x : JSON.stringify(x)))
  if (a === b) { passed++; console.log(`ok    ${what}`) } else { failed++; console.log(`FAIL  ${what}\n  got  ${a}\n  want ${b}`) }
}

const home = () => `http://localhost:${server.address().port}/app/`

async function open(browser, at = '', options = {}) {
  const { permissions, keeps, ...rest } = options
  const all = { viewport: { width: 600, height: 500 }, ...rest, ...(isChromium && permissions ? { permissions } : {}) }
  // WebKit has private files only outside of private windows, which all others here are.
  const context = keeps ? await engine.launchPersistentContext(keeps, all) : await browser.newContext(all)
  const page = await context.newPage()
  // WebKit calls a request that fails an error of the page as well, though the app hears of it.
  page.on('pageerror', (e) => { if (name === 'webkit' && e.message.includes('due to access control checks')) return; failed++; console.log(`FAIL  error on the page: ${e.message} ${e.stack}`) })
  if (process.env.LOUD) page.on('console', (m) => console.log('   ', m.text()))
  await page.goto(home() + at)
  await ready(page)
  return page
}
const ready = (page) => page.waitForFunction(() => window.app?.exports && app.drawn !== undefined)

/** Has the app do `words`. */
const act = (page, ...words) => page.evaluate((w) => app.send('do', w), words.join('|'))
/** The same with a real press, as browsers want it for some things. */
async function press(page, ...words) {
  await page.evaluate((w) => app.send('later', w), words.join('|'))
  await page.locator('.bn .bn-button').click()
}
const log = (page) => page.evaluate(() => {
  const e = app.exports
  const at = e.blood_alloc(1 << 16, 16) >>> 0
  const len = e.check_log(app.handle, at, 1 << 16)
  const text = new TextDecoder().decode(new Uint8Array(e.memory.buffer, at, len))
  e.blood_free(at, 1 << 16)
  return text ? text.split('\n') : []
})
/** The log once it has `n` lines, or what there is after a while. */
async function lines(page, n) {
  const all = []
  for (let i = 0; i < 100 && all.length < n; i++) {
    all.push(...await log(page))
    if (all.length < n) await page.waitForTimeout(30)
  }
  return all
}
const rest = (page) => page.waitForTimeout(80)
/** Where the browser is, what the app shows, and how many entries lie before it. */
const where = async (page) => { await rest(page); return page.evaluate(() => [location.pathname + location.search + location.hash, document.querySelector('.bn-copy').textContent, app.site.index]) }
const go = async (page, by) => { await page.evaluate((by) => history.go(by), by); await page.waitForTimeout(120) }

async function checkHistory(browser) {
  const page = await open(browser, 'notes/7?x=1#end')
  check('an app opens at a deeper address', await where(page), ['/app/notes/7', '/notes/7', 0])
  await act(page, 'location')
  check('  and knows it', await log(page), ['/notes/7'])
  await act(page, 'route', '/')
  await act(page, 'route', '/notes')
  check('each address has an entry', await where(page), ['/app/notes', '/notes', 2])
  await go(page, -1)
  check('the browser goes back', [await where(page), await log(page)], [['/app/', '/', 1], ['move Back /']])
  await go(page, 1)
  check('  and forward', [await where(page), await log(page)], [['/app/notes', '/notes', 2], ['move Forward /notes']])
  await go(page, -2)
  check('  and further', [await where(page), await log(page)], [['/app/notes/7', '/notes/7', 0], ['move Back /notes/7']])
  await page.evaluate(() => { location.hash = '#part' })
  check('an address that the user writes', [await where(page), await log(page)], [['/app/notes/7', '/notes/7', 1], ['move Address /notes/7#part']])
  await act(page, 'stubborn', '1')
  await go(page, -1)
  check('  an app that does not follow stays where it is', [await where(page), await log(page)], [['/app/notes/7', '/notes/7', 0], []])
  await act(page, 'route', '/notes')
  await go(page, -1)
  check('  also with another address', [await where(page), await log(page)], [['/app/notes', '/notes', 1], ['move Back /notes/7']])
  await act(page, 'stubborn')
  await act(page, 'route', '/')
  const entries = await page.evaluate(() => history.length)
  for (const q of ['a', 'ab', 'abc']) await act(page, 'search', q)
  check('what replaces an address has no entry of its own', [await where(page), await page.evaluate(() => history.length) - entries], [['/app/?q=abc', '/?q=abc', 2], 0])
  await page.reload()
  await ready(page)
  check('the entries are still there after a reload', await where(page), ['/app/', '/', 2])
  await go(page, -1)
  check('  to go back through', await where(page), ['/app/notes', '/notes', 1])
  await page.goto(`${home()}../other`)
  // Where another app has entries of its own.
  await page.evaluate(async () => {
    const { run } = await import('/app/js/native.js')
    await run('/app/app.wasm', document.body.appendChild(document.createElement('div')), { base: '/open/', history: true })
  })
  await rest(page)
  await page.goBack()
  await ready(page)
  check('  and from another site', await where(page), ['/app/notes', '/notes', 1])
  await act(page, 'go', 'back')
  check('  as the app may ask as well', await where(page), ['/app/notes/7', '/notes/7', 0])
  check('  nothing failed', await page.evaluate(() => failures), [])
  await page.context().close()
}

async function checkStack(browser) {
  const page = await open(browser)
  await act(page, 'stacked')
  await act(page, 'route', '/notes')
  await act(page, 'route', '/notes/1')
  check('pages on each other', await where(page), ['/app/notes/1', '/notes/1', 2])
  await act(page, 'route', '/notes')
  check('  going back in the app goes back in the browser', await where(page), ['/app/notes', '/notes', 1])
  await go(page, 1)
  check('  so that forward opens the page again', [await where(page), await log(page)], [['/app/notes/1', '/notes/1', 2], ['move Forward /notes/1']])
  await go(page, -2)
  check('  the browser goes back through each of them', [await where(page), await log(page)], [['/app/', '/', 0], ['back', 'back']])
  await go(page, 2)
  await log(page)
  await act(page, 'dialogs', 2)
  check('dialogs have entries too', await where(page), ['/app/notes/1', '/notes/1', 4])
  await go(page, -1)
  check('  back closes the one in front', [await where(page), await log(page)], [['/app/notes/1', '/notes/1', 3], ['close dialog']])
  await go(page, 1)
  check('  which does not come back by itself', [await where(page), await log(page)], [['/app/notes/1', '/notes/1', 3], []])
  await act(page, 'dialogs', 0)
  check('  one that closes in the app takes its entry along', await where(page), ['/app/notes/1', '/notes/1', 2])
  await act(page, 'dialogs', 1)
  await rest(page)
  await act(page, 'open', '/notes/2')
  check('a dialog that opens a page gives it its entry', await where(page), ['/app/notes/2', '/notes/2', 3])
  await act(page, 'dialogs', 2)
  await rest(page)
  await act(page, 'open', '/notes/3')
  check('  also one of two', await where(page), ['/app/notes/3', '/notes/3', 4])
  await act(page, 'dialogs', 2)
  await rest(page)
  await go(page, -3)
  check('back over dialogs and a page closes them all', [await where(page), await log(page)], [['/app/notes/2', '/notes/2', 3], ['close dialog', 'close dialog', 'move Back /notes/2']])
  await act(page, 'stubborn', 1)
  await act(page, 'dialogs', 1)
  await rest(page)
  await go(page, -1)
  check('a dialog that has to be answered stays', [await where(page), await log(page)], [['/app/notes/2', '/notes/2', 4], ['close dialog']])
  await page.reload()
  await ready(page)
  check('after a reload its entry is gone', await where(page), ['/app/notes/2', '/notes/2', 3])
  await page.context().close()

  const replaced = await open(browser, '?q=a')
  await act(replaced, 'search', 'a')
  await act(replaced, 'dialogs', 2)
  await rest(replaced)
  await act(replaced, 'search', 'b')
  await rest(replaced)
  await go(replaced, -1)
  check('an address that changes under dialogs is there when one closes', await where(replaced), ['/app/?q=b', '/?q=b', 1])
  await replaced.context().close()

  const deep = await open(browser, 'notes/5')
  await act(deep, 'stacked')
  await act(deep, 'route', '/')
  check('an app that starts deep goes up without an entry', await where(deep), ['/app/', '/', 0])
  await deep.context().close()

  for (const stacked of [true, false]) {
    const asking = await open(browser)
    if (stacked) await act(asking, 'stacked')
    await act(asking, 'route', '/notes')
    await act(asking, 'unsaved', 'yes')
    await rest(asking)
    await go(asking, -1)
    check(`an app that asks first is still there, ${stacked ? 'on a stack' : 'with addresses alone'}`, [await where(asking), await log(asking)], [['/app/notes', '/notes', 2], [stacked ? 'asks' : 'move Back /']])
    await go(asking, -1)
    check('  back answers its question', [await where(asking), await log(asking)], [['/app/notes', '/notes', 1], ['close dialog']])
    await act(asking, 'unsaved', '')
    await go(asking, -1)
    check('  and goes on when there is none', await where(asking), ['/app/', '/', 0])
    await asking.context().close()
  }

  const plain = await open(browser)
  await act(plain, 'unaddressed')
  await act(plain, 'deep', 3)
  await rest(plain)
  check('pages without an address have one entry together', await plain.evaluate(() => [location.pathname, app.site.index]), ['/app/', 1])
  await go(plain, -1)
  await go(plain, -1)
  check('  back goes through them all the same', [await log(plain), await plain.evaluate(() => app.site.index)], [['back', 'back'], 1])
  await go(plain, -1)
  check('  until there is nothing to go back to', [await log(plain), await plain.evaluate(() => app.site.index)], [['back'], 0])
  await plain.context().close()

  const framed = await open(browser)
  await framed.evaluate(async () => {
    const { run } = await import('/app/js/native.js')
    const el = document.body.appendChild(document.createElement('div'))
    el.style.cssText = 'width:200px;height:200px'
    window.other = await run('/app/app.wasm', el, { base: '/app/' })
    other.send('do', 'route|/notes/9')
  })
  check('an app in a part of a page leaves the address alone', await where(framed), ['/app/', '/', 0])
  await framed.evaluate(() => other.close())
  check('  and takes along only its own part of the head', await framed.evaluate(() => document.querySelectorAll('[data-bn-head]').length), 4)
  await framed.context().close()
}

const head = (page) => page.evaluate(() => ({
  title: document.title, language: document.documentElement.lang,
  tags: [...document.head.querySelectorAll('[data-bn-head]')].map((e) => [e.localName, e.getAttribute('name') ?? e.getAttribute('property') ?? e.rel ?? e.type, e.content ?? e.getAttribute('href') ?? e.textContent].join(' ')),
}))

async function checkHead(browser) {
  const page = await open(browser)
  await rest(page)
  const plain = { title: 'Checks', language: 'en', tags: ['meta description All of it', 'meta og:title Checks', 'meta og:description All of it', 'meta og:type website'] }
  check('the head says what the app declares', await head(page), plain)
  await act(page, 'route', '/notes/3')
  await rest(page)
  const note = {
    title: 'Note 3', language: 'de',
    tags: ['meta description All of it', `link canonical ${home()}notes/3`, 'meta og:title Note 3', 'meta og:description All of it', `meta og:image ${home()}note.png`, 'meta og:type article', 'script application/ld+json {"name":"</script>"}'],
  }
  check('  a page wins over the app around it', await head(page), note)
  await act(page, 'title', 'Of the window')
  await rest(page)
  check('  also over the title of the window', (await head(page)).title, 'Note 3')
  check('  pictures and links stand at the folder of the site', await page.evaluate(() => [document.querySelector('img').naturalWidth, document.querySelector('.bn-copy a').href]), [30, `${home()}notes`])
  await go(page, -1)
  check('  and gives it back', await head(page), plain)

  const document_ = await page.evaluate(() => {
    const e = app.exports
    const path = new TextEncoder().encode('/notes/3')
    const at = e.blood_alloc(1 << 16, 16) >>> 0
    new Uint8Array(e.memory.buffer, at, path.length).set(path)
    const len = e.check_document(at, path.length, at + 64, (1 << 16) - 64)
    return new TextDecoder().decode(new Uint8Array(e.memory.buffer, at + 64, len))
  })
  written = document_.replaceAll('https://example.com/app/', home()).replace('src="/app/start.js"', '$& data-module="module.js"')
  const bare = await browser.newContext({ javaScriptEnabled: false })
  const still = await bare.newPage()
  await still.goto(`${home()}notes/3`)
  check('a document from a server has all of it without the app', [await still.title(), await still.locator('html').getAttribute('lang'), await still.locator('link[rel=canonical]').getAttribute('href'), await still.locator('meta[name=x]').getAttribute('content'), await still.locator('.bn-copy').first().textContent()], ['Note 3', 'de', `${home()}notes/3`, 'y', '/notes/3'])
  check('  and finds its pictures and pages from a deeper address', await still.evaluate(() => [document.querySelector('img').naturalWidth, document.querySelector('.bn-copy a').href]), [30, `${home()}notes`])
  await bare.close()
  const taken = await open(browser, 'notes/3')
  await rest(taken)
  check('  and the app takes it over', [await head(taken), await taken.locator('.bn-root').count()], [{ ...note }, 1])
  written = null
  await taken.context().close()
  await page.context().close()
}

async function checkServers(browser) {
  const page = await open(browser, 'notes/7')
  const ask = async (n, ...words) => { await log(page); asked.length = 0; await act(page, ...words); return lines(page, n) }
  check('an answer has its headers and where it came from', await ask(1, 'get', 'api/moved'), ['get 200 seen yes at 6 all right'])
  check('  and its status', await ask(1, 'get', 'api/missing'), ['get 404 not here'])
  await ask(1, 'options', 'api/echo')
  check('  a request says all that it is told to', [asked[0].method, asked[0].headers['x-one'], asked[0].headers['cache-control'], asked[0].headers.cookie, asked[0].body], ['PUT', '1', 'no-cache', 'a=1', 'hi'])
  await ask(1, 'omit', 'api/echo')
  check('  and keeps its cookies back', asked[0].headers.cookie, undefined)
  check('  it may not be sent on', (await ask(1, 'options', 'api/moved')).map((l) => l.startsWith('options 0 ')), [true])
  check('text in pieces keeps its letters whole', await ask(5, 'stream', 'api/text', 'text'), ['stream 200 began ', 'stream 200 piece one ', 'stream 200 piece t', 'stream 200 piece \u00fco', 'stream 200 '])
  check('  lines', await ask(6, 'stream', 'api/lines', 'lines'), ['stream 200 began ', 'stream 200 piece a', 'stream 200 piece bc', 'stream 200 piece d', 'stream 200 piece ', 'stream 200 piece end', 'stream 200 '].slice(0, 7))
  await rest(page)
  await log(page)
  check('  events of a server', await ask(5, 'stream', 'api/events', 'events'), ['stream 200 began ', 'stream 200 piece <message > one\nmore', 'stream 200 piece <note 7> two', 'stream 200 '].join('\n').split('\n'))
  check('  bytes', (await ask(3, 'stream', 'api/seen', 'bytes')), ['stream 200 began seen yes at 6 ', 'stream 200 piece seen yes at 6 all right', 'stream 200 seen yes at 6 '])
  check('a request has a limit', await ask(1, 'limit', 'api/slow'), ['limit 0 no answer within 100 milliseconds'])
  await act(page, 'get', 'api/slow')
  await act(page, 'cancel', 'get')
  await page.waitForTimeout(150)
  check('  or is given up', await log(page), [])
  const sent = await ask(3, 'progress', 'api/large')
  check('a request tells how far it is', [sent.includes('progress 0 sent true true '), sent.includes('progress 200 got true 200000.0 '), sent.at(-1) === 'progress 200 200000 bytes'], [true, true, true])
  check('  and that it was sent on', await ask(2, 'progress-fails', 'api/moved').then((l) => l.at(-1)), 'progress 0 the server sent the request on')
  check('  a limit may be longer than a browser counts', await ask(1, 'limit', 'api/seen', '1e12'), ['limit 200 seen yes at 6 all right'])
  await ask(2, 'long name', 'api/form')
  check('a long name is cut in its address, and not for the server', [asked[0].body.includes(`filename="${'\u{1f389}\u00fc'.repeat(60)}.txt"`), asked.length], [true, 1])
  check('what went wrong is said in words', [
    ...await ask(1, 'why', 'http://localhost:1/'), ...await ask(1, 'why', 'api/missing'), ...await ask(1, 'why', 'grumble', 'page'), ...await ask(1, 'why', 'api/seen'),
  ], ['why not: the server cannot be reached, or does not allow this page to ask it', 'why not: the answer has the status 404', 'why not: just so', 'why ok all right'])
  check('  or that nobody is there', await ask(1, 'progress-fails', 'http://localhost:1/'), ['progress 0 the server cannot be reached, or does not allow this page to ask it'])
  await ask(2, 'form', 'api/form')
  const [form, file] = [asked.find((a) => a.body.includes('form-data')), asked.find((a) => !a.body.includes('form-data'))]
  check('forms and files go to a server', [/name="a"\r\n\r\n\u00fc\r\n/.test(form.body), /name="f"; filename="kept \u00fc.txt"\r\nContent-Type: text\/plain\r\n\r\nkept\r\n/.test(form.body), form.body.includes('filename="other.txt"'), file.body, file.headers['content-type']], [true, true, true, 'kept', 'text/plain'])
  check('the page answers a call', [...await ask(1, 'call', 'double', '21'), ...await ask(1, 'call', 'shout', 'hey')], ['call 200 {"twice":42}', 'call 200 HEY true'])
  check('  or fails', [...await ask(1, 'call', 'fail'), ...await ask(1, 'call', 'toString')], ['call 0 no such luck', 'call 0 the page has no function toString'])
  await ask(0, 'outlives', 'api/echo')
  await page.goto(`${home()}../other`)
  await rest(page)
  check('a request may outlive the page', asked.map((a) => a.body), ['last words'])
  await page.context().close()
}

async function checkSockets(browser) {
  const page = await open(browser, 'notes/7')
  const ask = async (n, ...words) => { await act(page, ...words); return lines(page, n) }
  check('a socket opens', await ask(1, 'connect', 'chat', 'one,two'), ['chat opened two'])
  check('  says and hears', await ask(3, 'say', 'hell\u00f6'), ['said true true true', 'chat text hell\u00f6', 'chat bytes 3'])
  check('  and closes', await ask(1, 'hang up'), ['chat closed 4001 done'])
  await ask(1, 'connect', 'chat')
  check('  with a reason as long as one may be', await ask(1, 'hang up', '\u00fc'.repeat(100)), [`chat closed 4001 ${'\u00fc'.repeat(61)}`])
  check('  after which it takes nothing', await ask(1, 'say', 'x'), ['said false false true'])
  await ask(1, 'connect', 'chat')
  check('  it tells when the connection breaks', await ask(2, 'say', 'break'), ['said true true true', 'chat closed 1006 '])
  check('  and that there is no server', await ask(1, 'connect', 'nobody'), ['chat closed 1006 '])
  await page.evaluate(() => { app.send('do', 'connect|chat'); app.send('do', 'connect|chat') })
  check('  another of the same name takes its place', await lines(page, 1), ['chat opened '])
  await rest(page)
  check('  without a word', await log(page), [])
  await page.context().close()
}

async function checkFiles(browser) {
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'services-'))
  const page = await open(browser, '', { acceptDownloads: true, keeps: profile })
  const chosen = async (what, files) => {
    const [chooser] = await Promise.all([page.waitForEvent('filechooser'), press(page, what)])
    await chooser.setFiles(files)
    return [chooser.isMultiple(), await chooser.element().getAttribute('accept'), ...await lines(page, 1)]
  }
  const file = (name, mimeType, text) => ({ name, mimeType, buffer: Buffer.from(text) })
  check('the user picks files', await chosen('pick', [file('a.txt', 'text/plain', 'gr\u00fcn'), file('b.txt', 'text/plain', 'x'.repeat(21)), file('c.txt', 'text/plain', 'third')]), [true, '.txt,.md', '2 files; a.txt text/plain 5 5 true 0x0 gr\u00fcn; b.txt text/plain 21 0 false 0x0 '])
  const canvas = await page.evaluate(() => { const c = document.createElement('canvas'); c.width = 40; c.height = 20; return c.toDataURL('image/png').split(',')[1] })
  const [, , picture] = await chosen('pick images', [{ name: 'p.png', mimeType: 'image/png', buffer: Buffer.from(canvas, 'base64') }])
  check('  and pictures, no larger than wanted', [/^1 files; p.png image\/png (\d+) \1 true 10x5$/.test(picture)], [true])
  if (isChromium) {
    // The browser forgets a press after some seconds.
    await page.waitForTimeout(5200)
    await act(page, 'pick')
    check('  but not without a press', await lines(page, 1), ['0 files'])
  }
  const [saved] = await Promise.all([page.waitForEvent('download'), act(page, 'download')])
  check('the app offers a download', [saved.suggestedFilename(), fs.readFileSync(await saved.path(), 'utf8')], ['a b.txt', 'saved'])

  const ask = async (...words) => { await act(page, ...words); return (await lines(page, 1))[0] }
  check('files that stay', [await ask('write', 'drafts/one.txt', 'first'), await ask('write', 'drafts/one.txt', '2nd'), await ask('read file', 'drafts/one.txt')], ['write 200 ', 'write 200 ', 'read 200 2nd'])
  check('  are looked at', [await ask('make', 'drafts/more/deep'), await ask('list', 'drafts'), await ask('info', '/drafts/one.txt'), await ask('list', '')], ['make 200 ', 'list more:true:0:false one.txt:false:3:true', 'info one.txt:false:3:true', 'list drafts:true:0:false'])
  check('  are moved', [await ask('move', 'drafts/one.txt', 'other/two.txt'), await ask('read file', 'drafts/one.txt'), await ask('read file', 'other/two.txt')], ['move 200 ', 'read 404 there is nothing at drafts/one.txt', 'read 200 2nd'])
  check('  and removed', [await ask('remove', 'other/two.txt'), (await ask('remove', 'drafts')).slice(0, 10), await ask('remove', 'drafts', 'whole'), await ask('list', '')], ['remove 200 ', 'remove 409', 'remove 200 ', 'list other:true:0:false'])
  await ask('write', 'large', 'x'.repeat(50))
  check('  what is wrong has a status', [await ask('read file', 'large', '10'), await ask('read file', 'other'), await ask('list', 'large'), await ask('read file', '../large'), await ask('move', 'large', 'other')].map((l) => l.split(' ').slice(0, 2).join(' ')), ['read 413', 'read 409', 'list 409', 'read 0', 'move 409'])
  check('  and words, as far as an app shows them', await ask('why', 'none', 'file'), 'why not: there is nothing at none')
  await page.evaluate(() => { for (let i = 0; i < 50; i++) app.send('do', `write|same|${i}`); app.send('do', 'read file|same') })
  check('  and all is done in order', (await lines(page, 51)).at(-1), 'read 200 49')
  await page.reload()
  await ready(page)
  check('  they are there the next time', await ask('read file', 'same'), 'read 200 49')
  // As in Safaris before 26.
  await page.evaluate(() => { delete FileSystemFileHandle.prototype.createWritable })
  check('  a browser that lets only workers write does it so', [await ask('write', 'a/b.txt', 'long before'), await ask('write', 'a/b.txt', 'by hand'), await ask('read file', 'a/b.txt'), await ask('list', 'a')], ['write 200 ', 'write 200 ', 'read 200 by hand', 'list b.txt:false:7:true'])
  check('  nothing failed', await page.evaluate(() => failures), [])
  await page.context().close()
  fs.rmSync(profile, { recursive: true, force: true })
}

async function checkClipboard(browser) {
  const page = await open(browser, '', { permissions: ['clipboard-read', 'clipboard-write'] })
  await press(page, 'copy', 'plain', '<b>bold</b>')
  check('text goes to the clipboard with its HTML', await lines(page, 1), ['copied 200 '])
  await press(page, 'paste')
  const [clip] = await lines(page, 1)
  // This WebKit lets no page read the clipboard, and this Firefox gives no pictures back: a bare page gets the same.
  if (name === 'webkit') check('  the app hears that it may not read it', clip.startsWith('clip 0 '), true)
  else check('  and comes back', [clip.startsWith('clip clip plain|'), clip.includes('<b>bold</b>')], [true, true])
  await page.locator('.bn-field').focus()
  await act(page, 'pastes', 'told')
  await page.keyboard.press('Control+v')
  const [told] = await lines(page, 1)
  check('a paste into a field is told', [told.startsWith('web.pasted clip plain|'), told.includes('<b>bold</b>'), told.endsWith('|true|0 files'), await page.locator('.bn-field').inputValue()], [true, true, true, 'plain'])
  await act(page, 'pastes', 'held')
  await page.keyboard.press('Control+v')
  await lines(page, 1)
  check('  or left to the app', await page.locator('.bn-field').inputValue(), 'plain')
  await press(page, 'copy image')
  check('a picture goes to the clipboard', await lines(page, 1), ['copied 200 '])
  await press(page, 'paste')
  const [image] = await lines(page, 1)
  if (isChromium) check('  and comes back', /^clip clip \|.*\|false\|1 files; image.png image\/png (\d+) \1 true 0x0$/.test(image), true)
  await page.locator('.bn-field').focus()
  await page.keyboard.press('Control+v')
  const [pasted] = await lines(page, 1)
  // More than the 100 bytes that the app wants, if the browser has written it anew.
  if (isChromium) check('  and into a field', /^web.pasted clip \|.*\|true\|1 files; image.png image\/png \d+ \d+ (true|false) 0x0$/.test(pasted), true)
  await act(page, 'pastes')
  await page.keyboard.press('Control+v')
  await rest(page)
  check('  nobody hears of it who does not want to', await log(page), [])
  // As a paste of the user's, with a file that no browser lets a script put into the clipboard.
  const paste = () => page.evaluate(() => {
    const data = new DataTransfer()
    data.setData('text/plain', 'words')
    data.setData('text/html', '<i>words</i>')
    data.items.add(new File(['what is in it'], 'a.txt', { type: 'text/plain' }))
    return !document.querySelector('.bn-field').dispatchEvent(new ClipboardEvent('paste', { clipboardData: data, bubbles: true, cancelable: true }))
  })
  if (isChromium) {
    await act(page, 'field pastes', 'told')
    check('a field tells what is pasted into it, and the app reads the files', [await paste(), await lines(page, 3)], [false, ['pasted words|<i>words</i>|1', 'a.txt text/plain true false', 'pasted 200 what is in it']])
    await act(page, 'field pastes', 'held')
    check('  or leaves it to the app', [await paste(), (await lines(page, 3)).length], [true, 3])
  }
  await page.context().close()
}

async function checkLeaving(browser) {
  const page = await open(browser)
  let asks = 0
  let answer = 'dismiss'
  page.on('dialog', (d) => { asks++; d[answer]() })
  const leave = async () => { await page.goto(`${home()}../other`).catch(() => {}); await rest(page) }
  const ended = () => page.evaluate(() => localStorage.getItem('native:/app/:ended'))
  // Browsers ask only for a page that the user has touched.
  await press(page, 'unsaved', 'yes')
  await leave()
  check('unsaved work keeps the page', [asks, page.url() === home(), await log(page)], [1, true, ['leave']])
  await act(page, 'unsaved', 'saves')
  await leave()
  check('  an app that has saved lets it go', [asks, page.url().endsWith('/other'), await ended()], [1, true, '1'])
  await page.goto(home())
  await ready(page)
  await press(page, 'unsaved', 'yes')
  answer = 'accept'
  await leave()
  check('  the user may leave all the same, and the app hears that it ends', [asks, page.url().endsWith('/other'), await ended()], [2, true, '2'])
  await page.goto(home())
  await ready(page)
  await press(page, 'unsaved', '')
  await leave()
  check('  without a question if there is nothing to lose', [asks, await ended()], [2, '3'])
  await page.goBack()
  await ready(page)
  check('an app that ends itself', await page.evaluate(async () => { app.send('do', 'quit'); await new Promise((done) => setTimeout(done, 50)); return [app.closed, document.title, document.querySelectorAll('.bn').length] }), [true, 'Native', 0])
  check('  is told that, too', await ended(), '4')
  await page.context().close()
}

async function checkAround(browser) {
  startData = '{"user":"Ada"}'
  const page = await open(browser, '', { timezoneId: 'Europe/Vienna', locale: 'de-AT' })
  startData = null
  check('the app starts with the data of the page', [await log(page), await page.evaluate(() => siteBase === new URL('.', location.href).href)], [['start {"user":"Ada"}'], true])
  await act(page, 'data')
  await act(page, 'env')
  const [data, env, offset] = await log(page)
  check('  and has it as long as it runs', data, '{"user":"Ada"}')
  check('it knows what surrounds it', [/^Desktop 1.0 Other (true|false) \d true (60|120)$/.test(env), offset], [true, '60 120'])
  await act(page, 'clock')
  check('  the clock of Blood goes, and knows the zone', await log(page), [`true true ${env.split(' ').at(-1) * 60}`])
  await act(page, 'offers')
  const [offers] = await log(page)
  check('  and what the browser offers', [offers.split(' ').length, offers.split(' ').slice(2, 7).join(' ')], [7, isChromium ? 'true true true true true' : offers.split(' ').slice(2, 7).join(' ')])
  if (isChromium) check('  where it offers all', offers, 'offers true true true true true true')
  await page.evaluate(() => { Object.defineProperty(document, 'hidden', { value: true, configurable: true }); document.dispatchEvent(new Event('visibilitychange')) })
  check('it hears that it is hidden', await log(page), ['background true'])
  await page.evaluate(() => { delete document.hidden; document.dispatchEvent(new Event('visibilitychange')) })
  check('  and shown', await log(page), ['background false'])
  await page.evaluate(() => { window.dispatchEvent(new PageTransitionEvent('pagehide', { persisted: true })); window.dispatchEvent(new PageTransitionEvent('pageshow', { persisted: true })) })
  check('  put aside and taken back', (await log(page)).sort(), ['background false', 'background true', 'wakes 1'])
  await page.evaluate(() => { document.dispatchEvent(new Event('freeze')); document.dispatchEvent(new Event('resume')) })
  check('  and frozen', (await log(page)).sort(), ['background false', 'background true', 'wakes 2'])
  await page.context().setOffline(true)
  await act(page, 'env')
  check('it hears that there is no network', (await log(page))[0].split(' ')[2], 'None')
  await page.context().setOffline(false)
  await act(page, 'announce')
  check('several words at once are all said', await page.evaluate(() => new Promise((done) => setTimeout(() => done(document.querySelector('.bn-said').textContent)))), 'first\nsecond')
  await act(page, 'read')
  check('a reader goes on from a text', await page.evaluate(() => document.activeElement.textContent), '/')
  await page.locator('.bn-field').focus()
  await act(page, 'read')
  await rest(page)
  check('  but takes nobody away who types', await page.evaluate(() => [document.activeElement.localName, document.querySelector('.bn-said').textContent]), ['input', '/'])
  await page.context().close()

  const phone = await open(browser, '', { hasTouch: true, isMobile: isChromium, viewport: { width: 390, height: 700 }, screen: { width: 390, height: 700 } })
  if (isChromium) {
    await act(phone, 'env')
    check('a phone is one', (await log(phone))[0].split(' ')[0], 'Phone')
  }
  await phone.context().close()
}

/** What stands in for the parts of the browser that a script cannot see. */
function standIns() {
  window.seen = []
  window.Notification = class {
    static permission = 'default'
    static async requestPermission() { Notification.permission = 'granted'; return 'granted' }
    constructor(title, { body, tag }) { seen.push(`notice ${tag} ${title} ${body}`); window.notice = this }
    close() { this.onclose?.() }
  }
  navigator.setAppBadge = async (n) => { seen.push(`badge ${n}`) }
  navigator.clearAppBadge = async () => { seen.push('no badge') }
  window.EyeDropper = class { async open() { return { sRGBHex: '#1a2b3c' } } }
  const { mediaSession } = navigator
  const set = mediaSession.setActionHandler.bind(mediaSession)
  mediaSession.setActionHandler = (name, f) => { if (f) { window.media = f; seen.push(`media ${name}`) } set(name, f) }
}

async function checkSystem(browser) {
  const page = await open(browser)
  await page.evaluate(standIns)
  await act(page, 'may notify')
  await act(page, 'may notify', 'ask')
  check('the user is asked about notifications', await lines(page, 2), ['may 200 default', 'may 200 granted'])
  await act(page, 'notify', 'n1', 'Title', 'Body')
  await page.evaluate(() => notice.onclick())
  check('  a press on one comes to the app', [await log(page), await page.evaluate(() => seen.splice(0))], [['web.notice 200 n1'], ['notice n1 Title Body']])
  await page.evaluate(() => { Notification.permission = 'denied' })
  await act(page, 'notify', 'n2', 'Title', 'Body')
  check('  or that there is none', await log(page), ['web.notice 0 n2'])
  await act(page, 'badge')
  check('a number on the icon', await page.evaluate(() => seen.slice(1)), ['badge 3', 'no badge'])
  await act(page, 'media', 'Song')
  await page.evaluate(() => media())
  check('the keys for music', [await log(page), await page.evaluate(() => [seen.at(-1), navigator.mediaSession.metadata.title, navigator.mediaSession.metadata.artist, navigator.mediaSession.playbackState])], [['web.media 200 pause'], ['media pause', 'Song', 'Ada', 'playing']])
  await act(page, 'color')
  check('a color of the screen', await lines(page, 1), ['color 200 #1a2b3c'])
  await page.evaluate(() => { EyeDropper.prototype.open = async () => { throw new DOMException('no', 'AbortError') } })
  await act(page, 'color')
  check('  or none', await lines(page, 1), ['color 0 '])
  await page.context().close()
}

/** The page that build.sh writes with `--connect`. */
async function checkPolicy(browser) {
  const page = await open(browser)
  check('the page names the servers of the app', await page.locator('meta[http-equiv]').getAttribute('content'), `connect-src 'self' blob: http://localhost:${process.env.PORT} ws://localhost:${process.env.PORT}`)
  await act(page, 'get', `http://127.0.0.1:${server.address().port}/open/`)
  const [refused] = await lines(page, 1)
  check('  and the browser refuses all others', refused.startsWith('get 0 '), true)
  await page.context().close()
}

async function main() {
  await new Promise((done) => server.listen(Number(process.env.PORT) || 0, done))
  const browser = await engine.launch()
  console.log(`${name} ${browser.version()}`)
  const parts = { history: checkHistory, stack: checkStack, head: checkHead, servers: checkServers, sockets: checkSockets, files: checkFiles, clipboard: checkClipboard, leaving: checkLeaving, around: checkAround, system: checkSystem, policy: checkPolicy }
  for (const [name, part] of Object.entries(parts)) if (!process.env.ONLY || process.env.ONLY.split(',').includes(name)) await part(browser)
  await browser.close()
  server.close()
  console.log(`${passed} passed, ${failed} failed`)
  process.exit(failed ? 1 : 0)
}
main().catch((e) => { console.error(e); process.exit(1) })
