// Drives the app of main.blood in a browser with real clicks and keys, and compares what stands on
// the page with what the core declared. Exits 1 if anything differs.
//
//     [BROWSER=firefox] [ONLY=pointer,tabs] node run.cjs DIR [PICTURES]
//
// DIR is what web/build.sh wrote. PICTURES is a folder for screenshots. Needs Playwright. BROWSER is chromium,
// firefox or webkit. What only Chromium's own protocol can do, such as input methods, is left out in the others.

const fs = require('fs')
const http = require('http')
const path = require('path')
const playwright = require('playwright')

const name = process.env.BROWSER || 'chromium'
const engine = playwright[name]
if (!engine) { console.error(`no browser ${name}`); process.exit(2) }
const isChromium = name === 'chromium'

const [dir, pictures] = process.argv.slice(2)
if (!dir) { console.error('usage: node run.cjs DIR [PICTURES]'); process.exit(2) }

const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.css': 'text/css' }
const POLICY = "default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' blob: data:; connect-src 'self' blob:; base-uri 'none'"
/** The plain page of web/, which stands in folders that serve it well or badly. */
const whole = path.join(__dirname, '..')
const server = http.createServer((q, s) => {
  if (q.url.startsWith('/echo')) {
    let body = ''
    q.on('data', (part) => { body += part }).on('end', () => s.writeHead(201).end([q.method, q.url, q.headers['x-one'], q.headers['x-two'], body].join(' ')))
    return
  }
  if (q.url === '/slow') { setTimeout(() => s.end('at last'), 100); return }
  // DejaVu's letters by another name, of which every one is as wide as the next.
  if (q.url === '/late.ttf') { setTimeout(() => s.writeHead(200, { 'content-type': 'font/ttf' }).end(fs.readFileSync(process.env.MONO_FONT || '/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf')), 200); return }
  if (q.url.startsWith('/late.svg')) {
    // After the first layout.
    setTimeout(() => s.writeHead(200, { 'content-type': 'image/svg+xml' }).end('<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20"><rect width="40" height="20" fill="#00f"/></svg>'), 200)
    return
  }
  const [, folder, rest] = /^\/(strict|slow-app|no-app|old)\/(.*)$/.exec(q.url) ?? []
  if (folder) {
    if (rest === 'app.wasm' && folder === 'no-app') { s.writeHead(404).end(); return }
    const file = rest === 'app.wasm' ? path.join(dir, rest) : path.join(whole, rest || 'index.html')
    // As an older browser would see a word it does not know.
    const body = folder === 'old' && rest === 'js/native.js' ? 'let of = 1 ??= 2' : rest === 'start.js' ? String(fs.readFileSync(file)).replace("'app.wasm', root", "'app.wasm', root, { imports: { own_half() {}, own_shout() {} } }") : fs.existsSync(file) ? fs.readFileSync(file) : null
    if (body === null) { s.writeHead(404).end(); return }
    const send = () => s.writeHead(200, { 'content-type': TYPES[path.extname(file)], 'content-security-policy': POLICY }).end(body)
    if (rest === 'app.wasm' && folder === 'slow-app') setTimeout(send, 1500)
    else send()
    return
  }
  const file = path.join(dir, q.url === '/' ? 'index.html' : path.normalize(decodeURIComponent(q.url.split('?')[0])))
  if (!fs.existsSync(file)) { s.writeHead(404).end(); return }
  s.writeHead(200, { 'content-type': TYPES[path.extname(file)] ?? 'application/octet-stream' }).end(fs.readFileSync(file))
})

let failed = 0
let passed = 0
function check(name, got, want) {
  const [a, b] = [got, want].map((x) => (typeof x === 'string' ? x : JSON.stringify(x)))
  if (a === b) { passed++; console.log(`ok    ${name}`) } else { failed++; console.log(`FAIL  ${name}\n  got  ${a}\n  want ${b}`) }
}

/** Helpers inside the page. */
function helpers() {
  const e = app.exports
  const text = (name) => {
    let size = 1 << 16
    for (;;) {
      const at = e.blood_alloc(size, 16) >>> 0
      const len = e[name](app.handle, at, size) >>> 0
      const out = len <= size ? new TextDecoder().decode(new Uint8Array(e.memory.buffer, at, len)) : null
      e.blood_free(at, size)
      if (out !== null) return out
      size = len
    }
  }
  window.html = () => text('check_html')
  // The kinds of the events but those that tell the surroundings, and the last one of each.
  window.posted = []
  window.last = {}
  const post = app.post.bind(app)
  app.post = (event, done) => {
    if (event.kind !== 19 && event.kind !== 20 && event.kind !== 28) { posted.push(event.kind); last[event.kind] = event }
    post(event, done)
  }
  window.sizes = new Map()
  const measure = app.measurer.text.bind(app.measurer)
  app.measurer.text = (t, room) => {
    const size = measure(t, room)
    const key = t.spans.map((s) => s.text).join('')
    sizes.set(key, [...(sizes.get(key) ?? []), [room, size.h]])
    return size
  }
  window.state = () => {
    const s = { log: [] }
    for (const line of text('check_state').trim().split('\n')) {
      const at = line.indexOf(' ')
      if (line.startsWith('log ')) s.log.push(line.slice(4))
      else s[line.slice(0, at)] = line.slice(at + 1)
    }
    e.check_clear(app.handle)
    return s
  }
  window.id = (p) => {
    const bytes = new TextEncoder().encode(p)
    const at = e.blood_alloc(bytes.length, 16) >>> 0
    new Uint8Array(e.memory.buffer, at, bytes.length).set(bytes)
    const id = BigInt.asUintN(64, e.check_id(at, bytes.length))
    e.blood_free(at, bytes.length)
    return id
  }
  window.view = (p) => app.views.find(id(p))
  /** Whatever stands elsewhere than the core put it, and how many views there are. */
  window.differences = () => {
    const out = []
    const lines = text('check_nodes').trim().split('\n').filter(Boolean)
    const kinds = ['view', 'text', 'image', 'scroll', 'input', 'canvas', 'control']
    const stage = app.views.stage.getBoundingClientRect()
    if (lines.length !== app.views.byId.size) out.push(`${app.views.byId.size} views for ${lines.length} nodes`)
    if (document.querySelectorAll('.bn').length !== lines.length) out.push(`${document.querySelectorAll('.bn').length} elements for ${lines.length} nodes`)
    for (const line of lines) {
      const [key, parent, kind, ...place] = line.split(' ')
      const v = app.views.find(BigInt(key))
      if (!v) { out.push(`no view ${line}`); continue }
      if (kinds[v.kind] !== kind) out.push(`${line} is a ${kinds[v.kind]}`)
      if (v.outer.parentElement !== (parent === '0' ? app.views.stage : app.views.find(BigInt(parent))?.holder)) out.push(`${line} is in another view`)
      const r = v.el.getBoundingClientRect()
      const got = [r.left - stage.left, r.top - stage.top, r.width, r.height]
      const want = place.map(Number)
      if (got.some((x, i) => Math.abs(x - want[i]) > 0.51)) out.push(`${line} stands at ${got}`)
      // Text needs no more lines than when the core asked for its size. Frames stand on whole
      // pixels, so there can be up to one more pixel of room and a line less.
      if (v.kind === 1 && v.inside.textContent.trim()) {
        const { height } = v.inside.firstChild.getBoundingClientRect()
        const asked = sizes.get(v.inside.textContent) ?? []
        const fits = ([room, h]) => Math.abs(h - height) < 0.51 || (height < h && Math.abs(room - v.inside.offsetWidth) <= 1)
        if (!asked.some(fits)) out.push(`${line} is ${height} high, not ${JSON.stringify(asked)}: ${v.inside.textContent}`)
      }
    }
    return { out, count: lines.length }
  }
  window.trees = (from, to) => {
    let views = 0
    posted.length = 0
    for (let seed = from; seed < to; seed++) {
      e.check_show(app.handle, BigInt(seed))
      app.tellEnv()
      const d = differences()
      if (d.out.length) return { wrong: `tree ${seed}: ${d.out.slice(0, 5).join('; ')}`, views }
      views += d.count
    }
    return { wrong: '', views }
  }
}

async function open(browser, options = {}) {
  // Only Chromium has these permissions. The others ask, or let a page read what it wrote itself.
  const { permissions, ...rest } = options
  const context = await browser.newContext({ viewport: { width: 700, height: 640 }, ...rest, ...(isChromium && permissions ? { permissions } : {}) })
  const page = await context.newPage()
  page.on('pageerror', (e) => { failed++; console.log(`FAIL  error on the page: ${e.stack}`) })
  await page.goto(`http://localhost:${server.address().port}/`)
  await page.waitForFunction(() => window.app?.exports)
  await page.evaluate(helpers)
  await page.evaluate((text) => { window.helperText = text }, String(helpers))
  return page
}

const wait = (page) => page.evaluate(() => new Promise((done) => requestAnimationFrame(() => requestAnimationFrame(done))))

async function checkTrees(browser) {
  // The page of a real screen this dense rounds other than the emulated one, whose lines are never thinner than a point.
  const [dense, denser] = isChromium ? await Promise.all([1.25, 1.75].map((x) => engine.launch({ args: [`--force-device-scale-factor=${x}`] }))) : [null, null]
  for (const [name, options, prepare, on = browser, from = 1] of [
    ['at one pixel a point', {}],
    ['at two pixels a point', { deviceScaleFactor: 2 }],
    ['at one and a quarter', { viewport: null, deviceScaleFactor: undefined }, null, dense],
    ['at one and a half', { deviceScaleFactor: 1.5 }, null, browser, 1101],
    ['at three quarters more', { viewport: null, deviceScaleFactor: undefined }, null, denser],
    ['from right to left', {}, () => { document.documentElement.dir = 'rtl' }],
  ]) {
    if (!on) continue
    const page = await open(on, options)
    if (prepare) await page.evaluate(prepare)
    const { wrong, views } = await page.evaluate((from) => trees(from, from + 400), from)
    check(`400 random trees ${name}, ${views} views in all, stand where the core put them`, wrong, '')
    await wait(page)
    check('  updates made by the app are not events', await page.evaluate(() => posted), [])
    check('  and nothing failed', await page.evaluate(() => failures), [])
    await page.context().close()
  }
  await dense?.close()
  await denser?.close()
}

const state = (page) => page.evaluate(() => state())
const log = async (page) => (await state(page)).log
/** The place of the view at `p` on the page. */
const box = (page, p) => page.evaluate((p) => { const r = view(p).el.getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height } }, p)
const center = async (page, p) => { const b = await box(page, p); return [b.x + b.w / 2, b.y + b.h / 2] }
const click = async (page, p, options) => page.mouse.click(...(await center(page, p)), options)
/** Text and cursor of the field at `p`. */
const field = (page, p) => page.evaluate((p) => { const f = view(p).field; return `${f.value}|${f.selectionStart}` }, p)

/** The page of the check app with what came with the third version of the core. */
async function openCore(browser, options = {}) {
  const page = await open(browser, options)
  await page.evaluate(() => { app.exports.check_core(app.handle); app.tellEnv() })
  await wait(page)
  return page
}

/** The name of what has the focus: a key of a view, the text of a link, or where else it is. */
const focusName = (page) => page.evaluate(() => {
  const el = app.views.focused()
  if (el.closest('.bn-copy')) return `link ${el.textContent}`
  const v = app.views.of(el)
  return v ? el.getAttribute('aria-label') || el.placeholder || el.textContent : el.id || el.localName
})

/** Views that draw their text themselves get what is typed, composed and pasted. */
async function checkTyping(browser) {
  const page = await openCore(browser, { permissions: ['clipboard-read', 'clipboard-write'] })
  await click(page, 'page/editor')
  const typing = () => page.evaluate(() => { const { el } = view('page/editor').typing; return [app.views.focused() === el, el.value.length, el.getBoundingClientRect().x - view('page/editor').el.getBoundingClientRect().x] })
  check('a view that draws its text gets a field for typing', [await typing(), await log(page)], [[true, 2, 5], ['editor focus true false']])
  await page.keyboard.type('h\u00e9y !')
  check('  what is typed arrives as text and not as keys', [(await state(page)).typed, await log(page)], ['h\u00e9y !', []])
  check('  the field stays empty and goes along with the caret', await typing(), [true, 2, 5 + 6 * 7])
  await page.keyboard.press('Backspace')
  await page.keyboard.press('Enter')
  await page.keyboard.press('Control+b')
  const s = await state(page)
  check('  other keys are keys, with their place', [s.typed, s.log.filter((l) => !l.includes('Control')).map((l) => l.replace('|b|', '||'))], ['h\u00e9y ', ['key Enter||Enter||0', 'key b||KeyB||2']])
  await page.evaluate(() => {
    const { el } = view('page/editor').typing
    const edit = (inputType, data = null) => el.dispatchEvent(new InputEvent('beforeinput', { inputType, data, bubbles: true, cancelable: true }))
    // As a keyboard on screen does it, without any key.
    app.input.lastKey = null
    edit('deleteContentBackward')
    edit('insertText', 'yo')
    edit('insertLineBreak')
    // One that cannot be stopped.
    el.value = '\u00a0ok\u00a0'
    el.dispatchEvent(new InputEvent('input', { inputType: 'insertText' }))
  })
  const t = await state(page)
  check('  so are the edits of a keyboard on screen', [t.typed, t.log, await typing()], ['h\u00e9yyook', ['key Enter||||0'], [true, 2, 5 + 8 * 7]])

  check('  words and lines are deleted as the system does it', await page.evaluate(() => {
    const { el } = view('page/editor').typing
    const was = app.env.apple
    const struck = []
    const { strike } = app.input
    app.input.strike = (v, key, mods) => { struck.push(`${key} ${mods}`) }
    for (const apple of [true, false]) {
      app.env.apple = apple
      for (const inputType of ['deleteWordBackward', 'deleteSoftLineBackward', 'deleteWordForward']) el.dispatchEvent(new InputEvent('beforeinput', { inputType, bubbles: true, cancelable: true }))
    }
    app.env.apple = was
    app.input.strike = strike
    return struck
  }), ['Backspace 4', 'Backspace 8', 'Delete 4', 'Backspace 2', 'Backspace 3', 'Delete 2'])

  if (isChromium) {
    const cdp = await page.context().newCDPSession(page)
    await cdp.send('Input.imeSetComposition', { text: 'k', selectionStart: 1, selectionEnd: 1 })
    await cdp.send('Input.imeSetComposition', { text: '\u304b\u306a', selectionStart: 1, selectionEnd: 2 })
    check('  an input method shows what it puts together, with its part in bytes', await log(page), ['compose k 1 1', 'compose \u304b\u306a 3 6'])
    await cdp.send('Input.insertText', { text: '\u4eee\u540d' })
    const u = await state(page)
    check('  and then the text comes', [u.typed, u.log, await typing()], ['h\u00e9yyook\u4eee\u540d', ['compose \u4eee\u540d 6 6', 'compose  0 0'], [true, 2, 5 + 14 * 7]])
    await cdp.send('Input.imeSetComposition', { text: 'x', selectionStart: 1, selectionEnd: 1 })
    await cdp.send('Input.imeSetComposition', { text: '', selectionStart: 0, selectionEnd: 0 })
    check('  or not', [(await state(page)).typed, await typing()], ['h\u00e9yyook\u4eee\u540d', [true, 2, 5 + 14 * 7]])
  }
  await log(page)
  // Writes to the clipboard as every browser allows it.
  const copy = (text) => page.evaluate((text) => app.copy(text), text)
  await copy('pasted \u00fc')
  await page.waitForTimeout(100)
  await page.keyboard.press('Control+v')
  await page.waitForTimeout(300)
  check('  a paste that the app asks for', (await log(page)).filter((l) => l.startsWith('paste')), ['paste pasted \u00fc'])
  await page.keyboard.press('Tab')
  check('  Tab leaves it', [await focusName(page), await log(page)], ['A', ['editor focus false false']])
  await page.keyboard.press('Shift+Tab')
  check('  the ring is around the view', [await log(page), await page.evaluate(() => getComputedStyle(view('page/editor').typing.el).outlineStyle)], [['editor focus true true'], 'none'])
  await page.context().close()
}

/** Tab goes in the order the app declared, by the links in texts, and in and out of the app. */
async function checkTabs(browser) {
  const page = await openCore(browser)
  await page.evaluate(() => {
    const before = document.createElement('button')
    before.id = 'before'
    before.textContent = 'before'
    document.body.prepend(before)
  })
  const go = async (key, n) => { const out = []; for (let i = 0; i < n; i++) { await page.keyboard.press(key); out.push(await focusName(page)) } return out }
  await page.focus('#before')
  const order = ['Editor', 'A', 'B', 'link one', 'link two', 'C', 'Choose']
  check('Tab comes in at the start, goes as declared, stops at links and goes on behind the app', await go('Tab', 8), [...order, 'beside'])
  check('  and back again', await go('Shift+Tab', 8), [...order.reverse(), 'before'])
  await page.focus('#beside')
  await go('Shift+Tab', 1)
  await page.keyboard.press('Enter')
  await wait(page)
  check('a dialog takes it', [await focusName(page), (await state(page)).front], ['X', 'true'])
  check('  and keeps it', await go('Tab', 2), ['X', 'X'])
  const behind = () => page.evaluate(() => [...app.views.stage.children].map((el) => el.inert))
  check('  what is behind it is out of reach', [await behind(), await page.evaluate(() => { view('page/order/a').el.focus(); return app.views.of(app.views.focused()).id === id('page/order/a') })], [[true, false], false])
  await page.keyboard.press('Escape')
  await wait(page)
  check('  until it closes', [await behind(), await focusName(page)], [[false], 'Choose'])
  check('  nobody hears of any other key', await page.evaluate(() => failures), [])
  await page.context().close()
}

/** Keys on other keyboards, and the areas that keys and the wheel scroll. */
async function checkKeys(browser) {
  const page = await openCore(browser)
  await page.mouse.click(300, 500)
  const press = (init) => page.evaluate((init) => {
    const e = new KeyboardEvent('keydown', { bubbles: true, cancelable: true, ...init })
    document.body.dispatchEvent(e)
    return e.defaultPrevented
  }, init)
  check('a shortcut on a Russian keyboard', [await press({ key: '\u044f', code: 'KeyZ', ctrlKey: true }), await log(page)], [true, ['undo']])
  await press({ key: 'z', code: 'KeyY' })
  check('  on a German one', [await press({ key: 'z', code: 'KeyY', ctrlKey: true }), await log(page)], [true, ['undo']])
  check('  another key with it is left to the browser', [await press({ key: 'y', code: 'KeyZ', ctrlKey: true }), await log(page)], [false, []])
  await page.evaluate(() => app.input.bases.delete('KeyZ'))
  check('  a key that waits for its letter alone does not wait with Ctrl', [await press({ key: 'Dead', code: 'KeyZ', ctrlKey: true }), await press({ key: 'Dead', code: 'KeyZ' }), await log(page)], [true, false, ['undo']])
  await page.keyboard.down('ShiftLeft')
  await page.keyboard.up('ShiftLeft')
  check('  held keys say which side they are on', await page.evaluate(() => last[6].text.split('\x1f')[2]), 'ShiftLeft')

  const at = () => page.evaluate(() => [Math.round(view('page').scroller.scrollTop), Math.round(view('page/side').scroller.scrollLeft)])
  const settled = async () => { let was = ''; for (;;) { await page.waitForTimeout(120); const now = String(await at()); if (now === was) return at(); was = now } }
  const scrolled = async (key) => { await page.keyboard.press(key); return settled() }
  check('keys scroll the area under the mouse while nothing has the focus', [await scrolled('ArrowDown'), await scrolled('End'), await scrolled('Home')], [[40, 0], [613, 0], [0, 0]])
  const [x, y] = await center(page, 'page/side')
  await page.mouse.move(x, y)
  check('  the innermost that goes that way', [await scrolled('ArrowRight'), await scrolled('PageDown')], [[0, 40], [504, 40]])
  await scrolled('Home')
  await page.focus('#beside')
  await page.keyboard.press('ArrowDown')
  check('  but not those of the page around', await settled(), [0, 40])
  await page.evaluate(() => { view('page').scroller.scrollTop = 1e6 })
  await settled()
  const [sx, sy] = await center(page, 'page/tail')
  await page.mouse.move(sx, Math.min(sy, 500))
  await page.evaluate(() => { view('page').scroller.scrollTop = 0; view('page/side').scroller.scrollLeft = 0 })
  await settled()
  // A list that goes sideways in a page that cannot go up any more turns by the wheel.
  await page.mouse.move(x, y)
  await page.mouse.wheel(0, 100)
  const down = await settled()
  await page.evaluate(() => { const { scroller, axes } = view('page'); scroller.scrollTop = 0; scroller.style.overflowY = 'hidden'; axes.y = false })
  await page.waitForTimeout(250)
  await page.mouse.wheel(0, 100)
  await page.mouse.wheel(0, 100)
  const turned = await settled()
  check('the wheel moves the page, and a sideways list where nothing goes down', [down[0], down[1], turned[1]], [100, 0, 200])
  await page.context().close()
}

/** Text is selected over several views, as on every page. */
async function checkSelection(browser) {
  const page = await openCore(browser, { permissions: ['clipboard-read', 'clipboard-write'] })
  const start = await box(page, 'page/title')
  const end = await box(page, 'page/below')
  const drag = async (from, to) => { await page.mouse.move(...from); await page.mouse.down(); await page.mouse.move(...to, { steps: 4 }); await page.mouse.up(); await wait(page) }
  const text = () => page.evaluate(() => app.page.selection()?.[0] ?? '')
  const nav = await box(page, 'page/nav')
  await drag([nav.x + 1, nav.y + 5], [end.x + 200, end.y + 10])
  check('text is selected across lines and copied line by line', await text(), 'Navigation\nleft right\nbelow')
  check('  the app hears of it once it asked', (await log(page)).at(-1).replace(/ \d+$/, ''), 'selected Navigation/left right/below 4')
  await page.keyboard.press('Control+c')
  check('  as the clipboard has it', await clipboard(page), 'Navigation\nleft right\nbelow')
  // The clipboard may have been read beside the app.
  await page.mouse.click(start.x + 400, start.y + 500)
  await page.keyboard.press('Control+a')
  await wait(page)
  const all = await text()
  check('Ctrl+A takes all text of the app, but not what is on buttons', [all.split('\n').slice(0, 2), all.includes('Item 19'), /\bA\b/.test(all), all.endsWith('In it')], [['Core', 'one and two'], true, false, true])
  await page.mouse.click(start.x + 400, start.y + 500)
  await wait(page)
  check('  a press takes it away', (await log(page)).filter((l) => l.startsWith('selected')).at(-1), 'selected nothing')
  await page.keyboard.press('Control+a')
  await page.keyboard.press('Escape')
  check('  so does Escape', await text(), '')
  const a = await center(page, 'page/order/a')
  await drag(a, [a[0] + 60, a[1]])
  check('  a button cannot be selected', await text(), '')
  await page.context().close()
}

/** The parts of the page as HTML and ARIA have them. */
async function checkParts(browser) {
  const page = await openCore(browser)
  const tags = () => page.evaluate(() => ['page/title', 'page/side/item-0', 'page/nav', 'page/below', 'page/order/a/t'].map((p) => view(p).el.localName))
  check('parts of the page are the elements HTML has for them', await tags(), ['h1', 'li', 'nav', 'p', 'div'])
  const said = (p) => page.evaluate((p) => Object.fromEntries([...view(p).target.attributes].filter((a) => a.name.startsWith('aria') || a.name === 'role').map((a) => [a.name, a.value])), p)
  const below = await page.evaluate(() => view('page/below').el.id)
  check('  a number with its ends and its name', await said('page/bar'), {
    role: 'meter', 'aria-label': 'Fuel', 'aria-valuetext': 'half', 'aria-valuenow': '5', 'aria-valuemin': '0', 'aria-valuemax': '10', 'aria-busy': 'true', 'aria-describedby': below,
  })
  check('  a field that has to be filled in', await said('page/editor'), { 'aria-multiline': 'true', 'aria-label': 'Editor', 'aria-required': 'true' })
  check('  one of many', await said('page/side/item-3'), { role: 'listitem', 'aria-posinset': '4', 'aria-setsize': '40' })
  await click(page, 'page/opener')
  await wait(page)
  const list = await page.evaluate(() => { const v = app.views.overlays()[0]; return [v.el.id, v.el.getAttribute('aria-activedescendant'), [...v.children][0].el.id] })
  check('  what is open, and what in it is active', [await said('page/opener'), list[1] === list[2] && !!list[0]], [{ role: 'button', 'aria-label': 'Choose', 'aria-expanded': 'true', 'aria-haspopup': 'listbox', 'aria-controls': list[0] }, true])
  check('  a view that went and came back can still be named', await page.evaluate(() => {
    const { views } = app
    const v = view('page/below')
    const { el } = v
    const name = el.id
    const out = new DataView(new ArrayBuffer(40))
    out.setUint32(0, 4, true); out.setUint8(4, 1); out.setUint32(5, 30, true); out.setBigUint64(9, v.id, true); out.setBigUint64(17, v.parent.id, true)
    views.remove(v)
    views.apply(out.buffer, 0, 40)
    return view('page/below').el.id === name && view('page/below').el !== el
  }), true)
  check('  a heading can change its level', (await tags())[0], 'h3')
  check('  what is read as one, with the rest of what is said', [await said('page/whole'), await page.evaluate(() => [view('page/whole').el.dataset.testid, view('page/whole/t').el.getAttribute('aria-hidden')])], [
    { role: 'group', 'aria-label': 'All of it', 'aria-description': 'More', 'aria-live': 'polite', 'aria-haspopup': 'menu', 'aria-current': 'page' }, ['whole', 'true']])
  await page.context().close()
}

/** A page written from right to left is mirrored. */
async function checkMirror(browser) {
  const page = await openCore(browser)
  const places = () => page.evaluate(() => ['page/order/a', 'page/order/b', 'page/line/l', 'page/editor'].map((p) => { const r = view(p).el.getBoundingClientRect(), s = app.views.stage.getBoundingClientRect(); return [Math.round(r.left - s.left), Math.round(s.right - r.right)] }))
  const ltr = await places()
  await page.evaluate(() => { document.documentElement.dir = 'rtl'; app.tellEnv() })
  await wait(page)
  check('rows, text and boxes are mirrored', await places(), ltr.map(([l, r]) => [r, l]))
  check('  where the core put them', await page.evaluate(() => differences().out), [])
  // A sideways list starts at its right end.
  check('  a sideways list starts at the right', await page.evaluate(() => { const s = view('page/side').scroller; return [s.scrollLeft, view('page/side/item-0').el.getBoundingClientRect().right === s.getBoundingClientRect().right] }), [968, true])
  if (pictures) await page.screenshot({ path: path.join(pictures, 'mirrored.png') })
  await page.evaluate(() => { document.documentElement.dir = 'ltr' })
  await wait(page)
  check('  and back, without being told', await places(), ltr)
  await page.context().close()
  const other = await open(browser)
  await other.evaluate(() => { document.documentElement.dir = 'rtl'; app.tellEnv() })
  await click(other, 'page/fields/name')
  await other.keyboard.type('abc')
  check('  a field starts at its right, whatever is written in it', await other.evaluate(() => { const cs = getComputedStyle(view('page/fields/name').field); return [cs.textAlign, cs.direction] }), ['right', 'ltr'])
  await other.context().close()
}

/** What surrounds the app, what it says and shows, and its own zoom. */
async function checkAround(browser) {
  const page = await openCore(browser, { timezoneId: 'Europe/Vienna' })
  await page.keyboard.press('?')
  check('the app knows what is around it', await log(page), ['true Europe/Vienna true true false true'])
  await page.keyboard.press('y')
  check('  it can have a screen reader say something', await page.evaluate(() => [...document.querySelectorAll('.bn-said')].map((e) => [e.getAttribute('aria-live'), e.textContent])), [['polite', 'Said'], ['assertive', 'Now']])
  check('  and be dark', await page.evaluate(() => getComputedStyle(app.root).colorScheme), 'dark')
  const size = () => page.evaluate(() => ['page/editor', 'page/title', 'page/side/item-0'].map((p) => view(p).el).map((e) => [e.offsetWidth, e.offsetHeight, e.offsetLeft]))
  const before = await size()
  await page.keyboard.press('+')
  await wait(page)
  const after = await size()
  check('  zoomed, everything is twice as large', [after[0], after[2], after[1][1] - 2 * before[1][1] <= 1], [before[0].map((x) => 2 * x), before[2].map((x) => 2 * x), true])
  await click(page, 'page/editor')
  await page.keyboard.type('ab')
  check('  and where it types is, too', await page.evaluate(() => { const v = view('page/editor'); return v.typing.el.getBoundingClientRect().x - v.el.getBoundingClientRect().x }), 38)
  await page.context().close()
}

/** A language that the app sets for itself, on a page that has another. */
async function checkLanguage(browser) {
  const page = await openCore(browser)
  const seen = () => page.evaluate(() => {
    const { left, width } = app.root.getBoundingClientRect(), a = view('page/order/a').el.getBoundingClientRect(), title = view('page/title').el
    return [app.root.getAttribute('lang'), getComputedStyle(app.root).direction, a.left > left + width / 2, getComputedStyle(title.querySelector('*') ?? title).textAlign.replace('start', 'left'), document.documentElement.dir]
  })
  const before = await seen()
  check('an app without a language of its own leaves that of the page', before.slice(0, 3), [null, 'ltr', false])
  await page.keyboard.press('p')
  await wait(page)
  const after = await seen()
  check('one that sets a language has it for its texts, and their direction', [after[0], after[1], after[2], after[4]], ['fa', 'rtl', true, before[4]])
  check('  where the core put them', await page.evaluate(() => differences().out), [])
  if (pictures) await page.screenshot({ path: path.join(pictures, 'language.png') })
  await page.keyboard.press('Shift+P')
  await wait(page)
  check('  and gives it back', await seen(), before)
  await page.context().close()
}

/** Functions of the page's own, messages in both directions, and pictures that report. */
async function checkOwn(browser) {
  const page = await openCore(browser)
  await page.keyboard.press('o')
  check('the app calls functions the page brings along', [await log(page), await page.evaluate(() => told)], [['own 45 QUIET'], ['answer from the app 12']])
  await page.evaluate(() => app.send('knock', 'who'))
  check('  a message reaches the views, too', (await log(page)).sort(), ['knock 0 who', 'post who'])
  check('  random numbers are the browser\'s', await page.evaluate(() => {
    const at = app.exports.blood_alloc(32, 1)
    app.bytesAt(at, 32).fill(0)
    const answers = [app.imports.getentropy(at, 32), app.imports.getentropy(at, 257)]
    return [answers, app.bytesAt(at, 32).some((b) => b !== 0)]
  }), [[0, -1], true])
  check('  names of the host are taken', await page.evaluate(async () => {
    const { run } = await import('./js/native.js')
    const el = document.body.appendChild(document.createElement('div'))
    return run('app.wasm', el, { imports: { bn_apply() {} }, notices: false }).catch((e) => e.message)
  }), 'native: imports may not be named bn_apply, as names from bn_ on are taken')
  await page.evaluate(() => { window.old = true })
  await page.keyboard.press('r')
  await page.waitForFunction(() => !window.old && window.app?.exports)
  check('an app can start again', await page.evaluate(() => app.closed), undefined)
  await page.context().close()
  const other = await open(browser)
  await other.evaluate(() => { app.exports.check_pictures(app.handle); app.tellEnv() })
  await other.waitForTimeout(500)
  check('pictures say when they are there, or cannot be', (await log(other)).sort(), ['broken false', 'shown true'])
  await other.context().close()
}

/** The page that web/build.sh writes for an app that fills the window, under the strictest policy it can have. */
async function checkWhole(browser) {
  const context = await browser.newContext({ viewport: { width: 700, height: 640 } })
  const page = await context.newPage()
  const wrong = []
  page.on('console', (m) => { if (m.type() === 'error') wrong.push(m.text()) })
  await page.addInitScript(() => { window.refused = []; addEventListener('securitypolicyviolation', (e) => refused.push(`${e.violatedDirective} ${e.sourceFile}:${e.lineNumber}`)) })
  const go = (name) => page.goto(`http://localhost:${server.address().port}/${name}/`)
  await go('strict')
  await page.waitForSelector('.bn-button')
  check('the page works under a strict content policy', [await page.evaluate(() => refused), wrong], [[], []])
  check('  it stands still', await page.evaluate(() => [getComputedStyle(document.documentElement).overscrollBehaviorY ?? 'none', getComputedStyle(document.querySelector('.bn-root')).touchAction, getComputedStyle(document.querySelector('.bn-scroller')).touchAction]), ['none', 'none', 'pan-x pan-y'])
  check('  and leaves room for what a phone has around it, without zooming in on fields', await page.evaluate(() => document.querySelector('meta[name=viewport]').content), 'width=device-width, initial-scale=1, maximum-scale=1, viewport-fit=cover')
  check('  nor does it zoom by a pinch in Safari', await page.evaluate(() => { const e = new Event('gesturestart', { bubbles: true, cancelable: true }); document.querySelector('.bn-stage').dispatchEvent(e); return e.defaultPrevented }), true)
  check('  and does not zoom by the wheel', await page.evaluate(() => { const e = new WheelEvent('wheel', { deltaY: 9, ctrlKey: true, bubbles: true, cancelable: true }); document.querySelector('.bn-stage').dispatchEvent(e); return e.defaultPrevented }), true)
  if (pictures) await page.screenshot({ path: path.join(pictures, 'whole.png') })
  wrong.length = 0
  await go('slow-app')
  await page.waitForSelector('[role=progressbar][aria-label=Loading]')
  await page.waitForTimeout(700)
  if (pictures) await page.screenshot({ path: path.join(pictures, 'loading.png') })
  check('a sign while the app loads', await page.evaluate(() => getComputedStyle(document.querySelector('.bn-loading')).opacity), '1')
  await page.waitForSelector('.bn-button')
  check('  goes when it is there', await page.locator('.bn-notice').count(), 0)
  await go('no-app')
  const alert = page.getByRole('alert')
  await alert.waitFor()
  check('a message when there is no app', (await alert.innerText()).split(/\n+/).map((l) => l.replace(/^http.*app/, 'app')), ['This app could not start.', 'app.wasm: 404 Not Found', 'Reload'])
  if (pictures) await page.screenshot({ path: path.join(pictures, 'failed.png') })
  await go('old')
  await alert.waitFor()
  check('  or in a browser that cannot read the scripts', (await alert.innerText()).startsWith('This app could not be loaded. It needs Safari'), true)
  // One that reads them, but has not all they use.
  await page.addInitScript(() => { if (location.pathname === '/strict/') window.CSSStyleSheet = class { constructor() { throw new TypeError('Illegal constructor') } } })
  await go('strict')
  await alert.waitFor()
  check('  or in one that lacks something', (await alert.innerText()).includes('This browser is too old. The app needs Safari 16.4'), true)
  await context.close()
}

/** What is in the clipboard. Where a page may not read it, a field beside the app has to paste it. */
async function clipboard(page) {
  if (isChromium) return page.evaluate(() => navigator.clipboard.readText())
  await page.evaluate(() => { const area = document.body.appendChild(document.createElement('textarea')); area.id = 'pasted'; area.focus() })
  await page.keyboard.press('Control+v')
  await page.waitForTimeout(100)
  return page.evaluate(() => { const area = document.getElementById('pasted'); area.remove(); return area.value })
}

async function checkControls(browser) {
  const page = await open(browser, { permissions: ['clipboard-read', 'clipboard-write'] })
  await click(page, 'page/top/press')
  await click(page, 'page/top/press')
  check('a button is pressed twice', (await state(page)).presses, '2')
  await click(page, 'page/top/press')
  check('  and not while it is disabled', (await state(page)).presses, '2')
  check('  it shows both', await page.evaluate(() => { const b = view('page/top/press').control.el; return [b.textContent, b.disabled] }), ['Press 2', true])
  await click(page, 'page/top/tick')
  check('a checkbox is ticked with its label', [(await state(page)).ticked, await page.getByRole('checkbox', { name: 'Tick' }).isChecked()], ['true', true])
  await page.keyboard.press('Space')
  check('  and cleared with the space bar', (await state(page)).ticked, 'false')
  await click(page, 'page/top/switch')
  check('a switch that the app does not turn', [await log(page), await page.getByRole('switch', { name: 'Switch' }).isChecked()], [['switch true'], false])
  await click(page, 'page/top/level')
  check('a slider goes to where it is pressed', (await state(page)).level, '50')
  await page.keyboard.press('ArrowRight')
  await page.keyboard.press('PageUp')
  check('  and moves by keys', [(await state(page)).level, await page.getByRole('slider').inputValue()], ['61', '61'])
  await page.keyboard.press('Home')
  check('  to its start', (await state(page)).level, '0')

  await click(page, 'page/fields/name')
  await page.keyboard.type('h\u00e9y')
  check('a field takes text', [(await state(page)).name, await field(page, 'page/fields/name')], ['h\u00e9y', 'h\u00e9y|3'])
  await page.keyboard.type('!!')
  check('  and shows the text of the app when that refuses more', [(await state(page)).name, await field(page, 'page/fields/name')], ['h\u00e9y', 'h\u00e9y|3'])
  await page.keyboard.press('ArrowLeft')
  await page.keyboard.type('z')
  check('  with the cursor where it was', await field(page, 'page/fields/name'), 'h\u00e9y|2')
  await page.keyboard.press('Enter')
  check('  Enter submits it', await log(page), ['submit'])
  await page.keyboard.press('ArrowDown')
  await page.keyboard.press('Control+s')
  await page.keyboard.press('Control+a')
  await page.keyboard.press('x')
  check('  what a line of text has no use for goes to the app', await log(page), ['arrow down', 'save'])

  const kept = await page.evaluate(() => ['s', 'd', 's'].map((key) => {
    const e = new KeyboardEvent('keydown', { key, ctrlKey: true, bubbles: true, cancelable: true })
    app.views.focused().dispatchEvent(e)
    return e.defaultPrevented
  }))
  check('  and the browser gets the keys that the app leaves', [kept, await log(page)], [[true, false, true], ['save', 'save']])

  await click(page, 'page/fields/code')
  await page.keyboard.type('abcdefg')
  check('a field with a limit takes as much as fits', [(await state(page)).code, await field(page, 'page/fields/code')], ['abcde', 'abcde|5'])
  await page.evaluate(async () => { view('page/fields/code').field.setSelectionRange(1, 3); await navigator.clipboard.writeText('\u{1f600}\u{1f600}\u{1f600}') })
  await page.keyboard.press('Control+v')
  check('  counted in characters', (await state(page)).code, 'a\u{1f600}\u{1f600}de')
  const { h } = await box(page, 'page/fields/notes')
  await click(page, 'page/fields/notes')
  await page.keyboard.type('one')
  await page.keyboard.press('Enter')
  await page.keyboard.type('two')
  await page.keyboard.press('ArrowUp')
  const notes = await state(page)
  check('a field with several lines keeps Enter and the arrows', [notes.notes, notes.log, await field(page, 'page/fields/notes')], ['one/two', [], 'one\ntwo|3'])
  check('  and grows with them', (await box(page, 'page/fields/notes')).h - h, 17)

  await click(page, 'page/jump')
  const after = await state(page)
  check('a press moves the focus and scrolls', [after.cards, after.list, await page.evaluate(() => app.views.focused() === view('page/fields/name').field)], ['1', '140', true])
  check('  the list stands there', await page.evaluate(() => view('page/list').scroller.scrollTop), 140)
  await page.keyboard.press('Escape')
  check('  keys go on to the app', await log(page), ['escape'])
  await page.evaluate(() => {
    const gone = id('page/nothing')
    app.post({ kind: 3, id: gone, a: 1 })
    app.post({ kind: 8, id: gone, text: 'late' })
  })
  check('events for a view that is gone change nothing', [(await state(page)).log, await page.evaluate(() => failures)], [[], []])
  await page.context().close()
}

async function checkPointer(browser) {
  const page = await open(browser)
  await page.mouse.move(600, 500)
  await log(page)
  const [x, y] = await center(page, 'page/card')
  await page.mouse.move(x, y)
  await page.mouse.down()
  await page.mouse.up()
  await page.mouse.move(600, 500)
  check('a press as the view hears it', await log(page), ['card hover true', 'card focus true false', 'card active true', 'card active false', 'card press 1 0', 'card hover false'])
  await page.mouse.move(x, y)
  await page.mouse.down()
  await page.mouse.move(600, 500)
  await page.mouse.up()
  check('  nothing is pressed when it ends elsewhere', await log(page), ['card hover true', 'card active true', 'card hover false', 'card active false'])
  await page.mouse.dblclick(x, y, { modifiers: [] })
  check('  twice counts', (await log(page)).filter((l) => l.includes('press')), ['card press 1 0', 'card press 2 0'])
  await page.keyboard.press('Tab')
  await page.keyboard.press('Shift+Tab')
  await page.keyboard.press('Enter')
  await page.keyboard.press(' ')
  check('  with keys, and the focus to be seen from the first one on', await log(page), ['card focus true true', 'card focus false false', 'card focus true true', 'card press 1 0', 'card active true', 'card active false', 'card press 1 0'])
  await page.keyboard.down(' ')
  await page.keyboard.press('Tab')
  await page.keyboard.up(' ')
  check('  the space bar presses nothing once the focus went on', await log(page), ['card active true', 'card active false', 'card focus false false'])
  await page.keyboard.press('Shift+Tab')
  await log(page)
  const ring = () => page.evaluate(() => { const el = view('page/card').el; return [el.classList.contains('bn-ring'), getComputedStyle(el).outlineStyle] })
  check('  drawn by the page, as the app draws none', await ring(), [true, 'solid'])
  await page.keyboard.down('Shift')
  await page.mouse.click(x, y)
  await page.keyboard.up('Shift')
  check('  until the pointer is used again', [await log(page), await ring()], [['card focus true false', 'card active true', 'card active false', 'card press 1 1'], [false, 'none']])

  await page.keyboard.press('e')
  await page.mouse.move(x + 1, y)
  await page.mouse.click(x, y)
  check('a view that is disabled hears nothing, and loses the focus', [await log(page), await page.evaluate(() => app.views.focused() === document.body)], [['card focus true true'], true])
  await page.keyboard.press('e')
  await page.mouse.move(x - 1, y)
  await page.mouse.move(600, 500)
  check('  and once it is not, the pointer is on it again', await log(page), ['card hover true', 'card hover false'])

  await page.evaluate(() => app.views.focused().blur())
  const pad = await box(page, 'page/pad')
  const at = (dx, dy) => [pad.x + dx, pad.y + dy]
  await page.mouse.move(...at(50, 10))
  check('a pointer over a view', (await log(page)).filter((l) => l.startsWith('pad')), ['pad hover 50 10 1 0'])
  await page.mouse.down()
  await page.mouse.move(...at(150, -20))
  await page.keyboard.down('Shift')
  await page.mouse.up()
  await page.keyboard.up('Shift')
  check('  is its own while it is held', await log(page), ['pad focus true false', 'pad down 50 10 1 0', 'pad move 150 -20 1 0', 'pad up 150 -20 1 1'])
  await page.mouse.move(...at(5, 5))
  await page.mouse.down()
  await page.mouse.up()
  await page.mouse.down()
  await page.mouse.up()
  check('  and presses are counted', (await log(page)).filter((l) => l.includes('down')), ['pad down 5 5 1 0', 'pad down 5 5 2 0'])
  await page.mouse.click(...at(7, 8), { button: 'right' })
  check('  the other button opens a menu', (await log(page)).filter((l) => !l.includes('hover')), ['pad down 7 8 1 0', 'pad context 7 8', 'pad up 7 8 1 0'])
  await page.evaluate(() => view('page/pad').el.focus())
  await page.keyboard.press('Shift+F10')
  await page.keyboard.press('ContextMenu')
  check('  as do two keys, at its lower corner', await log(page), ['pad focus true true', 'pad context 0 40', 'pad context 0 40'])
  await page.mouse.move(...at(7, 8))
  await log(page)
  await page.mouse.wheel(0, 120)
  // Playwright makes steps only.
  await page.evaluate(() => view('page/pad').el.dispatchEvent(new WheelEvent('wheel', { deltaX: 3, deltaY: 25, wheelDeltaX: -9, wheelDeltaY: -75, bubbles: true, cancelable: true })))
  await wait(page)
  check('  the wheel turns by steps and by points', await log(page), [`pad wheel 0 ${isChromium ? 1 : 3} false`, 'pad wheel 3 25 true'])
  await page.evaluate(() => {
    const e = new WheelEvent('wheel', { deltaMode: 1, deltaY: 6, bubbles: true, cancelable: true })
    for (const name of ['wheelDeltaX', 'wheelDeltaY']) Object.defineProperty(e, name, { value: undefined })
    view('page/pad').el.dispatchEvent(e)
  })
  check('  or by lines, in browsers that know no steps', await log(page), ['pad wheel 0 2 false'])

  const list = await center(page, 'page/list')
  await page.mouse.move(...list)
  await page.mouse.wheel(0, 100)
  await page.waitForTimeout(500)
  const top = await page.evaluate(() => view('page/list').scroller.scrollTop)
  check('a list is scrolled by the browser and says so', [top > 50, (await state(page)).list], [true, String(top)])

  const [tx, ty] = await center(page, 'page/space/turned')
  await log(page)
  // Turned to the right and twice as large, so up on the page is right in the view.
  await page.mouse.move(tx + 10, ty - 20)
  const [line] = await log(page)
  check('a view that is turned and scaled counts in its own points', line, 'turned hover 10 5 1 0')
  await page.context().close()
}

async function checkOverlays(browser) {
  const page = await open(browser)
  await click(page, 'page/top/open')
  const near = await page.evaluate(() => { const a = view('page/top/open').el.getBoundingClientRect(), b = document.querySelector('.bn-stage').lastElementChild.getBoundingClientRect(); return [b.left - a.left, b.top - a.bottom] })
  check('a menu opens below its button', near.map(Math.round), [0, 0])
  const menu = () => page.evaluate(() => app.views.overlays().length)
  await page.mouse.click(...(await page.evaluate(() => { const r = [...document.querySelectorAll('.bn-copy')].find((e) => e.textContent === 'Two').getBoundingClientRect(); return [r.x + 2, r.y + 2] })))
  check('  what is in it can be pressed', await log(page), ['two'])
  await page.getByText('One').click()
  check('  and opens the next', [(await state(page)).sub, await menu()], ['true', 2])
  if (pictures) await page.screenshot({ path: path.join(pictures, 'overlays.png') })
  await page.keyboard.press('Escape')
  const one = await state(page)
  check('Escape closes the topmost only and is no key of the app', [one.open, one.sub, one.log], ['true', 'false', []])
  await page.getByText('One').click()
  await page.getByText('Two').click()
  const two = await state(page)
  check('a press in the lower one closes the upper and does nothing else', [two.open, two.sub, two.log], ['true', 'false', []])
  await click(page, 'page/top/press')
  const three = await state(page)
  check('a press beside it closes it and does nothing else', [three.open, three.presses, await menu()], ['false', '0', 0])
  await click(page, 'page/top/press')
  check('  the next one does', (await state(page)).presses, '1')
  await click(page, 'page/top/open')
  await page.evaluate(() => addEventListener('contextmenu', (e) => { window.theirs = !e.defaultPrevented }, { capture: true, once: true }))
  await click(page, 'page/pad', { button: 'right' })
  const four = await state(page)
  check('the other button closes it as well, and opens nothing', [four.open, four.log.filter((l) => l.includes('context'))], ['false', []])
  await click(page, 'page/top/open')
  await page.getByText('Two').click()
  await page.keyboard.press('Shift+Tab')
  const one2 = await focusName(page)
  await page.keyboard.press('Shift+Tab')
  check('Tab goes from a menu to where it was declared', [one2, await page.evaluate(() => app.views.focused() === view('page/glide').el)], ['One', true])
  await page.context().close()
}

/** A dialog holds the focus, whatever comes in meanwhile, and gives it back. */
async function checkDialog(browser) {
  const page = await open(browser)
  const focus = () => page.evaluate(() => { const el = app.views.focused(); const v = app.views.of(el); return v ? [...document.querySelectorAll('.bn')].indexOf(v.el) >= 0 && (v.field ? 'field' : v.el.textContent || v.el.getAttribute('aria-label')) : 'none' })
  await click(page, 'page/card')
  await page.keyboard.press('d')
  check('a dialog takes the focus', await focus(), 'First')
  await page.keyboard.press('Tab')
  const high = () => page.evaluate(() => document.querySelector('.bn-stage').lastElementChild.querySelector('img').height)
  const before = await high()
  await page.keyboard.type('ab')
  await page.waitForTimeout(400)
  await page.keyboard.type('cd')
  check('  an image in it that comes in late gets its room', [before, (await high()) > 0], [0, true])
  check('  and leaves the focus where it is', [await focus(), (await state(page)).notes], ['field', 'abcd'])
  await page.keyboard.press('Tab')
  check('  Tab goes round', await focus(), 'First')
  await page.keyboard.press('Escape')
  check('  closed, it gives the focus back', await focus(), 'Card')
  await page.context().close()
}

/** What the browser keeps for the app, what servers answer, and what the page says. */
async function checkPage(browser) {
  const page = await open(browser)
  await click(page, 'page/fields/name')
  await page.keyboard.type('z\u00f6')
  await page.evaluate(() => app.views.focused().blur())
  await page.keyboard.press('k')
  check('the browser keeps values', await log(page), ['kept true empty,long,name \u00fc 6000 true'])
  await page.reload()
  await page.waitForFunction(() => window.app?.exports)
  await page.evaluate(helpers)
  check('  until the next visit', [(await state(page)).name, await field(page, 'page/fields/name')], ['z\u00f6', 'z\u00f6|2'])
  await page.keyboard.press('f')
  check('  or until they are erased', await log(page), ['kept empty,name \u00fc false z\u00f6'])
  const other = await page.context().newPage()
  await other.goto(page.url())
  await other.evaluate(() => { localStorage.setItem('native:/:color', 'red'); localStorage.setItem('native:/else/:color', 'blue') })
  await page.waitForFunction(() => window.posted.includes(101))
  check('  another tab changes one', await log(page), ['web.saved 0 color'])
  await page.evaluate(() => { Storage.prototype.setItem = () => { throw new DOMException('no room', 'QuotaExceededError') } })
  await page.keyboard.press('k')
  check('  and it says when it does not', (await log(page))[0].split(' ').slice(0, 2), ['kept', 'false'])

  await page.keyboard.press('a')
  await page.waitForFunction(() => window.posted.filter((k) => k === 101).length === 4)
  check('servers answer, or it says why not', (await log(page)).sort().map((l) => (l.startsWith('dead 0 ') && l.length > 7 ? 'dead 0 why' : l.slice(0, 56).trimEnd())), ['dead 0 why', 'echo 201 POST /echo?a=1 1 zwoelf body \u00fc', 'none 404'])
  await page.keyboard.press('g')
  await page.waitForTimeout(250)
  check('  a request can be given up', await log(page), ['late 200 at last'])
  await page.keyboard.press('m')
  await page.evaluate(() => { app.send('hi', '\u00fc'); app.send('bytes', new Uint8Array([104, 105])); app.send('none') })
  check('the page and the app can talk', [await page.evaluate(() => told), await log(page)], [['greeting hell\u00f6 6', 'empty  0'], ['hi 0 \u00fc', 'bytes 0 hi', 'none 0']])
  await page.context().close()
}

/** What no app writes and no user does, but a fault somewhere might. */
async function checkHarm(browser) {
  const page = await open(browser)
  const wire = await page.evaluate(() => {
    let seed = 7
    const next = (n) => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n }
    const seen = []
    const { views } = app
    const apply = views.apply.bind(views)
    views.apply = (b, at, len) => { seen.push(new Uint8Array(b, at, len).slice()); apply(b, at, len) }
    for (let i = 1; i < 6; i++) { app.exports.check_show(app.handle, BigInt(i)); app.tellEnv() }
    views.apply = apply
    const wrong = []
    const names = new Set()
    let longest = 0
    const tell = (bytes, broken) => {
      const from = performance.now()
      try { apply(bytes.buffer, 0, bytes.length); if (broken) wrong.push('read one that is cut off') } catch (e) { names.add(e.name) }
      longest = Math.max(longest, performance.now() - from)
    }
    for (const u of seen) for (let i = 0; i < 200; i++) tell(u.slice(0, next(u.length)), true)
    for (const u of seen) for (let i = 0; i < 400; i++) { const c = u.slice(); for (let k = 0; k <= next(4); k++) c[4 + next(c.length - 4)] = next(256); tell(c) }
    // Whatever it was, every view that is left is on the page.
    for (const v of views.byId.values()) if (!views.stage.contains(v.el)) wrong.push(`${v.id} is lost`)
    return { wrong, names: [...names].sort(), quick: longest < 200 }
  })
  check('updates that are cut off or changed end in an error and in no more', [wire.wrong, wire.names.every((n) => n.endsWith('Error')), wire.quick], [[], true, true])
  await page.context().close()

  const other = await open(browser)
  check('events that make no sense do no harm', await other.evaluate(() => {
    let seed = 11
    const next = (n) => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n }
    const e = app.exports
    // It may press all but the button that ends the app.
    const ids = [...app.views.byId.keys()].filter((x) => x !== id('page/top/quit'))
    for (let i = 0; i < 2000; i++) {
      const len = next(120)
      const at = e.blood_alloc(len, 16) >>> 0
      const view = new DataView(e.memory.buffer, at, len)
      for (let k = 0; k < len; k++) view.setUint8(k, next(256))
      // All but the kind that brings a new size of the window.
      if (len) view.setUint8(0, [next(19), next(5) + 20, 101][next(3)])
      if (len > 16 && next(2)) view.setBigUint64(1, ids[next(ids.length)], true)
      e.bn_step(app.handle, at, len, performance.now() - app.started)
      e.blood_free(at, len)
    }
    app.tellEnv()
    // Some have scrolled the list to nowhere, but every node still has its view.
    return [failures, app.closed, differences().out.filter((d) => !/ high, not | stands at /.test(d))]
  }), [[], undefined, []])
  await other.context().close()

  const third = await open(browser)
  check('numbers that are none, or too large', await third.evaluate(async () => {
    const { Reader } = await import('./js/wire.js')
    return new Reader(new Float32Array([NaN, Infinity, -Infinity, 1e30, 2.5]).buffer, 0, 20).floats(5)
  }), [0, 1e7, -1e7, 1e7, 2.5])
  check('text as the browser changes it is not set twice', await third.evaluate(() => {
    const v = view('page/fields/notes')
    v.field.focus()
    app.views.setValue(v, '\ufeffa\r\nb\rc')
    v.field.setSelectionRange(1, 3)
    app.views.setValue(v, '\ufeffa\r\nb\rc')
    return [v.field.value, v.field.selectionStart, v.field.selectionEnd]
  }), ['\ufeffa\nb\nc', 1, 3])
  check('  and what is selected stays so when only its look changes', await third.evaluate(async () => {
    const { fillText } = await import('./js/text.js')
    const box = document.body.appendChild(document.createElement('div'))
    const text = (color, ...parts) => ({ align: 0, lines: 0, selectable: true, wrap: true, spans: parts.map((text) => ({ text, link: '', style: { color, size: 14, bg: '' } })) })
    return [['one'], ['one', 'two']].map((parts) => {
      fillText(box, text('red', ...parts))
      getSelection().selectAllChildren(box)
      fillText(box, text('blue', ...parts))
      return [getSelection().toString(), (box.querySelector('.bn-span') ?? box).style.color]
    })
  }), [['one', 'blue'], ['onetwo', 'blue']])
  // Chromium itself gives up at some more than a thousand, and WebKit at 512.
  const most = name === 'webkit' ? 200 : 700
  check(`${most} boxes inside each other come and go`, await third.evaluate((n) => {
    const { views } = app
    const before = [views.byId.size, document.querySelectorAll('*').length]
    const out = new DataView(new ArrayBuffer(4 + n * (35 + 45) + 1))
    out.setUint32(0, 4, true)
    let at = 4
    const id = (i) => 77000n + BigInt(i)
    for (let i = 0; i < n; i++) {
      // Made inside the one before, then put one point from its corner.
      out.setUint8(at, 1); out.setUint32(at + 1, 30, true); out.setBigUint64(at + 5, id(i), true); out.setBigUint64(at + 13, i ? id(i - 1) : 0n, true); at += 35
      out.setUint8(at, 4); out.setUint32(at + 1, 40, true); out.setBigUint64(at + 5, id(i), true)
      for (const [k, x] of [1, 1, 50, 50].entries()) out.setFloat32(at + 13 + k * 4, x, true)
      at += 45
    }
    views.apply(out.buffer, 0, out.byteLength)
    const last = views.find(id(n - 1)).el.getBoundingClientRect().x
    views.remove(views.find(id(0)))
    return [last, views.byId.size === before[0], document.querySelectorAll('*').length === before[1]]
  }, most), [most, true, true])
  check('an event for a view that went before its turn is dropped', await third.evaluate(() => {
    app.batch(() => {
      app.post({ kind: 1, id: id('page/jump'), a: 1 })
      app.views.remove(view('page/jump'))
    })
    return state().cards
  }), '0')
  check('an element that is not on the page is refused', await third.evaluate(async () => {
    const { run } = await import('./js/native.js')
    return run('app.wasm', document.createElement('div')).catch((e) => e.message)
  }), 'native: the element to run in is not part of the page')
  await third.context().close()
}

/** Large trees, and what thousands of updates leave behind. */
async function checkMany(browser) {
  const page = await open(browser)
  const cdp = isChromium ? await page.context().newCDPSession(page) : null
  const show = (deep, rows) => page.evaluate(([deep, rows]) => {
    app.exports.check_many(app.handle, BigInt(deep), BigInt(rows))
    const from = performance.now()
    app.tellEnv()
    return [app.views.byId.size, performance.now() - from]
  }, [deep, rows])
  // The layout takes twice as long for each further one.
  const [boxes] = await show(14, 0)
  check('14 boxes inside each other', [boxes, await page.evaluate(() => [failures, differences().out])], [16, [[], []]])
  const [lines, first] = await show(0, 3000)
  check('3000 lines', [lines, await page.evaluate(() => failures)], [6002, []])
  const [, again] = await show(0, 3000)
  console.log(`      in ${Math.round(first)} ms, and ${Math.round(again)} ms to change them all`)
  await show(0, 40)
  const left = async () => {
    if (!cdp) return page.evaluate(() => [document.querySelectorAll('*').length, app.exports.memory.buffer.byteLength])
    await cdp.send('HeapProfiler.collectGarbage')
    const { nodes, jsEventListeners } = await cdp.send('Memory.getDOMCounters')
    return [nodes, jsEventListeners, await page.evaluate(() => app.exports.memory.buffer.byteLength)]
  }
  // The others take several times as long.
  const rounds = isChromium ? 800 : 160
  const churn = () => page.evaluate((rounds) => {
    for (let i = 1; i < rounds; i++) {
      app.exports.check_many(app.handle, BigInt(i % 9), 0n)
      app.tellEnv()
      app.exports.check_many(app.handle, 0n, BigInt(i % 50))
      app.tellEnv()
      if (i % 4) continue
      app.exports.check_many(app.handle, 0n, 0n)
      app.exports.check_show(app.handle, BigInt(i))
      app.tellEnv()
      app.exports.check_show(app.handle, 0n)
    }
    app.exports.check_many(app.handle, 0n, 40n)
    app.tellEnv()
  }, rounds)
  await churn()
  const was = await left()
  await churn()
  check(`${rounds * 2} updates later nothing is left of them`, await left(), was)
  await page.context().close()
}

/** Text that is put together before it is final, as for Japanese. */
async function checkComposing(browser) {
  if (!isChromium) return
  const page = await open(browser)
  const cdp = await page.context().newCDPSession(page)
  await click(page, 'page/fields/name')
  await cdp.send('Input.imeSetComposition', { text: 'k', selectionStart: 1, selectionEnd: 1 })
  await cdp.send('Input.imeSetComposition', { text: '\u304b', selectionStart: 1, selectionEnd: 1 })
  check('an input method writes in steps', [(await state(page)).name, await field(page, 'page/fields/name')], ['\u304b', '\u304b|1'])
  // Five bytes and more are refused, but only once the text is final.
  await cdp.send('Input.imeSetComposition', { text: '\u304b\u306a', selectionStart: 2, selectionEnd: 2 })
  check('  the app does not change its text halfway', await field(page, 'page/fields/name'), '\u304b\u306a|2')
  await page.evaluate(() => view('page/fields/name').field.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', keyCode: 229, isComposing: true, bubbles: true })))
  check('  Enter chooses and does not submit', await log(page), [])
  await cdp.send('Input.insertText', { text: '\u304b\u306a' })
  const s = await state(page)
  check('  then the app has its say', [s.name, await field(page, 'page/fields/name')], ['\u304b', '\u304b|1'])
  await page.context().close()
}

async function checkDrops(browser) {
  const page = await open(browser)
  const drop = (p, how) => page.evaluate(async ([p, how]) => {
    const el = view(p).el
    const data = new DataTransfer()
    if (how === 'files') { data.items.add(new File(['one'], 'a b.txt', { type: 'text/plain' })); data.items.add(new File(['two'], '\u00fc#1.txt')) } else data.setData('text/plain', how)
    const r = el.getBoundingClientRect()
    const fire = (type, to = el, related = null) => { const e = new DragEvent(type, { dataTransfer: data, bubbles: true, cancelable: true, clientX: r.x + 3, clientY: r.y + 3, relatedTarget: related }); to.dispatchEvent(e); return e.defaultPrevented }
    const inner = el.querySelector('.bn-copy') ?? el
    fire('dragenter')
    const over = fire('dragover')
    fire('dragenter', inner)
    fire('dragleave', el, inner)
    return [over, fire('drop', inner)]
  }, [p, how])
  check('files can be dropped', await drop('page/pad', 'files'), [true, true])
  check('  once over it, then with their names', await log(page), ['pad over true', 'pad files a b.txt \u00fc#1.txt'])
  check('  the page can read them', await page.evaluate(async () => { const [url, file] = [...app.files][1]; return [file.name, await (await fetch(url)).text(), app.file(`${url}#x`) === file] }), ['\u00fc#1.txt', 'two', true])
  // The address the app gets, name and all, is one that `web.request` can read.
  await page.evaluate(async () => { const [url, file] = [...app.files][1]; app.page.ask('request', 'file', ['GET', `${url}#${encodeURIComponent(file.name)}`, 'same-origin', 'follow', 'default', '', '', '0', '', '', '0'], new Uint8Array()); await new Promise((done) => setTimeout(done, 50)) })
  check('  and so can the app', await log(page), ['file 200 two'])
  await drop('page/pad', 'some text')
  check('text can be dropped', await log(page), ['pad over true', 'pad text some text 3 3'])
  check('files dropped elsewhere do not leave the page', [await drop('page/card', 'files'), await log(page)], [[true, true], []])
  await page.context().close()
}

async function checkMotion(browser) {
  const page = await open(browser, { permissions: ['clipboard-read', 'clipboard-write'] })
  const width = () => page.evaluate(() => view('page/glide').el.getBoundingClientRect().width)
  // The width in each frame until it is 200.
  await page.evaluate(() => {
    const { el } = view('page/glide')
    window.seen = new Promise((done) => {
      const all = []
      const look = () => { all.push(el.getBoundingClientRect().width); if (all.at(-1) === 200) done(all); else requestAnimationFrame(look) }
      look()
    })
  })
  await click(page, 'page/glide')
  check('a change of size takes its time', (await page.evaluate(() => seen)).some((w) => w > 100 && w < 200), true)
  check('  the commands that came with it', [await page.title(), await clipboard(page)], ['Glide true', 'copied \u00e9'])
  await page.emulateMedia({ reducedMotion: 'reduce' })
  await wait(page)
  await click(page, 'page/glide')
  check('  but not for those who want less motion', await width(), 100)
  await page.emulateMedia({ reducedMotion: 'no-preference' })
  await wait(page)
  await page.evaluate(() => { app.views.focused()?.blur(); posted.length = 0 })
  await page.evaluate(() => {
    const list = view('page/list').scroller
    window.ways = []
    list.scrollTo = (to) => { ways.push(to.behavior); Element.prototype.scrollTo.call(list, to) }
  })
  await page.keyboard.press('b')
  await page.waitForFunction(() => view('page/list').scroller.scrollTop === 300)
  await wait(page)
  check('a list is scrolled smoothly by the app', [await page.evaluate(() => ways), (await state(page)).list], [['smooth'], '300'])
  await page.keyboard.press('t')
  check('  or at once', [await page.evaluate(() => ways), (await state(page)).list], [['smooth', 'instant'], '0'])
  const soon = await page.evaluate(() => { document.body.dispatchEvent(new KeyboardEvent('keydown', { key: 'l', bubbles: true })); return state().log })
  await page.waitForTimeout(300)
  check('a message comes later', [soon, await log(page)], [[], ['later']])
  await page.context().close()
}

/** What the page can tell an app that asks for it, whether or not the core of this app does. */
async function checkAsked(browser) {
  const page = await open(browser)
  await page.evaluate(() => { view('page/fields/name').wants |= 0x80000 })
  await click(page, 'page/fields/name')
  await page.keyboard.insertText('h\u00e9y')
  const selection = async () => { await wait(page); return page.evaluate(() => [last[10]?.a, last[10]?.b]) }
  check('where the cursor stands, in bytes', await selection(), [4, 4])
  await page.keyboard.press('Shift+ArrowLeft')
  await page.keyboard.press('Shift+ArrowLeft')
  check('  what is selected', await selection(), [1, 4])

  // The app ends 80 points above the end of the window, so what the home bar takes is not its loss.
  if (isChromium) {
    const devtools = await page.context().newCDPSession(page)
    await devtools.send('Emulation.setSafeAreaInsetsOverride', { insets: { top: 30, right: 0, bottom: 20, left: 10 } })
    const insets = () => page.evaluate(() => app.insets().split('\x1f'))
    check('what a notch takes of the app', await insets(), ['30', '0', '0', '10', '0'])
    await page.evaluate(() => Object.defineProperty(window, 'visualViewport', { value: { height: 300, offsetTop: 0, scale: 1 } }))
    check('  and a keyboard on screen', await insets(), ['30', '0', '0', '10', '260'])
  }

  await page.evaluate(() => {
    window.opened = []
    window.open = (url) => { opened.push(url) }
    // Stays on the page, and notes whether the browser would have followed the link.
    addEventListener('click', (e) => { opened.push(e.defaultPrevented ? 'kept' : 'left'); e.preventDefault() })
    app.exports.check_pictures(app.handle)
    app.tellEnv()
  })
  // Until the pictures above are there and nothing moves any more.
  await page.waitForTimeout(600)
  const links = page.locator('.bn a')
  check('only a link that leads somewhere is one', await links.evaluateAll((all) => all.map((a) => a.getAttribute('href'))), ['https://example.com/a', null])
  await page.evaluate(() => { view('page/links').wants = 1 })
  await links.first().click()
  check('a press on a link', await page.evaluate(() => last[23]?.text), 'https://example.com/a')
  await links.first().focus()
  await page.keyboard.press('Enter')
  check('  or Enter', await page.evaluate(() => posted.filter((k) => k === 23).length), 2)
  await links.first().click({ modifiers: ['Control'] })
  check('  but not into another tab', await page.evaluate(() => [posted.filter((k) => k === 23).length, opened.filter((x) => x === 'left').length]), [2, 1])
  await page.context().close()
}

/** An app in a part of a page that is hidden, scaled or taken away. */
async function checkEmbedded(browser) {
  const page = await open(browser)
  await page.evaluate(() => {
    window.start = async (css, options = {}) => {
      const { run } = await import('./js/native.js')
      window.around = document.body.appendChild(document.createElement('div'))
      around.style.cssText = `position:absolute;left:10px;top:20px;transform-origin:0 0;${css}`
      const root = around.appendChild(document.createElement('div'))
      root.style.cssText = 'width:640px;height:560px'
      window.app = await run('app.wasm', root, { imports: window.app.options.imports, onError: (e) => failures.push(e.message), ...options })
      ;(0, eval)(`(${helperText})()`)
    }
    window.sizes2 = () => [...app.views.byId.values()].filter((v) => v.kind === 1 || v.kind === 6).map((v) => `${v.el.offsetWidth}x${v.el.offsetHeight}`).join(' ')
  })
  const sizes = () => page.evaluate(() => sizes2())
  const shown = async (on) => { await page.evaluate((on) => { around.style.display = on ? '' : 'none' }, on); await page.waitForTimeout(150) }
  const own = await sizes()
  await click(page, 'page/top/press')
  const press = (await box(page, 'page/top/press')).w
  await page.evaluate(() => app.close())
  await page.evaluate(() => start('display:none'))
  await shown(true)
  check('an app that starts unseen has its sizes once it is shown', await sizes(), own)
  await shown(false)
  await page.evaluate(() => { app.post({ kind: 1, id: id('page/jump'), a: 1 }); app.post({ kind: 1, id: id('page/top/press'), a: 1 }) })
  await page.waitForTimeout(100)
  await shown(true)
  check('  so has one that is hidden for a while', [await page.evaluate(() => [view('page/jump/t').el.offsetHeight, view('page/top/press').el.offsetWidth]), (await state(page)).cards], [[17, press], '1'])
  await page.evaluate(() => { app.close(); around.remove() })

  await page.evaluate(() => start('transform:scale(0)'))
  await wait(page)
  await page.evaluate(() => { around.style.transform = 'scale(0.5)' })
  await page.waitForTimeout(150)
  check('one that the page scales has the same sizes', await sizes(), own)
  await click(page, 'page/top/press')
  check('  and is pressed where it stands', (await state(page)).presses, '1')
  const pad = await box(page, 'page/pad')
  await page.mouse.click(pad.x + 15, pad.y + 5)
  check('  in its own points', (await log(page)).filter((l) => l.startsWith('pad down')), ['pad down 30 10 1 0'])
  const twice = await page.evaluate(async () => {
    const { run } = await import('./js/native.js')
    return run('app.wasm', app.root).catch((e) => e.message)
  })
  check('an element holds one app', twice, 'native: another app runs in this element. Close that one first')

  check('an app can be taken away while it loads, and another put in its place at once', await page.evaluate(async () => {
    const { run } = await import('./js/native.js')
    const { root } = app
    const { imports } = app.options
    app.close()
    const stop = new AbortController()
    const first = run('app.wasm', root, { imports, signal: stop.signal }).catch((e) => e.name)
    stop.abort()
    const left = [root.childElementCount, root.className]
    const again = new AbortController()
    const second = await run('app.wasm', root, { imports, signal: again.signal })
    const there = [await first, second.views.byId.size > 20]
    again.abort()
    return [left, there, second.closed, root.childElementCount, root.className]
  }), [[0, ''], ['AbortError', true], true, 0, ''])
  check('functions that the app calls and nobody gave are named', await page.evaluate(async () => {
    const { run } = await import('./js/native.js')
    const root = document.body.appendChild(document.createElement('div'))
    return run('app.wasm', root, { imports: { own_half() {} } }).catch((e) => [e.message, root.querySelector('[role=alert]').innerText.includes(e.message)])
  }), ['the app calls own_shout, which `imports` of run() does not have', true])
  check('  and so is what is wrong with a module, or where it is', await page.evaluate(async () => {
    const { run } = await import('./js/native.js')
    const root = document.body.appendChild(document.createElement('div'))
    const out = []
    for (const source of [new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0]), 'http://localhost:1/app.wasm']) out.push(await run(source, root).catch((e) => e.message))
    return [out[0], out[1].startsWith('http://localhost:1/app.wasm: ') && out[1].length > 30]
  }), ['the app exports no bn_start and no bn_step. Its package has to name what it exports under ffi.symbols', true])
  check('a function of the page may close the app', await page.evaluate(async () => {
    const { run } = await import('./js/native.js')
    const root = document.body.appendChild(document.createElement('div'))
    root.style.cssText = 'width:640px;height:560px'
    const one = await run('app.wasm', root, { imports: { own_half: () => { one.close(); return 1 }, own_shout: () => 0 }, onError: (e) => failures.push(e.message) })
    one.exports.check_core(one.handle)
    one.tellEnv()
    document.body.dispatchEvent(new KeyboardEvent('keydown', { key: 'o', bubbles: true }))
    return [one.closed, root.childElementCount]
  }), [true, 0])
  check('  nothing failed', await page.evaluate(() => failures), [])
  await page.context().close()
}

/** Two apps on one page, the second in a shadow root. */
async function checkTwo(browser) {
  const page = await open(browser)
  await page.evaluate(async () => {
    const { run } = await import('./js/native.js')
    const beside = document.body.appendChild(document.createElement('div'))
    beside.style.cssText = 'position:absolute;left:0;top:300px'
    const root = beside.attachShadow({ mode: 'open' }).appendChild(document.createElement('div'))
    root.style.cssText = 'width:640px;height:560px'
    window.first = app
    window.second = await run('app.wasm', root, { imports: app.options.imports })
    // The helpers follow whichever is `app`.
    window.on = (a) => { window.app = a; (0, eval)(`(${helperText})()`) }
  })
  const on = (which) => page.evaluate((which) => window.on(window[which]), which)
  const key = async (k) => { await page.keyboard.press(k); const out = []; for (const w of ['first', 'second']) { await on(w); out.push(...(await log(page)).map((l) => `${w} ${l}`)) } return out }
  const sizes = () => page.evaluate(() => [...app.views.byId.values()].map((v) => [v.el.offsetWidth, v.el.offsetHeight]))
  const own = await sizes()
  await on('second')
  check('an app in a shadow root looks like one on the page', await sizes(), own)
  await click(page, 'page/top/press')
  check('  and works like it', [(await state(page)).presses, await page.evaluate(() => app.views.focused().textContent)], ['1', 'Press 1'])
  await page.evaluate(() => app.views.focused().blur())
  check('  the app used last hears the keys', await key('x'), ['second x'])
  await on('first')
  await page.mouse.move(600, 100)
  await click(page, 'page/card')
  check('  or the one with the focus', (await key('x')).filter((l) => l.endsWith(' x')), ['first x'])
  await page.evaluate(() => { second.close(); first.views.focused().blur() })
  check('  and once one has gone, the other goes on', [await key('x'), await page.evaluate(() => failures)], [['first card focus false false', 'first x'], []])
  await page.context().close()
}

async function checkEnd(browser) {
  const page = await open(browser)
  await page.focus('#beside')
  await page.keyboard.type('x')
  check('keys pressed in another field of the page are not the app\'s', await log(page), [])
  await page.evaluate(() => document.activeElement.blur())
  await page.keyboard.press('x')
  check('  the others are', await log(page), ['x'])
  await click(page, 'page/top/quit')
  check('an app that quits leaves nothing', await page.evaluate(() => [ended, app.root.childElementCount, app.root.className, app.root.getAttribute('style')]), [1, 0, '', ''])
  await page.keyboard.press('x')
  await page.mouse.click(20, 20)
  check('  and does nothing more', await page.evaluate(() => failures), [])
  await page.context().close()
}

async function checkTouch(browser) {
  const page = await open(browser, { hasTouch: true })
  const cdp = isChromium ? await page.context().newCDPSession(page) : null
  const touch = (type, x, y) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchEnd' ? [] : [{ x, y }] })
  await page.touchscreen.tap(...(await center(page, 'page/card')))
  check('a tap presses, without hover', await log(page), ['card active true', 'card active false', 'card focus true false', 'card press 1 0'])
  if (!cdp) { await page.context().close(); return }
  const [x, y] = await center(page, 'page/pad')
  await touch('touchStart', x, y)
  await page.waitForTimeout(650)
  await touch('touchEnd')
  check('a finger held down opens the menu once', (await log(page)).filter((l) => l.includes('context')), ['pad context 50 20'])
  await touch('touchStart', x, y)
  await touch('touchMove', x + 20, y)
  await touch('touchMove', x + 40, y + 60)
  await touch('touchEnd')
  check('  one that moves draws', (await log(page)).filter((l) => /down|up|cancel|context/.test(l)), ['pad down 50 20 1 0', 'pad up 90 80 1 0'])
  const [lx, ly] = await center(page, 'page/list')
  await touch('touchStart', lx, ly)
  for (let i = 1; i <= 5; i++) await touch('touchMove', lx, ly - i * 15)
  await touch('touchEnd')
  await page.waitForTimeout(200)
  check('  or scrolls', Number((await state(page)).list) > 20, true)
  // As a part of a page the app leaves it what it has no use for itself.
  const swipe = async (x, y) => {
    await touch('touchStart', x, y)
    for (let i = 1; i <= 6; i++) await touch('touchMove', x, y - i * 20)
    await touch('touchEnd')
    await page.waitForTimeout(300)
    // A page that glides on would take the next swipe for one that moved it.
    return page.evaluate(async () => {
      let y = -1
      while (y !== scrollY) { y = scrollY; await new Promise((done) => setTimeout(done, 150)) }
      scrollTo({ top: 0, behavior: 'instant' })
      return y > 40
    })
  }
  await page.evaluate(() => { document.body.style.height = '2000px' })
  const moved = await swipe(300, 480)
  await page.evaluate(() => { app.root.classList.add('bn-full') })
  await wait(page)
  check('a swipe beside everything moves the page around the app, but not under one that fills it', [moved, await swipe(300, 480)], [true, false])
  await page.context().close()
}

async function checkPictures(browser) {
  const page = await open(browser, { deviceScaleFactor: 2 })
  await page.evaluate(() => {
    const style = document.head.appendChild(document.createElement('style'))
    style.textContent = '@font-face { font-family: Late; src: url(late.ttf) }'
    app.exports.check_pictures(app.handle)
    app.tellEnv()
    window.early = view('page/font').el.offsetWidth
  })
  const sizes = () => page.evaluate(() => ['own', 'wide', 'dense', 'cover', 'tint', 'free'].map((k) => view(`page/${k}`).el).map((e) => `${e.offsetWidth}x${e.offsetHeight}`))
  check('an image has no size before it is there', (await sizes()).slice(0, 3), ['0x0', '80x0', '0x0'])
  await page.waitForFunction(() => view('page/own').el.offsetWidth > 0, null, { timeout: 5000 }).catch(() => {})
  await page.waitForTimeout(100)
  check('  then the page makes room for it', await sizes(), ['40x20', '80x40', '20x10', '30x30', '40x20', '60x40'])
  check('  and what is below stands below it', await page.evaluate(() => differences().out), [])
  const colors = async () => {
    const shot = (await page.screenshot({ scale: 'device' })).toString('base64')
    return page.evaluate(async (shot) => {
      const img = new Image()
      img.src = `data:image/png;base64,${shot}`
      await img.decode()
      const c = Object.assign(document.createElement('canvas'), { width: img.width, height: img.height }).getContext('2d')
      c.drawImage(img, 0, 0)
      const at = (key, x, y) => { const r = view(`page/${key}`).el.getBoundingClientRect(); return [...c.getImageData(Math.round((r.x + x) * 2), Math.round((r.y + y) * 2), 1, 1).data.slice(0, 3)].map((x) => x.toString(16).padStart(2, '0')).join('') }
      // The free image is 20 by 10 points in the middle of 60 by 40.
      return { own: at('own', 5, 5), cover: at('cover', 15, 2), tint: at('tint', 20, 10), free: [at('free', 30, 20), at('free', 18, 20), at('free', 30, 13)], canvas: [at('canvas', 25, 10), at('canvas', 70, 10), at('canvas', 10, 45)] }
    }, shot)
  }
  // Firefox loads what it masks with once more, and shows it when it is there.
  let seen = await colors()
  for (let i = 0; i < 20 && seen.tint !== '00ff00'; i++) { await page.waitForTimeout(100); seen = await colors() }
  check('  in their colors', seen, { own: '0000ff', cover: '0000ff', tint: '00ff00', free: ['0000ff', 'ffffff', 'ffffff'], canvas: ['ff0000', '0000ff', '000000'] })
  await page.emulateMedia({ colorScheme: 'dark' })
  await wait(page)
  check('  text without a color follows the theme', (await colors()).canvas[2], name === 'firefox' ? 'fbfbfe' : 'ffffff')
  check('  a drawing has a pixel for each of the screen', await page.evaluate(() => { const c = view('page/canvas').canvas; return [c.width, c.height] }), [197, 116])
  const wide = () => page.evaluate(() => view('page/font').el.offsetWidth)
  const before = await page.evaluate(() => window.early)
  await page.waitForTimeout(500)
  check('a font that comes in later is measured again', [before < 60, await wide()], [true, 85])
  await page.evaluate(() => app.setTheme('light'))
  await wait(page)
  check('  a page can keep its theme', (await colors()).canvas[2], '000000')
  await page.keyboard.press('f')
  const [failure] = await page.evaluate(() => failures)
  check('an app that fails says where and stops', [/the app stopped: bounds_check in/.test(failure), await page.evaluate(() => app.closed)], [true, true])
  check('  what is left of it can be taken away', await page.evaluate(() => { const { root } = app; const was = root.childElementCount > 0; app.close(); return [was, root.childElementCount, root.className] }), [true, 0, ''])
  await page.context().close()
}

async function checkBars(browser) {
  const page = await open(browser)
  if (!(await page.evaluate(() => view('page/list').bars.own))) {
    console.log('      the bars of this browser take no room, so it shows its own')
    await page.context().close()
    return
  }
  const list = await box(page, 'page/list')
  await page.mouse.move(list.x + 50, list.y + 30)
  await page.mouse.wheel(0, 40)
  await page.waitForFunction(() => view('page/list').scroller.scrollTop === 40)
  const bar = () => page.evaluate(() => { const b = view('page/list').el.querySelector('.bn-bar'); const r = b.getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y, h: r.height, shown: b.classList.contains('bn-shown') } })
  let b = await bar()
  check('a scroll bar shows where the list stands', [b.shown, b.h, Math.round(b.y - list.y)], [true, 28, 4])
  check('  and takes no room', await page.evaluate(() => view('page/list').scroller.clientWidth), 640)
  await page.mouse.move(b.x, b.y + 5)
  await page.mouse.down()
  await page.mouse.move(b.x + 40, b.y + 5 + 16)
  await page.mouse.up()
  await wait(page)
  check('  it can be dragged', [Math.round((await bar()).y - list.y), Math.round(Number((await state(page)).list))], [20, 210])
  await page.mouse.move(600, 500)
  await page.waitForTimeout(1100)
  b = await bar()
  check('  and goes away', b.shown, false)
  await page.context().close()
}

/** The page as a server would send it, next to the live one. */
async function checkHtml(browser) {
  const page = await open(browser)
  const places = () => page.evaluate(() => {
    const root = document.querySelector('.bn-root').getBoundingClientRect()
    return [...document.querySelectorAll('.bn button, .bn input, .bn textarea, .bn .bn-copy')].map((e) => {
      const r = e.closest('.bn').getBoundingClientRect()
      return { text: e.placeholder || e.textContent || e.type, at: [r.x - root.x, r.y - root.y, r.width, r.height].map(Math.round) }
    })
  })
  const live = await places()
  const html = await page.evaluate(() => html())
  await page.goto('about:blank')
  // The app lays its scroll bars over the content, where the browser makes room for them.
  await page.setContent(`<!doctype html><style>* { scrollbar-width: none }</style><body style="margin:0"><div style="width:640px;height:560px;display:grid">${html}</div>`)
  const still = await places()
  check('HTML without the app has the same parts', still.map((p) => p.text), live.map((p) => p.text))
  const far = still.filter((p, i) => p.at.some((x, k) => Math.abs(x - live[i].at[k]) > 2)).map((p) => `${p.text} at ${p.at}, not ${live.find((l) => l.text === p.text).at}`)
  check('  in the same places', far, [])
  if (pictures) await page.screenshot({ path: path.join(pictures, 'html.png') })
  await page.context().close()
}

/** Escape that the app has no use for ends typing in a field. */
async function checkEscape(browser) {
  const page = await open(browser)
  const found = await page.evaluate(() => {
    for (let i = 1; i < 60; i++) {
      app.exports.check_show(app.handle, BigInt(i))
      app.tellEnv()
      const v = [...app.views.byId.values()].find((v) => v.field)
      if (v) { v.field.focus(); return app.views.focused() === v.field }
    }
  })
  await page.keyboard.press('Escape')
  check('Escape that nobody wants leaves a field', [found, await page.evaluate(() => app.views.focused() === document.body)], [true, true])
  await page.context().close()
}

/** Moves a list around a field without a browser's help, which older ones do not have. */
async function checkMoves(browser) {
  for (const own of [true, false]) {
    const page = await open(browser)
    if (!own) await page.evaluate(() => { delete Element.prototype.moveBefore })
    const kept = await page.evaluate(() => {
      const list = view('page/list')
      const input = document.createElement('input')
      // The first row goes to the end when the card is pressed.
      const row = view('page/list/row-0')
      row.el.append(input)
      input.value = 'text'
      input.focus()
      input.setSelectionRange(1, 3)
      const order = () => [...list.holder.children].map((e) => e.textContent.slice(4))
      const before = order()
      app.exports.check_turn(app.handle)
      app.tellEnv()
      return [before[0], order().at(-1), order().length, app.views.focused() === input, input.selectionStart, input.selectionEnd]
    })
    check(`a view that moves keeps the focus${own ? '' : ' in older browsers'}`, kept, ['0', '0', 20, true, 1, 3])
    await page.context().close()
  }
}

async function checkRoles(browser) {
  const page = await open(browser)
  await click(page, 'page/top/open')
  // Playwright before 1.49 cannot tell.
  if (page.locator('#app').ariaSnapshot) check('what assistive technology sees', await page.locator('#app').ariaSnapshot(), fs.readFileSync(path.join(__dirname, 'roles.txt'), 'utf8').trim())
  // Of 0 not told, 1 no, 2 yes and 3 mixed.
  check('  and which state', await page.evaluate(async () => {
    const { setAccess } = await import('./js/access.js')
    const said = (a) => {
      const target = document.createElement('div')
      setAccess({ target, kind: 0, wants: 0 }, { role: 0, label: '', hint: '', value: '', checked: 0, selected: 0, expanded: 0, disabled: false, level: 0, hidden: false, ...a })
      return [...target.attributes].map((x) => `${x.name}=${x.value}`).join(' ')
    }
    const button = 1, item = 13, option = 15, slider = 7
    return [
      said({ role: button, selected: 2 }), said({ role: button, checked: 3 }), said({ role: button, selected: 2, expanded: 2 }),
      said({ role: item, selected: 2, checked: 2 }), said({ role: option, selected: 1 }), said({ role: slider, value: 'loud' }),
      said({ label: 'one', hint: 'two', value: 'three' }), said({ hidden: true }),
    ]
  }), [
    'role=button aria-pressed=true', 'role=button aria-pressed=mixed', 'role=button aria-expanded=true',
    'role=listitem aria-current=true', 'role=option aria-selected=false', 'role=slider aria-valuetext=loud',
    'role=group aria-label=one aria-description=two, three', 'aria-hidden=true',
  ])
  await page.context().close()
}

/** The page of the check app for what was repaired after a review. */
async function openRepairs(browser, options = {}, before = () => {}) {
  const page = await open(browser, options)
  await page.evaluate(before)
  await page.evaluate(() => { app.exports.check_repairs(app.handle); app.tellEnv() })
  await wait(page)
  return page
}

/** What a review found, part by part. */
async function checkRepairs(browser) {
  let page = await openRepairs(browser)
  await click(page, 'page/long')
  await page.keyboard.press('End')
  await page.keyboard.press('Backspace')
  check('a text of the app over the limit of its field is not cut by a deletion', [(await field(page, 'page/long')).split('|')[0], (await log(page)).filter((l) => l.startsWith('long'))], ['abcdefghi', ['long abcdefghi']])
  await page.keyboard.type('x')
  check('  and takes no more', (await field(page, 'page/long')).split('|')[0], 'abcdefghi')

  const prevented = await page.evaluate(() => {
    const e = new KeyboardEvent('keydown', { key: '\u0444', code: 'KeyA', ctrlKey: true, bubbles: true, cancelable: true })
    view('page/long').field.dispatchEvent(e)
    return e.defaultPrevented
  })
  check('Ctrl+A in a field on a Russian keyboard is the field\'s', [prevented, await page.evaluate(() => String(getSelection()).includes('Row'))], [false, false])

  await click(page, 'page/menu/inmenu')
  await log(page)
  await page.keyboard.press('Shift+F10')
  check('the menu key in a field leaves the field its own menu', (await log(page)).filter((l) => l.startsWith('menu context')), [])

  await log(page)
  await click(page, 'page/chat')
  check('a field that selects on focus does so', await page.evaluate(() => { const f = view('page/chat').field; return [f.selectionStart, f.value.length - f.selectionEnd] }), [0, 0])
  await page.keyboard.press('Enter')
  check('  Enter sends in one of several lines that asks for it', [(await log(page)).includes('sent'), await page.evaluate(() => view('page/chat').field.value)], [true, 'draft'])
  await page.keyboard.press('End')
  await page.evaluate(() => { window.broke = 0; view('page/chat').field.addEventListener('beforeinput', (e) => { if (e.inputType === 'insertLineBreak') broke++ }) })
  await page.keyboard.press('Shift+Enter')
  check('  and with Shift breaks the line', [(await log(page)).includes('sent'), await page.evaluate(() => broke)], [false, 1])

  await click(page, 'page/lines')
  await wait(page)
  check('a field that comes to have several lines keeps its name', await page.evaluate(() => [view('page/grows').field.localName, view('page/grows').field.getAttribute('aria-label')]), ['textarea', 'Grows'])

  await page.keyboard.press('Tab')
  await click(page, 'page/edit')
  await page.evaluate(() => view('page/long').field.setSelectionRange(2, 2))
  await page.evaluate(() => app.views.focus(view('page/long')))
  check('a Tab before a click does not select the field that gets the focus later', await field(page, 'page/long'), 'abcdefghi|2')

  await page.evaluate(() => { window.opened = []; window.open = (url) => { opened.push(url); return null } })
  await click(page, 'page/spotify')
  check('an address for another program is opened', await page.evaluate(() => opened), ['spotify:track:1'])

  check('a value that the content says is not said twice', await page.evaluate(() => ['value', 'other-value'].map((k) => view(`page/${k}`).el.getAttribute('aria-description'))), [null, 'Pear'])

  check('an alpha outside 0 to 1 is left out', await page.evaluate(() => view('page/canvas').canvas.getContext('2d').getImageData(0, 0, 1, 1).data[3]), 128)

  const sel = await box(page, 'page/sel')
  await page.mouse.move(sel.x + 2, sel.y + sel.h / 2)
  await page.mouse.down()
  await page.mouse.move(sel.x + 40, sel.y + sel.h / 2, { steps: 3 })
  await page.mouse.up()
  await page.keyboard.press('Control+a')
  check('Ctrl+A with a selection in selectable text selects that text alone', await page.evaluate(() => String(getSelection())), 'Select me alone')

  await page.evaluate(() => { app.announce('File saved'); app.announce('3 items left') })
  await page.waitForTimeout(200)
  const said = () => page.evaluate(() => app.sayings[0].textContent)
  const heard = await said()
  await page.waitForTimeout(7300)
  check('what was announced is all said, and does not stay on the page', [heard, await said()], ['File saved\n3 items left', ''])

  const folder = await page.evaluate(() => {
    const items = [
      { kind: 'file', getAsFile: () => new File([], 'Photos'), webkitGetAsEntry: () => ({ isDirectory: true }) },
      { kind: 'file', getAsFile: () => new File(['a'], 'a.png'), webkitGetAsEntry: () => ({ isDirectory: false }) },
    ]
    const sent = []
    const { send, wanting, local } = app.input
    app.input.send = (e) => sent.push(e.text)
    app.input.wanting = () => ({ id: 1n })
    app.input.local = () => [0, 0]
    app.input.drops.event({ type: 'drop', target: document.body, preventDefault() {}, dataTransfer: { types: ['Files'], items, files: items.map((i) => i.getAsFile()), getData: () => '' } })
    Object.assign(app.input, { send, wanting, local })
    return sent.map((t) => t.split('\x1e').map((part) => part.slice(1).split('\x1f')[0]))
  })
  check('a folder that is dropped is left out', folder, [['a.png']])
  await page.context().close()

  // Two apps in one page: each tells of its own selection alone.
  page = await openRepairs(browser)
  check('an app does not tell of the cursor in a field that is not its own', await page.evaluate(() => {
    const outside = document.body.appendChild(document.createElement('div'))
    const field = outside.appendChild(document.createElement('input'))
    const posted = []
    const { send } = app.input
    const { of } = app.views
    app.input.send = (e) => posted.push(e.kind)
    // What the elements of another app on the page say of themselves.
    app.views.of = () => ({ id: 1n, el: outside, field, wants: 0x80000 })
    field.focus()
    app.input.selected()
    app.views.of = of
    app.input.send = send
    return posted.length
  }), 0)
  await page.context().close()

  // A browser in Arabic, and a page that says nothing about its direction.
  page = await openRepairs(browser, { locale: 'ar-EG' })
  check('the direction follows the language where the page sets none', await page.evaluate(() => [app.env.rtl, getComputedStyle(view('page/sel').el).direction]), [true, 'rtl'])
  await page.evaluate(() => { document.documentElement.dir = 'ltr' })
  await wait(page)
  check('  and the page where it sets one', await page.evaluate(() => app.env.rtl), false)
  await page.context().close()

  page = await openRepairs(browser, {}, () => { document.documentElement.dir = 'rtl' })
  if (await page.evaluate(() => view('page/across').bars?.own)) {
    await page.evaluate(() => { view('page/across').scroller.scrollLeft = 200; view('page/across').bars.show() })
    await wait(page)
    check('a bar of our own that goes sideways stays in its view from right to left', await page.evaluate(() => {
      const bar = view('page/across').el.querySelector('.bn-bar-x').getBoundingClientRect()
      const box = view('page/across').el.getBoundingClientRect()
      return bar.left >= box.left - 1 && bar.right <= box.right + 1
    }), true)
  }
  await page.context().close()

  page = await openRepairs(browser)
  if (await page.evaluate(() => view('page/list').bars.own)) {
    const list = await box(page, 'page/list')
    await page.mouse.move(list.x + 50, list.y + 30)
    await page.waitForTimeout(1300)
    const shown = () => page.evaluate(() => view('page/list').el.querySelector('.bn-bar-y').classList.contains('bn-shown'))
    const faded = await shown()
    await page.mouse.move(list.x + list.w - 4, list.y + 12)
    check('a faded scroll bar comes back under the mouse', [faded, await shown()], [false, true])
  }
  await page.context().close()

  if (!isChromium) return
  page = await openRepairs(browser, { hasTouch: true })
  const cdp = await page.context().newCDPSession(page)
  const touch = (type, x, y) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchEnd' ? [] : [{ x, y }] })
  const drag = async (path, dx, dy, held = 0) => {
    const [x, y] = await center(page, path)
    await touch('touchStart', x, y)
    if (held) await page.waitForTimeout(held)
    for (let i = 1; i <= 6; i++) await touch('touchMove', x + dx * i, y + dy * i)
    await touch('touchEnd')
    await page.waitForTimeout(400)
  }
  const top = () => page.evaluate(() => { const s = view('page/list').scroller; const at = s.scrollTop; s.scrollTop = 0; return at })
  await log(page)
  await drag('page/list/row-3', 0, -15)
  check('a finger scrolls a list whose rows can be held down', await top() > 20, true)
  await log(page)
  await drag('page/list/row-2', 15, 0)
  check('  a row that goes sideways is swiped', [(await log(page)).includes('swiped true'), await top()], [true, 0])
  await drag('page/list/row-2', 0, -15)
  check('  and scrolls the list otherwise', await top() > 20, true)
  await log(page)
  await drag('page/list/row-4', 0, 12, 800)
  check('  one that took a finger held on it keeps it', [(await log(page)).includes('dragged'), await top()], [true, 0])
  await page.context().close()
}

/** One of the pages of hands.blood. */
async function openPage(browser, name, options = {}) {
  const page = await open(browser, options)
  await page.evaluate((name) => {
    const e = app.exports
    const bytes = new TextEncoder().encode(name)
    const at = e.blood_alloc(bytes.length, 16) >>> 0
    new Uint8Array(e.memory.buffer, at, bytes.length).set(bytes)
    e.check_page(app.handle, at, bytes.length)
    e.blood_free(at, bytes.length)
    app.tellEnv()
  }, name)
  await wait(page)
  await log(page)
  return page
}

/** Several fingers on the screen, by numbers. Chromium only. */
async function fingers(page) {
  const cdp = await page.context().newCDPSession(page)
  const down = new Map()
  const send = (type, points = [...down]) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: points.map(([id, [x, y]]) => ({ x, y, id })) })
  const hand = {
    put: async (id, x, y) => { down.set(id, [x, y]); await send('touchStart') },
    move: async (places) => { for (const [id, x, y] of places) down.set(id, [x, y]); await send('touchMove'); await page.waitForTimeout(16) },
    // Names the finger that goes, unless it is the last one.
    lift: async (id) => { const at = down.get(id); down.delete(id); await send('touchEnd', down.size ? [[id, at]] : []) },
    /** One finger from `x`, `y` by `dx`, `dy`. */
    swipe: async (x, y, dx, dy, { steps = 8, hold = 0, rest = 500 } = {}) => {
      await hand.put(1, x, y)
      for (let i = 1; i <= steps; i++) await hand.move([[1, x + (dx * i) / steps, y + (dy * i) / steps]])
      if (hold) await page.waitForTimeout(hold)
      await hand.lift(1)
      await page.waitForTimeout(rest)
    },
  }
  return hand
}
const scrolled = (page, p) => page.evaluate((p) => { const s = view(p).scroller; return [s.scrollLeft, s.scrollTop].map(Math.round) }, p)
const words = (page, p) => page.evaluate((p) => view(p).el.textContent, p)

/** Every button and finger is heard of. */
async function checkButtons(browser) {
  const page = await openPage(browser, 'hands')
  const b = await box(page, 'page/first/one')
  const at = [b.x + 10, b.y + 20]
  const place = `10 20 ${Math.round(at[0])} ${Math.round(at[1])}`
  await page.mouse.move(...at)
  await page.mouse.down({ button: 'middle' })
  await page.mouse.up({ button: 'middle' })
  await page.mouse.down()
  await page.mouse.down({ button: 'right' })
  await page.mouse.up()
  await page.mouse.up({ button: 'right' })
  check('every button of the mouse is told, and what is held', await log(page), [
    `one down 1 mouse 2 false ${place} 1`, `one up 1 mouse 0 false ${place} 1`, `one down 0 mouse 1 false ${place} 1`, `one down 2 mouse 5 false ${place} 1`,
    `one up 0 mouse 4 false ${place} 1`, `one up 2 mouse 0 false ${place} 1`,
  ])
  await click(page, 'page/first/tab', { button: 'middle' })
  check('a click with the middle button is one of its own', await log(page), ['closed'])
  await click(page, 'page/first/tab')
  check('  beside the usual', await log(page), ['tab'])
  if (isChromium) {
    const cdp = await page.context().newCDPSession(page)
    const [x, y] = await center(page, 'page/first/tab')
    const depth = await page.evaluate(() => { history.pushState(null, '', '#further'); return location.hash })
    for (const type of ['mousePressed', 'mouseReleased']) await cdp.send('Input.dispatchMouseEvent', { type, x, y, button: 'back', clickCount: 1 })
    await page.waitForTimeout(300)
    check('the button at the side goes back in the app, and the page stays', [await log(page), depth, await page.evaluate(() => location.hash)], [['back'], '#further', '#further'])
  }
  const pad = await center(page, 'page/first/pinched')
  await page.mouse.move(...pad)
  await page.keyboard.down('Control')
  await page.mouse.wheel(0, -100)
  await page.waitForTimeout(500)
  await page.keyboard.up('Control')
  // How far a step is, each browser says differently.
  const wheeled = (await log(page)).map((l) => l.split(' '))
  check('the wheel with Ctrl pinches', [wheeled.map((l) => l[1]), wheeled.at(-1)[2] > 105], [['start', 'move', 'end'], true])
  // As Safari tells of two fingers on a touchpad.
  const kept = await page.evaluate(() => {
    const { el } = view('page/first/pinched')
    const r = el.getBoundingClientRect()
    const fire = (type, scale, rotation) => { const e = Object.assign(new MouseEvent(type, { bubbles: true, cancelable: true, clientX: r.x + 5, clientY: r.y + 5 }), { scale, rotation }); el.dispatchEvent(e); return e.defaultPrevented }
    return [fire('gesturestart', 1, 0), fire('gesturechange', 1.5, 20), fire('gestureend', 1.5, 20)]
  })
  check('  and so do two fingers on a touchpad in Safari', [kept, await log(page)], [[true, true, true], ['pinch start 100 0 0', 'pinch move 150 20 0', 'pinch end 150 20 0']])
  check('fingers that move at once are not taken for one', await page.evaluate(() => {
    app.held++
    const { id } = view('page/first/one')
    for (const d of [1, 2, 2]) app.post({ kind: 7, id, code: 1, d })
    const n = app.queue.length
    app.queue.length = 0
    app.held--
    return n
  }), 2)
  await page.context().close()
}

/** Several fingers, and who gets one. */
async function checkFingers(browser) {
  if (!isChromium) return
  const page = await openPage(browser, 'hands', { hasTouch: true })
  const hand = await fingers(page)
  const [ax, ay] = await center(page, 'page/first/one')
  const [bx, by] = await center(page, 'page/first/two')
  await hand.put(1, ax, ay)
  await hand.put(2, bx, by)
  await hand.move([[1, ax + 5, ay + 5], [2, bx - 5, by]])
  await hand.lift(2)
  await hand.lift(1)
  const both = (await log(page)).map((l) => l.split(' ').filter((_, i) => i !== 8 && i !== 9).join(' '))
  // Which one moves first is the browser's business.
  check('two fingers are told apart', [...both.slice(0, 2), ...both.slice(2, 4).sort(), ...both.slice(4)], [
    'one down 0 touch 1 true 40 30 1', 'two down 0 touch 1 true 40 30 1', 'one move 0 touch 1 true 45 35 1', 'two move 0 touch 1 true 35 30 1', 'two up 0 touch 0 true 35 30 1', 'one up 0 touch 0 true 45 35 1',
  ])
  const [cx, cy] = await center(page, 'page/first/c')
  const [dx, dy] = await center(page, 'page/first/d')
  await hand.put(1, cx, cy)
  await hand.put(2, dx, dy)
  await hand.lift(2)
  await hand.lift(1)
  check('  and both press', await log(page), ['key d', 'key c'])
  const [px, py] = await center(page, 'page/first/pinched')
  await hand.put(1, px - 10, py)
  await hand.put(2, px + 10, py)
  for (const d of [15, 20]) await hand.move([[1, px - d, py], [2, px + d, py]])
  await hand.lift(1)
  await hand.lift(2)
  check('  or pinch', (await log(page)).filter((l) => !l.includes('move')), ['pinch start 100 0 2', 'pinch end 200 0 2'])
  await hand.put(1, ...(await center(page, 'page/first/held')))
  await page.waitForTimeout(650)
  await hand.lift(1)
  check('a finger that stays is a long press', await log(page), ['long'])
  const s = await box(page, 'page/first/small')
  await page.touchscreen.tap(s.x + 20, s.y + 5)
  check('a small button takes a tap beside it', await log(page), ['small'])

  const [lx, ly] = await center(page, 'page/lists/across')
  await hand.swipe(lx, ly, 0, -70)
  let t = await log(page)
  check('a list scrolls from a row that is dragged sideways', [(await scrolled(page, 'page/lists/across'))[1] > 30, t.filter((l) => !l.includes('drag') && !l.includes('glide') && !l.includes('rest'))], [true, []])
  check('  and tells how', [t[0], t.at(-1)], ['across drag', 'across rest'])
  const was = await scrolled(page, 'page/lists/across')
  await hand.swipe(lx, ly, 60, 4)
  check('  which stays as the row goes sideways', [await log(page), await scrolled(page, 'page/lists/across')], [['across start 5 0', 'across end 50 3'], was])
  await page.touchscreen.tap(lx, ly)
  check('  and can be pressed', (await log(page)).filter((l) => l.includes('pressed')).length, 1)

  const [ex, ey] = await center(page, 'page/lists/left')
  await hand.swipe(ex, ey, -40, 0)
  await hand.swipe(ex, ey, 40, 0)
  await hand.swipe(ex, ey, 0, -40)
  t = await log(page)
  check('one that goes only to the left leaves all other ways', [t.filter((l) => l.includes('start')).length, (await scrolled(page, 'page/lists/left'))[1] > 10], [1, true])
  const [ux, uy] = await center(page, 'page/lists/up')
  await page.evaluate(() => { view('page/lists/up').scroller.scrollTop = 100 })
  await wait(page)
  await log(page)
  await hand.swipe(ux, uy, 0, -40)
  const stays = await scrolled(page, 'page/lists/up')
  await hand.swipe(ux, uy - 30, 0, 60)
  t = await log(page)
  check('  and one that goes up leaves the way down', [t.filter((l) => l.includes('start')).length, stays[1], (await scrolled(page, 'page/lists/up'))[1] < 90], [1, 100, true])
  const [sx, sy] = await center(page, 'page/lists/still')
  await hand.swipe(sx, sy, 0, -50)
  await page.mouse.move(sx, sy)
  await page.mouse.wheel(0, 50)
  await page.waitForTimeout(200)
  check('what only the app scrolls stays', await scrolled(page, 'page/lists/still'), [0, 0])

  // What goes away under a finger is not heard of any more, and nothing is left of it.
  await hand.put(1, ax, ay)
  await log(page)
  await page.evaluate(() => { app.exports.check_show(app.handle, 0n) })
  await page.evaluate(() => { app.views.remove(view('page')) })
  await hand.move([[1, ax + 20, ay]])
  await hand.lift(1)
  check('a view may go under a finger', await page.evaluate(() => [app.input.fingers.all.size, failures.length]), [0, 0])
  await page.context().close()
}

/** Places to rest at, pulling, zooming and what stays in sight. */
async function checkScrolls(browser) {
  if (!isChromium) return
  const page = await openPage(browser, 'hands', { hasTouch: true })
  const hand = await fingers(page)
  const [x, y] = await center(page, 'page/more/pager')
  await hand.swipe(x + 40, y, -90, 0, { rest: 900 })
  check('a swipe goes to the next page, also over a list in it', await scrolled(page, 'page/more/pager'), [140, 0])
  let t = await log(page)
  check('  from a drag to rest', [t[0], t.at(-1)], ['pager drag', 'pager rest'])
  await hand.swipe(x + 60, y, -120, 0, { steps: 3, rest: 900 })
  check('  by one, however fast', await scrolled(page, 'page/more/pager'), [280, 0])
  await hand.swipe(x + 40, y, -30, 0, { hold: 200, rest: 900 })
  check('  and back from less than half', await scrolled(page, 'page/more/pager'), [280, 0])
  await hand.swipe(x, y, 0, -60)
  check('  while the list in it scrolls', [(await scrolled(page, 'page/more/pager/page-2'))[1] > 20, await scrolled(page, 'page/more/pager')], [true, [280, 0]])

  const [px, py] = await center(page, 'page/more/pulled')
  await log(page)
  await hand.put(1, px, py - 40)
  for (let i = 1; i <= 6; i++) await hand.move([[1, px, py - 40 + i * 20]])
  const pulled = [await words(page, 'page/more/past'), await page.evaluate(() => view('page/more/pulled').scroller.style.transform)]
  await hand.lift(1)
  await page.waitForTimeout(400)
  check('a finger pulls a list past its top', pulled, ['-60', 'translate(0px, 60px)'])
  check('  which asks for new ones, and goes back', [await log(page), await words(page, 'page/more/past'), await page.evaluate(() => view('page/more/pulled').scroller.style.transform)], [['reload'], '0', ''])
  await hand.swipe(px, py - 30, 0, 50)
  check('  but not after a short way', await log(page), [])
  await hand.swipe(px, py + 30, 0, -60)
  check('  and it scrolls up as ever', (await scrolled(page, 'page/more/pulled'))[1] > 20, true)

  const z = await box(page, 'page/more/zoomed')
  const [zx, zy] = [z.x + z.w / 2, z.y + z.h / 2]
  await hand.put(1, zx - 20, zy)
  await hand.put(2, zx + 20, zy)
  for (const d of [25, 30, 40]) await hand.move([[1, zx - d, zy], [2, zx + d, zy]])
  await hand.lift(1)
  await hand.lift(2)
  await page.waitForTimeout(400)
  check('two fingers zoom', [await words(page, 'page/more/zoom'), await scrolled(page, 'page/more/zoomed')], ['200', [70, 50]])
  const spot = await box(page, 'page/more/zoomed/in/spot')
  await page.touchscreen.tap(spot.x + 10, spot.y + 10)
  check('  and places are those of the content', [spot.w, await log(page)], [40, ['spot 5 5']])
  // Beside the spot, which has fingers for itself.
  await hand.swipe(zx + 50, zy + 35, -30, -20)
  const after = await scrolled(page, 'page/more/zoomed')
  check('  which one finger moves', after[0] > 75, true)
  await hand.put(1, zx - 10, zy)
  await hand.put(2, zx + 10, zy)
  for (const d of [30, 50, 60]) await hand.move([[1, zx - d, zy], [2, zx + d, zy]])
  const far = Number(await words(page, 'page/more/zoom'))
  await hand.lift(1)
  await hand.lift(2)
  await page.waitForTimeout(500)
  check('  a little past the most, and back', [far > 420 && far < 600, await words(page, 'page/more/zoom')], [true, '400'])
  await page.mouse.move(zx, zy)
  await page.keyboard.down('Control')
  for (let i = 0; i < 9; i++) await page.mouse.wheel(0, 100)
  await page.keyboard.up('Control')
  await wait(page)
  check('  and so does the wheel with Ctrl', [await words(page, 'page/more/zoom'), await scrolled(page, 'page/more/zoomed')], ['100', [0, 0]])
  await page.keyboard.press('z')
  await wait(page)
  check('  and the app', [await words(page, 'page/more/zoom'), await scrolled(page, 'page/more/zoomed')], ['300', [140, 100]])
  // The second finger comes while the browser scrolls with the first.
  await hand.put(1, z.x + 125, zy)
  for (let i = 1; i <= 4; i++) await hand.move([[1, z.x + 125, zy + i * 10]])
  await hand.put(2, z.x + 125, zy - 30)
  for (const d of [10, 20, 25]) await hand.move([[1, z.x + 125, zy + 40 - d], [2, z.x + 125, zy - 30 + d]])
  await hand.lift(2)
  await hand.lift(1)
  await page.waitForTimeout(500)
  check('  also with a finger that comes later', Number(await words(page, 'page/more/zoom')) < 200, true)

  const parts = await page.evaluate(async () => {
    const { scroller } = view('page/parts')
    const out = []
    for (const top of [0, 30, 100, 170, 400, 10000]) {
      scroller.scrollTop = top
      await new Promise((done) => setTimeout(done, 80))
      out.push(differences().out.filter((l) => !l.includes('more')))
    }
    scroller.scrollTop = 60
    await new Promise((done) => setTimeout(done, 80))
    const r = scroller.getBoundingClientRect()
    return [out, ['head', 'foot'].map((k) => { const h = view(`page/parts/part-0/${k}`).el.getBoundingClientRect(); return [h.top - r.top, r.bottom - h.bottom] })]
  })
  check('headers stay in sight where the core says', [parts[0].flat(), parts[1][0][0], parts[1][1][1]], [[], 5, 0])
  await page.evaluate(() => { app.exports.check_wide(app.handle); app.tellEnv() })
  await page.evaluate(() => view('page/parts').zoom.to(2, 0, 100, false))
  await wait(page)
  const large = await page.evaluate(() => { const r = view('page/parts').scroller.getBoundingClientRect(); const h = view('page/parts/part-0/head').el.getBoundingClientRect(); return [h.top - r.top, h.height] })
  check('  also zoomed, and it scrolls sideways then, too', [large, await page.evaluate(() => { const s = view('page/parts').scroller; s.scrollLeft = 50; return s.scrollLeft })], [[10, 40], 50])
  if (pictures) await page.screenshot({ path: path.join(pictures, 'hands.png') })
  // As `wheel` and `bar_inset` of its axes set them.
  const own = await page.evaluate(() => {
    const v = view('page/lists/left')
    Object.assign(v.axes, { wheel: 40, inset: [10, 3, 20, 0] })
    v.scroller.scrollTop = 0
    app.views.setBars(v)
    const [r, b] = [v.el, v.bars.bars[0].el].map((e) => e.getBoundingClientRect())
    const top = b.top - r.top
    v.scroller.scrollTop = 1e6
    v.bars.place()
    const low = v.bars.bars[0].el.getBoundingClientRect()
    v.scroller.scrollTop = 0
    return [top, r.right - b.right, Math.round(r.bottom - low.bottom)]
  })
  await page.mouse.move(...(await center(page, 'page/lists/left')))
  await page.mouse.wheel(0, 100)
  await page.waitForTimeout(300)
  check('bars keep from the edges, and a step of the wheel is as long as the app says', [own, await scrolled(page, 'page/lists/left')], [[10, 3, 20], [0, 40]])
  await page.context().close()
}

/** Components that nobody but the browser scrolls. */
async function checkComponents(browser) {
  const page = await openPage(browser, 'parts', isChromium ? { hasTouch: true } : {})
  // A keyboard on the screen covers the lower part of the page.
  const bottom = () => page.evaluate(() => app.views.stage.getBoundingClientRect().bottom - view('page/bar').el.getBoundingClientRect().bottom)
  const free = await bottom()
  await page.evaluate(() => {
    const r = app.root.getBoundingClientRect()
    Object.defineProperty(visualViewport, 'height', { configurable: true, get: () => r.bottom - 200 })
    visualViewport.dispatchEvent(new Event('resize'))
  })
  await wait(page)
  check('a bar stands on the keyboard of the screen', [free, await bottom()], [0, 200])
  await page.evaluate(() => { delete visualViewport.height; visualViewport.dispatchEvent(new Event('resize')) })
  await wait(page)
  if (!isChromium) { await page.context().close(); return }
  const hand = await fingers(page)
  const [x, y] = await center(page, 'page/feed')
  await log(page)
  await hand.swipe(x, y - 60, 0, 260, { hold: 50, rest: 800 })
  check('a finger pulls the list of the components for new ones', await log(page), ['reload'])
  await hand.swipe(x, y + 40, 0, -80, { rest: 800 })
  check('  and scrolls it up', [(await scrolled(page, 'page/feed/view'))[1] > 30, await log(page)], [true, []])
  const [px, py] = await center(page, 'page/pages')
  for (const [by, to] of [[-180, 300], [-200, 600], [180, 300], [-40, 300]]) {
    await hand.swipe(px, py, by, 0, { hold: Math.abs(by) < 50 ? 250 : 0, rest: 1300 })
    check(`  its pages rest at ${to}`, await scrolled(page, 'page/pages/view'), [to, 0])
  }
  const s = await box(page, 'page/slides')
  // Between its buttons.
  await hand.swipe(s.x + 230, s.y + 30, -180, 0, { rest: 1300 })
  check('a swipe turns a carousel by one slide', await log(page), ['slide 1'])
  await page.context().close()
}

/** What fields bring to the keyboard, and what they tell. */
async function checkFields(browser) {
  const page = await openPage(browser, 'fields')
  check('a field can have the focus from the start', await page.evaluate(() => app.views.focused() === view('page/chat').field), true)
  const said = (p) => page.evaluate((p) => { const f = view(p).field; return [f.type, ...['inputmode', 'autocapitalize', 'autocorrect', 'spellcheck', 'enterkeyhint', 'autocomplete'].map((n) => f.getAttribute(n) ?? '')].join(' ') }, p)
  check('fields bring the right keyboard', [await said('page/mail'), await said('page/sum'), await said('page/name'), await said('page/secret'), await said('page/keys'), await said('page/chat')], [
    'text email off off false next email', 'text decimal sentences    off', 'text  words off false  given-name', 'password  off off false  new-password', 'text none characters on true  ', 'textarea  sentences   send ',
  ])
  check('  and colors', await page.evaluate(() => {
    const cs = (p, e) => getComputedStyle(view(p).field, e)
    return [cs('page/name').caretColor, cs('page/name', '::selection').backgroundColor, cs('page/keys').caretColor]
  }), ['rgb(255, 0, 0)', 'rgb(0, 255, 0)', 'rgba(0, 0, 0, 0)'])

  await page.keyboard.type('hi')
  await wait(page)
  let t = await log(page)
  check('a field tells each key and where its caret is', [t.filter((l) => l.startsWith('typing')), t.filter((l) => /^caret \d+ \d+ true$/.test(l)).length >= 1], [['typing h', 'typing i'], true])
  const caret = await page.evaluate(() => { const f = view('page/chat').field; return [f.value, view('page/chat').caret] })
  const wide = await page.evaluate(() => { const c = document.createElement('canvas').getContext('2d'); const cs = getComputedStyle(view('page/chat').field); c.font = cs.font; return 4 + c.measureText('hi').width })
  check('  which is behind the letters', Math.abs(caret[1][0] - wide) < 1.5, true)
  await page.keyboard.press('Shift+Enter')
  await page.keyboard.type('ho')
  await page.keyboard.press('Alt+Enter')
  await page.keyboard.press('Backspace')
  await log(page)
  await page.keyboard.press('Enter')
  t = await log(page)
  check('Enter sends, and with Shift or Alt it breaks the line', [t.filter((l) => l.startsWith('sent')), await page.evaluate(() => view('page/chat').field.value)], [['sent hi/ho'], 'hi\nho'])
  // As a keyboard on the screen does it, without a key.
  await page.evaluate(() => { view('page/chat').field.dispatchEvent(new InputEvent('beforeinput', { inputType: 'insertLineBreak', bubbles: true, cancelable: true })) })
  check('  also on a screen', await log(page), ['typing Enter', 'sent hi/ho'])
  await click(page, 'page/does/insert')
  check('the app types into a field', await page.evaluate(() => view('page/chat').field.value), 'hi\nho[in]')
  await click(page, 'page/does/undo')
  // WebKit takes back more at once.
  check('  so that it can be undone', await page.evaluate((all) => { const { value } = view('page/chat').field; return all ? value : value.includes('[in]') }, name !== 'webkit'), name === 'webkit' ? false : 'hi\nho')
  await click(page, 'page/does/all')
  check('  and selects all', await page.evaluate(() => { const f = view('page/chat').field; return [f.selectionStart, f.value.length - f.selectionEnd] }), [0, 0])
  await log(page)
  if (isChromium) {
    const cdp = await page.context().newCDPSession(page)
    await cdp.send('Input.imeSetComposition', { text: 'ka', selectionStart: 2, selectionEnd: 2 })
    await cdp.send('Input.insertText', { text: 'ca' })
    check('what an input method composes is told', (await log(page)).filter((l) => l.startsWith('composing')).map((l) => l.trim()), ['composing ka', 'composing ca', 'composing'])
  }

  await click(page, 'page/grid/cell')
  await log(page)
  await page.keyboard.type('ab')
  await page.keyboard.press('ArrowUp')
  await page.keyboard.press('Control+c')
  await page.keyboard.press('ArrowLeft')
  await page.keyboard.type('x')
  await page.keyboard.press('Tab')
  check('some keys are the app\'s before they are the field\'s', [(await log(page)).filter((l) => l.startsWith('first')), await field(page, 'page/grid/cell'), await page.evaluate(() => app.views.focused() === view('page/grid/cell').field)], [['first ArrowUp', 'first c', 'first Tab'], 'axb|2', true])

  await page.evaluate(() => app.views.blur())
  await page.keyboard.type('q!')
  check('typing goes to a field while none has the focus', await page.evaluate(() => [view('page/chat').field.value.slice(-2), app.views.focused() === view('page/chat').field]), ['q!', true])

  // The text of an editor that draws itself, for readers.
  const text = () => page.evaluate(() => { const { el } = view('page/page-text').typing; return [el.value, el.selectionStart, el.selectionEnd] })
  await page.evaluate(() => view('page/page-text').target.focus())
  await page.keyboard.type('ab')
  check('a reader finds the text of an editor in its field', await text(), ['Gr\u00fc\u00dfe\nab', 8, 8])
  await page.keyboard.press('Backspace')
  check('  with every edit', await text(), ['Gr\u00fc\u00dfe\na', 7, 7])
  await log(page)
  await page.evaluate(() => view('page/page-text').typing.el.setSelectionRange(3, 5))
  await wait(page)
  check('  and moves the caret in it', await log(page), ['reader 4 7'])
  if (isChromium) {
    await page.evaluate(() => { const v = view('page/page-text'); v.target.blur(); v.typing.rest(); v.target.focus() })
    const cdp = await page.context().newCDPSession(page)
    await cdp.send('Input.imeSetComposition', { text: 'ni', selectionStart: 2, selectionEnd: 2 })
    await cdp.send('Input.insertText', { text: '\u4f60' })
    check('  while input methods work as before', [(await log(page)).filter((l) => l.startsWith('compose')).map((l) => l.trim()), await text()], [['compose ni', 'compose \u4f60', 'compose'], ['Gr\u00fc\u00dfe\na\u4f60', 8, 8]])
  }
  await page.context().close()

  const small = await openPage(browser, 'fields', { hasTouch: true, isMobile: isChromium })
  check('  on a phone it stands beside the field, whose keyboard would change it', await small.evaluate(() => { const v = view('page/page-text'); return app.touch ? [v.typing.el.value.length, v.el.querySelector('.bn-said')?.textContent] : [2, 'Gr\u00fc\u00dfe\n'] }), [2, 'Gr\u00fc\u00dfe\n'])
  if (isChromium) {
    const does = []
    for (const [p, dx] of [['hides', 15], ['hides', 60], ['unless', 15], ['unless', 60], ['stays', 60]]) {
      await small.evaluate(() => view('page/chat').field.focus())
      await log(small)
      const b = await box(small, `page/taps/${p}`)
      await small.touchscreen.tap(b.x + dx, b.y + 15)
      await wait(small)
      does.push([p, (await log(small)).some((l) => l.includes('pressed')), await small.evaluate(() => app.views.focused() === view('page/chat').field)].join(' '))
    }
    check('a tap beside a field does with the keyboard what the app says', does, ['hides false false', 'hides false false', 'unless true true', 'unless false false', 'stays false true'])
  }
  await small.context().close()
}

/** What is dropped says what it is as it hovers, and what is dragged out takes something along. */
async function checkGoods(browser) {
  const page = await openPage(browser, 'fields')
  const drag = (kind, name, ends) => page.evaluate(([kind, name, ends]) => {
    const { el } = view('page/inbox')
    const data = new DataTransfer()
    if (kind) data.items.add(new File(['x'], name, { type: kind }))
    else { data.setData('text/uri-list', '# a remark\r\nhttps://example.com/x'); data.setData('text/plain', 'https://example.com/x') }
    const r = el.getBoundingClientRect()
    const fire = (type) => { const e = new DragEvent(type, { dataTransfer: data, bubbles: true, cancelable: true, clientX: r.x + 3, clientY: r.y + 3 }); el.dispatchEvent(e); return e.defaultPrevented }
    const out = [fire('dragenter'), fire('dragover'), app.input.drops.may, app.views.find(id('page/offer'))?.el.textContent ?? '']
    if (ends) fire(ends)
    return out
  }, [kind, name, ends])
  check('an app says what may be dropped while it hovers', await drag('image/png', 'a.png', 'drop'), [true, true, true, '1 true'])
  check('  and gets it with an address', await log(page), ['dropped [a.png] [] true'])
  check('  and refuses the rest', await drag('text/csv', 'a.csv', 'dragleave'), [true, true, false, '1 false'])
  await page.waitForTimeout(150)
  check('  until it is gone', [await page.evaluate(() => !!app.views.find(id('page/offer'))), await log(page)], [false, []])
  await drag('', '', 'drop')
  check('links are goods, too', await log(page), ['dropped [] [https://example.com/x] true'])
  const [from, to] = [await center(page, 'page/given'), await center(page, 'page/inbox')]
  await page.mouse.move(...from)
  await page.mouse.down()
  await page.mouse.move(from[0] + 10, from[1])
  await page.mouse.move(...to, { steps: 4 })
  await page.mouse.up()
  await page.waitForTimeout(200)
  check('what is dragged out takes its text along', await log(page), ['dropped [] [https://example.com/given] true'])
  await page.context().close()
}

async function main() {
  await new Promise((done) => server.listen(0, done))
  const browser = await engine.launch(isChromium ? { ignoreDefaultArgs: ['--hide-scrollbars'] } : {})
  console.log(`${name} ${browser.version()}`)
  const parts = { buttons: checkButtons, fingers: checkFingers, scrolls: checkScrolls, components: checkComponents, fields: checkFields, goods: checkGoods, repairs: checkRepairs, typing: checkTyping, tabs: checkTabs, keys: checkKeys, selection: checkSelection, parts: checkParts, mirror: checkMirror, around: checkAround, language: checkLanguage, own: checkOwn, whole: checkWhole, trees: checkTrees, controls: checkControls, pointer: checkPointer, overlays: checkOverlays, dialog: checkDialog, page: checkPage, harm: checkHarm, many: checkMany, composing: checkComposing, drops: checkDrops, motion: checkMotion, touch: checkTouch, embedded: checkEmbedded, roles: checkRoles, pictures: checkPictures, bars: checkBars, html: checkHtml, moves: checkMoves, escape: checkEscape, asked: checkAsked, two: checkTwo, end: checkEnd }
  for (const [name, part] of Object.entries(parts)) if (!process.env.ONLY || process.env.ONLY.split(',').includes(name)) await part(browser)
  await browser.close()
  server.close()
  console.log(`${passed} passed, ${failed} failed`)
  process.exit(failed ? 1 : 0)
}
main().catch((e) => { console.error(e); process.exit(1) })
