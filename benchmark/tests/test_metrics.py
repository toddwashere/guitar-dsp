"""Metric definitions (benchmark/README.md "Metrics"), checked on tiny hand-computed cases."""

import unittest

import metrics


def note(onset, midi, offset=None, string=None):
    return {"onset": onset, "offset": onset + 0.5 if offset is None else offset, "midi": midi, "string": string}


def seg(start, end, symbol):
    return {"start": start, "end": end, "symbol": symbol, "chordId": None}


class NoteMetricsTest(unittest.TestCase):
    def test_note_f1_uses_50ms_onset_and_exact_pitch(self):
        reference = [
            note(1.0, 60.2, string=0), note(1.0, 59.9, string=1),  # same (onset, rounded pitch): counted once
            note(2.0, 64), note(3.0, 67),
        ]
        estimated = [(1.04, 60), (2.06, 64), (3.0, 68)]  # hit; 60 ms late; wrong pitch
        counts = metrics.note_counts(reference, estimated)
        self.assertEqual((counts["reference"], counts["predicted"], counts["matched"]), (3, 3, 1))
        scores = metrics.note_scores(counts)
        self.assertAlmostEqual(scores["precision"], 1 / 3)
        self.assertAlmostEqual(scores["recall"], 1 / 3)
        self.assertAlmostEqual(scores["f1"], 1 / 3)

    def test_pitch_octave_accuracy_counts_missed_notes_as_wrong(self):
        reference = [note(1.0, 60), note(2.0, 62), note(3.0, 64), note(4.0, 65)]
        estimated = [(1.01, 60), (2.0, 74), (3.0, 65)]  # correct; octave error; wrong pitch class; 4.0 missed
        scores = metrics.pitch_scores(metrics.pitch_counts(reference, estimated))
        self.assertAlmostEqual(scores["pitch_octave_accuracy"], 1 / 4)
        self.assertAlmostEqual(scores["pitch_class_accuracy"], 2 / 4)
        self.assertAlmostEqual(scores["octave_error_rate"], 1 / 4)

    def test_note_results_split_by_pattern_group(self):
        reference = [
            note(1.000, 52), note(1.010, 55), note(1.020, 59),  # strum
            note(3.0, 60),  # single
            note(5.00, 62), note(5.05, 64), note(5.09, 66),  # fast run
            note(7.0, 48, offset=9.0), note(8.0, 67),  # single, then let_ring over the ringing note
        ]
        estimated = [(1.0, 52), (3.0, 60), (8.0, 67)]
        groups = metrics.note_counts(reference, estimated)["groups"]
        self.assertEqual(groups["strum"], {"reference": 3, "matched": 1})
        self.assertEqual(groups["single"], {"reference": 2, "matched": 1})
        self.assertEqual(groups["fast"], {"reference": 3, "matched": 0})
        self.assertEqual(groups["let_ring"], {"reference": 1, "matched": 1})


class TunerMetricsTest(unittest.TestCase):
    def test_tuner_cents_error_scores_only_sustained_single_note_frames(self):
        reference = [
            note(0.0, 45, offset=1.0, string=0),  # sustained single note: scored inside [0.10, 0.95]
            note(2.0, 50, offset=2.25, string=1),  # shorter than 0.30 s: not scored
            note(3.0, 55, offset=4.0, string=2), note(3.0, 59, offset=4.0, string=3),  # two strings: not scored
        ]
        times = [round(0.01 * k, 2) for k in range(101)]
        contours = {0: (times, [110.0] * len(times)), 2: ([3.0, 4.0], [196.0, 196.0]),
                    3: ([3.0, 4.0], [247.0, 247.0])}
        ten_cents = 110.0 * 2 ** (10 / 1200)
        track = []
        for k in range(90):
            t = 0.025 + 0.05 * k
            hz = ten_cents
            if abs(t - 0.075) < 1e-9:
                hz = 200.0  # attack frame, inside the first 0.10 s
            elif abs(t - 0.525) < 1e-9:
                hz = None  # no pitch: lowers coverage
            elif abs(t - 0.725) < 1e-9:
                hz = 110.0 * 2 ** (60 / 1200)  # gross error
            elif t > 1.0:
                hz = 999.0  # short note, chord and silence frames must not count
            track.append((t, hz))
        scores = metrics.tuner_scores(metrics.tuner_stats(reference, contours, track))
        self.assertEqual(scores["frames"], 17)
        self.assertAlmostEqual(scores["coverage"], 16 / 17)
        self.assertAlmostEqual(scores["cents_error_median"], 10.0, places=6)
        self.assertAlmostEqual(scores["cents_error_p95"], 22.5, places=6)
        self.assertAlmostEqual(scores["gross_error_rate"], 1 / 16)


class ChordMetricsTest(unittest.TestCase):
    def test_chord_time_accuracy_is_time_weighted_majmin(self):
        reference = [seg(0, 4, "G:maj"), seg(4, 6, "D#:sus2(6,b9,*1)/5"), seg(6, 10, "E:min7")]
        shown = [(0.0, "G"), (3.0, "C"), (6.0, "Em"), (8.0, None)]
        majmin = metrics.chord_scores(metrics.chord_stats(reference, shown, "majmin"))
        self.assertAlmostEqual(majmin["time_accuracy"], 5 / 8)  # sus2 segment is not comparable in majmin
        full = metrics.chord_scores(metrics.chord_stats(reference, shown, "full"))
        self.assertAlmostEqual(full["time_accuracy"], 3 / 8)  # E:min shown for E:min7 is wrong in full

    def test_chord_change_latency_and_misses(self):
        reference = [seg(0, 2, "C:maj"), seg(2, 4, "G:maj"), seg(4, 6, "A:min"), seg(6, 8, "F:maj")]
        shown = [(0.0, "C"), (2.2, "G"), (6.1, "F")]  # A minor is never shown
        scores = metrics.chord_scores(metrics.chord_stats(reference, shown, "majmin"))
        self.assertAlmostEqual(scores["change_latency_s"], 0.15)  # median of 0.2 and 0.1
        self.assertAlmostEqual(scores["change_miss_rate"], 1 / 3)

    def test_short_wrong_chord_counts_as_flicker(self):
        reference = [seg(0, 60, "G:maj")]
        shown = [(0.0, "G"), (10.0, "C"), (10.3, "G"),  # 0.3 s wrong: flicker
                 (30.0, "Em"), (31.0, "G"),  # wrong but 1 s long: not flicker
                 (45.0, None), (45.2, "G")]  # 0.2 s with nothing shown: not flicker
        scores = metrics.chord_scores(metrics.chord_stats(reference, shown, "majmin"))
        self.assertAlmostEqual(scores["flicker_per_minute"], 1.0)


if __name__ == "__main__":
    unittest.main()
