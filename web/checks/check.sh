#!/usr/bin/env bash
# Builds the app of main.blood and drives it in Chromium: web/checks/check.sh [PICTURES]
# Needs Node with Playwright and its Chromium. NODE_PATH may have to say where Playwright is.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
"$here/../build.sh" web_checks "$out" "$here/index.html"
node "$here/run.cjs" "$out" "$@"
