#!/usr/bin/env bash
# Runs the UIKit host (mobile/ios/uikit*.m) on Linux with the app mobile/ios/services, which has a button for every
# service of the system. mobile/ios/checks has the declarations of UIKit it needs, written from Apple's
# documentation, and an imitation of what they do on top of GNUstep. That shows what the host does with the answers it
# expects, not whether the real UIKit gives those: only a Mac can.
#
#   scripts/check-uikit.sh           runs the checks
#   scripts/check-uikit.sh --build OUT  only builds the program with the checks, for a debugger
#   scripts/check-uikit.sh --types   only checks the types of the host, with every warning
#
# Needs a GNUstep as `scripts/check-gnustep.sh --build DIR` makes it, with GNUSTEP_ROOT naming DIR, and clang, lld,
# xvfb, python3 and the headers of cairo. OUT names a folder for a picture of the page.
set -euo pipefail
clang=${BLOOD_CC:-clang}
root=${GNUSTEP_ROOT:?build a GNUstep with "scripts/check-gnustep.sh --build DIR" and set GNUSTEP_ROOT to DIR}
cd "$(dirname "$0")/.."
export PATH=$root/bin:$PATH LD_LIBRARY_PATH=$root/lib
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# Every framework is that one file.
for f in UIKit/UIKit UIKit/UIGestureRecognizerSubclass AVFAudio/AVFAudio CoreImage/CoreImage CoreTelephony/CTCellularData CoreText/CoreText ImageIO/ImageIO \
    MediaPlayer/MediaPlayer Network/Network PhotosUI/PhotosUI QuartzCore/QuartzCore UniformTypeIdentifiers/UniformTypeIdentifiers UserNotifications/UserNotifications; do
    mkdir -p "$work/include/${f%/*}"
    echo "#import \"$PWD/mobile/ios/checks/declarations.h\"" > "$work/include/$f.h"
done
gnustep=$(gnustep-config --objc-flags | sed 's/-MMD -MP//; s/-Wall//; s/-DGNUSTEP //')
common="$gnustep -std=gnu17 -fobjc-arc -Wno-deprecated-declarations -I$work/include -I$root/include -Idesktop/host"
ios="$common -UGNUSTEP -DTARGET_OS_IPHONE=1 -include UIKit/UIKit.h"
if [ "${1:-}" = --types ]; then
    failed=0
    for f in mobile/ios/uikit*.m; do "$clang" $ios -Wall -Wextra -Werror -fsyntax-only "$f" || failed=1; done
    exit $failed
fi

# The library of the app, as an iPhone has it: without the hosts for the desktop.
mkdir "$work/tree"
git ls-files -z --cached --others --exclude-standard | xargs -0 cp --parents -t "$work/tree" 2>/dev/null || true
[ ! -d .blood/pkgs ] || { mkdir -p "$work/tree/.blood" && cp -r .blood/pkgs "$work/tree/.blood/"; }
python3 - "$work/tree" <<'P'
import sys
for name in ("desktop", "system"):
    path = f"{sys.argv[1]}/{name}/package.blood"
    text = open(path).read()
    linux, macos, windows = (text.index(f"{one}: Link {{") for one in ("linux", "macos", "windows"))
    end = min(at for at in (macos, windows) if at > linux)
    open(path, "w").write(text[:linux] + text[end:])
P
(cd "$work/tree" && blood build mobile/ios/services --emit staticlib -o "$work/libapp.a")

for f in mobile/ios/uikit*.m mobile/ios/checks/*.m; do
    echo "$f $work/$(basename "$f" .m).o"
done | xargs -P "$(nproc)" -L1 sh -c '"$0" '"$ios"' $(pkg-config --cflags cairo) -g -w -c "$1" -o "$2"' "$clang"
"$clang" $common -DGNUSTEP $(pkg-config --cflags cairo) -w -c desktop/host/appkit_gnustep.m -o "$work/gnustep.o"
"$clang" -fuse-ld=lld "$work"/*.o "$work/libapp.a" -L"$root/lib" "-Wl,-rpath,$root/lib" -lgnustep-gui -lgnustep-base -lobjc -lcairo -lm -lpthread -ldl -rdynamic -o "$work/checks"
if [ "${1:-}" = --build ]; then
    cp "$work/checks" "$2"
    exit
fi
export OUT=${OUT:-$work}
# GNUstep keeps its settings, and the app its documents, below the home folder.
mkdir -p "$work/home"
HOME=$work/home TMPDIR=$work TEMP=$work timeout 300 xvfb-run -a "$work/checks"
