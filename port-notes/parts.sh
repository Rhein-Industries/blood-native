#!/usr/bin/env bash
# Runs the tests of the checkout in the current folder in a few parts, one after the other: all of them, or those of
# the packages named. In one run all take 9 GB and more, and `base` alone 8 GB; a part stays far below that. Every
# package belongs to exactly one part, a large one is split by its test files, so nothing is left out. The last line
# adds the counts up like `blood test` does for a single run. Exit code: 0 only if every part passed.
# `parts.sh --show` prints the parts, one per line.
most=${PART_TESTS:-1300} large=${LARGE:-600} piece=${PIECE:-400}
show=; [ "$1" = --show ] && { show=1; shift; }
is='^\s*(test|property|prop) "'
if [ $# -gt 0 ]; then all=("${@%/}"); else mapfile -t all < <(git ls-files -co --exclude-standard '*package.blood' | sed -E 's#/?package\.blood$##' | grep -v '^$' | sort -u); fi
count() { git grep --untracked -hE "$is" -- "$@" | wc -l; }
parts=(); cur=; n=0; own=0
for d in "${all[@]}"; do
  c=$(count "$d")
  [ $c = 0 ] && continue # without tests of its own Blood would run everything that uses it, once more
  if [ $c -gt $large ]; then # files with the most tests first, each into the group that has the fewest so far
    mapfile -t -O ${#parts[@]} parts < <(git grep --untracked -cE "$is" -- "$d" | sort -t: -k2,2nr -k1,1 |
      awk -F: -v n=$(((c + piece - 1) / piece)) '{m=1; for(i=2;i<=n;i++) if(s[i]+0<s[m]+0) m=i; s[m]+=$2; g[m]=g[m] $1 " "} END{for(i=1;i<=n;i++) if(g[i]!="") print g[i]}')
    continue
  fi
  if [ -n "$cur" ] && [ $((n + c)) -gt $most ]; then parts+=("$cur"); cur=; n=0; fi
  cur+="$d "; n=$((n + c))
done
[ -n "$cur" ] && parts+=("$cur")
own=$(count "${all[@]}") # in one search: a package inside another one counts once
[ $show ] && { printf '%s\n' "${parts[@]}"; exit 0; }
# A third of `base` peaked at 4.7 GB, a part of small packages at 2.2 GB: start only when there is room for it.
room() { local need=2800; [[ $1 == *.blood* ]] && need=5000; for i in $(seq 300); do [ "$(awk '/MemAvailable/{print int($2/1024)}' /proc/meminfo)" -ge $need ] && return; sleep 2; done; }
declare -A sum; bad=0; t=$(mktemp)
for p in "${parts[@]}"; do
  for try in 1 2; do
    from=$SECONDS; room "$p"; waited=$((SECONDS - from)); from=$SECONDS
    TIMEFORMAT='%U %S'; { time /usr/bin/env blood test $p > "$t" 2>&1; rc=$?; } 2> "$t.cpu"
    [ $rc = 143 ] && [ $try = 1 ] && { echo "somebody stopped this part from outside, once more: $p"; continue; }
    [ $rc = 137 ] && [ $try = 1 ] && { echo "out of memory, this part once more: $p"; sleep 20; continue; }
    break
  done
  cat "$t"; echo "part of $(wc -w <<< "$p") took $((SECONDS - from))s, $(awk '{printf "%d", $1 + $2}' "$t.cpu")s of processors, waited ${waited}s for memory"; last=$(grep -E 'picked=[0-9]+' "$t" | tail -1)
  [ $rc = 0 ] && [ -n "$last" ] || { bad=1; echo "PART FAILED (exit $rc): blood test $p"; [ $rc = 137 ] && bad=137; }
  for kv in $(grep -oE '[a-z]+=[0-9]+' <<< "$last"); do sum[${kv%=*}]=$((${sum[${kv%=*}]:-0} + ${kv#*=})); done
done
rm -f "$t" "$t.cpu"
if [ $bad = 0 ] && [ $((${sum[picked]:-0} + 20)) -lt $own ]; then bad=1; echo "TESTS LEFT OUT: the source has $own, the parts ran ${sum[picked]:-0}"; fi
line=; for k in listed picked executed passed failed skipped refused cached; do line+=" $k=${sum[$k]:-0}"; done
[ $bad = 0 ] && echo "ok$line parts=${#parts[@]}" || echo "failed$line parts=${#parts[@]}"
exit $bad
