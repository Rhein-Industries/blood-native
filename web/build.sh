#!/usr/bin/env bash
# Builds an app for the browser: web/build.sh PACKAGE OUTDIR [PAGE]
# OUTDIR then holds app.wasm, the host's scripts and index.html (PAGE, or a plain full-window one),
# to be served by any web server.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [[ $# -lt 2 ]]; then sed -n '2,4s/^# //p' "$0" >&2; exit 2; fi
package="$1"
mkdir -p "$2/js"
out="$(cd "$2" && pwd)"
page="$(realpath "${3:-$here/index.html}")"
cd "$here/.."
"${BLOOD:-blood}" build "$package" --release --target wasm32-unknown-unknown --emit cdylib -o "$out/app.wasm"
cp "$here"/js/*.js "$out/js/"
cp "$page" "$out/index.html"
echo "$out: $(($(wc -c < "$out/app.wasm") / 1024)) KB of WebAssembly"
