#!/bin/sh
# Builds the static library of an app for iOS. Xcode runs this (see example/project.yml), and so does
# app.sh.
#   library.sh PACKAGE iphoneos|iphonesimulator OUT.a
set -e
package=$1 sdk=$2 out=$3
case "$sdk" in
    iphoneos) target=ios-arm64 ;;
    iphonesimulator) target=ios-sim-arm64 ;;
    *) echo "error: Blood builds for iphoneos and iphonesimulator, not for '$sdk'" >&2; exit 1 ;;
esac
# Xcode does not read the profile of your shell.
PATH="$HOME/.blood/bin:$PATH"
command -v blood > /dev/null || { echo "error: blood is not in PATH; see https://github.com/anomalyco/blood#get-started" >&2; exit 1; }
cd "$(dirname "$0")/../.."
mkdir -p "$(dirname "$out")"
exec blood build "$package" --emit staticlib --target "$target" -o "$out"
