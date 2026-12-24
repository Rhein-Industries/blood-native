// The images of an app by address, each loaded once.

/** How many are kept. Those not asked for the longest go first; what is on screen has its own. */
const MOST = 1000

export class Images {
  /** `changed(uri)` is called when an image has come in, and `resolve(uri)` gives the whole address of one. */
  constructor(changed, resolve = (uri) => uri) {
    this.known = new Map()
    this.changed = changed
    this.resolve = resolve
  }

  get(uri) {
    let i = this.known.get(uri)
    if (!i) {
      const el = new Image()
      i = { el, ready: false, done: [] }
      this.known.set(uri, i)
      el.onload = () => {
        i.ready = true
        this.changed(uri)
        for (const f of i.done.splice(0)) f(true)
      }
      // Asked for again the next time something wants it.
      el.onerror = () => {
        this.known.delete(uri)
        console.warn(`native: no image at ${uri.slice(0, 200)}`)
        for (const f of i.done.splice(0)) f(false)
      }
      el.src = this.resolve(uri)
      // A `data:` address may be there at once.
      if (el.complete && el.naturalWidth > 0) i.ready = true
      this.drop()
    } else {
      this.known.delete(uri)
      this.known.set(uri, i)
    }
    return i
  }

  /** Calls `f` once it is known whether the image can be shown. */
  whenDone(uri, f) {
    const i = this.get(uri)
    if (i.ready) f(true)
    else i.done.push(f)
  }

  drop() {
    for (const [uri, i] of this.known) {
      if (this.known.size <= MOST) return
      if (i.ready) this.known.delete(uri)
    }
  }
}
