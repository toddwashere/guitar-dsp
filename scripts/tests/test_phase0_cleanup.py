"""Guards for plan F01 (Phase 0 cleanup).

Each test names the regression it prevents: GitHub Actions starting on its
own (paid minutes), audio drifting back into the repo root, build or scratch
folders showing up as untracked (and being committed by `git add -A`), tests
hidden from the local gate without a stated reason, and a README whose links
or build steps are dead."""

import re
import subprocess
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TESTS = REPO / "tests"
THIS_FILE = Path(__file__).resolve().relative_to(REPO).as_posix()

LEGACY = "assets/audio/legacy/"
OLD_ROOT_PATTERNS = [
    re.compile(r"(?<!assets/audio/legacy/)11labs-gently-speaks-brit-1\.mp3"),
    re.compile(r"11labs-gently-speaks-brit-2-yelling\.mp3\.mp3"),
]
# Files allowed to name the old root paths: the F01 plan (its "Move:" line is
# the historical record), this test, and Fabrica's own card files for F01.
OLD_PATH_ALLOWED = {"docs/plans/F01-phase0-cleanup.md", THIS_FILE}
OLD_PATH_ALLOWED_PREFIXES = ("docs/factory/tasks/gds-003-",)

AUDIO_SUFFIXES = (".mp3", ".wav", ".aif", ".aiff", ".aifc", ".m4a", ".flac")
SOURCE_SUFFIXES = (".cpp", ".cc", ".c", ".h", ".hpp", ".mm", ".m")

# Skips already on main when F01 landed (AC 4). Each has a reason string.
# file -> (SKIP( calls, hidden tags other than [.network]/[.manual])
SKIP_BASELINE = {
    "tests/integration/test_apple_speaking_scene.cpp": (1, 0),
    "tests/unit/app/test_pack_store_v2.cpp": (2, 0),
    "tests/unit/audio/test_apple_tts_source.cpp": (2, 0),
    "tests/unit/audio/test_piper_tts_source.cpp": (2, 0),
    "tests/integration/test_whisper_transcriber.cpp": (0, 2),
}
ALLOWED_OTHER_HIDDEN_TAGS = {"[.requires_model]"}


def git(*args):
    return subprocess.run(["git", *args], cwd=REPO, capture_output=True,
                          text=True, timeout=60)


def is_root_audio_name(name):
    """True for names AC 2 bans from the root: *.mp3, *.wav, *.aif*, *.m4a, *.flac."""
    lower = name.lower()
    return lower.endswith(AUDIO_SUFFIXES) or ".aif" in lower


def iter_test_sources():
    for path in sorted(TESTS.rglob("*")):
        if path.is_file() and path.suffix in SOURCE_SUFFIXES:
            yield path.relative_to(REPO).as_posix(), path.read_text(errors="replace")


class Phase0CleanupTest(unittest.TestCase):

    def test_ci_workflow_runs_only_on_workflow_dispatch(self):
        lines = (REPO / ".github/workflows/ci.yml").read_text().splitlines()
        start = next(i for i, l in enumerate(lines) if re.match(r"^['\"]?on['\"]?:", l))
        self.assertEqual(lines[start].split(":", 1)[1].strip(), "",
                         "on: must be a block, not an inline trigger list")
        triggers = []
        for line in lines[start + 1:]:
            if line.strip() == "" or line.lstrip().startswith("#"):
                continue
            if not line.startswith((" ", "\t")):
                break
            m = re.match(r"^  ([A-Za-z_]+):", line)
            if m:
                triggers.append(m.group(1))
        self.assertEqual(triggers, ["workflow_dispatch"])
        comments = " ".join(l for l in lines if l.lstrip().startswith("#"))
        self.assertIn("CI runs locally", comments)

    def test_repo_root_has_no_audio_files(self):
        # AC 2 forbids *.aif*, so any extension starting with .aif counts.
        for name in ("capture.aif.tmp", "capture.aif24", "x.AIFF", "a.mp3", "b.flac"):
            self.assertTrue(is_root_audio_name(name), name)
        for name in ("README.md", "aiff-notes.txt"):
            self.assertFalse(is_root_audio_name(name), name)
        audio = [p.name for p in REPO.iterdir()
                 if p.is_file() and is_root_audio_name(p.name)]
        self.assertEqual(audio, [])

    def test_legacy_mp3s_live_in_assets_audio_legacy(self):
        for name in ("11labs-gently-speaks-brit-1.mp3",
                     "11labs-gently-speaks-brit-2-yelling.mp3"):
            tracked = git("ls-files", "--error-unmatch", LEGACY + name)
            self.assertEqual(tracked.returncode, 0, f"{LEGACY}{name} is not tracked")

        stale = []
        for path in git("ls-files").stdout.splitlines():
            if path in OLD_PATH_ALLOWED or path.startswith(OLD_PATH_ALLOWED_PREFIXES):
                continue
            full = REPO / path
            if not full.is_file() or path.lower().endswith(AUDIO_SUFFIXES):
                continue
            try:
                text = full.read_text()
            except (UnicodeDecodeError, OSError):
                continue
            if any(p.search(text) for p in OLD_ROOT_PATTERNS):
                stale.append(path)
        self.assertEqual(stale, [], "files still name the old root MP3 paths")

        for doc in ("docs/superpowers/plans/2026-06-19-mp3-import-and-gspeak-persistence.md",
                    "docs/superpowers/specs/2026-06-19-mp3-import-and-gspeak-persistence-design.md"):
            self.assertIn(LEGACY + "11labs-gently-speaks-brit-1.mp3",
                          (REPO / doc).read_text(), doc)

    def test_gitignore_covers_local_build_and_scratch_folders(self):
        paths = ["build/", "build-asan/", "build-bake/", "build-ios/", "build-kits/",
                 "build-mac/", "build-tests/", "cmake-build-debug/", "temp/",
                 "probe_out/", "VocalSetRaw/", ".clone/worktrees/old/file.cpp",
                 "prebake/example.bake"]
        not_ignored = [p for p in paths
                       if git("check-ignore", "-q", "--no-index", p).returncode != 0]
        self.assertEqual(not_ignored, [])

    def test_no_tracked_file_is_ignored(self):
        result = git("ls-files", "--cached", "--ignored", "--exclude-standard")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.split(), [])

    def test_hidden_catch2_tests_state_a_reason(self):
        missing = []
        for path, text in iter_test_sources():
            lines = text.splitlines()
            for i, line in enumerate(lines):
                if "[.network]" not in line and "[.manual]" not in line:
                    continue
                # Tags may sit on a continuation line under TEST_CASE(.
                j = next((k for k in range(i, max(i - 4, -1), -1)
                          if "TEST_CASE" in lines[k]), None)
                ok = (j is not None and j > 0
                      and re.match(r"^\s*// Hidden from CI: \S", lines[j - 1]))
                if not ok:
                    missing.append(f"{path}:{i + 1}")
        self.assertEqual(missing, [], "hidden tests need '// Hidden from CI: <reason>' above TEST_CASE")

    def test_no_new_skip_mechanisms_in_tests(self):
        counts = {}
        banned = []
        for path, text in iter_test_sources():
            skips = len(re.findall(r"\bSKIP\s*\(", text))
            hidden = [t for t in re.findall(r"\[\.[^\]\s]*\]", text)
                      if t not in ("[.network]", "[.manual]")]
            if any(t not in ALLOWED_OTHER_HIDDEN_TAGS for t in hidden):
                banned.append(f"{path}: hidden tag {sorted(set(hidden))}")
            if skips or hidden:
                counts[path] = (skips, len(hidden))
            for tag in ("[!mayfail]", "[!shouldfail]", "[!hide]"):
                if tag in text:
                    banned.append(f"{path}: {tag}")
            if re.search(r"^\s*#\s*if\s+0\b", text, re.M):
                banned.append(f"{path}: #if 0")
        self.assertEqual(banned, [])
        self.assertEqual(counts, SKIP_BASELINE)

    def test_readme_is_current_and_its_links_resolve(self):
        text = (REPO / "README.md").read_text()
        self.assertLess(len(text.splitlines()), 150)
        for phrase in ("Standalone macOS audio app", "Phase 5a"):
            self.assertNotIn(phrase, text)
        for needed in ("Guitar Speech", "scripts/dev/init_submodules.sh",
                       "build/src/app/guitar_dsp_app_artefacts/Release/Standalone/",
                       "(AGENTS.md)", "(apps/ios/README.md)",
                       "(tools/kitbuilder/README.md)", "(docs/plans/README.md)",
                       "(docs/superpowers/)", "(docs/operator-notes.md)"):
            self.assertIn(needed, text)
        # The operator detail the old README carried lives here now.
        notes = (REPO / "docs/operator-notes.md").read_text()
        for needed in ("CC#80", "Sing mode", "Latch", "Advance", "Syllable",
                       "Rewind", "syllableTimingsMs", "tts.fallback",
                       "scripts/build_developers_clip.py", "pluginval"):
            self.assertIn(needed, notes)

        product = re.search(r'set\(GUITAR_DSP_PRODUCT_NAME "([^"]+)"\)',
                            (REPO / "src/app/CMakeLists.txt").read_text()).group(1)
        self.assertIn(f"Release/Standalone/{product}.app", text)

        dead = []
        for target in re.findall(r"\]\(([^)\s]+)\)", text):
            if re.match(r"^[a-z]+:", target) or target.startswith("#"):
                continue
            if not (REPO / target.split("#", 1)[0]).exists():
                dead.append(target)
        self.assertEqual(dead, [])


if __name__ == "__main__":
    unittest.main()
