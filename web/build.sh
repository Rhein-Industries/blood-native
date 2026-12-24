#!/usr/bin/env bash
# Builds an app for the browser: web/build.sh PACKAGE OUTDIR [PAGE]
# OUTDIR then holds app.wasm, the host's scripts and index.html (PAGE, or a plain full-window one),
# to be served by any web server. The page has no script and no style in itself, so that it works under the
# strict content policy that this prints.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [[ $# -lt 2 ]]; then sed -n '2,6s/^# //p' "$0" >&2; exit 2; fi
package="$1"
mkdir -p "$2/js"
out="$(cd "$2" && pwd)"
page="$(realpath "${3:-$here/index.html}")"
cd "$here/.."
"${BLOOD:-blood}" build "$package" --release --target wasm32-unknown-unknown --emit cdylib -o "$out/app.wasm"
cp "$here"/js/*.js "$out/js/"
cp "$here/page.css" "$here/start.js" "$out/"
cp "$page" "$out/index.html"
echo "$out: $(($(wc -c < "$out/app.wasm") / 1024)) KB of WebAssembly"
echo "strictest policy: default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; img-src 'self' blob: data:; connect-src 'self' blob:; base-uri 'none'"
echo "(connect-src and img-src also need the servers that the app asks)"
