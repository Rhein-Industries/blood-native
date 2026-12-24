#!/usr/bin/env bash
# Presses real keys on a real app: Ctrl+Q, Ctrl+W and F11, Escape in a field, a press beside it and one that brings the focus.
# Usage: checks/window.sh CHECKS, where CHECKS is the program built from checks.main. Needs Openbox, xdotool,
# xprop and an X server without a window manager, such as `xvfb-run -a checks/window.sh out/checks`.
set -uo pipefail
app=$1
failed=0
openbox --sm-disable >/dev/null 2>&1 &
manager=$!
trap 'kill $manager $pid 2>/dev/null' EXIT
pid=
is() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got \"$2\", want \"$3\""; failed=1; fi; }
title() { xdotool getwindowname "$w"; }
# Waits up to five seconds for a title.
heard() { for _ in $(seq 50); do [ "$(title)" = "$2" ] && break; sleep .1; done; is "$1" "$(title)" "$2"; }
fills() { xprop -id "$w" _NET_WM_STATE | grep -c FULLSCREEN; }
filled() { for _ in $(seq 50); do [ "$(fills)" = "$2" ] && break; sleep .1; done; is "$1" "$(fills)" "$2"; }
start() {
    "$app" window & pid=$!
    w=$(timeout 20 xdotool search --sync --onlyvisible --name '^Keys$' | head -1)
    xdotool windowfocus --sync "$w"
    sleep .5
}
click() { xdotool mousemove --window "$w" "$1" "$2" click 1; sleep .3; }
ended() { for _ in $(seq 50); do kill -0 $pid 2>/dev/null || break; sleep .1; done; kill -0 $pid 2>/dev/null && { echo "FAIL  $1: it still runs"; failed=1; kill $pid; return; }; wait $pid; is "$1" $? 0; }
where() { eval "$(xdotool getwindowgeometry --shell "$w")"; }

start
where
# The field is 20 points from the edges of the content, which ends at the lower edge of the window.
click 100 $((HEIGHT - 165)); xdotool key b
heard "a field is written in" "field b"
xdotool key a
heard "and takes keys that the page has a use for" "field ba"
xdotool key Escape key a
heard "Escape leaves it, and keys go to the page" "page"
click 100 $((HEIGHT - 165)); xdotool key End key c
heard "a press in it begins again" "field bac"
click 100 $((HEIGHT - 30)); xdotool key a
heard "and one beside it ends that" "page"
click 100 $((HEIGHT - 125))
heard "a press counts that brings the focus and changes what is pressed" "pressed"
click 100 $((HEIGHT - 30)); xdotool key a
heard "and the page hears keys again" "page"
xdotool key F11
filled "F11 lets the window fill the screen" 1
xdotool key F11
filled "and gives it back its size" 0
xdotool key ctrl+w
heard "a key that the app uses is the app's" "own"
xdotool key ctrl+q
ended "Ctrl+Q closes the window"
start
kill -TERM $pid
ended "SIGTERM lets the app end by itself"
exit $failed
