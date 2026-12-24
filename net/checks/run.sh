#!/usr/bin/env bash
# Checks the network against servers on this machine: TLS 1.2 and 1.3, certificates, proxies, WebSockets,
# TCP, calls that are given up. First the C host alone with the sanitizers, then the package. With a
# MinGW compiler and Wine it checks the host of Windows as well.
#
# Needs python3, openssl and a C compiler. `blood` has to be in PATH.
set -euo pipefail
cd "$(dirname "$0")"
cc=${CC:-cc}
out=$(mktemp -d)
server=
trap '[ -z "$server" ] || kill "$server"; rm -rf "$out"' EXIT
mkdir "$out/ports"

# The numbers of curl_api.h are those of the real header.
if echo '#include <curl/curl.h>' | "$cc" -E - >/dev/null 2>&1; then
    names=$(grep -oE '\bCURL[A-Z0-9_a-z]+ = ' ../host/curl_api.h | cut -d' ' -f1 | grep -vE '^CURLOPT_(LONG|PTR|FN|OFF)$|^CURLPROTO_HTTP_HTTPS$')
    for header in '"../host/curl_api.h"' '<curl/curl.h>'; do
        { echo "#include $header"; echo '#include <stdio.h>'; echo 'int main(void) {'
          for n in $names; do echo "printf(\"$n %ld\\n\", (long)$n);"; done; echo '}'; } |
            "$cc" -w -I. -xc - -o "$out/numbers"
        "$out/numbers" >"$out/numbers.${header//[^a-z]/}"
    done
    cmp "$out"/numbers.*
    echo "$(echo "$names" | wc -l) numbers of libcurl are right"
fi

python3 server.py "$out/ports" &
server=$!
for _ in $(seq 300); do [ -f "$out/ports/ports" ] && break; sleep 0.1; done
export SSL_CERT_FILE=$out/ports/ca.pem

"$cc" -std=gnu17 -g -fsanitize=address,undefined -Wall -Wextra ../host/curl.c drive.c -o "$out/drive" -lpthread -ldl
timeout 120 "$out/drive" "$out/ports"
# A program may end at any moment of a call.
for i in $(seq 60); do timeout 20 "$out/drive" "$out/ports" $((i / 3)); done
echo "60 programs ended while they were loading"

(cd ../.. && blood build net_checks.main -o "$out/checks")
timeout 120 "$out/checks" "$out/ports"

if command -v x86_64-w64-mingw32-gcc >/dev/null && command -v wine >/dev/null; then
    x86_64-w64-mingw32-gcc -std=gnu17 -Wall -Wextra ../host/winhttp.c drive.c -o "$out/drive.exe" -lwinhttp -lws2_32
    # Wine does not start with every environment.
    env -i HOME="$HOME" PATH="$PATH" WINEPREFIX="$out/wine" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" \
        bash -c 'cd "$1" && timeout 300 wineboot -i >/dev/null 2>&1; timeout 120 wine drive.exe ports; code=$?; wineserver -k; exit $code' _ "$out"
fi
