"""Regression tests for the pinned music-theory-core validation boundary."""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
AGENTS = REPO / "AGENTS.md"
GITMODULES = REPO / ".gitmodules"
HELPER = REPO / "scripts" / "ci" / "check_music_theory_core.sh"
EXPECTED_SHA = "3cf44290212de9e2e4074a8f50ff474b345c5482"


class MusicTheorySubmoduleTest(unittest.TestCase):
    def test_submodule_metadata_points_to_music_theory_core(self):
        text = GITMODULES.read_text()
        block = text.split('[submodule "external/music-theory-core"]', 1)[1]
        self.assertIn("path = external/music-theory-core", block)
        self.assertIn(
            "url = https://github.com/toddwashere/music-theory-core", block)

    def test_submodule_gitlink_matches_the_verified_commit(self):
        result = subprocess.run(
            ["git", "ls-files", "-s", "external/music-theory-core"],
            cwd=REPO, capture_output=True, text=True, timeout=30, check=True)
        fields = result.stdout.split()
        self.assertGreaterEqual(len(fields), 3)
        self.assertEqual(fields[0], "160000")
        self.assertEqual(fields[1], EXPECTED_SHA)

    def test_local_gate_validates_pinned_theory_data_before_build(self):
        command = next(
            line.split("|", 2)[2].strip()
            for line in AGENTS.read_text().splitlines()
            if line.startswith("| Test "))
        self.assertIn("bash scripts/ci/check_music_theory_core.sh", command)
        self.assertLess(
            command.index("bash scripts/ci/check_music_theory_core.sh"),
            command.index("cmake -B build"))

    def test_agents_repo_map_documents_theory_submodule(self):
        text = AGENTS.read_text()
        self.assertIn("external/music-theory-core", text)
        self.assertIn(
            "Theory data is consumed from the pinned external/music-theory-core submodule.",
            text)

    def test_gate_helper_is_executable_and_fail_closed_for_missing_submodule(self):
        self.assertTrue(os.access(HELPER, os.X_OK))
        with tempfile.TemporaryDirectory(prefix="music-theory-gate-") as temp:
            temp_helper = Path(temp) / "scripts" / "ci" / HELPER.name
            temp_helper.parent.mkdir(parents=True)
            shutil.copy2(HELPER, temp_helper)

            def run():
                return subprocess.run(
                    ["bash", str(temp_helper)], cwd=temp,
                    capture_output=True, text=True, timeout=30)

            missing = run()
            self.assertNotEqual(missing.returncode, 0)
            self.assertIn("submodule is missing", missing.stderr)

            validator = (Path(temp) / "external" / "music-theory-core"
                         / "tools" / "check.sh")
            validator.parent.mkdir(parents=True)
            validator.write_text("exit 3\n")
            self.assertEqual(run().returncode, 3)
            validator.write_text("exit 0\n")
            self.assertEqual(run().returncode, 0)


if __name__ == "__main__":
    unittest.main()
