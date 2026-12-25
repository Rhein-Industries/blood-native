#!/bin/bash
# An app in Blood that is for Windows altogether, steered from outside: `steered.sh CHECKS.exe FOLDER`, with CHECKS made of
# system/checks. Each further start hands its arguments to the one that runs, which asks Windows for what they say and writes
# down what it hears. Needs WINEPREFIX, a display and a window manager. Prints `ok` or `FAIL` for each thing.
set -uo pipefail
app=$1 log=$2/steered.log
mkdir -p "$2"
home=$WINEPREFIX/drive_c/steered
# Neither the files nor the place of the window of an earlier run.
rm -rf "$home" "$WINEPREFIX"/drive_c/users/*/AppData/*/org.example.Checks; mkdir -p "$home"
: >"$log"

start() { wine "$app" "$@" 2>>"$log" & running=$!; }
# Asks for something, and waits for a line that has all of the given parts.
now=0
ask() { now=$(wc -l <"$log"); (cd "$home" && timeout 60 wine "$app" "$@" 2>>"$log"); }
hears() {
    local name=$1 line; shift
    for _ in $(seq 100); do
        line=$(tail -n +$((now + 1)) "$log" | tr -d '\r')
        for part in "$@"; do line=$(grep -F -- "$part" <<<"$line" || true); done
        [ -n "$line" ] && { echo "ok    $name"; return; }
        sleep 0.1
    done
    echo "FAIL  $name"; echo "        no line with $*, only"; tail -n +$((now + 1)) "$log" | tail -5 | sed 's/^/        /'
}

start
hears "the app hears of the displays" 'Event.Displays' 'main: true'
hears "and of its window" 'Event.Window' 'width: 420' 'height: 360'
ask first
hears "a second start is told to the first" 'Event.Launched' 'args: [first]' 'C:\steered'
ask 'checks:hello?a=1'
hears "a link comes as one" 'Event.Link { 0: checks:hello?a=1 }'
echo x >"$home/a b.note"
ask 'C:\steered\a b.note'
hears "a file comes as one" 'Event.Open { 0: C:\steered\a b.note }'
ask 'a b.note'
hears "also by its name in the folder" 'Event.Open { 0: C:\steered\a b.note }'
ask 'file:///C:/steered/a%20b.note'
hears "and by its address" 'Event.Open { 0: C:\steered\a b.note }'
# Only ASCII: Blood reads all of the arguments with the C library of Visual Studio alone, which MinGW-w64 is not.
ask copy c 'Hello, you' '<b>Hello</b>'
hears "a text is copied" 'Done { tag: c }'
ask paste p
hears "and pasted" 'Text { tag: p' 'text: Hello, you' '<b>Hello</b>'
ask copy-image i
hears "a picture is copied" 'Done { tag: i }'
ask paste-image j
hears "and pasted" 'Image { tag: j' 'width: 2'
ask copy-files f 'C:\steered\a b.note'
hears "a file is copied" 'Done { tag: f }'
ask paste-files g
hears "and pasted" 'Files { tag: g, paths: [C:\steered\a b.note] }'
ask autostart l on
hears "it starts at login" 'Autostart { tag: l, on: true, needs_approval: false }'
ask autostart l off
hears "or not" 'Autostart { tag: l, on: false, needs_approval: false }'
ask shortcut s 'Ctrl+Alt+K' 'Find'
hears "a shortcut is taken" 'ShortcutReady { tag: s, keys: Ctrl+Alt+K }'
xdotool key ctrl+alt+k
hears "and pressed" 'ShortcutPressed { tag: s }'
ask tray icon '' 'Title'
hears "an icon is beside the clock" 'Done { tag: icon }'
ask no-tray icon
hears "and goes" 'Done { tag: icon }'
ask share x 'Look'
hears "what Windows does not have is unavailable" 'Failed { tag: x' 'Unavailable'
ask url u 'file:///C:/windows/notepad.exe'
hears "an address that starts a program is refused" 'Failed { tag: u' 'Invalid'
ask trash t 'a b.note'
hears "a path that is not whole is refused" 'Failed { tag: t' 'not an absolute path' 'Invalid'
ask trash t 'C:\steered\a b.note'
hears "a file is thrown away" 'Done { tag: t }'
[ -e "$home/a b.note" ] && echo "FAIL  but it is still there" || echo "ok    and is gone"
ask window w bounds 130 110 440 340
hears "the window moves" 'Event.Window' 'width: 440' 'x: Option.Some { value: 130'
ask hide h
hears "goes away" 'Event.Window' 'visible: false'
ask show h
hears "and comes back" 'Event.Window' 'visible: true' 'width: 440'
ask window w maximized
hears "gets large" 'Event.Window' 'Maximized' 'width: 440'
ask quit now
wait $running
code=$?
[ $code = 3 ] && echo "ok    the app ends with its code" || echo "FAIL  the app ended with $code"
now=$(wc -l <"$log")
start
hears "the next one has the window of the last" 'Event.Window' 'Maximized' 'width: 440' 'x: Option.Some { value: 130'
ask quit
wait $running
now=$(wc -l <"$log")
start --hidden
hears "one can start without a window" 'Event.Window' 'visible: false'
ask show h
hears "and show it later" 'Event.Window' 'visible: true'
ask quit
wait $running
wine "$app" --nsh-unregister
wine reg query 'HKCU\Software\Classes\checks' >/dev/null 2>&1 && echo "FAIL  an uninstaller finds a scheme" || echo "ok    an uninstaller finds nothing left"
