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
  touch-action: manipulation;
}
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
  outline: none;
}
.bn-ring, .bn-control:focus-visible { outline: 2px solid Highlight; outline-offset: 1px; }

.bn-copy { overflow-wrap: anywhere; white-space: pre-wrap; }
.bn-copy.bn-nowrap { white-space: pre; overflow-wrap: normal; }
.bn-copy.bn-line { overflow: hidden; text-overflow: ellipsis; }
.bn-copy.bn-lines { display: -webkit-box; -webkit-box-orient: vertical; overflow: hidden; }
.bn-copy.bn-selectable { -webkit-user-select: text; user-select: text; cursor: text; touch-action: auto; }
.bn-span { font: var(--bn-size) var(--bn-font); letter-spacing: normal; }
.bn-copy a { color: inherit; cursor: pointer; text-decoration-line: none; }

.bn-scroller { position: absolute; inset: 0; direction: ltr; outline: none; overflow-anchor: none; }
.bn-holder { position: relative; direction: var(--bn-dir, ltr); }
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
.bn-bar-x { bottom: 0; height: 10px; }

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
  touch-action: auto;
}
.bn-field::placeholder { color: var(--bn-hint, GrayText); opacity: 1; }
.bn-field::-webkit-search-cancel-button, .bn-field::-webkit-search-decoration { -webkit-appearance: none; }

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
