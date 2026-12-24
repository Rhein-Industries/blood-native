#!/usr/bin/env bash
# Watches the disk for two hours. Only removes compile output (.blood) of worktrees that nothing used for an hour,
# and the Android test library's unpacked copies. Ends early if less than 6 GB are left.
S=/tmp/claude-0/s/582132403189/scratchpad
free() { df --output=avail -BG / | tail -1 | tr -dc 0-9; }
for i in $(seq 1 42); do
  if [ "$(free)" -lt 16 ]; then
    for d in $S/wt/*/; do n=$(basename "$d"); b=$d.blood
      [ -d "$b" ] || continue
      pgrep -f "/wt/$n" >/dev/null && continue
      find "$d" -mmin -60 -type f -print -quit 2>/dev/null | grep -q . && continue
      rm -rf "$b"
    done
    for r in /tmp/robolectric-nativeruntime*; do [ -d "$r" ] && ! fuser -s "$r"/* 2>/dev/null && find "$r" -maxdepth 0 -mmin +30 -exec rm -rf {} +; done
  fi
  [ "$(free)" -lt 6 ] && { echo "DISK LOW: $(free) GB"; du -sm $S/tmp/* $S/wt/* | sort -rn | head -12; exit 1; }
  sleep 170
done
echo "two hours over, $(free) GB free"; tail -12 $S/land.log
