"""Tests for the AGENTS.md `## Commands` table that Fabrica runs as the gate.

Parses the table the way Fabrica's commandsFromAgentsMd does: the first
`## Commands` heading, the first run of `|` lines under it (stopping at the
next heading), cells split on `|`, label lowercased, command = the first
backticked span. A dropped row or a `|` inside a command makes Fabrica fall
back to `pnpm`, which fails on this C++ repo."""

import re
import subprocess
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
AGENTS = REPO / "AGENTS.md"

ROWS = ["install", "typecheck", "lint", "test", "build", "dev"]


def commands_section(text):
    lines = text.splitlines()
    for i, line in enumerate(lines):
        if re.match(r"^##\s+Commands\b", line):
            out = []
            for rest in lines[i + 1:]:
                if re.match(r"^#{1,2}\s", rest):
                    break
                out.append(rest)
            return out
    raise AssertionError("AGENTS.md has no ## Commands section")


def parse_commands(text):
    commands = {}
    in_table = False
    for line in commands_section(text):
        if line.lstrip().startswith("|"):
            in_table = True
            cells = [c.strip() for c in line.strip().strip("|").split("|")]
            if len(cells) < 2:
                continue
            match = re.search(r"`([^`]*)`", cells[1])
            if match:
                commands[cells[0].lower()] = match.group(1)
        elif in_table:
            break
    return commands


class AgentsCommandsTest(unittest.TestCase):
    def setUp(self):
        self.text = AGENTS.read_text()
        self.commands = parse_commands(self.text)

    def test_commands_table_has_every_fabrica_row(self):
        self.assertEqual(sorted(self.commands), sorted(ROWS))
        for label in ROWS:
            self.assertTrue(self.commands[label].strip(), label)
        self.assertEqual(self.commands["build"], self.commands["typecheck"])

    def test_no_command_contains_a_pipe(self):
        # A raw table line with more cells than the header means a `|`
        # inside a command split it.
        for line in commands_section(self.text):
            if line.lstrip().startswith("|"):
                self.assertEqual(line.count("|"), 3, line)
        for label, cmd in self.commands.items():
            self.assertNotIn("|", cmd, label)

    def test_test_command_runs_release_then_sanitizer_debug(self):
        cmd = self.commands["test"]
        steps = [
            "-DCMAKE_BUILD_TYPE=Release -DGUITAR_DSP_ASAN=OFF -DGUITAR_DSP_UBSAN=OFF",
            "ctest --test-dir build ",
            "-DCMAKE_BUILD_TYPE=Debug -DGUITAR_DSP_ASAN=ON -DGUITAR_DSP_UBSAN=ON",
            "ctest --test-dir build-asan",
        ]
        pos = -1
        for step in steps:
            found = cmd.find(step, pos + 1)
            self.assertGreater(found, pos, f"missing or out of order: {step}")
            pos = found
        self.assertNotIn(";", cmd)

    def test_no_command_has_a_machine_path(self):
        for label, cmd in self.commands.items():
            self.assertNotIn("/Users/", cmd, label)

    def test_no_command_turns_asset_fetch_off(self):
        for label, cmd in self.commands.items():
            self.assertNotIn("GUITAR_DSP_AUTO_FETCH_ASSETS=OFF", cmd, label)

    def test_build_section_states_whisper_asset_requirement(self):
        section = self.text.split("## 3. Build and test (Mac)\n", 1)[1]
        section = section.split("\n## ", 1)[0]
        for needed in ["Resources/whisper/*.bin", "GUITAR_DSP_AUTO_FETCH_ASSETS",
                       "(ON)", ".fabrica.json"]:
            self.assertIn(needed, section)

    def test_no_command_uses_pnpm(self):
        for label, cmd in self.commands.items():
            self.assertIsNone(re.search(r"\bp?npm\b", cmd), label)

    def test_lint_row_runs_unittest_discovery(self):
        self.assertIn("unittest discover -s scripts/tests", self.commands["lint"])

    def test_sanitizer_build_dir_is_gitignored(self):
        # Ask git itself, so a broader rule such as build*/ also counts.
        result = subprocess.run(
            ["git", "check-ignore", "-q", "--no-index", "build-asan/"],
            cwd=REPO, timeout=30)
        self.assertEqual(result.returncode, 0, "build-asan/ is not gitignored")

    def test_commands_section_is_last_and_points_at_f03(self):
        headings = [l for l in self.text.splitlines() if l.startswith("## ")]
        self.assertTrue(re.match(r"^##\s+Commands\b", headings[-1]), headings[-1])
        section = "\n".join(commands_section(self.text))
        self.assertIn("scripts/ci/local.sh", section)
        self.assertIn("F03", section)


if __name__ == "__main__":
    unittest.main()
