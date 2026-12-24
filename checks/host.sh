#!/usr/bin/env bash
# Builds the GTK host with the address and undefined-behavior sanitizers, drives it with
# checks/host.c, and then looks at its memory without them. Needs a C compiler with both, GTK 4, D-Bus and Xvfb.
# Usage: checks/host.sh [SEEDS [UPDATES]]
set -euo pipefail
cd "$(dirname "$0")/.."
if [ -n "${BUILD_DIR:-}" ]; then
    dir=$BUILD_DIR
    mkdir -p "$dir"
else
    dir=$(mktemp -d)
    trap 'rm -rf "$dir"' EXIT
fi
cc=${CC:-cc}
flags=(-std=c17 -g -Wall -Wextra -Werror $(pkg-config --cflags gtk4))
libs=($(pkg-config --libs gtk4 x11) -lm)
"$cc" "${flags[@]}" -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined desktop/host/*.c checks/host.c -o "$dir/host-asan" "${libs[@]}"
"$cc" "${flags[@]}" -O2 desktop/host/*.c checks/host.c -o "$dir/host" "${libs[@]}"
export GSK_RENDERER=${GSK_RENDERER:-cairo}
# What GTK and its libraries keep until the end is not ours to free.
export ASAN_OPTIONS=detect_leaks=0:hard_rss_limit_mb=2000
run() { if [ -n "${DISPLAY:-}" ]; then "$@"; else xvfb-run -a -s "-screen 0 1000x800x24" "$@"; fi; }
run "$dir/host-asan" all "${1:-60}"
GTK_A11Y=none run "$dir/host-asan" desktop
code=0
env -u DISPLAY -u WAYLAND_DISPLAY "$dir/host-asan" 2>"$dir/said" || code=$?
if [ $code = 2 ] && grep -q "no display" "$dir/said"; then echo "ok    without a display it says so"; else echo "FAIL  without a display it says so"; exit 1; fi
# A mistake may ask for a picture larger than this computer.
ulimit -v 4000000
run "$dir/host" memory "${2:-10000}"
