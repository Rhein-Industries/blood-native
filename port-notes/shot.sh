#!/bin/bash
# shot.sh APP TITLE OUT [xdotool script file]: runs an app, optionally drives it, takes pictures.
app=$1; title=$2; out=$3; script=$4
$app >$out.log 2>&1 & pid=$!
for _ in $(seq 60); do w=$(xdotool search --onlyvisible --name "^$title" 2>/dev/null | head -1); [ -n "$w" ] && break; sleep .1; done
[ -z "$w" ] && { echo "no window"; cat $out.log; kill $pid 2>/dev/null; exit 1; }
sleep .7; xdotool windowfocus $w 2>/dev/null; sleep .2
shot() { sleep .4; import -window $w $out-$1.png; }
click() { xdotool mousemove --window $w $1 $2; sleep .1; xdotool click ${3:-1}; sleep .2; }
key() { xdotool key $1; sleep .2; }
if [ -n "$script" ]; then source $script; else shot 1; fi
kill -0 $pid 2>/dev/null && echo alive || echo "DIED"
kill $pid 2>/dev/null; wait $pid 2>/dev/null
grep -v 'libEGL\|MESA\|dconf' $out.log | head -20
