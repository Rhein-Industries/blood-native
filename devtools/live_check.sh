#!/usr/bin/env bash
# Uses the demo in a real window through the program `devtools` and checks what came of it.
#
#   blood build devtools.main -o DIR/devtools
#   xvfb-run -a devtools/live_check.sh DIR
#
# Leaves its pictures in DIR. Ends with 1 if anything is not as it should be.
set -u
dir=$1
export XDG_RUNTIME_DIR=$dir/run
rm -rf "$XDG_RUNTIME_DIR" && mkdir -p "$XDG_RUNTIME_DIR" && chmod 700 "$XDG_RUNTIME_DIR"
passed=0 failed=0

tool() { timeout 30 "$dir/devtools" "$@" 2>&1; }

# is WHAT WANT GOT: checks that GOT is WANT.
is() {
    if [ "$2" = "$3" ]; then passed=$((passed + 1)); else failed=$((failed + 1)); printf 'WRONG %s\n  wanted %s\n  got    %s\n' "$1" "$2" "$3"; fi
}
# has WHAT PART GOT: checks that GOT contains PART.
has() { case "$3" in *"$2"*) passed=$((passed + 1)) ;; *) failed=$((failed + 1)); printf 'WRONG %s\n  wanted %s\n  in     %s\n' "$1" "$2" "$3" ;; esac; }
hasnt() { case "$3" in *"$2"*) failed=$((failed + 1)); printf 'WRONG %s\n  did not want %s\n  in           %s\n' "$1" "$2" "$3" ;; *) passed=$((passed + 1)) ;; esac; }

"$dir/devtools" demo > "$dir/demo.out" 2>&1 &
app=$!
trap 'kill $app 2>/dev/null' EXIT
for _ in $(seq 100); do [ -n "$(tool title)" ] && [ "$(tool title)" = Notes ] && break; sleep 0.1; done

# Finding it, and looking.
has "the app is listed" "notes  $app  \"Notes\"" "$(tool sessions)"
has "a window" '"width": 420' "$(tool windows)"
has "the tree" 'draft: textfield "New note" holds ""' "$(tool tree)"
has "bounds in the tree" ' at 0, 0 size 420, 460' "$(tool tree --bounds)"
is "only the owner may use the socket" "srw-------" "$(stat -c %A "$XDG_RUNTIME_DIR"/blood-native/notes-"$app".sock)"
is "only the owner may read the record" "-rw-------" "$(stat -c %A "$XDG_RUNTIME_DIR"/blood-native/notes-"$app".json)"
is "only the owner may enter the folder" "drwx------" "$(stat -c %A "$XDG_RUNTIME_DIR"/blood-native)"

# A real text field.
tool type id:draft "Buy milk"
has "the field has the text and the focus" 'holds "Buy milk" [focused]' "$(tool tree id:draft)"
tool key Backspace && tool key ctrl+ArrowLeft && tool key X
has "keys move the real cursor" 'holds "Buy Xmil"' "$(tool tree id:draft)"
tool key ctrl+z
hasnt "undo is the field's own" 'holds "Buy Xmil"' "$(tool tree id:draft)"
tool clear id:draft
has "it is empty again" 'holds ""' "$(tool tree id:draft)"
tool type id:draft "Grüße €"
tool key Enter
has "Enter adds a note" 'Grüße €' "$(tool texts)"
is "the title follows" "Notes (1)" "$(tool title)"
tool paste id:draft "Pasted"
tool press "role:button[Add]"
has "and the button another" "Pasted" "$(tool texts)"
has "a disabled button refuses" "is disabled" "$(tool press 'role:button[Add]')"
tool press "role:button[Add]" > /dev/null; is "with an exit status" 1 $?

# Controls of the platform.
tool press "role:checkbox[Pasted]"
has "a checkbox" '"checked": "yes"' "$(tool find 'role:checkbox[Pasted]')"
tool slide label:Volume 75
is "a slider" "75" "$(tool find id:at | sed -n 's/.*"text": "\(.*\)".*/\1/p')"
tool press label:Loud
has "a switch" '"checked": "yes"' "$(tool find label:Loud)"
tool focus label:Volume && tool key ArrowRight
hasnt "keys move a slider" '"text": "75"' "$(tool find id:at)"
tool type id:secret "tiger"
hasnt "a password stays secret" "tiger" "$(tool tree; tool find id:secret; tool texts)"

# Scrolling.
for i in 3 4 5 6 7 8 9 10; do tool type id:draft "Note $i"; tool submit id:draft; done
hasnt "the list scrolled to the last note" '"y": 0' "$(tool find id:list | grep -A2 '"scroll": {' | tail -1)"
tool scroll id:list --dy -1000
has "and back" '"y": 0' "$(tool find id:list | grep -A3 '"scroll": {' | tr -d '\n')"
tool reveal "text:Note 10"
has "revealing scrolls" '10' "$(tool find 'text:Note 10')"

# A popup, and time.
tool press id:empty
has "a popup" "Remove all notes?" "$(tool texts)"
tool key Escape
hasnt "Escape closes it" "Remove all notes?" "$(tool texts)"
tool press id:empty && tool press id:yes
has "choosing in it" "No notes yet" "$(tool texts)"
tool press id:start && tool wait-for "text:5 ticks"
is "a timer" "5 ticks" "$(tool find id:ticks | sed -n 's/.*"text": "\(.*\)".*/\1/p')"
has "the log" "tools can use this app as \`notes\`" "$(tool logs)"
has "the terminal has it, too" "tools can use this app as \`notes\`" "$(cat "$dir/demo.out")"

# Tab goes on as the platform does it.
tool focus id:draft && tool key Tab
hasnt "Tab leaves the field" '"path": "page/new/box/draft"' "$(tool focused)"
tool key shift+Tab
has "and Shift+Tab goes back" '"path": "page/new/box/draft"' "$(tool focused)"

# Pictures and the inspector.
tool screenshot --out "$dir/window.png"
is "a picture of the window" "PNG" "$(head -c 4 "$dir/window.png" | tail -c 3)"
tool screenshot id:sound --out "$dir/part.png"
tool inspect id:box --outlines --fps && tool wait 1500
tool screenshot --out "$dir/inspector.png"
hasnt "tools do not see the inspector" "devtools" "$(tool tree)"
tool inspect
tool dark on && tool wait 300
has "dark mode" '"dark": true' "$(tool windows)"
tool screenshot --out "$dir/dark.png"
tool dark off
tool resize 520 500 && tool wait 300
has "another size" '"width": 520' "$(tool windows)"

is "requests one after the other" '{"id":1,"ok":true,"value":"Notes (10)"}' "$(printf '{"id":1,"do":"title"}\n' | tool send)"

tool close
wait $app
is "closing ends the app well" 0 $?
is "and nothing is left behind" "" "$(ls "$XDG_RUNTIME_DIR"/blood-native)"
echo "$passed checks passed, $failed failed"
[ $failed = 0 ]
