#!/usr/bin/env bash
# Builds the GTK host with the address and undefined-behavior sanitizers, drives it with
# checks/host.c, and then looks at its memory without them. Needs clang, GTK 4 and Xvfb.
# Usage: checks/host.sh [SEEDS [UPDATES]]
set -euo pipefail
cd "$(dirname "$0")/.."
dir=${BUILD_DIR:-$(mktemp -d)}
mkdir -p "$dir"
cc=${CC:-clang}
flags=(-std=c17 -g -Wall -Wextra -Werror $(pkg-config --cflags gtk4))
libs=($(pkg-config --libs gtk4) -lm)
"$cc" "${flags[@]}" -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined desktop/host/*.c checks/host.c -o "$dir/host-asan" "${libs[@]}"
"$cc" "${flags[@]}" -O2 desktop/host/*.c checks/host.c -o "$dir/host" "${libs[@]}"
export GSK_RENDERER=${GSK_RENDERER:-cairo}
# What GTK and its libraries keep until the end is not ours to free.
export ASAN_OPTIONS=detect_leaks=0:abort_on_error=0
run() { if [ -n "${DISPLAY:-}" ]; then "$@"; else xvfb-run -a -s "-screen 0 1000x800x24" "$@"; fi; }
run "$dir/host-asan" all "${1:-60}"
run "$dir/host" memory "${2:-10000}"
