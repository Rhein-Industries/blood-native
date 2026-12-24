#!/usr/bin/env bash
# Every check: the docs, types, lint, the windowless tests, then the real widgets of this platform.
# On Linux without a display it uses Xvfb.
set -euo pipefail
cd "$(dirname "$0")/.."
# One after the other: two `blood` commands in one checkout cancel each other.
scripts/docs.py --check
blood check
blood lint
# In parts, as all tests at once take more than 9 GB of memory.
scripts/test.py --timeout 120
# A new app, from the first command to its package.
scripts/check-app.sh
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
blood build checks.main -o "$out/checks"
if [ "$(uname)" != Linux ]; then
    "$out/checks"
    exit
fi
run=()
if [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then run=(xvfb-run -a); fi
# Mostly waiting for the next frame of the screen, so the parts run side by side.
pids=()
for from in 1 101 201 301; do
    GSK_RENDERER=cairo timeout 60 "${run[@]}" "$out/checks" "$from" "$((from + 100))" >"$out/$from.txt" 2>&1 &
    pids+=($!)
done
GSK_RENDERER=cairo timeout 60 "${run[@]}" "$out/checks" work >"$out/work.txt" 2>&1 &
pids+=($!)
failed=0
for pid in "${pids[@]}"; do wait "$pid" || failed=1; done
cat "$out"/*.txt
exit "$failed"
