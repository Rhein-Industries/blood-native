// The images of an app by address, each loaded once.

export class Images {
  /** `changed(uri)` is called when an image has come in. */
  constructor(changed) {
    this.known = new Map()
    this.changed = changed
  }

  get(uri) {
    let i = this.known.get(uri)
    if (!i) {
      const el = new Image()
      i = { el, ready: false }
      this.known.set(uri, i)
      el.onload = () => {
        i.ready = true
        this.changed(uri)
      }
      // Asked for again the next time something wants it.
      el.onerror = () => {
        this.known.delete(uri)
        console.warn(`native: no image at ${uri.slice(0, 200)}`)
      }
      el.src = uri
      // A `data:` address may be there at once.
      if (el.complete && el.naturalWidth > 0) i.ready = true
    }
    return i
  }
}
