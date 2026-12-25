#!/bin/sh
# Builds an app for the simulator without an Xcode project, and starts it in the one that is open.
# (A device takes only signed apps: use the project for that.)
#   app.sh PACKAGE Info.plist BUNDLE_ID NAME
#   app.sh mobile/ios/example mobile/ios/example/Info.plist org.example.shopping Shopping
# Paths are taken from the root of this repository.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
[ $# = 4 ] || { sed -n '4,6s/^# *//p' "$0" >&2; exit 2; }
package=$1 plist=$2 id=$3 name=$4
cd "$root"
work="$root/.blood/ios/$name"
app="$work/$name.app"
rm -rf "$app"
mkdir -p "$app"
"$here/library.sh" "$package" iphonesimulator "$work/libapp.a"
xcrun --sdk iphonesimulator clang -target arm64-apple-ios17.0-simulator -fobjc-arc -fmodules -std=gnu17 -Os -Wall -Wextra \
    "$here"/*.m "$work/libapp.a" -o "$app/$name" \
    -framework UIKit -framework QuartzCore -framework CoreGraphics -framework CoreText -framework CoreImage -framework Network -framework UniformTypeIdentifiers -framework PhotosUI -framework ImageIO \
    -framework UserNotifications -framework MediaPlayer -framework AVFAudio -framework CoreTelephony
# What Xcode fills in.
sed -e "s/\$(EXECUTABLE_NAME)/$name/g" -e "s/\$(PRODUCT_NAME)/$name/g" -e "s/\$(PRODUCT_BUNDLE_IDENTIFIER)/$id/g" "$plist" > "$app/Info.plist"
plutil -insert MinimumOSVersion -string 17.0 "$app/Info.plist"
plutil -insert CFBundleSupportedPlatforms -json '["iPhoneSimulator"]' "$app/Info.plist"
plutil -insert UIDeviceFamily -json '[1, 2]' "$app/Info.plist"
codesign --force --sign - "$app"
xcrun simctl install booted "$app"
exec xcrun simctl launch --console-pty booted "$id"
