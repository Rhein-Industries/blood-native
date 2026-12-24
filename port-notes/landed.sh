#!/usr/bin/env bash
# landed.sh [--wait] NAME...: which of these branches (w-<package> or c-<component>) are in the trunk on GitHub.
# With --wait it blocks until at least one is, for at most 9 minutes, and then says NOTHING YET.
D=$(dirname "$(readlink -f "$0")"); R=${LAND_REPO:-/home/user/blood-native}
w=; [ "$1" = --wait ] && { w=1; shift; }
end=$((SECONDS + ${LANDED_WAIT:-540}))
while :; do
  git -C $R fetch -q origin nsh-port 2>/dev/null; f=
  for n in "$@"; do [ -n "$(git -C $R log origin/nsh-port --extended-regexp --grep "port/$n( |\$)" -1 --format=%h)" ] && { echo "$n"; f=1; }; done
  [ $f ] && { $D/sync.sh >/dev/null; exit 0; }
  [ $w ] && [ $SECONDS -lt $end ] || { echo "NOTHING YET"; exit 0; }
  sleep 30
done
