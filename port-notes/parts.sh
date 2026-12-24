#!/usr/bin/env bash
# Runs ALL tests of the checkout in the current folder, package by package in a few parts, one after the other. In one
# run they take 9 GB and more, and grow with every package; a part stays far below that. Every package belongs to
# exactly one part, so nothing is left out. The last line adds the counts up like `blood test` does for a single run.
# Exit code: 0 only if every part passed. `parts.sh --show` prints the parts.
most=${PART_TESTS:-1300}
mapfile -t all < <(git ls-files '*package.blood' | sed -E 's#/?package\.blood$##' | grep -v '^$' | sort)
count() { git grep -hE '^\s*(test|property|prop) "' -- "$1" | wc -l; }
parts=(); cur=; n=0
for d in "${all[@]}"; do
  c=$(count "$d")
  [ $c = 0 ] && continue # without tests of its own Blood would run everything that uses it, once more
  if [ -n "$cur" ] && { [ "$d" = base ] || [ "${cur% }" = base ] || [ $((n + c)) -gt $most ]; }; then parts+=("$cur"); cur=; n=0; fi
  cur+="$d "; n=$((n + c))
done
[ -n "$cur" ] && parts+=("$cur")
[ "$1" = --show ] && { printf '%s\n' "${parts[@]}"; exit 0; }
declare -A sum; bad=0; t=$(mktemp)
for p in "${parts[@]}"; do
  for try in 1 2; do
    /usr/bin/env blood test $p > "$t" 2>&1; rc=$?
    [ $rc = 137 ] && [ $try = 1 ] && { echo "out of memory, this part once more: $p"; sleep 20; continue; }
    break
  done
  cat "$t"; last=$(grep -E 'picked=[0-9]+' "$t" | tail -1)
  [ $rc = 0 ] && [ -n "$last" ] || { bad=1; echo "PART FAILED (exit $rc): blood test $p"; [ $rc = 137 ] && bad=137; }
  for kv in $(grep -oE '[a-z]+=[0-9]+' <<< "$last"); do sum[${kv%=*}]=$((${sum[${kv%=*}]:-0} + ${kv#*=})); done
done
rm -f "$t"
own=$(count .)
if [ $bad = 0 ] && [ $((${sum[picked]:-0} + 20)) -lt $own ]; then bad=1; echo "TESTS LEFT OUT: the source has $own, the parts ran ${sum[picked]:-0}"; fi
line=; for k in listed picked executed passed failed skipped refused cached; do line+=" $k=${sum[$k]:-0}"; done
[ $bad = 0 ] && echo "ok$line parts=${#parts[@]}" || echo "failed$line parts=${#parts[@]}"
exit $bad
