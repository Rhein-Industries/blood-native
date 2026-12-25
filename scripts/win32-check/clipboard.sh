#!/bin/bash
# Checks what a terminal app asks of Windows itself, its clipboard and its language: builds a small program for Windows
# around those calls of `console`, and runs it under Wine.
#
#   scripts/win32-check/clipboard.sh [FOLDER]
#
# FOLDER (/tmp/win32-clipboard unless given) gets everything that is made and has to lie outside of the repository. Needs
# what run.sh needs, and clang.
set -euo pipefail
# Bash writes the letters it compares with only in such a locale.
export LC_ALL=C.UTF-8

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
out=${1:-${TMPDIR:-/tmp}/win32-clipboard}
mkdir -p "$out"
out=$(cd "$out" && pwd)
case "$out/" in "$repo"/*) echo "$out lies inside of the repository" >&2; exit 2;; esac
gcc=x86_64-w64-mingw32-gcc

rm -rf "$out/copy" "$out/ir"
mkdir "$out/copy"
(cd "$repo" && git ls-files -z --cached --others --exclude-standard | xargs -0 cp --parents -t "$out/copy" --)
mkdir "$out/copy/clipcheck"
cp "$here"/clipboard/*.blood "$out/copy/clipcheck"
sed -i 's/^        "console",/        "console",\n        "clipcheck",/' "$out/copy/workspace.blood"
# They are no part of what `console` offers.
sed -i 's/^fn windows_/pub fn windows_/' "$out/copy/console/clipboard.blood"
# The copy has none of Blood's own packages yet.
(cd "$out/copy" && ${BLOOD:-blood} pkg fetch >/dev/null)
(cd "$out/copy" && ${BLOOD:-blood} build clipcheck.main --emit-ir --target x86_64-pc-windows-msvc -o "$out/ir")
mkdir "$out/ir/objects"
(cd "$out/ir" && ls -- *.ll | xargs -P "$(nproc)" -I{} "${CLANG:-clang}" --target=x86_64-pc-windows-msvc -O1 -Wno-override-module -c {} -o objects/{}.o)
$gcc -o "$out/clipcheck.exe" "$out"/ir/objects/*.o "$here/names.c" -static -luser32 -lws2_32 -lbcrypt -lsynchronization -ladvapi32 -lshell32 \
    -Wl,--defsym,__chkstk=___chkstk_ms,--defsym,blood_restore_abnormal_exit=__blood_default_blood_restore_abnormal_exit,--defsym,blood_restore_abnormal_exit_async=__blood_default_blood_restore_abnormal_exit_async
$gcc -o "$out/fill.exe" "$here/clipboard/fill.c" -static -luser32
rm -rf "$out/ir" "$out/copy"

export WINEPREFIX=$out/wine WINEDEBUG=-all WINEDLLOVERRIDES="mscoree=;mshtml="
cd "$out"
timeout 300 xvfb-run -a bash -c 'wineboot -i; wine fill.exe clipcheck.exe full; wine fill.exe clipcheck.exe; LC_ALL=de_AT.UTF-8 wine clipcheck.exe; wineserver -k' >"$out/log" 2>&1 || true
bad=0
for want in $'clipboard [Gr\u00fc\u00dfe' $'aus \u4f60\u597d \U0001f600]' 'clipboard [nothing]' 'language [de-AT]'; do
    if tr -d '\r' <"$out/log" | grep -qFx -- "$want"; then echo "ok    $want"; else echo "FAIL  $want"; bad=1; fi
done
exit $bad
