#!/usr/bin/env bash
# See land.py: takes the branch of a worktree into the trunk. land.sh WORKTREE
exec python3 "$(dirname "$(readlink -f "$0")")/land.py" "$@"
