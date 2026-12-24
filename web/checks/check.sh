#!/usr/bin/env bash
# Builds the apps of main.blood and services/main.blood and drives them in Chromium: web/checks/check.sh [PICTURES]
# Needs Node with Playwright and its Chromium. NODE_PATH may have to say where Playwright is.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
"$here/../build.sh" web_checks "$out/views" "$here/index.html"
node "$here/run.cjs" "$out/views" "$@"
export PORT="${PORT:-4871}"
"$here/../build.sh" --base /app/ --module "$here/services/module.js" --connect "http://localhost:$PORT" --connect "ws://localhost:$PORT" web_services_checks "$out/services"
node "$here/services/run.cjs" "$out/services"
