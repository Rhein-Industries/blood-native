#!/usr/bin/env bash
# Runs the checks of the AppKit host (desktop/host/appkit*.m) on Linux: its own, in
# desktop/host/appkit*_checks.m, those of the macOS side of `system`, in system/host/macos_checks.m, and the
# program `checks`. GNUstep stands in for AppKit and
# desktop/host/appkit_gnustep.m for the layers GNUstep does not have. They cover the tree of views,
# their places, text, fields, controls, scrolling, keys, focus, events, drawings, broken buffers,
# memory and some colors on the screen. It is no substitute for scripts/check.sh and the host's own
# checks on a Mac: what the host asks of AppKit there may behave differently, and code under
# `#ifndef GNUSTEP` is not even compiled. For that there is --types, and scripts/first-mac.sh for a Mac.
#
#   scripts/check-gnustep.sh [FROM TO]    the random trees to check, as for `checks`
#   scripts/check-gnustep.sh --app MODULE OUT  builds another program that way, to look at it
#   scripts/check-gnustep.sh --types      type-checks what only a Mac compiles, with
#                                         scripts/apple_declarations.h for what GNUstep lacks
#   scripts/check-gnustep.sh --build DIR  builds a GNUstep that has ARC into DIR (some minutes)
#
# GNUSTEP_ROOT names the folder that --build filled. The GNUstep of Debian and Ubuntu is made for
# GCC's runtime, which has neither ARC nor blocks. Needs: clang, xvfb and the headers of cairo; for
# --build also cmake, ninja, lld, make, curl and the headers of libffi, libxml2, gnutls, libpng,
# libjpeg, X11, Xcursor, Xft and, where libxslt is installed, of that.
set -euo pipefail
clang=${BLOOD_CC:-clang}

if [ "${1:-}" = --build ]; then
    root=$(mkdir -p "$2" && cd "$2" && pwd)
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    cd "$work"
    export CC=$clang CXX=${clang/clang/clang++} CPPFLAGS="-I$root/include" LDFLAGS="-L$root/lib -Wl,-rpath,$root/lib -fuse-ld=lld"
    fetch() { mkdir "$1" && curl -fsSL "$2" | tar xz -C "$1" --strip-components=1; }
    from=https://ftp.gnustep.org/pub/gnustep/core
    fetch objc https://codeload.github.com/gnustep/libobjc2/tar.gz/refs/tags/v2.2.1
    fetch make $from/gnustep-make-2.9.4.tar.gz
    fetch base $from/gnustep-base-1.32.0.tar.gz
    fetch gui $from/gnustep-gui-0.33.0.tar.gz
    fetch back $from/gnustep-back-0.33.0.tar.gz
    cmake -S objc -B objc/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$root" \
        -DTESTS=OFF -DGNUSTEP_INSTALL_TYPE=NONE -DEMBEDDED_BLOCKS_RUNTIME=ON
    ninja -C objc/build install
    (cd make && ./configure --prefix="$root" --with-layout=fhs --with-library-combo=ng-gnu-gnu \
        --with-runtime-abi=gnustep-2.0 --disable-importing-config-file && make install)
    set +u
    . "$root/share/GNUstep/Makefiles/GNUstep.sh"
    set -u
    export LD_LIBRARY_PATH=$root/lib
    (cd base && ./configure --prefix="$root" --disable-libdispatch && make -j"$(nproc)" install)
    (cd gui && ./configure --prefix="$root" --disable-sound --disable-icu-config && make -j"$(nproc)" install)
    (cd back && ./configure --prefix="$root" --enable-graphics=cairo && make -j"$(nproc)" install)
    echo "GNUSTEP_ROOT=$root"
    exit
fi

root=${GNUSTEP_ROOT:?build a GNUstep with "$0 --build DIR" and set GNUSTEP_ROOT to DIR}
root=$(realpath "$root") # what follows works in other folders
if [ "${1:-}" = --types ]; then
    cd "$(dirname "$0")/../desktop/host"
    export PATH=$root/bin:$PATH
    work=$(mktemp -d)
    trap 'rm -rf "$work"' EXIT
    # Every framework is that one file.
    for f in CoreText QuartzCore CoreGraphics Network Carbon ImageIO MediaPlayer ServiceManagement UniformTypeIdentifiers UserNotifications; do
        mkdir "$work/$f"
        echo '#import "../../scripts/apple_declarations.h"' > "$work/$f/$f.h"
    done
    flags=$(gnustep-config --objc-flags | sed 's/-MMD -MP//; s/-Wall//; s/-DGNUSTEP //')
    failed=0
    for f in appkit*.m; do
        [ "$f" != appkit_gnustep.m ] || continue
        "$clang" $flags -UGNUSTEP "-I$work" -I. -std=gnu17 -fobjc-arc -Wall -Wextra -Werror -fsyntax-only "$f" || failed=1
    done
    cd ../../system/host
    for f in macos*.m apple*.m; do
        "$clang" $flags -UGNUSTEP "-I$work" -I. -I../../desktop/host -include ../../scripts/apple_declarations.h -std=gnu17 -fobjc-arc -Wall -Wextra -Werror -fsyntax-only "$f" || failed=1
    done
    exit $failed
fi
module=checks.main out=
if [ "${1:-}" = --app ]; then module=$2 out=$(realpath -m "$3"); fi
cd "$(dirname "$0")/.."
work=$(mktemp -d)
# GNUstep starts helpers that outlive the programs. Those of this run have its folder as TEMP.
finish() {
    local p
    for p in /proc/[0-9]*; do
        if grep -qzxF "TEMP=$work/tmp" "$p/environ" 2>/dev/null; then kill -KILL "${p#/proc/}" 2>/dev/null || true; fi
    done
    rm -rf "$work"
}
trap finish EXIT
cp -r ./*/ workspace.blood package.lock "$work"
export PATH=$root/bin:$PATH LD_LIBRARY_PATH=$root/lib

# In this copy the Linux host is the AppKit one.
python3 - "$work" <<'PY'
import glob, json, os, sys
for package, files, more in [("desktop", "appkit*.m", []), ("system", "[ma][ap][cp]*.m", ["host/provide.c"])]:
    at = os.path.join(sys.argv[1], package)
    sources = more + sorted("host/" + os.path.basename(f) for f in glob.glob(at + "/host/" + files) if not f.endswith("_checks.m"))
    text = open(at + "/package.blood").read()
    start, end = text.index("linux: Link {"), text.index("macos: Link {")
    link = 'linux: Link { c_sources: %s, c_flags: ["-fobjc-arc"], libs: ["gnustep-gui", "gnustep-base", "objc", "cairo", "m"] }' % json.dumps(sources)
    open(at + "/package.blood", "w").write(text[:start] + link + "\n        " + text[end:])
PY
# A package in the folder of another is not looked for there.
sed -i "s#../../desktop/host/#$work/desktop/host/#" "$work"/system/host/{macos,apple}*

# Its loop of the system is one of GTK's. The host's own checks have one of AppKit's.
sed -i 's/^#ifdef __linux__/#if 0/' "$work/checks/loop.c"

# A package may not name folders outside of itself, so the compiler adds those of GNUstep.
flags=$(gnustep-config --objc-flags | sed 's/-MMD -MP//; s/-Wall//')
cat > "$work/cc" <<CC
#!/usr/bin/env bash
for a in "\$@"; do
    case "\$a" in *.m) exec "$clang" $flags $(pkg-config --cflags cairo) "-L$root/lib" -Wno-unused-command-line-argument -std=gnu17 "\$@" ;; esac
done
exec "$clang" "-L$root/lib" -Wno-unused-command-line-argument "\$@"
CC
chmod +x "$work/cc"
cd "$work"
BLOOD_CC=$work/cc blood build "$module" -o "${out:=$work/run-checks}"
[[ $(ldd "$out") == *gnustep-gui* ]] || { echo "not linked against GNUstep" >&2; exit 1; }
[ "${1:-}" != --app ] || exit 0
"$work/cc" -fobjc-arc desktop/host/appkit*.m -x c desktop/host/post.c -x none -o "$work/host-checks" -lgnustep-gui -lgnustep-base -lobjc -lcairo -lm
"$work/cc" -fobjc-arc $(ls desktop/host/appkit*.m system/host/{macos,apple}*.m | grep -v '/appkit.*_checks') -x c desktop/host/post.c -x none -o "$work/system-checks" -lgnustep-gui -lgnustep-base -lobjc -lcairo -lm
run=()
if [ -z "${DISPLAY:-}" ]; then run=(xvfb-run -a); fi
# Programs with GNUstep share a process for the clipboard, which they find through this folder and
# which ends with the display of the first of them. These two get one of their own.
export TEMP=$work/tmp
mkdir -m 700 "$TEMP"
# GNUstep catches the signal that asks a program to end.
"${run[@]}" timeout -k 5 "${CHECK_SECONDS:-600}" "$work/host-checks"
"${run[@]}" timeout -k 5 "${CHECK_SECONDS:-600}" "$work/system-checks"
"${run[@]}" timeout -k 5 "${CHECK_SECONDS:-600}" "$work/run-checks" "$@"
"${run[@]}" timeout -k 5 60 "$work/run-checks" work
