// Starts the app of this folder in the element `app`. Kept apart from js/native.js, and in the words of older
// browsers, so that one which cannot read that says so instead of showing nothing.
//
// What the page brings along: an element `<script type="application/json" id="bn-data">` with data for the app
// (`web.start_data`), and `data-module` at the element of this script, the name of a module whose `export default`
// has options for `run`, or is a function that is given the folder of the site and returns them.
const root = document.getElementById('app')
// Not the folder of the page, which may have been opened at a deeper address of the app.
const base = new URL('.', import.meta.url).href

function plain(error) {
  const p = document.createElement('p')
  p.className = 'plain'
  p.setAttribute('role', 'alert')
  p.textContent = 'This app could not be loaded. It needs Safari 16.4, Chrome or Edge 111, Firefox 113 or a newer browser. (' + error.message + ')'
  root.replaceChildren(p)
}

function own() {
  const name = document.querySelector('script[data-module]')
  if (!name) return Promise.resolve({})
  return import(new URL(name.dataset.module, base).href).then((module) => (typeof module.default === 'function' ? module.default(base) : module.default))
}

const data = document.getElementById('bn-data')
const options = { base: base }
if (data) options.data = data.textContent

// What fails later, `run` itself says on the page.
Promise.all([import('./js/native.js'), own()]).then(
  (all) => all[0].run(base + 'app.wasm', root, Object.assign(options, all[1])).catch((error) => console.error(error)), plain)
