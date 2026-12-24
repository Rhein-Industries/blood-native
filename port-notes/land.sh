#!/usr/bin/env bash
# land.sh WORKTREE: takes the finished branch of a worktree into the trunk (`nsh-port`) and pushes it.
# One at a time. It merges the trunk into the branch, writes the generated files, type-checks and runs ALL tests
# there, and only then moves the trunk. Needs 5 to 40 minutes: run it in the background.
# Exit codes: 0 landed; 2 uncommitted files; 3 conflict with the trunk; 5 type check; 6 tests; 7 trunk or push.
S=/tmp/claude-0/s/582132403189/scratchpad
R=/home/user/blood-native
w=$(cd "$1" && pwd) || exit 2
cd "$w" || exit 2
b=$(git branch --show-current)
say() { printf '%s %s: %s\n' "$(date -u +%H:%M)" "$b" "$*" | tee -a $S/land.log; }
trailer=$'\n\nCo-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>\nClaude-Session: https://claude.ai/code/session_01KbH56zYQ5onMdxPAvJf6UH'
[ -n "$b" ] && [ "$b" != main ] && [ "$b" != nsh-port ] || { echo "not on a branch of your own"; exit 2; }
[ -z "$(git status --short)" ] || { git status --short | head; echo "commit first"; exit 2; }
exec 8>$S/land.lock
flock 8
log=$S/tmp/land-$(echo "$b" | tr / -).log; : > "$log"
export BB_NOW=1
if ! git merge-base --is-ancestor nsh-port HEAD; then
  if ! git merge --no-ff nsh-port -m "Merge nsh-port into $b$trailer" >>"$log" 2>&1; then
    if [ "$(git diff --name-only --diff-filter=U | sort -u)" = package.lock ]; then git checkout --ours package.lock; git add package.lock; git commit -qm "Merge nsh-port into $b$trailer"
    else git diff --name-only --diff-filter=U | head -30; git merge --abort; say "conflict with the trunk"; echo "Merge nsh-port into your branch yourself, resolve, test, and call this again."; exit 3; fi
  fi
fi
[ -f scripts/gallery.py ] && python3 scripts/gallery.py >>"$log" 2>&1
$S/bb blood pkg lock --offline >>"$log" 2>&1 || $S/bb blood pkg lock >>"$log" 2>&1
[ -z "$(git status --short)" ] || { git add -A; git commit -qm "Write the generated files again$trailer"; }
timeout 1200 $S/bb blood check >"$log" 2>&1 || { tail -40 "$log"; say "type check failed"; exit 5; }
timeout 4000 $S/bb blood test >"$log" 2>&1 || { grep -vE '^\s*pass|native$' "$log" | tail -60; say "tests failed, see $log"; exit 6; }
t=$(tail -1 "$log")
cd $R || exit 7
[ -z "$(git status --short)" ] || { say "the trunk's checkout is not clean"; exit 7; }
git merge -q --ff-only "$b" || { say "the trunk cannot move forward"; exit 7; }
ok=1; for i in 1 2 3 4; do git push -q origin nsh-port 2>>"$log" && { ok=0; break; }; sleep $((2**i)); done
[ $ok = 0 ] || say "landed here, but the push failed"
rm -rf "$w/.blood"
say "landed $(git rev-parse --short HEAD) | $t"
