#!/usr/bin/env bash
# Runs beside the work: keeps the local trunk up to date and the disk from filling. Start it once, detached.
# Only removes compile output (.blood) of worktrees that nothing used for an hour, of trial folders that nothing used
# for two hours, and old unpacked Android test files.
S=/tmp/claude-0/s/582132403189/scratchpad
exec 6>$S/keep.lock; flock -n 6 || { echo "runs already"; exit 0; }
free() { df --output=avail -BG / | tail -1 | tr -dc 0-9; }
while :; do
  $S/sync.sh >/dev/null 2>&1
  if [ "$(free)" -lt 16 ]; then
    for d in $S/wt/*/; do n=$(basename "$d"); b=$d.blood
      [ -d "$b" ] || continue
      pgrep -f "/wt/$n" >/dev/null && continue
      find "$d" -mmin -60 -type f -print -quit 2>/dev/null | grep -q . && continue
      rm -rf "${b:?}"
    done
    find $S/tmp -maxdepth 6 -type d -name .blood -prune 2>/dev/null | while read -r b; do
      find "$b" -mmin -120 -type f -print -quit 2>/dev/null | grep -q . && continue
      ls -l /proc/[0-9]*/cwd 2>/dev/null | grep -qF -- "-> ${b%/.blood}" && continue
      rm -rf "${b:?}"
    done
    for r in /tmp/robolectric-nativeruntime*; do [ -d "$r" ] && ! fuser -s "$r"/* 2>/dev/null && find "$r" -maxdepth 0 -mmin +30 -exec rm -rf {} +; done
  fi
  [ "$(free)" -lt 6 ] && echo "$(date -u +%H:%M) DISK LOW: $(free) GB" >> $S/land.log
  sleep 170
done
