#!/usr/bin/env bash
# Builds checks/wayland.c with the address and undefined-behavior sanitizers and runs it on a real Wayland compositor
# without a screen, where windows draw their own title bars. Needs clang, GTK 4, D-Bus, labwc and wl-clipboard.
set -euo pipefail
cd "$(dirname "$0")/.."
dir=$(mktemp -d)
labwc=
trap '[ -z "$labwc" ] || kill $labwc 2>/dev/null; rm -rf "$dir"' EXIT
"${CC:-clang}" -std=c17 -g -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined $(pkg-config --cflags gtk4 pangoft2) \
    desktop/host/gtk*.c desktop/host/post.c desktop/host/element.c checks/wayland.c -rdynamic -o "$dir/wayland" $(pkg-config --libs gtk4 pangoft2 fontconfig wayland-client x11) -lm
mkdir -m 700 "$dir/run" "$dir/labwc"
echo '<labwc_config><core><decoration>client</decoration></core></labwc_config>' >"$dir/labwc/rc.xml"
unset DISPLAY WAYLAND_DISPLAY
export XDG_RUNTIME_DIR=$dir/run GDK_BACKEND=wayland GSK_RENDERER=${GSK_RENDERER:-cairo} ASAN_OPTIONS=detect_leaks=0
WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman labwc -C "$dir/labwc" >"$dir/said" 2>&1 &
labwc=$!
for _ in $(seq 100); do [ -S "$dir/run/wayland-0" ] && break; sleep .1; done
[ -S "$dir/run/wayland-0" ] || { cat "$dir/said"; exit 1; }
WAYLAND_DISPLAY=wayland-0 timeout 120 dbus-run-session -- "$dir/wayland"
