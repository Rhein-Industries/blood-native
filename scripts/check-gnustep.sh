#!/usr/bin/env bash
# Runs the widget checks against desktop/host/appkit.m on Linux, with GNUstep standing in for
# AppKit. It covers creating, moving, updating and removing widgets and their events. It does not
# cover sizing, and it is no substitute for scripts/check.sh on a Mac.
# Needs: clang, gobjc, libgnustep-gui-dev, gnustep-back, xvfb.
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp -r native examples checks workspace.blood scripts "$work"

objc=$(gcc -print-file-name=include)
flags=$(gnustep-config --objc-flags | sed 's/-MMD -MP//; s/-fobjc-exceptions//')
# Blood compiles the Linux host, host/gtk.c. This compiler builds appkit.m in its place.
cat > "$work/cc" <<CC
#!/usr/bin/env bash
args=() extra=() link=(-L$(dirname "$objc") -lgnustep-gui -lgnustep-base -lobjc -lm)
for a in "\$@"; do
    case "\$a" in
        -c) link=(); args+=("\$a") ;;
        *host/gtk.c)
            extra=($flags -idirafter $objc -fobjc-runtime=gcc -x objective-c -w -include $work/scripts/gnustep_stack.h)
            args+=("\${a%gtk.c}appkit.m") ;;
        -std=c17) args+=(-std=gnu17) ;;
        -lgtk-4|-lpango-1.0|-lgobject-2.0|-lglib-2.0) ;;
        *) args+=("\$a") ;;
    esac
done
exec "${BLOOD_CC:-clang}" "\${extra[@]}" "\${args[@]}" "\${link[@]}"
CC
chmod +x "$work/cc"
cd "$work"
BLOOD_CC="$work/cc" blood build checks.main -o "$work/run-checks"
[[ $(ldd "$work/run-checks") == *gnustep-gui* ]] || { echo "not linked against GNUstep" >&2; exit 1; }
timeout 40 xvfb-run -a "$work/run-checks" 2> >(grep -v "Failed to determine offsets" >&2)
