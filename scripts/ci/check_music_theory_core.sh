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
bash "$validator"
