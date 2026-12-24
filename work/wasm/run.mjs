// Runs the checks of main.blood: node run.mjs CHECKS.wasm
import { readFileSync } from 'node:fs'
import { getentropy } from './random.js'

const module = new WebAssembly.Module(readFileSync(process.argv[2]))
let failed = 0
const check = (ok, what) => {
  console.log(`${ok ? 'ok   ' : 'FAIL '} ${what}`)
  if (!ok) failed++
}

let app
app = new WebAssembly.Instance(module, { env: { getentropy: getentropy(() => app.memory) } }).exports
app.__wasm_call_ctors?.()

const room = 200
const at = app.blood_alloc(room, 1)
const words = (name) => {
  const length = Number(app[name](at, room))
  return new TextDecoder().decode(new Uint8Array(app.memory.buffer, Number(at), length))
}

const names = WebAssembly.Module.imports(module).map((i) => `${i.module}.${i.name}`)
check(names.join() === 'env.getentropy', 'nothing but random bytes is asked of the page')
const said = words('check_work')
check(said === 'got 8, line 0, line 1, line 2, got 3', `work is done in turn, in order and without what was replaced: ${said}`)
const ids = Array.from({ length: 100 }, () => words('check_random'))
check(ids.every((id) => /^[\da-f]{8}-[\da-f]{4}-4[\da-f]{3}-[89ab][\da-f]{3}-[\da-f]{12}$/.test(id)), `an app gets random ids: ${ids[0]}`)
check(new Set(ids).size === ids.length, 'and another one each time')
process.exit(failed ? 1 : 0)
