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
LIST
exit $((failed > 0))
