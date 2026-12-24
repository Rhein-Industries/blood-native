#!/usr/bin/env bash
# Makes new apps with `blood-native`, as someone who starts with it does, and takes them all the way: test, check,
# build, package and run from the package, with the real compiler. The apps take blood-native from the last commit of
# this checkout. On Linux without a display it uses Xvfb. Needs git, and xdotool to look for the window.
# With platforms after it (`check-app.sh terminal web`), only builds for those.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
tool="$work/blood-native"
say() { echo "check-app: $*"; }
fail() { say "FAILED: $*" >&2; exit 1; }
(cd "$root" && blood build blood_native.main --dev -o "$tool") >/dev/null

# A picture, a theme and code that shows them: what the app ships has to be found wherever it runs.
furnish() { # FOLDER
    mkdir -p "$1/pictures"
    cp "$root/examples/gallery/pictures/ada.png" "$1/pictures/"
    printf ':root { --background: #fff4e8; } .dark { --background: #20140a; }\n' >"$1/theme.css"
    sed -i.old -e 's|^assets = .*|assets = ["pictures"]\ntheme = "theme.css"|' -e 's|^width = .*|&\ntitle = "Checked app"|' "$1/app.toml"
    rm "$1/app.toml.old"
}

say "a new counter"
"$tool" new "$work/counter" --template counter --source "$root"
furnish "$work/counter"
if [ $# -gt 0 ]; then
    for platform in "$@"; do say "for $platform"; "$tool" build "$work/counter" --target "$platform"; done
    exit
fi
"$tool" test "$work/counter"
# The app looks at itself: its version, its folders and where a file of its own is. Its tests know nothing of that.
"$tool" add app --app "$work/counter"
rm "$work/counter/main_tests.blood"
sed -i.old -e 's|^pub fn draw(.*|pub fn draw(s: State, mut v: native.View<Msg>) needs { app.About, std.sys.Env } {|' \
    -e 's|^\( *\)v.text("hint",.*|\1let about = app.About.settings()\n\1v.text("about", "${about.version} ${(app.About.asset("asset:/pictures/ada.png") ?? "").ends_with("pictures/ada.png")} ${about.folders().is_some()}", style.new())\n\1v.image("ada", native.Image { uri: "asset:/pictures/ada.png" }, style.new().size(60.0, 60.0), "Ada")|' \
    "$work/counter/main.blood"
rm "$work/counter/main.blood.old"
"$tool" check "$work/counter"
"$tool" package "$work/counter"
packed=$(find "$work/counter/build/package" -name app.json | head -1)
[ -n "$packed" ] || fail "the package has no app.json"
grep -q '"build":1' "$packed" || fail "app.json has no build number"
grep -q assetRoot "$packed" && fail "the package knows the folder it was made in"
[ -f "$(dirname "$packed")/pictures/ada.png" ] || fail "the package lacks the picture"

if [ "$(uname)" = Linux ]; then
    # Away from its sources.
    mv "$(dirname "$packed")" "$work/installed"
    mv "$work/counter" "$work/gone"
    program=$(find "$work/installed" -maxdepth 1 -type f -perm -u+x | head -1)
    cat >"$work/look.sh" <<'END'
"$1" & pid=$!
found=
for _ in $(seq 100); do
    if xdotool search --name '^Checked app$' >/dev/null 2>&1; then found=1; break; fi
    sleep 0.1
done
sleep 1
# A program that failed is gone by now.
kill "$pid" && [ -n "$found" ]
END
    run=()
    if [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then run=(xvfb-run -a); fi
    GSK_RENDERER=cairo timeout 60 "${run[@]}" bash "$work/look.sh" "$program" || fail "the packaged app opened no window"
    say "the packaged app runs"
fi

say "a new app of several files"
"$tool" new "$work/tasks" --template app --name "My Tasks" --source "$root"
"$tool" test "$work/tasks"
"$tool" check "$work/tasks"
"$tool" build "$work/tasks" --dev
say "all is well"
