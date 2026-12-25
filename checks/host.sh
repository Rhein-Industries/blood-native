#!/usr/bin/env bash
# Builds the GTK host with the address and undefined-behavior sanitizers, drives it with
# checks/host.c, what comes of hands with checks/hands.c, its window with checks/window.c and its surroundings with
# checks/around.c, looks at its threads with the thread sanitizer, and then at its memory without them. Needs clang,
# GTK 4, D-Bus, Openbox and Xvfb, and python3-gi with AT-SPI for what screen readers get. Where labwc and wl-clipboard
# are installed the window is checked on Wayland too, and where mutter is, that a window it suspends is in the
# background.
# Usage: checks/host.sh [SEEDS [UPDATES]]
# With fewer than the usual 10,000 updates the caches that drawing fills are still growing, and the memory seems to as well.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ -n "${BUILD_DIR:-}" ]; then
    dir=$BUILD_DIR
    mkdir -p "$dir"
else
    dir=$(mktemp -d)
    trap 'rm -rf "$dir"' EXIT
fi
cc=${CC:-clang}
host=(desktop/host/gtk*.c desktop/host/post.c desktop/host/element.c)
flags=(-std=c17 -g -Wall -Wextra -Werror $(pkg-config --cflags gtk4 pangoft2))
libs=($(pkg-config --libs gtk4 pangoft2 fontconfig x11) -lm)
"$cc" "${flags[@]}" -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined "${host[@]}" checks/host.c -o "$dir/host-asan" "${libs[@]}"
"$cc" "${flags[@]}" -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined "${host[@]}" checks/window.c -rdynamic -o "$dir/window-asan" "${libs[@]}"
"$cc" "${flags[@]}" -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined "${host[@]}" checks/hands.c -o "$dir/hands-asan" "${libs[@]}"
"$cc" "${flags[@]}" -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined "${host[@]}" checks/around.c -o "$dir/around-asan" "${libs[@]}"
"$cc" "${flags[@]}" -O1 -fsanitize=thread "${host[@]}" checks/host.c -o "$dir/host-tsan" "${libs[@]}"
"$cc" "${flags[@]}" -O2 "${host[@]}" checks/host.c -o "$dir/host" "${libs[@]}"
export GSK_RENDERER=${GSK_RENDERER:-cairo}
# Letters are UTF-8 on every desktop. In the plain C locale GTK itself complains when it pastes other letters than
# Latin ones that it has to fetch through the X server.
export LC_CTYPE=C.UTF-8
# What GTK and its libraries keep until the end is not ours to free.
export ASAN_OPTIONS=detect_leaks=0:hard_rss_limit_mb=2000
run() { if [ -n "${DISPLAY:-}" ]; then "$@"; else xvfb-run -a -s "-screen 0 1000x800x24" "$@"; fi; }
run "$dir/host-asan" all "${1:-60}"
GTK_A11Y=none run "$dir/host-asan" desktop
for part in fingers scrolling fields keys paste; do run "$dir/hands-asan" $part; done
for part in asked managed own drop start; do run "$dir/window-asan" $part; done
for part in settings gnome portal term; do run "$dir/around-asan" $part; done
python=
for one in python3 python3.12 /usr/bin/python3; do
    if "$one" -c "import gi; gi.require_version('Atspi', '2.0')" 2>/dev/null; then python=$one && break; fi
done
if [ -n "$python" ]; then run dbus-run-session -- "$python" checks/reader.py "$dir/around-asan"; else echo "screen readers: left out, it needs python3-gi and gir1.2-atspi-2.0"; fi
if command -v mutter >/dev/null; then
    mkdir -p "$dir/run"
    chmod 700 "$dir/run"
    rm -f "$dir/run"/bn-check*
    env -u DISPLAY XDG_RUNTIME_DIR="$dir/run" GTK_A11Y=none dbus-run-session -- bash -c '
        mutter --headless --wayland --no-x11 --virtual-monitor 800x600 --wayland-display bn-check >"$1/mutter" 2>&1 & shell=$!
        for _ in $(seq 100); do [ -S "$XDG_RUNTIME_DIR/bn-check" ] && break; sleep 0.1; done
        code=0
        WAYLAND_DISPLAY=bn-check "$1/around-asan" unseen || code=$?
        kill $shell
        wait $shell || true
        exit $code' unseen "$dir"
else echo "suspended windows: left out, it needs mutter"; fi
if command -v labwc >/dev/null && command -v wl-paste >/dev/null; then CC=$cc checks/wayland.sh; else echo "Wayland: left out, it needs labwc and wl-clipboard"; fi
code=0
env -u DISPLAY -u WAYLAND_DISPLAY "$dir/host-asan" 2>"$dir/said" || code=$?
if [ $code = 2 ] && grep -q "no display" "$dir/said"; then echo "ok    without a display it says so"; else echo "FAIL  without a display it says so"; exit 1; fi
# GTK is not built for it, so what it does with its own threads is left out.
TSAN_OPTIONS=ignore_noninstrumented_modules=1 run "$dir/host-tsan" threads
# A mistake may ask for a picture larger than this computer.
ulimit -v 4000000
run "$dir/host" memory "${2:-10000}"
