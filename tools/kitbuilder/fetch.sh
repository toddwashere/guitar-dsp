#!/bin/bash
# usage: fetch.sh <repo dir> <file with paths, one per line>
# Checks out just those files from a blobless sparse clone (git downloads them on demand).
# Portable: works with BSD (macOS) and GNU xargs.
cd "$1" && tr '\n' '\0' < "$2" | xargs -0 git checkout --ignore-skip-worktree-bits HEAD -- 2>&1 \
  | grep -v "Auto packing\|git help gc" | tail -3
