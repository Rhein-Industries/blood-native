#!/bin/sh
# Builds this folder's library and tests the host with it. Needs blood, a C compiler, a JDK of
# version 17 or newer, Maven, and GTK 4, which the package `system` brings on Linux; what follows the script's name goes to Maven, as in `run.sh -Dtest=FormTest`.
set -e
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$here/target"
cd "$here/../../.."
# What goes into the log of the device, on the pipes of this computer.
${CC:-cc} -std=c17 -Wall -Wextra "$here/log_check.c" "$here/../host/log.c" -o "$here/target/log_check"
"$here/target/log_check"
blood build mobile/android/checks --emit cdylib -o "$here/target/libchecks.so"
exec mvn -q -f "$here/pom.xml" test "$@"
