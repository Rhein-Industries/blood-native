#!/usr/bin/env bash
# setup.sh SESSION_URL: prepares a fresh cloud machine to work on the port exactly like the first one.
# Every path is the same as there, since the plan and the guides name them.
set -u
S=/tmp/claude-0/s/582132403189/scratchpad; R=/home/user/blood-native; URL=${1:?the claude.ai address of this session}
fail() { echo "SETUP FAILED: $*"; exit 1; }
mkdir -p $S/{wt,tmp/base,slots,queue,audit,reports,workflows}
top=$(git rev-parse --show-toplevel) || fail "run this inside the checkout of blood-native"
[ "$top" = $R ] || { [ -e $R ] || ln -s "$top" $R; }
cd $R || fail "no $R"
[ -f "$(git rev-parse --git-dir)/shallow" ] && { git fetch -q --unshallow origin || fail "history"; }
git config remote.origin.fetch '+refs/heads/*:refs/remotes/origin/*'; git config merge.ours.driver true
git fetch -q origin || fail "fetch"
git checkout -q -B nsh-port origin/nsh-port || fail "checkout"
echo "1. notes and tools"
N=$S/tmp/base/notes; mkdir -p $N; git archive origin/nsh-port-unfinished port-notes | tar x -C $N || fail "notes"
N=$N/port-notes
cp $N/{PORTING.md,CORE.md,bb,parts.sh,land.py,land.sh,landed.sh,sync.sh,gap.py,keep.sh,shot.sh,reports.py} $S/ && cp $N/{audit.json,gaps.json,where.txt} $S/audit/ && cp $N/reports/* $S/reports/ && cp $N/waves3.js $S/workflows/ || fail "copying the notes"
chmod +x $S/bb $S/*.sh $S/land.py
sed -i "s#https://claude.ai/code/session_01KbH56zYQ5onMdxPAvJf6UH#$URL#" $S/PORTING.md $S/land.py
echo "2. branches that have not landed"
sed -n 's/^- `\([^`]*\)` \([0-9a-f]\{40\}\).*/\1 \2/p' $N/README.md | while read -r ref h; do case $ref in heads/*|wip/*) git update-ref refs/$ref $h || echo "missing $ref";; esac; done
echo "3. system packages, nsh, Blood"
export DEBIAN_FRONTEND=noninteractive
( apt-get update -qq; apt-get install -y -qq libgtk-4-dev clang-19 lld-19 xvfb imagemagick x11-apps x11-utils x11-xkb-utils xdotool xclip wmctrl openbox gdb at-spi2-core python3-pyatspi gir1.2-atspi-2.0 dbus-x11 librsvg2-bin rsync psmisc desktop-file-utils tzdata-legacy gcc-mingw-w64-x86-64 ) > $S/tmp/base/apt.log 2>&1 &
( [ -d $S/nsh/src/.git ] || { mkdir -p $S/nsh/src && cd $S/nsh/src && git init -q && git remote add origin https://github.com/longbridge/nsh && git fetch -q --depth 1 origin b57d470b9f8f3b9928378a0e1bf00dbec2f1b466 && git checkout -q FETCH_HEAD; } ) || fail "nsh"
( [ -d $S/blood-src/.git ] || { mkdir -p $S/blood-src && cd $S/blood-src && git init -q && git remote add origin https://github.com/anomalyco/blood && git fetch -q --depth 1 origin 68d963823da4b480ad779a595f2712710f83326c && git checkout -q FETCH_HEAD; } ) || fail "Blood's sources"
[ -x $S/blood-home/bin/blood ] || sh $S/blood-src/tools/install/install.sh --version 0.0.20 --root $S/blood-home > $S/tmp/base/blood.log 2>&1 || { tail -5 $S/tmp/base/blood.log; fail "Blood"; }
wait; pkg-config --exists gtk4 || { tail -5 $S/tmp/base/apt.log; fail "GTK 4"; }
command -v clang-19 xvfb-run convert xdotool >/dev/null || fail "tools"
echo "4. trial"
cd $R && $S/bb blood pkg fetch > $S/tmp/base/fetch.log 2>&1; timeout 1500 $S/bb blood check > $S/tmp/base/check.log 2>&1 || { tail -5 $S/tmp/base/check.log; fail "type check"; }
timeout 1500 $S/bb blood test packages/style > $S/tmp/base/test.log 2>&1 || { tail -5 $S/tmp/base/test.log; fail "tests"; }
tail -1 $S/tmp/base/test.log
git push --dry-run origin nsh-port:refs/heads/nsh-port 2>&1 | tail -1
rm -rf /home/user/blood-native/.blood
[ -z "$(git status --short)" ] || fail "the checkout is not clean"
echo "SETUP OK on $(git log -1 --format=%h), $(git for-each-ref refs/heads/port refs/wip | wc -l) branches, $(nproc) cores, $(free -g | awk '/Mem/{print $2}') GB, $(df --output=avail -BG / | tail -1) free"
