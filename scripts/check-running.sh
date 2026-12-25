#!/usr/bin/env bash
# Makes the app of scripts/running with `blood-native`, installs it away from its sources, and looks whether it knows itself, keeps
# its values, reads its files and leaves its log as docs/guide/storage.md and log.md say: in a window on Linux, in a terminal and
# in Chromium. The app takes blood-native from the last commit of this checkout.
#   check-running.sh [desktop] [terminal] [web]      all of them without a word
# KEEP=FOLDER makes it there, in a folder that is empty, and leaves it.
# Needs git, xdotool and xprop (and Xvfb without a display), Python 3, and Node with Playwright for the web.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
work=${KEEP:-$(mktemp -d)}
[ -n "${KEEP:-}" ] && mkdir -p "$work" || trap 'rm -rf "$work"' EXIT
tool="$work/blood-native"
say() { echo "check-running: $*"; }
(cd "$root" && blood build blood_native.main --dev -o "$tool") >/dev/null
[ $# -gt 0 ] || set -- desktop terminal web

"$tool" new "$work/keeper" --template counter --id com.acme.keeper --source "$root"
rm "$work/keeper/main_tests.blood"
cp "$root/scripts/running/main.blood" "$work/keeper/main.blood"
mkdir "$work/keeper/notes"
echo 'hello from a file' >"$work/keeper/notes/hello.txt"
sed -i.old -e 's|^version = .*|version = "2.3.4"|' -e 's|^build = .*|build = 7|' -e 's|^assets = .*|assets = ["notes"]|' "$work/keeper/app.toml"
"$tool" add app appdata --app "$work/keeper"
"$tool" check "$work/keeper"

for what in "$@"; do
    case $what in
        desktop)
            "$tool" package "$work/keeper"
            packed=$(dirname "$(find "$work/keeper/build/package" -name app.json | head -1)")
            cp -r "$packed" "$work/installed"
            run=()
            if [ -z "${DISPLAY:-}" ]; then run=(xvfb-run -a); fi
            GSK_RENDERER=cairo timeout 200 "${run[@]}" python3 "$root/scripts/running/desktop.py" "$work/installed" "$work/home-desktop"
            ;;
        terminal)
            "$tool" build "$work/keeper" --target terminal
            program=$(find "$work/keeper/build" -path "$work/keeper/build/platforms" -prune -o -type f -name '*terminal*' -perm -u+x -print | head -1)
            timeout 100 python3 "$root/scripts/running/terminal.py" "$program" "$work/home-terminal"
            ;;
        web)
            "$tool" build "$work/keeper" --target web
            timeout 100 node "$root/scripts/running/web.cjs" "$work/keeper/build/web"
            ;;
        *) echo "check-running: no platform $what" >&2; exit 2 ;;
    esac
    say "$what is well"
done
