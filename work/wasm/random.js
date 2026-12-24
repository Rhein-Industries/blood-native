// Random numbers for apps in WebAssembly. A page that runs one has to offer this as `env.getentropy`, which
// `std.sys.Random` asks for; an app that uses it cannot be instantiated without.

/** `getentropy` as in C, for the memory that `memory()` returns: 0, or -1 for more than 256 bytes. */
export const getentropy = (memory) => (at, length) => {
  if (length > 256) return -1
  crypto.getRandomValues(new Uint8Array(memory().buffer, at >>> 0, length))
  return 0
}
