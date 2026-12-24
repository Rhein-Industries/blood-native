#!/usr/bin/env bash
# Every check: the docs, types, lint, the windowless tests, then the real widgets of this platform.
# On Linux without a display it uses Xvfb.
set -euo pipefail
cd "$(dirname "$0")/.."
# One after the other: two `blood` commands in one checkout cancel each other.
scripts/docs_test.py
scripts/docs.py --check
blood check
scripts/lint.py
# In parts, as all tests at once take more than 9 GB of memory.
scripts/test.py --timeout 120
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
# Presses real keys, for which it needs a window manager and a display of its own.
if type openbox xdotool xprop xvfb-run >/dev/null 2>&1; then
    GSK_RENDERER=cairo timeout 120 xvfb-run -a checks/window.sh "$out/checks" >"$out/window.txt" 2>&1 &
    pids+=($!)
else echo "checks/window.sh: left out, it needs openbox, xdotool, xprop and xvfb-run"; fi
failed=0
for pid in "${pids[@]}"; do wait "$pid" || failed=1; done
cat "$out"/*.txt
# What the package `system` asks of a desktop, against stand-ins for its services.
has_gi() { for python in python3 python3.12 /usr/bin/python3; do "$python" -c "from gi.repository import GdkPixbuf" 2>/dev/null && return; done; return 1; }
if type xdotool dbus-run-session xvfb-run >/dev/null 2>&1 && has_gi; then system/checks/run.sh || failed=1
else echo "system/checks: left out, it needs xdotool, dbus-run-session, xvfb-run and python3-gi with gir1.2-gdkpixbuf-2.0"; fi
exit "$failed"
