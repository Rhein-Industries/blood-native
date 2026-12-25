// The style sheet of the host. Everything that differs from view to view is set on the element.
// `:where` keeps these rules weak, so that a page can restyle the platform's own controls.

export const SHEET = `
.bn-root {
  --bn-font: system-ui, -apple-system, "Segoe UI", Roboto, "Helvetica Neue", "Noto Sans", sans-serif;
  --bn-size: 14px;
  --bn-pixel: 1px;
  color-scheme: light dark;
  position: relative;
  overflow: clip;
  background: Canvas;
  color: CanvasText;
  font: var(--bn-size) var(--bn-font);
  letter-spacing: normal;
  word-spacing: normal;
  text-indent: 0;
  text-align: start;
  text-transform: none;
  -webkit-text-size-adjust: 100%;
  text-size-adjust: 100%;
  -webkit-user-select: none;
  user-select: none;
  -webkit-tap-highlight-color: transparent;
  -webkit-touch-callout: none;
  touch-action: manipulation;
}
/* An app that fills the window: the page under it neither moves, zooms nor pulls. */
.bn-page { overscroll-behavior: none; }
.bn-root.bn-full { touch-action: none; }
.bn-full .bn-scroller, .bn-scroller.bn-zooms { touch-action: pan-x pan-y; }
.bn-root.bn-light { color-scheme: light; }
.bn-root.bn-dark { color-scheme: dark; }
.bn-stage {
  position: absolute;
  inset: 0;
  /* Read by the host, not used here: what a notch or a home bar takes away. */
  --bn-safe: env(safe-area-inset-top, 0px) env(safe-area-inset-right, 0px) env(safe-area-inset-bottom, 0px) env(safe-area-inset-left, 0px);
}
.bn {
  position: absolute;
  box-sizing: border-box;
  margin: 0;
  padding: 0;
  outline: none;
  /* Headings, lists and the like look as the app says. */
  font: inherit;
  list-style: none;
}
.bn-ring, .bn-control:focus-visible { outline: 2px solid Highlight; outline-offset: 1px; }

.bn-copy { display: block; overflow-wrap: anywhere; white-space: pre-wrap; }
.bn-copy.bn-nowrap { white-space: pre; overflow-wrap: normal; }
.bn-copy.bn-line { overflow: hidden; text-overflow: ellipsis; }
.bn-copy.bn-lines { display: -webkit-box; -webkit-box-orient: vertical; overflow: hidden; }
.bn-copy.bn-selectable { -webkit-user-select: text; user-select: text; -webkit-touch-callout: default; cursor: text; touch-action: auto; }
.bn-choose .bn-copy { -webkit-user-select: text; user-select: text; }
.bn-hands .bn-copy:not(.bn-selectable) { -webkit-user-select: none; user-select: none; }
.bn-span { font: var(--bn-size) var(--bn-font); letter-spacing: normal; }
.bn-copy a { color: inherit; cursor: pointer; text-decoration-line: none; }

.bn-scroller { position: absolute; inset: 0; direction: ltr; outline: none; overflow-anchor: none; }
.bn-holder { position: relative; direction: var(--bn-dir, ltr); }
/* Two fingers zoom it, and the browser may not scroll it along. */
.bn-scroller.bn-held { overflow: hidden !important; }
.bn-zoom { position: relative; overflow: clip; min-width: 100%; min-height: 100%; }
.bn-zoom > .bn-holder { position: absolute; left: 0; top: 0; transform-origin: 0 0; }
/* Pulled past its edge it moves, and shows no more than it did. */
.bn-pulled { overflow: clip; }
.bn-places { position: absolute; left: 0; top: 0; width: 0; height: 0; pointer-events: none; }
.bn-places > i { position: absolute; left: 0; top: 0; width: 1px; height: 1px; scroll-snap-align: start; }
.bn-pages > i { scroll-snap-stop: always; }
/* The way that a view may go that stays in sight. */
.bn-track { position: absolute; display: flex; flex-direction: column; pointer-events: none; }
.bn-track > .bn { flex: none; pointer-events: auto; }
/* A small button takes fingers beside it, too. */
.bn-slop::before { content: ""; position: absolute; inset: var(--bn-slop, 0px); }
.bn-finds-in { pointer-events: none; }
.bn-finds-in > .bn, .bn-finds-in > .bn-track > .bn { pointer-events: auto; }
.bn-finds-self .bn { pointer-events: none; }
.bn-finds-all { pointer-events: auto; }
.bn-hide-bars { scrollbar-width: none; }
.bn-hide-bars::-webkit-scrollbar { display: none; }
.bn-bar {
  position: absolute;
  box-sizing: border-box;
  z-index: 1;
  border: 2px solid transparent;
  border-radius: 6px;
  background: color-mix(in srgb, currentColor 45%, transparent) padding-box;
  opacity: 0;
  pointer-events: none;
  transition: opacity 200ms;
  touch-action: none;
  cursor: default;
}
.bn-bar.bn-shown { opacity: 1; pointer-events: auto; }
.bn-bar.bn-shown:hover, .bn-bar.bn-held { background-color: color-mix(in srgb, currentColor 70%, transparent); }
.bn-bar-y { right: 0; width: 10px; }
.bn-bar-x { left: 0; bottom: 0; height: 10px; }

.bn-image { display: block; position: absolute; width: 100%; height: 100%; pointer-events: none; }
.bn-inside { position: absolute; }

.bn-field {
  position: absolute;
  inset: 0;
  box-sizing: border-box;
  width: 100%;
  height: 100%;
  min-width: 0;
  margin: 0;
  border: 0;
  border-radius: 0;
  outline: none;
  background: none;
  color: inherit;
  font: inherit;
  letter-spacing: inherit;
  -webkit-appearance: none;
  appearance: none;
  resize: none;
  overflow-x: hidden;
  overflow-wrap: anywhere;
  white-space: pre-wrap;
  scrollbar-width: none;
  -webkit-user-select: text;
  user-select: text;
  -webkit-touch-callout: default;
  touch-action: auto;
}
.bn-colored::selection { background: var(--bn-selected); }
.bn-caret-copy { position: absolute; left: 0; top: 0; visibility: hidden; pointer-events: none; overflow-wrap: anywhere; }
.bn-field::placeholder { color: var(--bn-hint, GrayText); opacity: 1; }
.bn-field::-webkit-search-cancel-button, .bn-field::-webkit-search-decoration { -webkit-appearance: none; }

.bn-typing {
  position: absolute;
  left: 0;
  top: 0;
  width: 1px;
  height: 1em;
  margin: 0;
  padding: 0;
  border: 0;
  outline: none;
  resize: none;
  overflow: hidden;
  opacity: 0;
  white-space: pre;
  /* Phones zoom in on smaller text. */
  font-size: 16px;
  pointer-events: none;
}
.bn-said { position: absolute; width: 1px; height: 1px; overflow: hidden; clip-path: inset(50%); white-space: nowrap; }
.bn-guard { position: absolute; width: 1px; height: 1px; outline: none; pointer-events: none; }

.bn-control { box-sizing: border-box; margin: 0; font: inherit; letter-spacing: inherit; }
.bn-inside > .bn-control, .bn-inside > label { width: 100%; height: 100%; }
:where(.bn-button) {
  display: block;
  padding: 5px 12px;
  border: 1px solid color-mix(in srgb, CanvasText 22%, Canvas);
  border-radius: 6px;
  background: color-mix(in srgb, CanvasText 5%, Canvas);
  color: CanvasText;
  white-space: nowrap;
  text-align: center;
  touch-action: manipulation;
}
:where(.bn-button:hover) { background: color-mix(in srgb, CanvasText 9%, Canvas); }
:where(.bn-button:active) { background: color-mix(in srgb, CanvasText 16%, Canvas); }
:where(.bn-button:disabled) { color: GrayText; background: none; border-color: color-mix(in srgb, CanvasText 12%, Canvas); }
.bn-tick { display: flex; align-items: center; gap: 7px; white-space: nowrap; }
.bn-tick > .bn-control { flex: none; width: 15px; height: 15px; accent-color: var(--bn-accent, auto); }
.bn-tick:has(:disabled) { color: GrayText; }
:where(.bn-switch) {
  -webkit-appearance: none;
  appearance: none;
  display: block;
  position: relative;
  width: 40px;
  height: 22px;
  border-radius: 11px;
  background: color-mix(in srgb, CanvasText 28%, Canvas);
  transition: background-color 120ms;
}
:where(.bn-switch)::before {
  content: "";
  position: absolute;
  top: 2px;
  inset-inline-start: 2px;
  width: 18px;
  height: 18px;
  border-radius: 9px;
  background: #fff;
  box-shadow: 0 1px 2px #0004;
  transition: inset-inline-start 120ms;
}
:where(.bn-switch:checked) { background: var(--bn-accent, #0a66d8); }
:where(.bn-switch:checked)::before { inset-inline-start: 20px; }
:where(.bn-switch:disabled) { opacity: 0.45; }
.bn-inside > .bn-switch { width: 40px; height: 22px; position: absolute; top: calc(50% - 11px); }
.bn-slider { display: block; width: 100%; min-width: 0; height: 20px; accent-color: var(--bn-accent, auto); touch-action: pan-y; }
.bn-progress { display: block; width: 100%; height: 8px; margin-block: 6px; accent-color: var(--bn-accent, auto); }
.bn-inside > .bn-progress { position: absolute; top: calc(50% - 4px); height: 8px; margin: 0; }
.bn-spinner {
  display: block;
  width: 18px;
  height: 18px;
  border: 2px solid color-mix(in srgb, currentColor 25%, transparent);
  border-top-color: currentColor;
  border-radius: 50%;
  animation: bn-spin 800ms linear infinite;
}
.bn-inside > .bn-spinner { width: min(100%, 18px); height: auto; aspect-ratio: 1; position: absolute; inset: 0; margin: auto; }
.bn-notice { position: absolute; inset: 0; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 10px; padding: 24px; box-sizing: border-box; text-align: center; }
.bn-loading { animation: bn-appear 200ms 400ms both; pointer-events: none; }
.bn-failed > p { margin: 0; max-width: 60ch; overflow-wrap: anywhere; color: GrayText; -webkit-user-select: text; user-select: text; }
.bn-stopped { inset: auto 0 0; padding: 16px; background: Canvas; border-top: 1px solid color-mix(in srgb, CanvasText 22%, Canvas); }
@keyframes bn-appear { from { opacity: 0; } }
@keyframes bn-spin { to { transform: rotate(1turn); } }

.bn-measure {
  position: absolute;
  left: 0;
  top: 0;
  width: 0;
  height: 0;
  overflow: hidden;
  visibility: hidden;
  pointer-events: none;
  contain: strict;
}
.bn-measure > * { position: absolute; }

.bn-drag { -webkit-app-region: drag; app-region: drag; }
.bn-drag :is(button, input, textarea, a, [tabindex]) { -webkit-app-region: no-drag; app-region: no-drag; }

@media (prefers-reduced-motion: reduce) {
  .bn, .bn-switch, .bn-switch::before, .bn-bar { transition: none !important; }
  .bn-spinner { animation-duration: 3s; }
}
@media (forced-colors: active) {
  .bn-switch { border: 1px solid ButtonText; }
  .bn-switch:checked { background: Highlight; forced-color-adjust: none; }
}
`

let sheet = null

/** Adds the rules to the document or shadow root that holds `root`, once. */
export function addSheet(root) {
  const place = root.getRootNode()
  if (!sheet) {
    sheet = new CSSStyleSheet()
    sheet.replaceSync(SHEET)
  }
  if (!place.adoptedStyleSheets.includes(sheet)) place.adoptedStyleSheets = [sheet, ...place.adoptedStyleSheets]
}
