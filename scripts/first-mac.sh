#!/usr/bin/env bash
# The first run of the AppKit host on a Mac, and any later one after changes to it. So far everything
# in desktop/host/appkit*.m ran only on Linux, against GNUstep. This compiles the host with every
# warning, runs its own checks and those of the whole repository, builds the gallery, and says what is
# left to look at by hand. It goes on after a failure and leaves all output in one folder.
#
#   scripts/first-mac.sh [FOLDER]    needs macOS 11, Xcode's command line tools and `blood`
#
# Leave the mouse and the keyboard alone until it says so: some checks need the focus.
set -uo pipefail
[ "$(uname)" = Darwin ] || { echo "This is for a Mac. On Linux: scripts/check-gnustep.sh" >&2; exit 2; }
cd "$(dirname "$0")/.."
out=${1:-$(mktemp -d /tmp/blood-native.XXXXXX)}
mkdir -p "$out"
failed=0

step() {
    local name=$1 log=$out/$1.txt
    shift
    printf '%-28s' "$name"
    if "$@" >"$log" 2>&1; then echo ok; else echo "FAILED, see $log"; failed=$((failed + 1)); fi
}

{ sw_vers; uname -m; xcrun --show-sdk-version; clang --version; blood --version; } >"$out/system.txt" 2>&1
head -3 "$out/system.txt"
for tool in clang xcrun blood; do command -v $tool >/dev/null || { echo "$tool is missing" >&2; exit 2; }; done

frameworks=(-framework AppKit -framework QuartzCore -framework CoreImage -framework CoreText -framework CoreGraphics -framework Network)
sources=()
for f in desktop/host/appkit*.m; do [ "$f" = desktop/host/appkit_gnustep.m ] || sources+=("$f"); done

# Notes about names that Apple has replaced are warnings here, not failures.
step compile clang -std=gnu17 -fobjc-arc -Wall -Wextra -Werror -Wno-error=deprecated-declarations "${frameworks[@]}" "${sources[@]}" -x c desktop/host/post.c -o "$out/host-checks"
if [ -x "$out/host-checks" ]; then
    step host-checks "$out/host-checks"
    grep FAIL "$out/host-checks.txt"
fi
services=("${frameworks[@]}" -framework Carbon -framework ImageIO -framework MediaPlayer -framework ServiceManagement -framework UniformTypeIdentifiers -framework UserNotifications)
together=()
for f in desktop/host/appkit*.m system/host/macos*.m system/host/apple*.m; do case "$f" in desktop/host/*_checks.m | desktop/host/appkit_gnustep.m) ;; *) together+=("$f") ;; esac; done
step system-compile clang -std=gnu17 -fobjc-arc -Wall -Wextra -Werror -Wno-error=deprecated-declarations "${services[@]}" "${together[@]}" -x c desktop/host/post.c -o "$out/system-checks"
if [ -x "$out/system-checks" ]; then
    step system-checks "$out/system-checks"
    grep FAIL "$out/system-checks.txt"
fi
step repository scripts/check.sh
grep FAIL "$out/repository.txt"
step checks blood build checks.main -o "$out/checks"
[ -x "$out/checks" ] && step work "$out/checks" work
step gallery blood build gallery.main -o "$out/gallery"
step tasks blood build tasks.main -o "$out/tasks"

cat <<LIST

$failed of the steps failed. The output is in $out.

Now by hand. Start  $out/gallery  and  $out/tasks  and look at:

 1. Pictures: open "button", "dialog", "select" and "input". Shadows are soft, gradients run the right way,
    corners are round, nothing is upside down and no text is blurred, also on a second screen of
    another scale.
 2. System Settings, Appearance: switch between light and dark, and in Accessibility, Display, switch
    "Increase contrast" and "Reduce motion" while the gallery is open. It follows at once.
 3. Input methods: add Pinyin or Hiragana. Type in a field, in a text area and on the page
    "rich_editor".
    What is composed is underlined, and the choices open right below the caret. Option+E and E give an
    accent. In a field, holding E opens the menu of accents. An editor that the app draws cannot say what
    is before its caret, so there the menu may stay away or add the accent behind the E.
 4. Mouse: the right button, Ctrl and a click, and two fingers open menus. Hands, arrows and beams
    are where they belong. A long page glides on after a swipe and bounces at its ends.
 5. Moving the window by a title bar the app draws, a double click on it, tiling at the edges of the
    screen, full screen and back.
 6. Selecting: drag over a text, Shift with arrows, Command+C, Escape. A cut label shows whole after
    the pointer has rested on it.
 7. VoiceOver (Command+F5): step through "button", "link", "slider" and "dialog" with Ctrl+Option+arrows.
    Names, states and numbers are read, links in a text are stops of their own, an open dialog hides
    the page, and Ctrl+Option+Shift+Down and the arrows move a slider.
 8. Dragging a slider and a scroll bar while the page redraws, and resizing the window: the page follows
    the edge while you pull, and a spinner turns on while a menu is open.
 9. Menus: with the system in another language the app's own menus are too. About, Hide, Services, Full
    Screen and Close do what they say. Command+W hides the window of the gallery, a click on its icon in the
    Dock brings it back, and Command+Q ends it.
10. Log out with the gallery open and something unsaved in an app that uses View.on_close: it asks, and
    Cancel stops the logout.
11. The gallery's page "system": every button. Dialogs hang on the window. A tray icon shows, its menu opens,
    and a click on one that takes clicks opens a window below it. The Dock shows badge and progress.
12. What needs a package, which packages/bundler makes: notifications with buttons and a picture, also
    that the app hears of one without buttons that is closed,
    starting at login, links and files that open the app, Handoff, and an app without a Dock icon.
13. Settings while the gallery is open: accent color, 24-hour time, first day of the week, time zone,
    VoiceOver, Wi-Fi off, sleep and wake. Pages that show such things follow at once.
14. Tables in VoiceOver: Ctrl+Option+arrows go from cell to cell and say row, column and header, and
    Ctrl+Option+Command+Space or the rotor "Actions" offers the actions of a row.
15. Trackpad and mouse on the page "scroll_area": two fingers scroll and glide on, the area can be pulled past its
    ends and comes back, and a pull at the top of one that refreshes does. A mouse with a wheel scrolls by steps.
    Headers of the page "list" stick while the list glides, without trembling.
    A list in a page that has come to its end does not pass the wheel on until that has rested for a moment.
16. In an app with ScrollAxes.zoom_max above 1: pinching zooms around the fingers, two taps with two fingers go to twice
    the size and back, and letters are sharp once the fingers are up. View.on_pinch hears of pinching and turning.
17. The middle button closes a tab. Those at the side go back and forward on the page "nav_stack". A pen in an app that
    shows Pointer.pressure and tilt: the tilt goes the right way, and the other end of the pen erases.
18. Fields: Return sends and Shift+Return breaks the line in a field with on_return: .Send. Dictation and
    Option+E at the start of typing on a page with View.type_into begin in the field. A login field offers a saved password.
    With a Japanese or Chinese input method: View.on_composing hears of each step and of the end, a click elsewhere keeps
    what was composed, and Field.max_len cuts only what is taken over. View.on_caret in Hebrew or Arabic says where the caret is.
    The first press on a field with select_on_focus selects all of it.
    Copy a picture and a file, and paste them into a field with View.on_paste.
19. The menu of a text that can be selected, and that of a field: Look Up, Share, Speech, Services and own items, in the
    system's language.
20. Drops on a node with View.on_drop: files from the Finder, a picture and a link out of Safari, an attachment out of
    Mail. Dragging something out that carries a file, onto the Finder.
LIST
exit $((failed > 0))
