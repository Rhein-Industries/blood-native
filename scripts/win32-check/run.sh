#!/bin/bash
# Checks the host for Windows on Linux: builds it with MinGW-w64 and runs it under Wine.
#
#   scripts/win32-check/run.sh [FOLDER]
#
# FOLDER (/tmp/win32-check unless given) gets everything that is made, the pictures too. It has to
# lie outside of the repository. BLOOD names the toolchain if it is not `blood`; TREES how many
# random trees to try (400), ROUNDS how long to go on with random and broken changes (60).
#
# Needs, on Ubuntu: gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64 wine64 wine xvfb xauth x11-xkb-utils
# xdotool imagemagick openbox locales, and clang, no older than the one that Blood uses (CLANG if it has another name),
# for a second opinion on the sources and for a program that is for Windows altogether.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
out=${1:-${TMPDIR:-/tmp}/win32-check}
mkdir -p "$out"
out=$(cd "$out" && pwd)
case "$out/" in "$repo"/*) echo "$out lies inside of the repository" >&2; exit 2;; esac
mkdir -p "$out"/{objects,record,pictures,bin}
bad=0

say() { printf '\n== %s\n' "$*"; }
# Prints what went wrong, and how much went well.
result() {
    local ok; ok=$(grep -c '^ok' "$1" || true)
    grep '^skip' "$1" || true
    if [ "$2" = 0 ] && [ "$ok" != 0 ] && ! grep -q '^FAIL' "$1"; then echo "$ok ok"; else bad=1; grep -v '^ok\|^skip' "$1" || true; echo "$ok ok, but it ended with $2"; fi
}

defines=(-DWIN32_LEAN_AND_MEAN -DUNICODE -D_UNICODE -DCOBJMACROS -D_CRT_SECURE_NO_WARNINGS)
strict=(-std=c17 -O1 -g -Wall -Wextra -Wpedantic -Werror "${defines[@]}" -I"$repo/desktop/host")
libs=(-ld3d11 -ld2d1 -ldwrite -ldwmapi -limm32 -lole32 -loleaut32 -luuid -ldxguid -luser32 -lgdi32 -lshell32 -lshlwapi -luxtheme -lwindowscodecs -ladvapi32 -lpsapi)
gcc=x86_64-w64-mingw32-gcc

say "The sources, without a warning"
objects=()
for c in "$repo"/desktop/host/{win32*,post}.c; do
    o=$out/objects/$(basename "$c" .c).o
    $gcc "${strict[@]}" -c "$c" -o "$o"
    objects+=("$o")
done
# Those of the package `system`, which stand on the ones of the window.
services=()
for c in "$repo"/system/host/{windows*,provide}.c; do
    o=$out/objects/$(basename "$c" .c).o
    $gcc "${strict[@]}" -I"$repo/system/host" -c "$c" -o "$o"
    services+=("$o")
done
echo "gcc: ${#objects[@]} files and ${#services[@]}"
if command -v "${CLANG:=clang}" >/dev/null; then
    for c in "$repo"/system/host/windows*.c; do "$CLANG" --target=x86_64-w64-mingw32 "${strict[@]}" -I"$repo/system/host" -Wno-unknown-warning-option -fsyntax-only "$c"; done
    for c in "$repo"/desktop/host/win32*.c; do "$CLANG" --target=x86_64-w64-mingw32 "${strict[@]}" -Wno-unknown-warning-option -fsyntax-only "$c"; done
    echo "clang: ${#objects[@]} files"
fi
$gcc "${strict[@]}" -o "$out/host.exe" "$here/host.c" "${objects[@]}" -static "${libs[@]}"
$gcc "${strict[@]}" -I"$repo/system/host" -o "$out/services.exe" "$here/services.c" "${objects[@]}" "${services[@]}" -static "${libs[@]}"
$gcc "${strict[@]}" -I"$repo/system/host" -o "$out/screens.exe" "$here/screens.c" "${objects[@]}" $(printf '%s\n' "${services[@]}" | grep -v windows_window) -static "${libs[@]}"
$gcc "${strict[@]}" -o "$out/replay.exe" "$here"/replay*.c "${objects[@]}" -static "${libs[@]}"
x86_64-w64-mingw32-g++ -std=c++17 -w "${defines[@]}" -I"$repo/desktop/host" -o "$out/slots.exe" "$here/slots.cpp" -static

# The same programs as ever, on Linux, but what they call is host.exe under Wine.
say "The programs that drive it"
rm -rf "$out/copy"
mkdir "$out/copy"
# Everything the repository holds, as each member of the workspace has to be there.
(cd "$repo" && git ls-files -z --cached --others --exclude-standard | xargs -0 cp --parents -t "$out/copy" --)
cp -r "$here/pages" "$out/copy"
cp "$here"/{bridge.c,link.h} "$out/copy/desktop/host/"
sed -i 's/^\( *\)members: \[/\1members: ["pages", /' "$out/copy/workspace.blood"
sed -i '/^ *linux: Link {/,/^        }/c\        linux: Link { c_sources: ["host/bridge.c"], c_flags: ["-std=gnu17"] }' "$out/copy/desktop/package.blood"
# GTK's loop is not there, and Blood takes no file from outside of a package for another system.
sed -i 's/^#ifdef __linux__/#if 0/; s|^#include "../desktop/host/native_host.h"|#include <stdint.h>|' "$out/copy/checks/loop.c"
for n in checks pages; do (cd "$out/copy" && ${BLOOD:-blood} build $n.main -o "$out/bin/$n"); done

# And one that is for Windows altogether. Blood has the linker of Visual Studio make it; here MinGW-w64
# takes what Blood hands to that.
if command -v "${CLANG:=clang}" >/dev/null; then
    ir=$out/ir
    rm -rf "$ir"
    (cd "$out/copy" && ${BLOOD:-blood} build checks.main --emit-ir --target x86_64-pc-windows-msvc -o "$ir")
    mkdir "$ir/objects"
    (cd "$ir" && ls -- *.ll | xargs -P "$(nproc)" -I{} "$CLANG" --target=x86_64-pc-windows-msvc -O1 -Wno-override-module -c {} -o objects/{}.o)
    $gcc "${strict[@]}" -o "$out/checks.exe" "$ir"/objects/*.o "$out/copy/checks/loop.c" "$here/names.c" "${objects[@]}" -static "${libs[@]}" -lws2_32 -lbcrypt -lsynchronization \
        -Wl,--defsym,__chkstk=___chkstk_ms,--defsym,blood_restore_abnormal_exit=__blood_default_blood_restore_abnormal_exit,--defsym,blood_restore_abnormal_exit_async=__blood_default_blood_restore_abnormal_exit_async
    # The app that system/checks/main.blood is. Blood takes no file from outside of a package for another system.
    sed -i 's/common: Link { c_sources: \["around.c"\] }/common: Link {}/' "$out/copy/system/checks/package.blood"
    rm -rf "$ir"
    (cd "$out/copy" && ${BLOOD:-blood} build system.checks.main --emit-ir --target x86_64-pc-windows-msvc -o "$ir")
    mkdir "$ir/objects"
    (cd "$ir" && ls -- *.ll | xargs -P "$(nproc)" -I{} "$CLANG" --target=x86_64-pc-windows-msvc -O1 -Wno-override-module -c {} -o objects/{}.o)
    $gcc "${strict[@]}" -I"$repo/system/host" -o "$out/steered.exe" "$ir"/objects/*.o "$repo/system/checks/around.c" "$here/names.c" "${objects[@]}" "${services[@]}" -static "${libs[@]}" -lws2_32 -lbcrypt -lsynchronization \
        -Wl,--defsym,__chkstk=___chkstk_ms,--defsym,blood_restore_abnormal_exit=__blood_default_blood_restore_abnormal_exit,--defsym,blood_restore_abnormal_exit_async=__blood_default_blood_restore_abnormal_exit_async
    rm -rf "$ir"
fi

export WINEPREFIX=$out/wine WINEDEBUG=-all WINEDLLOVERRIDES="mscoree=;mshtml="
# What the checks throw away stays in here.
export XDG_DATA_HOME=$out/xdg
export BN_HOST_EXE="exec wine $out/host.exe 2>/dev/null"
# A picture with transparent corners, for the page with pictures.
convert -size 40x30 gradient:red-blue \( -size 40x30 xc:black -fill white -draw 'roundrectangle 0,0,39,29,8,8' \) -alpha off -compose CopyOpacity -composite "$out/picture.png"
export PAGES_PICTURE="Z:${out//\//\\}\\picture.png"
# A photo with another color in each corner, and an icon for a program that has none.
convert \( -size 20x15 xc:red xc:lime +append \) \( -size 20x15 xc:blue xc:white +append \) -append -quality 95 -sampling-factor 1x1 "$out/record/photo.jpg"
convert -size 48x48 gradient:red-blue -define icon:auto-resize=48,32,16 "$out/icon.ico"
# A German keyboard, for dead keys and AltGr.
screen() { timeout "$1" xvfb-run -a -s "-screen 0 1400x1200x24 -noreset" bash -c 'setxkbmap de; "$@" 2>"${ERRORS:-/dev/null}"' _ "${@:2}"; }
# The same with a window manager, which sizes windows, and does it in place of Windows.
managed() { screen "$1" bash -c 'openbox >/dev/null 2>&1 & sleep 1; "$@"' _ "${@:2}"; }
# Wine takes one program after another here; two X servers at once confuse it.
scale() { screen 120 wine reg add 'HKCU\Control Panel\Desktop' /v LogPixels /t REG_DWORD /d "$1" /f >/dev/null; }

say "A new Windows"
rm -rf "$WINEPREFIX"
screen 300 wineboot -i
# A drive Q: of a network, which has no Recycle Bin. It is the folder that services.exe works in.
mkdir -p "$out/files"
ln -sfn "$out/files" "$WINEPREFIX/dosdevices/q:"
screen 120 wine reg add 'HKLM\Software\Wine\Drives' /v q: /d network /f >/dev/null
scale 96

say "The interfaces that are written down in win32_com.h"
code=0; screen 60 wine "$out/slots.exe" >"$out/slots.log" || code=$?
tail -1 "$out/slots.log"
[ $code = 0 ] || bad=1

say "Several displays"
code=0; screen 60 wine "$out/screens.exe" >"$out/screens.log" || code=$?
result "$out/screens.log" $code

say "The checks of all hosts"
code=0; timeout 3600 xvfb-run -a -s "-screen 0 1400x1200x24 -noreset" "$out/bin/checks" 1 $((${TREES:-400} + 1)) >"$out/checks.log" 2>&1 || code=$?
result "$out/checks.log" $code

if [ -e "$out/checks.exe" ]; then
    say "The same checks as a program for Windows"
    code=0; ERRORS=$out/checks-exe.log screen 1800 wine "$out/checks.exe" 1 $((${TREES:-400} + 1)) || code=$?
    result "$out/checks-exe.log" $code
    say "Work in the background, there"
    code=0; ERRORS=$out/work-exe.log screen 300 wine "$out/checks.exe" work || code=$?
    result "$out/work-exe.log" $code
fi

pages="looks text controls controls-open canvas images roles input"
say "Pages of the core, recorded"
for p in $pages; do
    rm -f "$out/record/$p.wire"
    BN_RECORD=$out/record/$p.wire screen 120 "$out/bin/pages" $p record >"$out/record/$p.frames"
done
wc -l "$out"/record/*.frames | tail -1
for dpi in 96 144; do
    scale $dpi
    for p in $pages; do
        say "$p at $dpi dots an inch"
        code=0; screen 180 wine "$out/replay.exe" "$out/record" $p >"$out/$p-$dpi.log" || code=$?
        result "$out/$p-$dpi.log" $code
        PICTURE=$out/pictures/$p-$dpi.png screen 60 bash -c '"$@" & sleep 6; import -window root -trim "$PICTURE"; kill $!; wait' _ "$out/bin/pages" $p || true
    done
    say "What holds on every page, at $dpi dots an inch"
    code=0; screen 180 wine "$out/replay.exe" "$out/record" rules >"$out/rules-$dpi.log" || code=$?
    result "$out/rules-$dpi.log" $code
    say "The window, at $dpi dots an inch"
    code=0; managed 300 wine "$out/replay.exe" "$out/record" window >"$out/window-$dpi.log" || code=$?
    result "$out/window-$dpi.log" $code
    say "Fingers, buttons, keys, fields and what other programs hand over, at $dpi dots an inch"
    code=0; managed 300 wine "$out/replay.exe" "$out/record" hands >"$out/hands-$dpi.log" || code=$?
    result "$out/hands-$dpi.log" $code
    say "What surrounds the window, at $dpi dots an inch"
    code=0; managed 300 wine "$out/replay.exe" "$out/record" life >"$out/life-$dpi.log" || code=$?
    result "$out/life-$dpi.log" $code
    say "The services of the system, at $dpi dots an inch"
    mkdir -p "$out/files"
    code=0; managed 300 wine "$out/services.exe" "Z:$out/files" >"$out/services-$dpi.log" || code=$?
    result "$out/services-$dpi.log" $code
    say "The window moved and sized by hand, at $dpi dots an inch"
    code=0; screen 180 wine "$out/replay.exe" "$out/record" hand >"$out/hand-$dpi.log" || code=$?
    result "$out/hand-$dpi.log" $code
    say "Only what changed is painted, at $dpi dots an inch"
    code=0; managed 1800 wine "$out/replay.exe" "$out/record" parts "$((${ROUNDS:-60} / 3 + 1))" >"$out/parts-$dpi.log" || code=$?
    grep '^      ' "$out/parts-$dpi.log" || true
    result "$out/parts-$dpi.log" $code
done
scale 96

if [ -e "$out/steered.exe" ]; then
    say "An app in Blood that is steered from outside"
    code=0; managed 600 "$here/steered.sh" "$out/steered.exe" "$out" >"$out/steered-said.log" || code=$?
    result "$out/steered-said.log" $code
fi

say "A start that fails"
code=0; screen 120 wine "$out/replay.exe" "$out/record" start >"$out/start.log" || code=$?
result "$out/start.log" $code

if localedef -i he_IL -f UTF-8 "$out/he_IL.UTF-8" 2>/dev/null; then
    say "A user who reads from the right"
    code=0; screen 120 env LOCPATH="$out" LC_ALL=he_IL.UTF-8 wine "$out/replay.exe" "$out/record" hebrew >"$out/hebrew.log" || code=$?
    result "$out/hebrew.log" $code
else
    echo "skip  no Hebrew here for right to left"
fi

say "Tab through a page with links, with the core"
code=0; timeout 300 xvfb-run -a -s "-screen 0 1400x1200x24 -noreset" "$out/bin/pages" walk >"$out/walk.log" 2>&1 || code=$?
result "$out/walk.log" $code

for p in attack leaks; do
    say "$([ $p = attack ] && echo "Random, broken and huge changes" || echo "Thousands of changes")"
    code=0; screen 3600 wine "$out/replay.exe" "$out/record" $p "${ROUNDS:-60}" >"$out/$p.log" || code=$?
    result "$out/$p.log" $code
done

say "$([ $bad = 0 ] && echo "Everything is right" || echo "Something is wrong"); look at the pictures in $out/pictures"
exit $bad
