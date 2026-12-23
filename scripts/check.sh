#!/usr/bin/env bash
# Every check: types, lint, the windowless tests, then the real widgets of this platform.
# On Linux without a display it uses Xvfb.
set -euo pipefail
cd "$(dirname "$0")/.."
blood check
blood lint
blood test
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
blood build checks.main -o "$out/checks"
if [ "$(uname)" = Linux ] && [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
    GSK_RENDERER=cairo timeout 60 xvfb-run -a "$out/checks"
else
    "$out/checks"
fi
