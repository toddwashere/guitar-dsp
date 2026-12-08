"""Note scoring rule: exact rounded MIDI, 50 ms onset tolerance, no offset, one-to-one mir_eval matches.

Copied from guitar-live-notes src/glnotes/evaluate.py at commit 315df73 (MIT, see LICENSE and SOURCE.md).
Kept: reference_notes, reference_groups, and the match_notes call from score() as match_events. Removed: score()'s
model decoding, threshold calibration, main (they need torch). MIDI_MIN/MIDI_MAX come from src/glnotes/model.py.
"""

from mir_eval.transcription import match_notes
import numpy as np

MIDI_MIN = 36
MIDI_MAX = 88


def reference_notes(notes):
    """Project string labels to the app's pitch-only event space."""
    onsets = sorted({(note["onset"], round(note["midi"])) for note in notes
                     if MIDI_MIN <= round(note["midi"]) <= MIDI_MAX})
    return np.array(onsets, dtype=float).reshape(-1, 2)


def match_events(reference, predicted):
    """One-to-one matches between (onset, midi) arrays, as guitar-live-notes' score() calls match_notes."""
    return match_notes(
        np.column_stack((reference[:, 0], reference[:, 0] + 0.001)),
        440 * 2 ** ((reference[:, 1] - 69) / 12),
        np.column_stack((predicted[:, 0], predicted[:, 0] + 0.001)),
        440 * 2 ** ((predicted[:, 1] - 69) / 12),
        onset_tolerance=0.05, pitch_tolerance=0, offset_ratio=None,
    )


def reference_groups(reference, notes):
    times = reference[:, 0]
    starts = np.array([note["onset"] for note in notes])
    ends = np.array([note["offset"] for note in notes])
    groups = []
    for time in times:
        if np.count_nonzero(np.abs(times - time) <= 0.022) >= 3:
            groups.append("strum")
        elif np.count_nonzero(np.abs(times - time) <= 0.100) >= 3:
            groups.append("fast")
        elif np.any((starts < time - 0.030) & (ends > time + 0.050)):
            groups.append("let_ring")
        else:
            groups.append("single")
    return groups
