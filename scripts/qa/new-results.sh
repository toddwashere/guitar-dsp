#!/usr/bin/env bash
# Start a results file for the current build (plan Q06).
# QA_RESULTS_DIR overrides where it is written (default: docs/qa/results).
set -euo pipefail

usage() {
  echo 'Usage: scripts/qa/new-results.sh smoke|full [--device "<name>"]' >&2
  exit 2
}

kind="${1:-}"
[[ "$kind" == smoke || "$kind" == full ]] || usage
shift
device=TODO
if [[ $# -gt 0 ]]; then
  [[ $# -eq 2 && "$1" == --device && -n "$2" ]] || usage
  device="$2"
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
if [[ -f "$root/VERSION" ]]; then
  version="$(tr -d '[:space:]' < "$root/VERSION")"
else
  version="$(sed -n 's/^project(guitar_dsp VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")"
fi
[[ -n "$version" ]] || { echo "error: no version in VERSION or CMakeLists.txt" >&2; exit 1; }
build="$(git -C "$root" rev-list --count HEAD)"
commit="$(git -C "$root" rev-parse --short HEAD)"

dir="${QA_RESULTS_DIR:-$root/docs/qa/results}"
out="$dir/$version-$build-$kind.md"
[[ ! -e "$out" ]] || { echo "error: $out already exists; not overwriting" >&2; exit 1; }
mkdir -p "$dir"

{
  printf '# %s results: %s (%s)\n\n' "$kind" "$version" "$build"
  printf -- '- Version: %s\n- Build: %s\n- Commit: %s\n' "$version" "$build" "$commit"
  printf -- '- Date: %s\n- Device: %s\n- Tester: TODO\n\n---\n\n' "$(date +%Y-%m-%d)" "$device"
  # The full run starts with the smoke rows, so record them in the same file.
  if [[ "$kind" == full ]]; then
    cat "$root/docs/qa/smoke.md"
    printf '\n---\n\n'
  fi
  cat "$root/docs/qa/$kind.md"
} > "$out"
echo "$out"
