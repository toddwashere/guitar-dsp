#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
theory_root="$repo_root/external/music-theory-core"
validator="$theory_root/tools/check.sh"

if [[ ! -d "$theory_root" ]]; then
  echo "music-theory-core submodule is missing: $theory_root" >&2
  exit 1
fi
if [[ ! -f "$validator" ]]; then
  echo "music-theory-core validator is missing: $validator" >&2
  exit 1
fi

cd "$repo_root"

# The data being validated must be the data this repository pins.
pinned="$(git ls-files -s -- external/music-theory-core | awk '{print $2}')"
actual="$(git -C "$theory_root" rev-parse HEAD)"
if [[ "$actual" != "$pinned" ]]; then
  echo "music-theory-core checkout $actual does not match the pin $pinned" >&2
  exit 1
fi
changes="$(git -C "$theory_root" status --porcelain)"
if [[ -n "$changes" ]]; then
  echo "music-theory-core has local changes:" >&2
  echo "$changes" >&2
  exit 1
fi

bash "$validator"
