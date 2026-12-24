#!/usr/bin/env bash
# Checks the package `system` against a desktop made of stand-ins: a bus, a screen and a home folder of
# their own. Needs dbus, Xvfb, xdotool and python3-gi, xclip for the clipboard of other apps, and
# openbox, xprop and xwininfo for the place and the mode of the window.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
app=${1:-}
if [ -z "$app" ]; then
    app=$out/checks
    blood build system.checks.main -o "$app"
fi
python=python3
for one in python3 python3.12 /usr/bin/python3; do
    if "$one" -c "from gi.repository import Gio" 2>/dev/null; then python=$one && break; fi
done
mkdir "$out/home" "$out/run"
chmod 700 "$out/run"
export G_DEBUG=fatal-criticals
export HOME=$out/home XDG_RUNTIME_DIR=$out/run GSK_RENDERER=${GSK_RENDERER:-cairo} GTK_A11Y=none GIO_USE_VFS=local
unset XDG_DATA_HOME XDG_CONFIG_HOME XDG_CACHE_HOME WAYLAND_DISPLAY SNAP
# The bus of the session also plays the one of the system.
dbus-run-session -- bash -c 'export DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SESSION_BUS_ADDRESS
exec xvfb-run -a -s "-screen 0 1000x800x24" "$@"' run "$python" "$PWD/system/checks/desktop.py" "$app" "$HOME"
