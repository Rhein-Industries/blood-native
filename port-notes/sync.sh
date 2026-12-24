#!/usr/bin/env bash
# Brings the local trunk up to what other machines have landed. Safe at any time.
S=/tmp/claude-0/s/582132403189/scratchpad
R=${LAND_REPO:-/home/user/blood-native}
git -C $R fetch -q origin nsh-port 2>/dev/null
for i in 1 2 3 4; do git -C $R merge -q --ff-only origin/nsh-port 2>/dev/null && break; sleep 2; done
git -C $R log -1 --format='trunk: %h %s' nsh-port
echo "What finished packages ask of yours: $S/for-others.md. Stop only your own processes, by process id, never with pkill and a pattern."
