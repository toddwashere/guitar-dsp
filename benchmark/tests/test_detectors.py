"""Detector adapters (benchmark/detectors.py)."""

import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import numpy as np
import soundfile

import detectors


class DetectorsTest(unittest.TestCase):
    def test_fastlane_detector_returns_notes_chords_and_f0_on_synthetic_tone(self):
        rate = 48000
        t = np.arange(int(2.5 * rate)) / rate
        tone = np.where(t >= 0.5, 0.3 * np.sin(2 * np.pi * 220.0 * t) * np.exp(-(t - 0.5)), 0.0)  # A3 at 0.5 s
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "a3.wav"
            soundfile.write(path, tone, rate, subtype="PCM_16")
            out = detectors.run("fastlane", path)
        self.assertTrue(out.available)
        self.assertIn(57, [m for _, m in out.notes])
        self.assertTrue(any(abs(onset - 0.5) < 0.1 for onset, m in out.notes if m == 57))
        self.assertTrue(out.chords)
        self.assertEqual(out.f0[0][0], detectors.F0_WINDOW / rate)  # time = end of the analysis window
        voiced = [hz for time, hz in out.f0 if 1.0 < time < 2.0]
        self.assertTrue(voiced and all(hz and abs(1200 * np.log2(hz / 220.0)) < 10 for hz in voiced))

    def test_missing_glnotes_is_reported_not_available(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(os.environ, {"GLNOTES_ROOT": tmp}):
            out = detectors.run("glnotes", Path(tmp) / "any.wav")
        self.assertFalse(out.available)
        self.assertIn("not available", out.reason)
        self.assertEqual((out.notes, out.chords, out.f0), ([], [], []))

    def test_detector_that_raises_on_a_clip_becomes_a_failed_result(self):
        # Prevents one detector bug (fastlane_reference raises on a NaN pitch) aborting the whole benchmark run.
        def broken(path):
            raise ValueError("cannot convert float NaN to integer")

        with mock.patch.dict(detectors.DETECTORS, {"fastlane": broken}):
            out = detectors.run("fastlane", Path("/tmp/clip.wav"))
        self.assertFalse(out.available)
        self.assertIn("clip.wav", out.reason)
        self.assertIn("NaN", out.reason)


if __name__ == "__main__":
    unittest.main()
