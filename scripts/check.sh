#!/usr/bin/env bash
# Every check of the repository, one part after the other. A part whose tools this machine does not have is left out,
# and named at the end.
#
#   scripts/check.sh              all parts
#   scripts/check.sh types tests  only these; a tool that is missing is a failure then
#
#   docs     samples, links and tables of the docs, and the files that scripts write
#   types    types and ownership of everything
#   lint     what `blood lint` finds
#   tests    all tests without a window, in parts, as all at once take more than 9 GB of memory
#   app      a new app of `blood-native`, from the first command to its package
#   widgets  the real widgets of this platform, work in the background, and real keys on a real window
#   access   what a screen reader is told and can do: the task list and every page of the gallery (Linux)
#   system   the package `system` against stand-ins for a desktop (Linux)
#   network  the package `net` against servers on this machine, with TLS, proxies and WebSockets
#   host     the GTK host in C under sanitizers (Linux)
#   mobile   an app without a window, driven from C as a phone does
#   android  the Android host on this machine, against Android's code from Robolectric
#   wasm     background work as WebAssembly, in Node
#   web      an app in Chromium, driven by Playwright
#   gnustep  the AppKit host on Linux; GNUSTEP_ROOT says where a GNUstep is, see scripts/check-gnustep.sh
#   win32    the Win32 host on Linux, with MinGW-w64 and Wine
#
# On Linux without a display it uses Xvfb. Do not run anything else with `blood` in this checkout meanwhile.
set -uo pipefail
cd "$(dirname "$0")/.."

all=(docs types lint tests app widgets access system network host mobile android wasm web gnustep win32)
asked=$#
for part; do
    [[ " ${all[*]} " == *" $part "* ]] || { sed -n '2,/^$/s/^#$/# /; 2,/^set/s/^# //p' "$0"; exit 2; }
done
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
export GSK_RENDERER=${GSK_RENDERER:-cairo}
failed=() left=()

linux() { [ "$(uname)" = Linux ] || { echo "only on Linux"; return 1; }; }
# The first of these that is not installed.
tools() { local t; for t; do command -v "$t" >/dev/null || { echo "it needs $t"; return 1; }; done; }
# Runs on the display there is, or on one of its own.
shown() { if linux >/dev/null && [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then xvfb-run -a -s "-screen 0 1100x800x24" "$@"; else "$@"; fi; }
# Builds the program of a module once, and prints where it is.
program() { [ -x "$out/$1" ] || blood build "$1.main" -o "$out/$1" >&2 || return 1; echo "$out/$1"; }
# A Python that can speak to screen readers and to a desktop.
python() { local p; for p in python3 /usr/bin/python3 python3.12; do "$p" -c "import gi; gi.require_version('Atspi', '2.0')" 2>/dev/null && { echo "$p"; return; }; done; return 1; }

docs() { python3 -B scripts/docs_test.py && scripts/docs.py --check && scripts/gallery.py --check; }
types() { blood check; }
# Named one by one, as it would find fault with the packages that are fetched, too.
lint() {
    local files
    mapfile -t files < <(git ls-files '*.blood' ':!:*package.blood' ':!:docs/samples' ':!:scripts')
    blood lint "${files[@]}"
}
tests() { scripts/test_test.py && scripts/test.py --timeout 120; }

app_needs() { tools git && { ! linux >/dev/null || { tools xdotool && { [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] || tools xvfb-run; }; }; }; }
app() { scripts/check-app.sh; }

widgets_needs() { linux >/dev/null || return 0; [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] || tools xvfb-run; }
widgets() {
    local app from pid pids=() bad=0
    app=$(program checks) || return 1
    if ! linux >/dev/null; then "$app" && "$app" work; return; fi
    # Mostly waiting for the next frame of the screen, so the parts run side by side.
    for from in 1 101 201 301; do
        shown timeout 120 "$app" "$from" "$((from + 100))" >"$out/widgets-$from.txt" 2>&1 & pids+=($!)
    done
    shown timeout 120 "$app" work >"$out/widgets-work.txt" 2>&1 & pids+=($!)
    # Presses real keys, for which it needs a window manager and a display of its own.
    if tools openbox xdotool xprop xvfb-run >"$out/missing"; then
        xvfb-run -a checks/window.sh "$app" >"$out/widgets-window.txt" 2>&1 & pids+=($!)
    else left+=("keys on a window: $(cat "$out/missing")"); fi
    for pid in "${pids[@]}"; do wait "$pid" || bad=1; done
    cat "$out"/widgets-*.txt
    return $bad
}

access_needs() { linux && tools xdotool dbus-run-session xvfb-run && { python >/dev/null || { echo "it needs python3-gi and gir1.2-atspi-2.0"; return 1; }; }; }
access() {
    local tasks checks gallery
    tasks=$(program tasks) && checks=$(program checks) && gallery=$(program gallery) || return 1
    env -u WAYLAND_DISPLAY dbus-run-session -- xvfb-run -a -s "-screen 0 1100x800x24" "$(python)" checks/access.py "$tasks" "$checks" "$gallery"
}

system_needs() {
    linux && tools xdotool dbus-run-session xvfb-run || return 1
    local p; for p in python3 python3.12 /usr/bin/python3; do "$p" -c "from gi.repository import GdkPixbuf" 2>/dev/null && return; done
    echo "it needs python3-gi and gir1.2-gdkpixbuf-2.0"; return 1
}
system() { system/checks/run.sh; }

network_needs() {
    tools python3 openssl "${CC:-cc}" || return 1
    echo 'int main(void) { return 0; }' >"$out/try.c"
    "${CC:-cc}" -fsanitize=address,undefined "$out/try.c" -o "$out/try" 2>/dev/null || { echo "it needs the sanitizers of ${CC:-cc}"; return 1; }
}
network() { net/checks/run.sh; }

host_needs() {
    linux && tools "${CC:-clang}" pkg-config dbus-run-session openbox xvfb-run || return 1
    echo 'int main(void) { return 0; }' >"$out/try.c"
    "${CC:-clang}" -fsanitize=address,undefined "$out/try.c" -o "$out/try" 2>/dev/null || { echo "it needs the sanitizers of Clang"; return 1; }
}
host() { checks/host.sh; }

mobile_needs() { tools "${CC:-cc}"; }
mobile() { mobile/checks/run.sh; }

android_needs() {
    tools "${CC:-cc}" mvn javac || return 1
    [ "$(javac -version 2>&1 | sed -nE 's/^javac ([0-9]+).*/\1/p')" -ge 17 ] || { echo "it needs a JDK of version 17 or newer"; return 1; }
}
android() { mobile/android/checks/run.sh; }

wasm_needs() { tools node; }
wasm() { scripts/check-wasm.sh; }

web_needs() { tools node && { node -e 'require("playwright")' 2>/dev/null || { echo "it needs Playwright (NODE_PATH says where)"; return 1; }; }; }
web() { web/checks/check.sh; }

gnustep_needs() { linux && tools xvfb-run && { [ -n "${GNUSTEP_ROOT:-}" ] || { echo "it needs GNUSTEP_ROOT"; return 1; }; }; }
gnustep() { scripts/check-gnustep.sh --types && scripts/check-gnustep.sh; }

win32_needs() { linux && tools x86_64-w64-mingw32-gcc x86_64-w64-mingw32-g++ wine xvfb-run xdotool openbox; }
win32() { scripts/win32-check/run.sh "$out/win32"; }

[ $asked -gt 0 ] || set -- "${all[@]}"
for part; do
    if declare -F "${part}_needs" >/dev/null && ! why=$("${part}_needs"); then
        if [ $asked = 0 ]; then left+=("$part: $why"); else echo "$part: $why"; failed+=("$part"); fi
        continue
    fi
    printf '\n== %s\n' "$part"
    "$part" || failed+=("$part")
done

echo
for part in ${left[@]+"${left[@]}"}; do echo "left out  $part"; done
if [ ${#failed[@]} = 0 ]; then echo "ok"; else echo "FAILED: ${failed[*]}"; exit 1; fi
