"""Lab takes: sequence checks from benchmark/labels/lab/expectations.json (copied from regression.py).

The lab takes have no timed labels yet (Q08b), so each take is judged on what must come out of it:
- `notes`: expected note sequence with octaves. Accuracy = longest common subsequence / expected length, on full
  scientific pitch names (G#4), so an octave error is a miss. Passes at 1.0.
- `chords`: expected chord subsequence in the committed chords (shown for `chordHoldSeconds`, as regression.py does).
- `maxStrayNotes`: at most this many note events (strummed takes: every note event is a stray).
A take whose audio is missing is skipped, not failed.
"""

import json
from pathlib import Path

BENCHMARK = Path(__file__).resolve().parent
REPO = BENCHMARK.parent
EXPECTATIONS = BENCHMARK / "labels" / "lab" / "expectations.json"
NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def load_expectations(path=EXPECTATIONS):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def audio_path(take):
    path = Path(take["audio"])
    return path if path.is_absolute() else REPO / path


def note_name(midi):
    midi = int(round(midi))
    return f"{NOTE_NAMES[midi % 12]}{midi // 12 - 1}"


def lcs_length(a, b):
    row = [0] * (len(b) + 1)
    for x in a:
        diagonal = 0
        for j, y in enumerate(b, 1):
            diagonal, row[j] = row[j], diagonal + 1 if x == y else max(row[j], row[j - 1])
    return row[-1]


def committed_chords(stream, hold):
    """Chords as the tab writes them: only after ringing for `hold` seconds (regression.committed_chords)."""
    out, current, start = [], None, None
    for t, label in stream:
        if label != current:
            current, start = label, t
        if label and t - start >= hold and (not out or out[-1] != label):
            out.append(label)
    return out


def is_subsequence(needle, haystack):
    it = iter(haystack)
    return all(any(h == n for h in it) for n in needle)


def check_take(take, output, hold):
    """Judge one detector output against one take's expectations."""
    checks = {}
    if take["notes"]:
        names = [note_name(m) for _, m in output.notes]
        accuracy = lcs_length(take["notes"], names) / len(take["notes"])
        checks["notes"] = {"status": "pass" if accuracy == 1.0 else "fail", "accuracy": accuracy,
                           "detected": " ".join(names[:40])}
    if take["chords"]:
        if output.chords:
            committed = committed_chords(output.chords, hold)
            checks["chords"] = {"status": "pass" if is_subsequence(take["chords"], committed) else "fail",
                                "committed": " ".join(committed)}
        else:
            checks["chords"] = {"status": "n/a", "committed": "detector shows no chords"}
    if take["maxStrayNotes"] is not None:
        count = len(output.notes)
        checks["stray_notes"] = {"status": "pass" if count <= take["maxStrayNotes"] else "fail",
                                 "count": count, "limit": take["maxStrayNotes"]}
    statuses = {c["status"] for c in checks.values()}
    status = "fail" if "fail" in statuses else ("pass" if "pass" in statuses else "n/a")
    return {"name": take["name"], "status": status, "checks": checks}


def score_lab(expectations, run):
    """`run(path)` → DetectorOutput. Returns one result per take, missing audio as `skipped`."""
    results = []
    for take in expectations["takes"]:
        path = audio_path(take)
        if not path.is_file():
            results.append({"name": take["name"], "status": "skipped", "checks": {},
                            "reason": f"audio not found: {take['audio']}"})
            continue
        output = run(path)
        if not output.available:
            results.append({"name": take["name"], "status": "n/a", "checks": {}, "reason": output.reason})
            continue
        results.append(check_take(take, output, expectations["chordHoldSeconds"]))
    return results
