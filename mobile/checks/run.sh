#!/bin/sh
# Builds the library of the example for this machine and drives it from C. Needs blood and a C
# compiler; what it builds goes to a folder of its own under .blood/.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out="$root/.blood/mobile-checks"
mkdir -p "$out"
cd "$root"
blood build mobile/ios/example --emit staticlib -o "$out/libapp.a" --emit-header "$out/app.h"
# Both ways of saying what the library has must agree.
printf '#include "%s"\n#include "%s"\n' "$out/app.h" "$root/mobile/host/mobile_host.h" > "$out/agree.c"
${CC:-cc} -std=c17 -Wall -Wextra -Werror -fsyntax-only "$out/agree.c"
${CC:-cc} -std=c17 -g -Wall -Wextra -o "$out/steps" "$here/steps.c" "$out/libapp.a" -lm -lpthread -ldl
exec "$out/steps"
