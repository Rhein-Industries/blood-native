// What the page of the checks brings along: functions that the app calls, and a way for the script to reach the app.
export default (base) => {
  window.failures = []
  window.told = []
  window.siteBase = base
  return {
    functions: {
      double: async (text) => ({ twice: 2 * Number(text) }),
      fail: () => { throw new Error('no such luck') },
      grumble: () => { throw 'just so' },
      shout: (text, app) => `${text.toUpperCase()} ${app === window.app}`,
    },
    onStart: (app) => { window.app = app },
    onError: (e) => window.failures.push(`${e.message}\n${e.stack}`),
    onMessage: (name, text) => window.told.push(`${name} ${text}`),
  }
}
