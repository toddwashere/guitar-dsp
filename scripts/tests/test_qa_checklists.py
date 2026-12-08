"""Tests for the manual device checklists (plan Q06) in docs/qa/."""

import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
QA = REPO / "docs" / "qa"
SCRIPT = REPO / "scripts" / "qa" / "new-results.sh"

COLUMNS = ["ID", "Check", "Steps", "Expected", "Result (pass/fail)", "Notes", "Source"]

# One keyword per required topic, matched against the Check column.
SMOKE_TOPICS = ["testflight", "onboarding", "speaker", "headphones", "three kits",
                "talk", "rig", "loop", "plugin", "crash"]
FULL_TOPICS = ["wired headphones", "usb interface", "bluetooth", "unplug",
               "phone call", "siri", "other audio", "background", "low battery",
               "kit categor", "factory rig", "pedal", "host matrix", "tone",
               "cpu and memory", "consent", "send diagnostics"]


def table_rows(name):
    """Check rows of a checklist: every table row under the standard header."""
    rows, in_table = [], False
    for line in (QA / name).read_text().splitlines():
        if not line.startswith("|"):
            in_table = False
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if cells == COLUMNS:
            in_table = True
        elif set("".join(cells)) <= set("-: "):
            continue
        elif not in_table:
            raise AssertionError(f"{name}: table without the standard header: {line}")
        else:
            assert len(cells) == len(COLUMNS), f"{name}: wrong cell count: {line}"
            rows.append(dict(zip(COLUMNS, cells)))
    return rows


def plan_manual_tags():
    tags = []
    for plan in sorted((REPO / "docs" / "plans").glob("*.md")):
        if plan.name == "PLAN-TEMPLATE.md":
            continue
        text = plan.read_text()
        status = re.search(r"^\*\*Status:\*\*\s*(.*)$", text, re.M)
        if status and status.group(1).startswith("Draft"):
            continue
        section = re.search(r"^## Manual checks \(for Todd\)$(.*?)(?=^## |\Z)",
                            text, re.M | re.S)
        if not section:
            continue
        plan_id = re.match(r"[A-Z]\d{2}(-[A-Z]\d{2})?", plan.name).group(0)
        items = re.findall(r"^(?:- |\d+\. )", section.group(1), re.M)
        tags += [f"{plan_id}.{n}" for n in range(1, len(items) + 1)]
    return tags


def has_tag(text, tag):
    return re.search(rf"(?<![\w-]){re.escape(tag)}(?!\d)", text) is not None


class QaChecklistsTest(unittest.TestCase):
    def assert_topics(self, rows, topics):
        checks = [r["Check"].lower() for r in rows]
        for topic in topics:
            self.assertTrue(any(topic in c for c in checks), topic)

    def test_smoke_covers_required_checks_and_stays_short(self):
        rows = table_rows("smoke.md")
        self.assert_topics(rows, SMOKE_TOPICS)
        self.assertLessEqual(len(rows), 15)

    def test_full_includes_smoke_and_required_checks(self):
        full = (QA / "full.md").read_text()
        for row in table_rows("smoke.md"):
            self.assertTrue(has_tag(full, row["ID"]), row["ID"])
        self.assert_topics(table_rows("full.md"), FULL_TOPICS)
        self.assertIn("hosts.md", full)

    def test_every_check_row_has_steps_expected_result_notes_source(self):
        for name, prefix in [("smoke.md", "S"), ("full.md", "F")]:
            rows = table_rows(name)
            self.assertTrue(rows, name)
            ids = [r["ID"] for r in rows]
            self.assertEqual(len(ids), len(set(ids)), name)
            for row in rows:
                self.assertRegex(row["ID"], rf"^{prefix}\d{{2}}$")
                for column in ["Check", "Steps", "Expected", "Source"]:
                    self.assertTrue(row[column], f"{row['ID']} {column}")

    def test_every_plan_manual_check_is_in_a_checklist_or_one_time(self):
        sources = " ".join(r["Source"] for name in ["smoke.md", "full.md"]
                           for r in table_rows(name))
        one_time = re.findall(r"^- (\S+): \S", (QA / "one-time.md").read_text(), re.M)
        tags = plan_manual_tags()
        self.assertTrue(tags)
        missing = [t for t in tags if t not in one_time and not has_tag(sources, t)]
        self.assertEqual(missing, [])

    def test_agents_md_tells_plans_to_add_manual_checks(self):
        text = (REPO / "AGENTS.md").read_text()
        done = text.split("## 9. Definition of done\n", 1)[1].split("\n## ", 1)[0]
        for needed in ["docs/qa/smoke.md", "docs/qa/full.md",
                       "docs/qa/one-time.md", "<PlanID>.<n>"]:
            self.assertIn(needed, done)


def git(*args):
    return subprocess.run(["git", "-C", str(REPO), *args], check=True, timeout=30,
                          capture_output=True, text=True).stdout.strip()


def version():
    if (REPO / "VERSION").exists():
        return (REPO / "VERSION").read_text().strip()
    return re.search(r"project\(guitar_dsp VERSION ([\d.]+)",
                     (REPO / "CMakeLists.txt").read_text()).group(1)


class NewResultsScriptTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name)
        self.build = git("rev-list", "--count", "HEAD")

    def run_script(self, *args):
        env = {**os.environ, "QA_RESULTS_DIR": str(self.out)}
        # Run from outside the repo: the script must find the root itself.
        return subprocess.run([str(SCRIPT), *args], cwd=self.out, env=env,
                              timeout=60, capture_output=True, text=True)

    def results(self, kind):
        return self.out / f"{version()}-{self.build}-{kind}.md"

    def test_creates_results_file_with_build_info(self):
        run = self.run_script("smoke", "--device", "Test iPhone")
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.stdout.strip(), str(self.results("smoke")))
        header = self.results("smoke").read_text().split("---", 1)[0]
        for line in [f"Version: {version()}", f"Build: {self.build}",
                     f"Commit: {git('rev-parse', '--short', 'HEAD')}",
                     "Device: Test iPhone", "Tester: TODO"]:
            self.assertIn(line, header)
        self.assertRegex(header, r"Date: \d{4}-\d{2}-\d{2}")
        self.assertIn("| S01 |", self.results("smoke").read_text())

    def test_full_kind_uses_full_checklist_and_filename(self):
        run = self.run_script("full")
        self.assertEqual(run.returncode, 0, run.stderr)
        body = self.results("full").read_text()
        self.assertIn("Host matrix", body)
        # The smoke rows come along, so one file records the whole run.
        self.assertIn("| S01 |", body)

    def test_missing_device_writes_todo(self):
        run = self.run_script("smoke")
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertIn("Device: TODO", self.results("smoke").read_text())

    def test_rejects_unknown_kind_and_refuses_overwrite(self):
        for args in [("bogus",), (), ("smoke", "--device"), ("smoke", "extra")]:
            run = self.run_script(*args)
            self.assertNotEqual(run.returncode, 0, args)
            self.assertIn("Usage:", run.stderr, args)
        self.assertEqual(list(self.out.iterdir()), [])
        self.assertEqual(self.run_script("smoke").returncode, 0)
        self.results("smoke").write_text("filled in by hand\n")
        self.assertNotEqual(self.run_script("smoke").returncode, 0)
        self.assertEqual(self.results("smoke").read_text(), "filled in by hand\n")


if __name__ == "__main__":
    unittest.main()
