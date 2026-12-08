#!/usr/bin/env bash
# Detection benchmark step of the local gate (benchmark/README.md).
# 1. Benchmark unit tests: a failure fails this script.
# 2. `score.py --quick`: a non-blocking report. Its scores and exit status never fail this script.
# Without uv on PATH it prints a skip line and exits 0.
set -u
cd "$(dirname "$0")/../.." || exit 1

if ! command -v uv >/dev/null 2>&1; then
  echo "benchmark: SKIP (uv not found; install it with 'brew install uv')"
  exit 0
fi

echo "benchmark: unit tests"
if ! uv run --project benchmark python -m unittest discover -s benchmark/tests -t benchmark; then
  echo "benchmark: FAIL unit tests (if uv could not fetch packages, run 'uv sync --project benchmark' once online)"
  exit 1
fi

echo "benchmark: quick score (non-blocking report)"
if ! uv run --project benchmark python benchmark/score.py --quick; then
  echo "benchmark: quick score did not finish (non-blocking, ignored)"
fi
exit 0
