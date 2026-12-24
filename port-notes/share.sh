#!/usr/bin/env bash
# Machine A only, detached: puts new building plans (briefs/) and checked audit findings (audit/) on the helper branch,
# so that the other machines can read them. Every 5 minutes, only when something changed.
S=/tmp/claude-0/s/582132403189/scratchpad B=nsh-port-unfinished
exec 5>$S/share.lock; flock -n 5 || { echo "runs already"; exit 0; }
cd /home/user/blood-native || exit 1
while :; do
  for try in 1 2 3 4; do
    git fetch -q origin +$B:refs/remotes/origin/$B || break
    export GIT_INDEX_FILE=$S/tmp/share.index
    git read-tree origin/$B
    for f in $S/briefs/*.md $S/briefs/packages.json $S/audit/*.json; do
      [ -s "$f" ] || continue
      # Nothing personal and no key goes to a public branch.
      grep -qiE '@gmail|api[_-]?key *[=:] *[^ ]{16}|ghp_|github_pat_|-----BEGIN' "$f" && { echo "held back: $f"; continue; }
      git update-index --add --cacheinfo 100644,$(git hash-object -w "$f"),port-notes/${f#$S/}
    done
    t=$(git write-tree); unset GIT_INDEX_FILE
    [ "$t" = "$(git rev-parse origin/$B^{tree})" ] && break
    c=$(printf 'Port notes: building plans and audit findings\n\nCo-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>\nClaude-Session: https://claude.ai/code/session_01KbH56zYQ5onMdxPAvJf6UH\n' | git commit-tree $t -p origin/$B)
    git push -q origin $c:refs/heads/$B 2>/dev/null && break
    sleep $((try * 2))
  done
  sleep 300 5>&-
done
