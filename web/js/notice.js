// What a page says while its app loads, and when there is none.

const WORDS = { loading: 'Loading', failed: 'This app could not start.', stopped: 'This app has stopped.', again: 'Reload' }

export class Notice {
  /** Says things in `root`, in the words of the page if it has some. */
  constructor(root, words) {
    this.root = root
    this.words = { ...WORDS, ...words }
    this.el = null
  }

  show(el) {
    this.close()
    this.el = el
    this.root.append(el)
  }

  /** A turning ring, which comes only after a moment: most apps are there before. */
  loading() {
    const el = document.createElement('div')
    el.className = 'bn-notice bn-loading'
    const ring = el.appendChild(document.createElement('div'))
    ring.className = 'bn-spinner'
    ring.setAttribute('role', 'progressbar')
    ring.setAttribute('aria-label', this.words.loading)
    this.show(el)
  }

  /** `error` in place of the app, or over what is left of one that had `started`. */
  failed(error, started) {
    const el = document.createElement('div')
    el.className = `bn-notice bn-failed${started ? ' bn-stopped' : ''}`
    el.setAttribute('role', 'alert')
    const say = (tag, name, text) => Object.assign(el.appendChild(document.createElement(tag)), { className: name, textContent: text })
    say('strong', '', started ? this.words.stopped : this.words.failed)
    say('p', '', error?.message || String(error))
    const again = say('button', 'bn-control bn-button', this.words.again)
    again.type = 'button'
    again.addEventListener('click', () => location.reload())
    this.show(el)
  }

  close() {
    this.el?.remove()
    this.el = null
  }
}
