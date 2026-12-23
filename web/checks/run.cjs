// Drives the app of main.blood in Chromium with real clicks and keys, and compares what stands on
// the page with what the core declared. Exits 1 if anything differs.
//
//     node run.cjs DIR [PICTURES]
//
// DIR is what web/build.sh wrote. PICTURES is a folder for screenshots. Needs Playwright.

const fs = require('fs')
const http = require('http')
const path = require('path')
const { chromium } = require('playwright')

const [dir, pictures] = process.argv.slice(2)
if (!dir) { console.error('usage: node run.cjs DIR [PICTURES]'); process.exit(2) }

const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' }
const server = http.createServer((q, s) => {
  if (q.url === '/late.svg') {
    // After the first layout.
    setTimeout(() => s.writeHead(200, { 'content-type': 'image/svg+xml' }).end('<svg xmlns="http://www.w3.org/2000/svg" width="40" height="20"><rect width="40" height="20" fill="#00f"/></svg>'), 200)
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
    if (event.kind !== 19 && event.kind !== 20) { posted.push(event.kind); last[event.kind] = event }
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
      if (v.el.parentElement !== (parent === '0' ? app.views.stage : app.views.find(BigInt(parent))?.holder)) out.push(`${line} is in another view`)
      const r = v.el.getBoundingClientRect()
      const got = [r.left - stage.left, r.top - stage.top, r.width, r.height]
      const want = place.map(Number)
      if (got.some((x, i) => Math.abs(x - want[i]) > 0.51)) out.push(`${line} stands at ${got}`)
      // Text needs no more lines than when the core asked for its size. Frames stand on whole
      // pixels, so there can be up to one more pixel of room and a line less.
      if (v.kind === 1) {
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
  const context = await browser.newContext({ viewport: { width: 700, height: 640 }, ...options })
  const page = await context.newPage()
  page.on('pageerror', (e) => { failed++; console.log(`FAIL  error on the page: ${e.stack}`) })
  await page.goto(`http://localhost:${server.address().port}/`)
  await page.waitForFunction(() => window.app?.ready ?? window.app)
  await page.evaluate(helpers)
  return page
}

const wait = (page) => page.evaluate(() => new Promise((done) => requestAnimationFrame(() => requestAnimationFrame(done))))

async function checkTrees(browser) {
  // The page of a real screen this dense rounds other than the emulated one.
  const dense = await chromium.launch({ args: ['--force-device-scale-factor=1.25'] })
  for (const [name, options, prepare, on = browser] of [
    ['at one pixel a point', {}],
    ['at two pixels a point', { deviceScaleFactor: 2 }],
    ['at one and a quarter', { viewport: null, deviceScaleFactor: undefined }, null, dense],
    ['at three quarters more', { deviceScaleFactor: 1.75 }],
    ['from right to left', {}, () => { document.documentElement.dir = 'rtl' }],
  ]) {
    const page = await open(on, options)
    if (prepare) await page.evaluate(prepare)
    const { wrong, views } = await page.evaluate(() => trees(1, 401))
    check(`400 random trees ${name}, ${views} views in all, stand where the core put them`, wrong, '')
    await wait(page)
    check('  updates made by the app are not events', await page.evaluate(() => posted), [])
    check('  and nothing failed', await page.evaluate(() => failures), [])
    await page.context().close()
  }
  await dense.close()
}

const state = (page) => page.evaluate(() => state())
const log = async (page) => (await state(page)).log
/** The place of the view at `p` on the page. */
const box = (page, p) => page.evaluate((p) => { const r = view(p).el.getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height } }, p)
const center = async (page, p) => { const b = await box(page, p); return [b.x + b.w / 2, b.y + b.h / 2] }
const click = async (page, p, options) => page.mouse.click(...(await center(page, p)), options)
/** Text and cursor of the field at `p`. */
const field = (page, p) => page.evaluate((p) => { const f = view(p).field; return `${f.value}|${f.selectionStart}` }, p)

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
  check('a press as the view hears it', await log(page), ['card hover true', 'card active true', 'card focus true false', 'card active false', 'card press 1 0', 'card hover false'])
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
  check('  with keys, and the focus to be seen', await log(page), ['card hover true', 'card focus false false', 'card focus true true', 'card press 1 0', 'card press 1 0'].slice(1))
  check('  drawn by the page, as the app draws none', await page.evaluate(() => { const el = view('page/card').el; return [el.classList.contains('bn-ring'), getComputedStyle(el).outlineStyle] }), [true, 'solid'])

  await page.evaluate(() => app.views.focused().blur())
  const pad = await box(page, 'page/pad')
  const at = (dx, dy) => [pad.x + dx, pad.y + dy]
  await page.mouse.move(...at(50, 10))
  check('a pointer over a view', (await log(page)).slice(2), ['pad hover 50 10 1 0'])
  await page.mouse.down()
  await page.mouse.move(...at(150, -20))
  await page.keyboard.down('Shift')
  await page.mouse.up()
  await page.keyboard.up('Shift')
  check('  is its own while it is held', await log(page), ['pad down 50 10 1 0', 'pad move 150 -20 1 0', 'pad up 150 -20 1 1'])
  await page.mouse.move(...at(5, 5))
  await page.mouse.down()
  await page.mouse.up()
  await page.mouse.down()
  await page.mouse.up()
  check('  and presses are counted', (await log(page)).filter((l) => l.includes('down')), ['pad down 5 5 1 0', 'pad down 5 5 2 0'])
  await page.mouse.click(...at(7, 8), { button: 'right' })
  check('  the other button opens a menu', (await log(page)).filter((l) => !l.includes('hover')), ['pad context 7 8'])
  await page.evaluate(() => view('page/pad').el.focus())
  await page.keyboard.press('Shift+F10')
  await page.keyboard.press('ContextMenu')
  check('  as do two keys', await log(page), ['pad context 50 20', 'pad context 50 20'])
  await page.mouse.move(...at(7, 8))
  await log(page)
  await page.mouse.wheel(0, 120)
  // Playwright makes steps only.
  await page.evaluate(() => view('page/pad').el.dispatchEvent(new WheelEvent('wheel', { deltaX: 3, deltaY: 25, wheelDeltaX: -9, wheelDeltaY: -75, bubbles: true, cancelable: true })))
  await wait(page)
  check('  the wheel turns by steps and by points', await log(page), ['pad wheel 0 1 false', 'pad wheel 3 25 true'])

  const list = await center(page, 'page/list')
  await page.mouse.move(...list)
  await page.mouse.wheel(0, 100)
  await page.waitForFunction(() => view('page/list').scroller.scrollTop === 100)
  await wait(page)
  check('a list is scrolled by the browser and says so', (await state(page)).list, '100')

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
  await page.getByText('Two').click()
  const names = []
  for (let i = 0; i < 4; i++) { await page.keyboard.press(i < 3 ? 'Tab' : 'Shift+Tab'); names.push(await page.evaluate(() => app.views.focused().textContent)) }
  check('Tab stays inside', names, ['One', 'Two', 'One', 'Two'])
  await page.context().close()
}

/** Text that is put together before it is final, as for Japanese. */
async function checkComposing(browser) {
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
  await drop('page/pad', 'some text')
  check('text can be dropped', await log(page), ['pad over true', 'pad text some text'])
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
  check('  the commands that came with it', [await page.title(), await page.evaluate(() => navigator.clipboard.readText())], ['Glide true', 'copied \u00e9'])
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
  await page.keyboard.press('l')
  const soon = await log(page)
  await page.waitForTimeout(90)
  check('a message comes later', [soon, await log(page)], [[], ['later']])
  await page.context().close()
}

/** What is left of the page and what a second app on it hears. */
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
  const devtools = await page.context().newCDPSession(page)
  await devtools.send('Emulation.setSafeAreaInsetsOverride', { insets: { top: 30, right: 0, bottom: 20, left: 10 } })
  const insets = () => page.evaluate(() => app.insets().split('\x1f'))
  check('what a notch takes of the app', await insets(), ['30', '0', '0', '10', '0'])
  await page.evaluate(() => Object.defineProperty(window, 'visualViewport', { value: { height: 300, offsetTop: 0, scale: 1 } }))
  check('  and a keyboard on screen', await insets(), ['30', '0', '0', '10', '260'])

  await page.evaluate(() => {
    window.opened = []
    window.open = (url) => { opened.push(url) }
    // Stays on the page, and notes whether the browser would have followed the link.
    addEventListener('click', (e) => { opened.push(e.defaultPrevented ? 'kept' : 'left'); e.preventDefault() })
    app.exports.check_pictures(app.handle)
    app.tellEnv()
  })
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

async function checkEnd(browser) {
  const page = await open(browser)
  await page.focus('#beside')
  await page.keyboard.type('x')
  check('keys pressed in another field of the page are not the app\'s', await log(page), [])
  await page.evaluate(() => document.activeElement.blur())
  await page.keyboard.press('x')
  check('  the others are', await log(page), ['x'])
  await click(page, 'page/top/quit')
  check('an app that quits leaves nothing', await page.evaluate(() => [ended, app.root.childElementCount]), [1, 0])
  await page.keyboard.press('x')
  await page.mouse.click(20, 20)
  check('  and does nothing more', await page.evaluate(() => failures), [])
  await page.context().close()
}

async function checkTouch(browser) {
  const page = await open(browser, { hasTouch: true })
  const cdp = await page.context().newCDPSession(page)
  const touch = (type, x, y) => cdp.send('Input.dispatchTouchEvent', { type, touchPoints: type === 'touchEnd' ? [] : [{ x, y }] })
  await page.touchscreen.tap(...(await center(page, 'page/card')))
  check('a tap presses, without hover', await log(page), ['card active true', 'card active false', 'card focus true false', 'card press 1 0'])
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
  await page.context().close()
}

async function checkPictures(browser) {
  const page = await open(browser, { deviceScaleFactor: 2 })
  await page.evaluate(() => { app.exports.check_pictures(app.handle); app.tellEnv() })
  const sizes = () => page.evaluate(() => ['own', 'wide', 'dense', 'cover', 'tint', 'free'].map((k) => view(`page/${k}`).el).map((e) => `${e.offsetWidth}x${e.offsetHeight}`))
  check('an image has no size before it is there', (await sizes()).slice(0, 3), ['0x0', '80x0', '0x0'])
  await page.waitForTimeout(400)
  check('  then the page makes room for it', await sizes(), ['40x20', '80x40', '20x10', '30x30', '40x20', '60x40'])
  check('  and what is below stands below it', await page.evaluate(() => differences().out), [])
  const colors = async () => {
    const shot = (await page.screenshot({ scale: 'device' })).toString('base64')
    return page.evaluate(async (shot) => {
      const img = new Image()
      img.src = `data:image/png;base64,${shot}`
      await img.decode()
      const c = new OffscreenCanvas(img.width, img.height).getContext('2d')
      c.drawImage(img, 0, 0)
      const at = (key, x, y) => { const r = view(`page/${key}`).el.getBoundingClientRect(); return [...c.getImageData(Math.round((r.x + x) * 2), Math.round((r.y + y) * 2), 1, 1).data.slice(0, 3)].map((x) => x.toString(16).padStart(2, '0')).join('') }
      // The free image is 20 by 10 points in the middle of 60 by 40.
      return { own: at('own', 5, 5), cover: at('cover', 15, 2), tint: at('tint', 20, 10), free: [at('free', 30, 20), at('free', 18, 20), at('free', 30, 13)], canvas: [at('canvas', 25, 10), at('canvas', 70, 10), at('canvas', 10, 45)] }
    }, shot)
  }
  check('  in their colors', await colors(), { own: '0000ff', cover: '0000ff', tint: '00ff00', free: ['0000ff', 'ffffff', 'ffffff'], canvas: ['ff0000', '0000ff', '000000'] })
  await page.emulateMedia({ colorScheme: 'dark' })
  await wait(page)
  check('  text without a color follows the theme', (await colors()).canvas[2], 'ffffff')
  check('  a drawing has a pixel for each of the screen', await page.evaluate(() => { const c = view('page/canvas').canvas; return [c.width, c.height] }), [197, 116])
  const wide = () => page.evaluate(() => view('page/font').el.offsetWidth)
  const before = await wide()
  await page.evaluate(async () => {
    // A font made here: DejaVu's letters by another name, as every one is as wide as the next.
    const f = new FontFace('Late', 'local("DejaVu Sans Mono")')
    document.fonts.add(f)
    await f.load()
  })
  await wait(page)
  check('a font that comes in later is measured again', [before < 60, await wide()], [true, 85])
  await page.evaluate(() => app.setTheme('light'))
  await wait(page)
  check('  a page can keep its theme', (await colors()).canvas[2], '000000')
  await page.keyboard.press('f')
  const [failure] = await page.evaluate(() => failures)
  check('an app that fails says where and stops', [/the app stopped: bounds_check in/.test(failure), await page.evaluate(() => app.closed)], [true, true])
  await page.context().close()
}

async function checkBars(browser) {
  const page = await open(browser)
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
  check('what assistive technology sees', await page.locator('#app').ariaSnapshot(), fs.readFileSync(path.join(__dirname, 'roles.txt'), 'utf8').trim())
  await page.context().close()
}

async function main() {
  await new Promise((done) => server.listen(0, done))
  const browser = await chromium.launch({ ignoreDefaultArgs: ['--hide-scrollbars'] })
  const parts = { trees: checkTrees, controls: checkControls, pointer: checkPointer, overlays: checkOverlays, composing: checkComposing, drops: checkDrops, motion: checkMotion, touch: checkTouch, roles: checkRoles, pictures: checkPictures, bars: checkBars, html: checkHtml, moves: checkMoves, asked: checkAsked, end: checkEnd }
  for (const [name, part] of Object.entries(parts)) if (!process.env.ONLY || process.env.ONLY.split(',').includes(name)) await part(browser)
  await browser.close()
  server.close()
  console.log(`${passed} passed, ${failed} failed`)
  process.exit(failed ? 1 : 0)
}
main().catch((e) => { console.error(e); process.exit(1) })
