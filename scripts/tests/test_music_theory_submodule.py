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
        # Without this, git run from a hook would act on the real repository.
        env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
        with tempfile.TemporaryDirectory(prefix="music-theory-gate-") as temp:
            temp_helper = Path(temp) / "scripts" / "ci" / HELPER.name
            temp_helper.parent.mkdir(parents=True)
            shutil.copy2(HELPER, temp_helper)
            theory = Path(temp) / "external" / "music-theory-core"
            validator = theory / "tools" / "check.sh"

            def git(cwd, *args):
                return subprocess.run(
                    ["git", "-c", "user.name=t", "-c", "user.email=t@t",
                     "-c", "commit.gpgsign=false", "-c", "core.hooksPath=/dev/null",
                     *args],
                    cwd=cwd, env=env, capture_output=True, text=True,
                    timeout=30, check=True).stdout.strip()

            def commit(script):
                validator.write_text(script)
                git(theory, "add", "-A")
                git(theory, "commit", "-qm", "validator")
                return git(theory, "rev-parse", "HEAD")

            def pin(sha):
                git(temp, "update-index", "--add", "--cacheinfo",
                    f"160000,{sha},external/music-theory-core")

            def run():
                return subprocess.run(
                    ["bash", str(temp_helper)], cwd=temp, env=env,
                    capture_output=True, text=True, timeout=30)

            git(temp, "init", "-q")
            missing = run()
            self.assertNotEqual(missing.returncode, 0)
            self.assertIn("submodule is missing", missing.stderr)

            validator.parent.mkdir(parents=True)
            git(theory, "init", "-q")
            failing = commit("exit 3\n")
            pin(failing)
            self.assertEqual(run().returncode, 3)

            passing = commit("exit 0\n")
            moved = run()
            self.assertNotEqual(moved.returncode, 0)
            self.assertIn("does not match the pin", moved.stderr)

            pin(passing)
            self.assertEqual(run().returncode, 0)

            (theory / "extra.json").write_text("{}\n")
            edited = run()
            self.assertNotEqual(edited.returncode, 0)
            self.assertIn("local changes", edited.stderr)


if __name__ == "__main__":
    unittest.main()
