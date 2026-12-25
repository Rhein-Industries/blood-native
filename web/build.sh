#!/usr/bin/env bash
# Builds an app for the browser: web/build.sh [OPTIONS] PACKAGE OUTDIR [PAGE]
# OUTDIR then holds app.wasm, the host's scripts and index.html (PAGE, or a plain full-window one),
# to be served by any web server. The page has no script and no style in itself, so that it works under the
# strict content policy that this prints.
#   --base /notes/     the path that the site is served under, for an app that is opened at deeper addresses
#   --module FILE.js   a module of your own whose `export default` has options for `run` in js/native.js, or is a
#                      function that returns them: functions, imports, onMessage, data
#   --connect SERVER   a server that the app asks besides its own, such as https://api.example.com. Give it once for
#                      each, or `self` for none. The page then lets the browser refuse all others.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
usage() { sed -n '2,12s/^# \{0,1\}//p' "$0" >&2; exit 2; }
base= module= connect=
while [[ "${1:-}" == --* ]]; do
  [[ $# -ge 2 ]] || usage
  case "$1" in
    --base) base="/${2#/}"; base="${base%/}/" ;;
    --module) module="$(realpath "$2")" ;;
    --connect) connect="$connect $([[ "$2" == self ]] || echo "$2")" ;;
    *) usage ;;
  esac
  shift 2
done
[[ $# -ge 2 ]] || usage
if [[ ! "$base" =~ ^[A-Za-z0-9/._~%-]*$ ]]; then echo "--base: write other letters as %xx" >&2; exit 2; fi
if [[ "$connect" == *[!A-Za-z0-9:/.*_%\ -]* ]]; then echo "--connect: only a server such as https://api.example.com" >&2; exit 2; fi
package="$1"
mkdir -p "$2/js"
out="$(cd "$2" && pwd)"
page="$(realpath "${3:-$here/index.html}")"
# In a page of your own these have to be there, or an option would do nothing.
needs() { grep -q "$2" "$page" || { echo "$1 needs \`$3\` in $page" >&2; exit 2; }; }
if [[ -n "$module" ]]; then needs --module '<script type="module" src="[^"]*start\.js"' '<script type="module" src="start.js">'; fi
if [[ -n "$connect" ]]; then needs --connect '<meta charset="utf-8">' '<meta charset="utf-8">'; fi
cd "$here/.."
"${BLOOD:-blood}" build "$package" --release --target wasm32-unknown-unknown --emit cdylib -o "$out/app.wasm"
cp "$here"/js/*.js "$out/js/"
cp "$here/page.css" "$here/start.js" "$out/"
servers="'self' blob:$(echo "$connect" | sed 's/  */ /g; s/ $//')"
edits=()
if [[ -n "$base" ]]; then edits+=(-e "s|href=\"page.css\"|href=\"${base}page.css\"|; s|src=\"start.js\"|src=\"${base}start.js\"|"); fi
if [[ -n "$module" ]]; then
  cp "$module" "$out/module.js"
  edits+=(-e "s|\(<script type=\"module\" src=\"[^\"]*start.js\"\)|\1 data-module=\"module.js\"|")
fi
if [[ -n "$connect" ]]; then edits+=(-e "s|<meta charset=\"utf-8\">|&\n<meta http-equiv=\"Content-Security-Policy\" content=\"connect-src $servers\">|"); fi
if [[ ${#edits[@]} -gt 0 ]]; then sed "${edits[@]}" "$page" > "$out/index.html"; else cp "$page" "$out/index.html"; fi
echo "$out: $(($(wc -c < "$out/app.wasm") / 1024)) KB of WebAssembly"
echo "strictest policy: default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' blob: data:; connect-src $servers; base-uri 'none'"
echo "(connect-src and img-src also need the servers that the app asks; a page that a server wrote with web_html has its style in itself)"
