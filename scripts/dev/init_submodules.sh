#!/usr/bin/env bash
# Check out every submodule at the commit recorded in HEAD.
#
# In a linked worktree, clone each submodule from the primary checkout's
# local module repo (<git-common-dir>/modules/<name>) when it has the
# recorded commit, so no network is needed. Otherwise fall back to the
# configured submodule URL. The local URL is passed with `git -c` only, so
# no config file is written. Prints one line per submodule: ok, local or
# remote.
set -euo pipefail

cd "$(git rev-parse --show-toplevel)"
common="$(cd "$(git rev-parse --git-common-dir)" && pwd)"

git config -f .gitmodules --get-regexp '^submodule\..*\.path$' |
while read -r key path; do
    name="${key#submodule.}"
    name="${name%.path}"

    status="$(git submodule status -- "$path")"
    if [[ "$status" == " "* ]]; then
        echo "ok      $path"
        continue
    fi

    sha="$(git ls-tree HEAD -- "$path" | awk '{print $3}')"
    local_repo="$common/modules/$name"
    if [[ -n "$sha" ]] && git -C "$local_repo" cat-file -e "$sha^{commit}" 2>/dev/null; then
        git -c protocol.file.allow=always \
            -c "submodule.$name.url=$local_repo" \
            submodule update --init -- "$path"
        echo "local   $path"
    else
        git submodule update --init -- "$path"
        echo "remote  $path"
    fi
done

# Nested submodules, if any (none today).
git submodule update --init --recursive
