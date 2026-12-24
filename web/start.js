// Starts the app of this folder in the element `app`. Kept apart from js/native.js, and in the words of older
// browsers, so that one which cannot read that says so instead of showing nothing.
const root = document.getElementById('app')

function plain(error) {
  const p = document.createElement('p')
  p.className = 'plain'
  p.setAttribute('role', 'alert')
  p.textContent = 'This app could not be loaded. It needs Safari 16.4, Chrome or Edge 111, Firefox 113 or a newer browser. (' + error.message + ')'
  root.replaceChildren(p)
}

// What fails later, `run` itself says on the page.
import('./js/native.js').then((native) => native.run('app.wasm', root).catch((error) => console.error(error)), plain)
