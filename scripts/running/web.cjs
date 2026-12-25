// Drives the app of main.blood in Chromium: web.cjs FOLDER_OF_THE_SITE
const fs = require('fs'), http = require('http'), path = require('path')
const { chromium } = require('playwright')

const dir = process.argv[2]
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.css': 'text/css', '.json': 'application/json' }
const server = http.createServer((q, s) => {
  const file = path.join(dir, q.url === '/' ? 'index.html' : decodeURIComponent(q.url.split('?')[0]))
  if (!fs.existsSync(file) || fs.statSync(file).isDirectory()) return s.writeHead(404).end('nothing here')
  s.writeHead(200, { 'content-type': TYPES[path.extname(file)] ?? 'text/plain' }).end(fs.readFileSync(file))
})

const lines = []
const fail = (why) => { console.error(`FAILED: ${why}\n${lines.join('\n')}`); process.exit(1) }
const until = async (what, holds) => {
  for (let i = 0; i < 200; i++) { if (await holds()) return; await new Promise((r) => setTimeout(r, 50)) }
  fail(`${what} did not come about`)
}

server.listen(0, async () => {
  const browser = await chromium.launch()
  const context = await browser.newContext()
  const open = async () => {
    const page = await context.newPage()
    page.on('console', (m) => lines.push(`${m.type()}: ${m.text()}`))
    page.on('pageerror', (e) => lines.push(`thrown: ${e.message}`))
    await page.goto(`http://localhost:${server.address().port}/`)
    return page
  }
  const has = (page, text) => () => page.evaluate((t) => document.body.innerText.includes(t), text)
  const one = await open()
  await until('the first line', () => lines.some((l) => l.startsWith('info: start count=0 version=2.3.4 build=7')))
  await until('a detail', () => lines.includes('debug: a detail'))
  await until('the page', has(one, 'count 0'))
  await one.getByText('Up', { exact: true }).click()
  await until('the count', has(one, 'count 1'))
  await one.getByText('Read', { exact: true }).click()
  await until('the file', has(one, 'text hello from a file'))
  await until('the line about it', () => lines.includes('warning: reader: read text="hello from a file"'))
  await one.keyboard.press('m')
  await until('the missing file', has(one, 'there is no such file'))
  const two = await open()
  await until('the kept count', has(two, 'count 1'))
  await two.keyboard.press('t')
  await until('the theme here', has(two, 'theme dark'))
  await until('the theme in the other tab', has(one, 'theme dark'))
  await two.reload()
  await until('the theme after a reload', has(two, 'theme dark'))
  await one.keyboard.press('x')
  await until('the reason of a trap', () => lines.some((l) => /bounds_check/.test(l)))
  await browser.close()
  server.close()
})
