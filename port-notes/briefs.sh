#!/usr/bin/env bash
# briefs.sh: brings the newest building plans and audit findings from the helper branch into $S/briefs and $S/audit.
S=/tmp/claude-0/s/582132403189/scratchpad
cd /home/user/blood-native && git fetch -q origin +nsh-port-unfinished:refs/remotes/origin/nsh-port-unfinished || exit 1
mkdir -p $S/briefs $S/audit
for f in $(git ls-tree -r --name-only origin/nsh-port-unfinished port-notes/briefs port-notes/audit); do git show "origin/nsh-port-unfinished:$f" > "$S/${f#port-notes/}"; done
ls $S/briefs/*.md $S/audit/*.json 2>/dev/null | wc -l
