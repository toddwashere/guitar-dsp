"""Regression checks for the fast lane (chords + tab notes) on Todd's test takes.

Run after any tuning change to FastLane.swift / fastlane_reference.py:
    python3 prototypes/regression.py [folder-with-takes]
Defaults to apps/ios/test-results/Recordings. Needs numpy + scipy.

Each case says what the take is and what must come out. A take whose file isn't
there is skipped (reported), so the suite still runs on a fresh checkout.
"""
import os, sys
import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fastlane_reference as F

DEFAULT = os.path.join(HERE, '..', 'test-results', 'Recordings')
CHORD_HOLD = 0.25   # LiveListener.chordCommitSeconds


def load(path):
    sr, x = wavfile.read(path)
    x = x.astype(np.float64)
    if x.ndim > 1:
        x = x.mean(1)
    if np.abs(x).max() > 2:
        x /= 32768
    return sr, x


def committed_chords(stream, hold=CHORD_HOLD):
    """Chords as the tab writes them: only after ringing for `hold` seconds."""
    out, cur, start = [], None, None
    for t, label in stream:
        if label != cur:
            cur, start = label, t
        if label and t - start >= hold and (not out or out[-1] != label):
            out.append(label)
    return out


def committed_with_times(stream, hold=CHORD_HOLD):
    out, cur, start = [], None, None
    for t, label in stream:
        if label != cur:
            cur, start = label, t
        if label and t - start >= hold and (not out or out[-1][0] != label):
            out.append((label, start))
    return out


def shapes_shown(x, sr):
    """(chords drawn with a shape, chords shown at all, chords detected) as the tab shows them."""
    chords = committed_with_times(F.chord_stream(x, sr))
    styles = F.chord_styles(chords, F.note_events(x, sr), len(x) / sr)
    return styles.count('shape'), len(styles) - styles.count('hidden'), len(chords)


def pitch_classes(events):
    return [F.NOTES[m % 12] for _, m in events]


def is_subsequence(needle, hay):
    it = iter(hay)
    return all(any(h == n for h in it) for n in needle)


MARY_VERSE = 'G# F# E F# G# G# G# F# F# F# G# B B G# F# E F# G# G# G# G# F# F# G# F# E'.split()

# name → (file, description, check(sr, x) -> (ok, detail))
CASES = []


def case(name, filename, description):
    def wrap(fn):
        CASES.append((name, filename, description, fn))
        return fn
    return wrap


@case('mary-melody', 'Take 2026-12-02 00.09.32.wav',
      'Mary Had a Little Lamb, single notes; includes deliberate repeated notes (G# G# G#)')
def _(sr, x):
    events = F.note_events(x, sr)
    notes = pitch_classes(events)
    frets = [spot[1] for spot in F.best_fingering(events[:len(MARY_VERSE)]) if spot and spot[1] > 0]
    ok = notes[:len(MARY_VERSE)] == MARY_VERSE and max(frets) - min(frets) <= 3
    return ok, f"{len(notes)} notes: {' '.join(notes[:30])} · verse frets {min(frets)}–{max(frets)}"


@case('slow-strum', 'Take 2026-12-02 00.06.40.wav', 'Bm → G → D → A strummed slowly, 30 s')
def _(sr, x):
    chords = committed_chords(F.chord_stream(x, sr))
    notes = F.note_events(x, sr)
    shapes, shown, total = shapes_shown(x, sr)
    ok = is_subsequence(['Bm', 'G', 'D', 'A', 'Bm', 'G', 'D', 'A'], chords) and len(notes) <= 12 and shown >= total - 1
    return ok, f"chords {' '.join(chords)} · stray notes {len(notes)} (≤ 12) · shown {shown}/{total}, with shape {shapes}"


@case('fast-strum', 'Take 2026-12-02 00.08.22.wav', 'Bm → G → D → A strummed fast (~0.5 s per chord)')
def _(sr, x):
    chords = committed_chords(F.chord_stream(x, sr))
    notes = F.note_events(x, sr)
    shapes, shown, total = shapes_shown(x, sr)
    ok = is_subsequence(['G', 'D', 'A', 'Bm', 'G', 'D', 'A', 'Bm', 'G', 'D', 'A'], chords) and len(notes) <= 5 and shapes == total
    return ok, f"chords {' '.join(chords)} · stray notes {len(notes)} (≤ 5) · with shape {shapes}/{total}"


@case('strum-and-sing', 'Take 2026-12-02 00.11.06.wav', 'Strumming while singing (voice makes some notes)')
def _(sr, x):
    notes = F.note_events(x, sr)
    ok = len(notes) <= 20
    return ok, f"notes {len(notes)} (≤ 20)"


# Todd's semi-fast solo riff, hand around the 12th–15th fret, with the same note
# (A4, G string 14th fret) picked over and over near the end on purpose.
# Recorded in the lab screen; analysis JSON in test-results/. Key E minor, ~125 BPM.
def take_notes(x, sr):
    """Notes as a saved take has them (octave slips fixed)."""
    return F.fix_octave_slips(F.note_events(x, sr))


@case('fast-riff', 'Fast riff 2026-12-02.wav',
      'Semi-fast 12th-position riff (E minor); A4 picked repeatedly near the end')
def _(sr, x):
    events = take_notes(x, sr)
    midis = [m for _, m in events]
    frets = [spot[1] for spot in F.best_fingering(events) if spot]
    low = [m for m in midis if m < 62]                     # nothing below D4 (D string 12th fret) was played
    a4_tail = sum(1 for t, m in events if t > 10.3 and m == 69)
    ok = (not low and a4_tail >= 10 and min(frets) >= 11
          and pitch_classes(events)[:5] == ['E', 'G', 'E', 'E', 'D'])
    return ok, (f"{len(events)} notes · below D4: {len(low)} · repeated A4 at the end: {a4_tail} (≥ 10)"
                f" · frets {min(frets)}–{max(frets)} (all ≥ 11)")


# The same kind of riff recorded as a Songs take (audio.caf converted to WAV). The live
# tab jumped to 7 5 3 0 here: a passing Bm "chord" moved the hand to open position.
@case('riff-take', 'Riff 12th position 2026-12-02 15.38.wav',
      'Songs take of the 12th-position riff (was tabbed as 7 5 3 0 mid-riff)')
def _(sr, x):
    events = take_notes(x, sr)
    frets = [spot[1] for spot in F.best_fingering(events) if spot]
    low = [m for _, m in events if m < 62]
    ok = not low and min(frets) >= 11
    return ok, f"{len(events)} notes · below D4: {len(low)} · frets {min(frets)}–{max(frets)} (all ≥ 11)"


# Low-string riff (B pedal, then E D C# D E D C# A on the A/D strings), Songs take
# converted to WAV. Low picks over a still-ringing note used to come back with no
# pitch (24 of ~34 notes), and the chord detector showed chords there instead.
@case('low-riff', 'Low riff B minor 2026-12-02 15.18.wav',
      'Low-string riff in B minor (A and D strings, notes ring into each other)')
def _(sr, x):
    events = F.note_events(x, sr)
    names = pitch_classes(events)
    run = ['E', 'D', 'C#', 'D', 'E', 'D', 'C#', 'A']
    runs = sum(1 for i in range(len(names) - len(run) + 1) if names[i:i + len(run)] == run)
    frets = [spot[1] for spot in F.best_fingering(events) if spot]
    shapes, shown, total = shapes_shown(x, sr)
    ok = len(events) >= 30 and runs >= 2 and max(frets) <= 5 and shapes == 0 and shown <= 2
    return ok, (f"{len(events)} notes (≥ 30) · E D C# D E D C# A runs: {runs} (≥ 2) · frets 0–{max(frets)} (open position)"
                f" · false chords shown {shown}/{total} (≤ 2), with shape {shapes} (0)")


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else DEFAULT
    failed = 0
    for name, filename, description, check in CASES:
        path = os.path.join(folder, filename)
        if not os.path.exists(path):
            print(f"SKIP  {name:15} {filename} not found")
            continue
        sr, x = load(path)
        ok, detail = check(sr, x)
        status = 'INFO' if ok is None else ('PASS' if ok else 'FAIL')
        failed += ok is False
        print(f"{status}  {name:15} {description}\n      {detail}")
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
