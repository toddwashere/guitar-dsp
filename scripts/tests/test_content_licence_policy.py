"""Regression checks for the K01 content licence contract."""

import json
import pathlib
import unittest
import zipfile


ROOT = pathlib.Path(__file__).parents[2]


class ContentLicencePolicyTest(unittest.TestCase):
    def test_content_licence_document_has_plain_summary_and_required_terms(self):
        text = (ROOT / "docs/legal/content-licence.md").read_text()
        self.assertIn("Draft: lawyer review required before launch", text)
        self.assertIn("## The short version", text)
        self.assertGreaterEqual(sum(line.startswith(tuple(f"{n}." for n in range(1, 7))) for line in text.splitlines()), 5)
        for term in ("Grant", "Permitted uses", "Restrictions", "User-made content", "Third-party credits", "Termination", "No warranty"):
            self.assertIn(term.lower(), text.lower())

    def test_packaged_content_licence_matches_the_docs_copy(self):
        # The app ships assets/legal/content-licence.md; an edit to the docs copy alone would show stale terms.
        self.assertEqual((ROOT / "assets/legal/content-licence.md").read_text(),
                         (ROOT / "docs/legal/content-licence.md").read_text())

    def test_incoming_content_rules_define_allowlist_blocklist_and_ledger_fields(self):
        text = (ROOT / "docs/legal/incoming-content-rules.md").read_text().lower()
        for term in ("cc0", "cc by", "own recordings", "written assignment", "cc by-sa", "cc by-nc", "unclear", "d35"):
            self.assertIn(term, text)
        for field in ("source", "licence", "author", "date", "link"):
            self.assertIn(field, text)


    def test_bundled_kit_manifests_use_guitar_speech_content_licence(self):
        kits = sorted((ROOT / "assets/kits").glob("**/*.gspeak"))
        self.assertTrue(kits)
        for kit in kits:
            with zipfile.ZipFile(kit) as archive:
                manifest = json.loads(archive.read("manifest.json"))
            self.assertEqual(manifest["pack"]["licence"], "guitar-speech-content-1", kit)
