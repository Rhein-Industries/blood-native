// Ported from nsh crates/nsh-platform-web/web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// The files that the browser keeps for the app, in its origin private file system: see web/files.blood.

/** Says what went wrong with a status that web/files.blood names. */
const failed = (status, message) => Object.assign(new Error(message), { status })

const STATUS = { NotFoundError: 404, TypeMismatchError: 409, InvalidModificationError: 409, NoModificationAllowedError: 409, QuotaExceededError: 507, NotSupportedError: 501 }

/** The names in a path. None may lead out of the app's folder. */
function steps(path) {
  const all = path.split('/').filter((s) => s && s !== '.')
  if (all.some((s) => s === '..' || s.includes('\\'))) throw failed(0, `${path} is no path inside the app's folder`)
  return all
}

export class Disk {
  /** `name` tells this app from others of the same server. */
  constructor(name) {
    this.name = name
    this.last = Promise.resolve()
  }

  /** Does `what` once all is done that was asked before. Gives the body of the answer and what it has besides. */
  ask(what, path, more, bytes) {
    const done = this.last.then(async () => {
      try {
        return await this[what](steps(path), more, bytes)
      } catch (error) {
        const status = error.status ?? STATUS[error.name] ?? 0
        throw failed(status, status === 404 ? `there is nothing at ${path}` : error.message || error.name)
      }
    })
    this.last = done.catch(() => {})
    return done
  }

  /** The app's own folder. */
  root() {
    if (!navigator.storage?.getDirectory) throw failed(501, 'this browser keeps no files for a page, or only for one that came over HTTPS')
    // Any text becomes a name that a folder can have.
    this.folder ??= navigator.storage.getDirectory()
      .then((all) => all.getDirectoryHandle('native-files', { create: true }))
      .then((all) => all.getDirectoryHandle(encodeURIComponent(this.name).replaceAll('.', '%2E'), { create: true }))
    return this.folder.catch((error) => { this.folder = null; throw error })
  }

  async into(names, create = false) {
    let folder = await this.root()
    for (const name of names) folder = await folder.getDirectoryHandle(name, { create })
    return folder
  }

  /** What is at a path: the folder it is in, and itself. */
  async find(names) {
    if (!names.length) return { inside: null, at: await this.root() }
    const inside = await this.into(names.slice(0, -1))
    const name = names.at(-1)
    try {
      return { inside, name, at: await inside.getFileHandle(name) }
    } catch (error) {
      if (error.name !== 'TypeMismatchError') throw error
      return { inside, name, at: await inside.getDirectoryHandle(name) }
    }
  }

  async file(names) {
    const { at } = await this.find(names)
    if (at.kind !== 'file') throw failed(409, 'this is a folder')
    return at.getFile()
  }

  async read(names, most) {
    const file = await this.file(names)
    if (file.size > Number(most)) throw failed(413, `the file has ${file.size} bytes, which is more than ${most}`)
    return { body: await file.arrayBuffer() }
  }

  async write(names, _, bytes) {
    if (!names.length) throw failed(409, 'this is a folder')
    const inside = await this.into(names.slice(0, -1), true)
    if (!FileSystemFileHandle.prototype.createWritable) return this.writeAside(names, bytes)
    const handle = await inside.getFileHandle(names.at(-1), { create: true })
    const out = await handle.createWritable()
    try {
      await out.write(bytes)
      await out.close()
    } catch (error) {
      await out.abort().catch(() => {})
      throw error
    }
    return {}
  }

  /** Older Safaris let only a worker write. */
  async writeAside(names, bytes) {
    this.writer ??= new Worker(new URL('./writer.js', import.meta.url))
    const { writer } = this
    // Written beside the old one and then moved, so that no half of it is ever there.
    const part = `${names.at(-1)}.part-native`
    const folder = ['native-files', encodeURIComponent(this.name).replaceAll('.', '%2E'), ...names.slice(0, -1)]
    const answer = await new Promise((done, fail) => {
      writer.onmessage = (e) => done(e.data)
      writer.onerror = (e) => fail(failed(501, e.message || 'this browser lets nobody write files'))
      writer.postMessage({ folder, name: part, bytes }, [bytes.buffer])
    })
    const inside = await this.into(names.slice(0, -1))
    try {
      if (answer) throw Object.assign(new Error(answer.message), { name: answer.name })
      await (await inside.getFileHandle(part)).move(inside, names.at(-1))
    } catch (error) {
      await inside.removeEntry(part).catch(() => {})
      throw error
    }
    return {}
  }

  async remove(names, whole) {
    if (!names.length) throw failed(409, 'this is the folder of the app')
    const { inside, name } = await this.find(names)
    await inside.removeEntry(name, { recursive: !!whole })
    return {}
  }

  async move(names, path) {
    const target = steps(path)
    if (!names.length || !target.length) throw failed(409, 'this is the folder of the app')
    const { at } = await this.find(names)
    const there = await this.find(target).catch((error) => { if (error.name !== 'NotFoundError') throw error })
    if (there && await there.at.isSameEntry(at)) return {}
    if (there && (there.at.kind !== 'file' || at.kind !== 'file')) throw failed(409, `there is something at ${path} already`)
    const inside = await this.into(target.slice(0, -1), true)
    if (!at.move) throw failed(501, 'this browser cannot move that')
    await at.move(inside, target.at(-1))
    return {}
  }

  async make(names) { await this.into(names, true); return {} }

  async list(names) {
    const { at } = await this.find(names)
    if (at.kind !== 'directory') throw failed(409, 'this is a file')
    const all = []
    for await (const [name, handle] of at.entries()) all.push(await this.entry(name, handle))
    return { head: ['entries', ...all.flat()] }
  }

  async info(names) {
    const { at } = await this.find(names)
    return { head: ['entries', ...await this.entry(names.at(-1) ?? '', at)] }
  }

  async entry(name, handle) {
    if (handle.kind !== 'file') return [name, '1', '0', '0']
    const file = await handle.getFile()
    return [name, '', String(file.size), String(file.lastModified)]
  }

  close() { this.writer?.terminate() }
}
