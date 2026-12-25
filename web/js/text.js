// Ported from nsh crates/nsh-platform-web/src/text/css.rs and web/nsh.js (Apache-2.0, Copyright 2026 Longbridge), changed.
// How text looks in CSS. The same functions fill the views and the boxes that are measured, which
// is what makes the two agree.

const DECORATIONS = ['', 'underline', 'line-through', 'underline line-through']
const CASES = ['', 'uppercase', 'lowercase', 'capitalize']
const ALIGNS = ['', 'center', 'end', 'justify']
const GENERIC = /^(serif|sans-serif|monospace|cursive|fantasy|system-ui|ui-serif|ui-sans-serif|ui-monospace|ui-rounded|math|emoji|fangsong|inherit)$/i

/** A comma-separated list of font names as CSS wants it, with the system's fonts at its end. */
export function fontFamily(names) {
  const list = names.split(',').map((n) => n.trim()).filter(Boolean)
    .map((n) => (GENERIC.test(n) || /^(["']).*\1$/.test(n) ? n : JSON.stringify(n)))
  return [...list, 'var(--bn-font)'].join(',')
}

/** The declarations that decide how large text gets. */
export function fontCss(s) {
  let css = ''
  if (s.size > 0) css += `font-size:${s.size}px;`
  if (s.weight) css += `font-weight:${s.weight};`
  if (s.italic) css += 'font-style:italic;'
  if (s.family) css += `font-family:${fontFamily(s.family)};`
  if (s.lineHeight > 0) css += `line-height:${s.lineHeight}px;`
  if (s.spacing) css += `letter-spacing:${s.spacing}px;`
  return css
}

export function textCss(s) {
  let css = fontCss(s)
  if (s.color) css += `color:${s.color};`
  if (s.decoration) css += `text-decoration-line:${DECORATIONS[s.decoration] ?? ''};`
  if (s.case) css += `text-transform:${CASES[s.case] ?? ''};`
  if (s.bg) css += `background-color:${s.bg};`
  return css
}

/** The address of a link, or '' for one that would run a script or cannot be read. */
export function safeUrl(url) {
  try {
    const u = new URL(url, document.baseURI)
    return /^(https?|mailto|tel|sms|blob|ftp):$/.test(u.protocol) ? u.href : ''
  } catch {
    return ''
  }
}

/** An address that the app asks to have opened, by the browser or by another program. '' for one that would run a script or reach the page's own things. */
export function openableUrl(url) {
  try {
    const u = new URL(url, document.baseURI)
    return /^(javascript|vbscript|data|file|about):$/.test(u.protocol) ? '' : u.href
  } catch {
    return ''
  }
}

function plain(t) {
  return t.spans.length === 1 && !t.spans[0].link && !t.spans[0].style.bg
}

/** Makes `box` show the text `t` (see `readText`). `resolve` gives the whole address of a link. */
export function fillText(box, t, resolve = (link) => link) {
  box.className = 'bn-copy'
  let css = ''
  if (!t.wrap) box.classList.add('bn-nowrap')
  if (!t.wrap && t.lines === 1) box.classList.add('bn-line')
  if (t.wrap && t.lines > 0) {
    box.classList.add('bn-lines')
    css += `-webkit-line-clamp:${t.lines};`
  }
  if (t.selectable) box.classList.add('bn-selectable')
  if (t.align) css += `text-align:${ALIGNS[t.align] ?? ''};`
  // Text that stays the same is left alone, as setting it again would end a selection in it.
  if (plain(t)) {
    box.style.cssText = css + textCss(t.spans[0].style)
    if (box.firstElementChild || box.textContent !== t.spans[0].text) box.textContent = t.spans[0].text
    return
  }
  // The first span also sets the least height of a line, as it would alone.
  box.style.cssText = css + (t.spans.length ? fontCss(t.spans[0].style) : '')
  const same = (s, i) => box.childNodes[i].bnLink === s.link && box.childNodes[i].textContent === s.text
  if (box.childNodes.length === t.spans.length && t.spans.every(same)) {
    t.spans.forEach((s, i) => { box.childNodes[i].style.cssText = textCss(s.style) })
    return
  }
  box.replaceChildren(...t.spans.map((s) => {
    const href = s.link && safeUrl(resolve(s.link))
    const el = document.createElement(s.link ? 'a' : 'span')
    el.bnLink = s.link
    if (href) {
      el.href = href
      if (/^https?:/.test(href)) { el.target = '_blank'; el.rel = 'noopener noreferrer' }
    }
    // One that the app follows itself has no address the browser would take the focus to.
    if (s.link && !href) { el.tabIndex = -1; el.setAttribute('role', 'link') }
    el.className = 'bn-span'
    el.style.cssText = textCss(s.style)
    el.textContent = s.text
    return el
  }))
}

/** Keeps `text` on the lines it had when it was measured, though its box was rounded, which can take one of the screen's pixels from it. */
export function textSlack(t) {
  if (!t.wrap) return ''
  if (t.align === 1) return 'margin-inline:calc(var(--bn-pixel) / -2);'
  return t.align === 2 ? 'margin-inline-start:calc(var(--bn-pixel) * -1);' : 'margin-inline-end:calc(var(--bn-pixel) * -1);'
}
