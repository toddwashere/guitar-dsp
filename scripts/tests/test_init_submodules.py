"""Tests for scripts/dev/init_submodules.sh.

Builds a throwaway superproject with one submodule (name `sub`, path
`ext/sub`, so name and path differ) and checks that the script fills a
linked worktree's submodule from the primary checkout's local module repo,
falls back to the configured URL, never rewrites the shared .git/config, and
is a no-op in a primary checkout that is already up to date."""

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SCRIPT = REPO / "scripts" / "dev" / "init_submodules.sh"

BASE_ENV = {
    "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
    "HOME": tempfile.gettempdir(),
    "GIT_CONFIG_GLOBAL": "/dev/null",
    "GIT_CONFIG_NOSYSTEM": "1",
    "GIT_AUTHOR_NAME": "Test",
    "GIT_AUTHOR_EMAIL": "test@example.invalid",
    "GIT_COMMITTER_NAME": "Test",
    "GIT_COMMITTER_EMAIL": "test@example.invalid",
    "GIT_TERMINAL_PROMPT": "0",
}

# Only fixture setup and the fallback test may clone over file://.
FILE_ALLOWED = {
    "GIT_CONFIG_COUNT": "1",
    "GIT_CONFIG_KEY_0": "protocol.file.allow",
    "GIT_CONFIG_VALUE_0": "always",
}


def git(*args, cwd, env=None):
    result = subprocess.run(
        ["git", *args],
        cwd=cwd,
        env=env or BASE_ENV,
        capture_output=True,
        text=True,
        timeout=60,
    )
    if result.returncode != 0:
        raise AssertionError(f"git {' '.join(args)} failed: {result.stderr}")
    return result.stdout.strip()


def run_script(cwd, env=None):
    return subprocess.run(
        ["bash", str(SCRIPT)],
        cwd=cwd,
        env=env or BASE_ENV,
        capture_output=True,
        text=True,
        timeout=120,
    )


class InitSubmodulesTest(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="init-submodules-"))
        self.addCleanup(shutil.rmtree, self.tmp, ignore_errors=True)
        setup_env = {**BASE_ENV, **FILE_ALLOWED}

        self.upstream = self.tmp / "upstream"
        self.upstream.mkdir()
        git("init", "-q", "-b", "main", cwd=self.upstream)
        (self.upstream / "a.txt").write_text("one\n")
        git("add", "a.txt", cwd=self.upstream)
        git("commit", "-q", "-m", "one", cwd=self.upstream)

        self.sup = self.tmp / "super"
        self.sup.mkdir()
        git("init", "-q", "-b", "main", cwd=self.sup)
        git(
            "submodule", "add", "-q", "--name", "sub",
            str(self.upstream), "ext/sub",
            cwd=self.sup, env=setup_env,
        )
        git("commit", "-q", "-m", "add sub", cwd=self.sup)
        self.assertTrue((self.sup / ".git" / "modules" / "sub").is_dir())

    def gitlink(self, repo):
        return git("ls-tree", "HEAD", "ext/sub", cwd=repo).split()[2]

    def submodule_head(self, repo):
        return git("-C", "ext/sub", "rev-parse", "HEAD", cwd=repo)

    def add_worktree(self):
        wt = self.tmp / "wt"
        git("worktree", "add", "-q", "--detach", str(wt), "HEAD", cwd=self.sup)
        return wt

    def test_worktree_clones_submodule_from_local_objects_offline(self):
        self.upstream.rename(self.tmp / "upstream-gone")
        wt = self.add_worktree()

        result = run_script(wt)

        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.submodule_head(wt), self.gitlink(wt))
        self.assertIn("local", result.stdout)

    def test_falls_back_to_gitmodules_url_when_local_lacks_commit(self):
        (self.upstream / "a.txt").write_text("two\n")
        git("commit", "-q", "-am", "two", cwd=self.upstream)
        new_sha = git("rev-parse", "HEAD", cwd=self.upstream)
        git(
            "update-index", "--cacheinfo", f"160000,{new_sha},ext/sub",
            cwd=self.sup,
        )
        git("commit", "-q", "-m", "bump sub", cwd=self.sup)
        wt = self.add_worktree()

        result = run_script(wt, env={**BASE_ENV, **FILE_ALLOWED})

        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.submodule_head(wt), new_sha)
        self.assertIn("remote", result.stdout)

    def test_shared_config_unchanged(self):
        config = self.sup / ".git" / "config"
        before = config.read_bytes()
        wt = self.add_worktree()

        result = run_script(wt)

        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(config.read_bytes(), before)

    def test_primary_checkout_is_a_no_op(self):
        config = self.sup / ".git" / "config"
        before_config = config.read_bytes()
        before_status = git("status", "--porcelain", cwd=self.sup)
        before_head = self.submodule_head(self.sup)

        result = run_script(self.sup)

        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(config.read_bytes(), before_config)
        self.assertEqual(git("status", "--porcelain", cwd=self.sup), before_status)
        self.assertEqual(self.submodule_head(self.sup), before_head)
        self.assertIn("ok", result.stdout)


if __name__ == "__main__":
    unittest.main()
