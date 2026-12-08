"""The detection benchmark step of the local gate (scripts/ci/benchmark.sh)."""

import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SCRIPT = REPO / "scripts" / "ci" / "benchmark.sh"
FAKE_UV = """#!/bin/sh
echo "$*" >> "{log}"
case "$*" in
  *{fail_on}*) exit 1 ;;
esac
exit 0
"""


def run_with_fake_uv(fail_on):
    """Run benchmark.sh with a stand-in `uv` that fails only the step whose arguments contain `fail_on`."""
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "uv.log"
        uv = Path(tmp) / "uv"
        uv.write_text(FAKE_UV.format(log=log, fail_on=fail_on))
        uv.chmod(0o755)
        env = dict(os.environ, PATH=f"{tmp}:/usr/bin:/bin")
        result = subprocess.run(["bash", str(SCRIPT)], env=env, capture_output=True, text=True, timeout=60)
        calls = log.read_text().splitlines() if log.exists() else []
    return result, calls


class BenchmarkCiTest(unittest.TestCase):
    def test_gate_calls_benchmark_script(self):
        local = REPO / "scripts" / "ci" / "local.sh"
        if local.is_file():
            self.assertIn("scripts/ci/benchmark.sh", local.read_text())
            return
        text = (REPO / "AGENTS.md").read_text()
        row = re.search(r"^\| Test \| `([^`]*)` \|$", text, re.M)
        self.assertIsNotNone(row, "AGENTS.md has no Test row")
        self.assertTrue(row.group(1).endswith(" && scripts/ci/benchmark.sh"), row.group(1)[-80:])

    def test_quick_score_failure_does_not_fail_benchmark_script(self):
        result, calls = run_with_fake_uv("score.py")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(len(calls), 2, calls)
        self.assertIn("unittest discover -s benchmark/tests -t benchmark", calls[0])
        self.assertIn("benchmark/score.py --quick", calls[1])

    def test_unit_test_failure_fails_benchmark_script(self):
        result, calls = run_with_fake_uv("unittest")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(len(calls), 1, calls)

    def test_gitignore_keeps_benchmark_outputs_out_of_git(self):
        for path in ("benchmark/out/report.md", "benchmark/out/scores.json", "benchmark/.venv/bin/python"):
            result = subprocess.run(["git", "check-ignore", "-q", "--no-index", path], cwd=REPO, timeout=30)
            self.assertEqual(result.returncode, 0, f"{path} is not gitignored")
        tracked = subprocess.run(["git", "ls-files", "benchmark/out", "benchmark/.venv"], cwd=REPO,
                                 capture_output=True, text=True, timeout=30, check=True).stdout
        self.assertEqual(tracked, "")


if __name__ == "__main__":
    unittest.main()
