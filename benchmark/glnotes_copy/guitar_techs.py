"""Guitar-TECHS archives, MIDI note parsing and label alignment.

Copied from guitar-live-notes src/glnotes/guitar_techs.py at commit 315df73 (MIT, see LICENSE and SOURCE.md).
Kept: the MUSIC, SINGLES and CHORDS archive constants, midi_notes, alignment_seconds. Removed: everything that
builds model features or runs the model (it needs torch).
"""

from collections import defaultdict, deque
from io import BytesIO

import mido
import numpy as np

from .guitarset import Archive

MUSIC = Archive("P3_music.zip", "https://zenodo.org/records/14963133/files/P3_music.zip?download=1",
                "071ba80aecf00f4a31fbd167b3f22198")
SINGLES = Archive("P1_singlenotes.zip",
                  "https://zenodo.org/records/14963133/files/P1_singlenotes.zip?download=1",
                  "ca0c4674dde3805574685a313f7c39eb")
CHORDS = Archive("P1_chords.zip", "https://zenodo.org/records/14963133/files/P1_chords.zip?download=1",
                 "be9ef8bbdceb1912d565254e607a6d94")


def midi_notes(content):
    clock = 0.0
    pending = defaultdict(deque)
    notes = []
    for message in mido.MidiFile(file=BytesIO(content)):
        clock += message.time
        if message.type not in ("note_on", "note_off"):
            continue
        key = message.channel, message.note
        if message.type == "note_on" and message.velocity:
            pending[key].append(clock)
        elif pending[key]:
            notes.append({"onset": pending[key].popleft(), "offset": clock, "midi": message.note})
    return sorted(notes, key=lambda note: (note["onset"], note["midi"]))


def alignment_seconds(audio, rate, notes, limit_seconds=0.1):
    """Estimate a constant offset using positive log-RMS changes near MIDI onsets."""
    step = round(rate / 250)
    frame_count = len(audio) // step
    rms = np.sqrt(np.mean(audio[:frame_count * step].reshape(-1, step) ** 2, axis=1))
    log_rms = np.log(rms + 1e-5)
    flux = np.maximum(np.diff(log_rms, prepend=log_rms[0]), 0)
    onsets = np.unique(np.rint(np.array([note["onset"] for note in notes]) * rate / step).astype(int))
    limit = round(limit_seconds * rate / step)
    shifts = np.arange(-limit, limit + 1)
    onsets = onsets[(onsets >= limit) & (onsets < frame_count - limit)]
    if len(onsets) == 0:
        return 0.0
    offset = shifts[np.argmax(flux[onsets[:, None] + shifts].mean(axis=0))]
    return float(offset * step / rate)
