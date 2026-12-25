// Writes a file for js/disk.js, in the one way that older Safaris have: they let only a worker do it.
onmessage = async ({ data: { folder, name, bytes } }) => {
  let out = null
  try {
    let at = await navigator.storage.getDirectory()
    for (const step of folder) at = await at.getDirectoryHandle(step, { create: true })
    const file = await at.getFileHandle(name, { create: true })
    out = await file.createSyncAccessHandle()
    out.truncate(0)
    const written = out.write(bytes, { at: 0 })
    if (written < bytes.length) throw new DOMException('there is no room for the file', 'QuotaExceededError')
    out.flush()
    out.close()
    postMessage(null)
  } catch (error) {
    try { out?.close() } catch { /* It says no more than the first one. */ }
    postMessage({ name: error.name, message: error.message })
  }
}
