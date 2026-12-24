#!/bin/sh
# Builds this folder's library and tests the host with it. Needs blood, a JDK of version 17 or newer
# and Maven; what follows the script's name goes to Maven, as in `run.sh -Dtest=FormTest`.
set -e
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$here/target"
cd "$here/../../.."
blood build mobile/android/checks --emit cdylib -o "$here/target/libchecks.so"
exec mvn -q -f "$here/pom.xml" test "$@"
