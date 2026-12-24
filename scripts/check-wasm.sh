#!/usr/bin/env bash
# Runs background work and random numbers as WebAssembly, where there are no threads. Needs node.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${BLOOD:-blood}" build work_wasm --release --target wasm32-unknown-unknown --emit cdylib -o "$out/checks.wasm"
node work/wasm/run.mjs "$out/checks.wasm"
