"""Benchmark metrics: notes, single-note pitch, tuner and chords (definitions in benchmark/README.md "Metrics").

Each metric comes in two steps so results pool across clips: a `*_stats`/`*_counts` function turns one clip's
reference labels and detector output into raw counts (numbers and lists), `merge` adds those up, and a `*_scores`
function turns pooled counts into the reported numbers. A score with nothing to measure is `None`.

Note events from a detector are `(onset_seconds, midi)` pairs. Reference notes and chords are label-format dicts
(benchmark/labels/FORMAT.md).
"""

from functools import lru_cache
import warnings

import mir_eval.chord
from mir_eval.transcription import match_note_onsets
import numpy as np

from glnotes_copy.evaluate import match_events, reference_groups, reference_notes

ONSET_TOLERANCE = 0.05
PATTERN_GROUPS = ("single", "strum", "let_ring", "fast")

TUNER_MIN_NOTE = 0.30  # seconds a note must last to count as sustained
TUNER_SKIP_HEAD = 0.10  # attack skipped at the start of each note
TUNER_SKIP_TAIL = 0.05  # release skipped at the end
TUNER_MAX_CONTOUR_GAP = 0.05  # reference contour points further apart than this leave the frame unscored
GROSS_CENTS = 50.0

FLICKER_MAX = 0.50  # a shown chord shorter than this, wrong at its midpoint, is a flicker
VOCABULARIES = {"majmin": mir_eval.chord.majmin, "full": mir_eval.chord.sevenths}


def merge(a, b):
    """Add two count dicts: numbers add, lists concatenate, nested dicts merge."""
    out = dict(a)
    for key, value in b.items():
        if key not in out:
            out[key] = value
        elif isinstance(value, dict):
            out[key] = merge(out[key], value)
        else:
            out[key] = out[key] + value
    return out


def _events(estimated):
    return np.array([(float(t), float(round(m))) for t, m in estimated], dtype=float).reshape(-1, 2)


def _ratio(numerator, denominator):
    return numerator / denominator if denominator else None


# ---------------------------------------------------------------------------- notes

def note_counts(reference, estimated):
    """guitar-live-notes rule: exact rounded MIDI, 50 ms onset, no offset, duplicates across strings once."""
    ref = reference_notes(reference)
    est = _events(estimated)
    matches = match_events(ref, est) if len(ref) and len(est) else []
    groups = {g: {"reference": 0, "matched": 0} for g in PATTERN_GROUPS}
    labels = reference_groups(ref, reference) if len(ref) else []
    for group in labels:
        groups[group]["reference"] += 1
    for r, _ in matches:
        groups[labels[r]]["matched"] += 1
    return {"reference": len(ref), "predicted": len(est), "matched": len(matches), "groups": groups}


def note_scores(counts):
    precision = _ratio(counts["matched"], counts["predicted"])
    recall = _ratio(counts["matched"], counts["reference"])
    if precision is None or recall is None:
        f1 = 0.0 if counts["reference"] else None
    else:
        f1 = 2 * precision * recall / (precision + recall) if precision + recall else 0.0
    return {
        "precision": precision, "recall": recall, "f1": f1,
        "reference": counts["reference"], "predicted": counts["predicted"], "matched": counts["matched"],
        "recall_by_group": {g: _ratio(c["matched"], c["reference"]) for g, c in counts["groups"].items()},
        "reference_by_group": {g: c["reference"] for g, c in counts["groups"].items()},
    }


def pitch_counts(reference, estimated):
    """Match references to detections by onset alone (50 ms, one-to-one), then judge the pitch of each pair."""
    ref = reference_notes(reference)
    est = _events(estimated)
    counts = {"reference": len(ref), "correct": 0, "pitch_class_correct": 0, "octave_errors": 0}
    if not len(ref) or not len(est):
        return counts
    matches = match_note_onsets(np.column_stack((ref[:, 0], ref[:, 0] + 0.001)),
                                np.column_stack((est[:, 0], est[:, 0] + 0.001)),
                                onset_tolerance=ONSET_TOLERANCE)
    for r, e in matches:
        want, got = int(ref[r, 1]), int(est[e, 1])
        if want % 12 == got % 12:
            counts["pitch_class_correct"] += 1
            if want == got:
                counts["correct"] += 1
            else:
                counts["octave_errors"] += 1
    return counts


def pitch_scores(counts):
    n = counts["reference"]
    return {
        "pitch_octave_accuracy": _ratio(counts["correct"], n),
        "pitch_class_accuracy": _ratio(counts["pitch_class_correct"], n),
        "octave_error_rate": _ratio(counts["octave_errors"], n),
        "reference": n,
    }


# ---------------------------------------------------------------------------- tuner

def _contour_hz(contour, t):
    times, hz = contour
    if not len(times) or t < times[0] or t > times[-1]:
        return None
    j = int(np.searchsorted(times, t))
    lo, hi = max(j - 1, 0), min(j, len(times) - 1)
    if times[hi] - times[lo] > TUNER_MAX_CONTOUR_GAP:
        return None
    return float(np.interp(t, times, hz))


def tuner_stats(reference, contours, f0_track):
    """Cents errors on frames inside sustained single notes.

    `contours` maps string index → (times, Hz) of the reference pitch contour (voiced points only).
    `f0_track` is the detector's [(time, Hz or None)].
    """
    onsets = np.array([n["onset"] for n in reference], dtype=float)
    offsets = np.array([n["offset"] for n in reference], dtype=float)
    windows = [(n["onset"] + TUNER_SKIP_HEAD, n["offset"] - TUNER_SKIP_TAIL, n["string"]) for n in reference
               if n["string"] is not None and n["offset"] - n["onset"] >= TUNER_MIN_NOTE]
    arrays = {s: (np.asarray(t, dtype=float), np.asarray(h, dtype=float)) for s, (t, h) in contours.items()}
    stats = {"errors": [], "scored": 0, "covered": 0}
    for t, hz in f0_track:
        window = next((w for w in windows if w[0] <= t <= w[1]), None)
        if window is None or np.count_nonzero((onsets <= t) & (offsets > t)) != 1:
            continue
        contour = arrays.get(window[2])
        want = _contour_hz(contour, t) if contour is not None else None
        if want is None or want <= 0:
            continue
        stats["scored"] += 1
        if hz is None or hz <= 0:
            continue
        stats["covered"] += 1
        stats["errors"].append(abs(1200 * np.log2(hz / want)))
    return stats


def tuner_scores(stats):
    errors = np.asarray(stats["errors"], dtype=float)
    return {
        "cents_error_median": float(np.median(errors)) if len(errors) else None,
        "cents_error_p95": float(np.percentile(errors, 95)) if len(errors) else None,
        "coverage": _ratio(stats["covered"], stats["scored"]),
        "gross_error_rate": _ratio(int(np.count_nonzero(errors > GROSS_CENTS)), len(errors)),
        "frames": stats["scored"],
    }


# ---------------------------------------------------------------------------- chords

def harte(label):
    """Detector chord label → Harte symbol: None → N, 'Bm' → B:min, 'G' → G:maj; Harte symbols pass through."""
    if label is None:
        return "N"
    if ":" in label or label in ("N", "X"):
        return label
    if label.endswith("m"):
        return f"{label[:-1]}:min"
    return f"{label}:maj"


@lru_cache(maxsize=65536)
def compare(vocabulary, reference, estimated):
    """1 = same chord, 0 = different, -1 = reference not comparable in this vocabulary."""
    with warnings.catch_warnings():
        warnings.simplefilter("ignore")
        return int(VOCABULARIES[vocabulary]([reference], [estimated])[0])


def _shown_at(times, labels, t):
    j = int(np.searchsorted(times, t, side="right")) - 1
    return harte(labels[j]) if j >= 0 else "N"


def chord_stats(reference, shown, vocabulary):
    """Time accuracy, change latency and flicker counts for one clip.

    `shown` is the detector's [(time, label or None)]: each label is shown from its time until the next entry.
    """
    times = np.array([t for t, _ in shown], dtype=float)
    labels = [label for _, label in shown]
    stats = {"comparable_s": 0.0, "correct_s": 0.0, "latencies": [], "changes": 0, "missed": 0, "flickers": 0}
    comparable = [compare(vocabulary, s["symbol"], s["symbol"]) >= 0 for s in reference]

    for segment, ok in zip(reference, comparable):
        if not ok:
            continue
        start, end = segment["start"], segment["end"]
        cuts = [start] + [t for t in times if start < t < end] + [end]
        stats["comparable_s"] += end - start
        for a, b in zip(cuts, cuts[1:]):
            if compare(vocabulary, segment["symbol"], _shown_at(times, labels, a)) == 1:
                stats["correct_s"] += b - a

    for i in range(1, len(reference)):
        prev, cur = reference[i - 1], reference[i]
        if not (comparable[i - 1] and comparable[i]) or abs(prev["end"] - cur["start"]) > 1e-6:
            continue
        if compare(vocabulary, prev["symbol"], cur["symbol"]) != 0:
            continue
        stats["changes"] += 1
        candidates = [cur["start"]] + [t for t in times if cur["start"] < t < cur["end"]]
        hit = next((t for t in candidates
                    if compare(vocabulary, cur["symbol"], _shown_at(times, labels, t)) == 1), None)
        if hit is None:
            stats["missed"] += 1
        else:
            stats["latencies"].append(hit - cur["start"])

    end_of_clip = max((s["end"] for s in reference), default=0.0)
    runs = []
    for t, label in shown:
        if not runs or runs[-1][1] != label:
            runs.append([t, label])
    for k, (start, label) in enumerate(runs):
        stop = runs[k + 1][0] if k + 1 < len(runs) else end_of_clip
        if label is None or stop - start >= FLICKER_MAX:
            continue
        mid = (start + stop) / 2
        for segment, ok in zip(reference, comparable):
            if ok and segment["start"] <= mid < segment["end"]:
                if compare(vocabulary, segment["symbol"], harte(label)) == 0:
                    stats["flickers"] += 1
                break
    return stats


def chord_scores(stats):
    minutes = stats["comparable_s"] / 60
    return {
        "time_accuracy": _ratio(stats["correct_s"], stats["comparable_s"]),
        "change_latency_s": float(np.median(stats["latencies"])) if stats["latencies"] else None,
        "change_miss_rate": _ratio(stats["missed"], stats["changes"]),
        "flicker_per_minute": _ratio(stats["flickers"], minutes),
        "changes": stats["changes"],
        "comparable_s": stats["comparable_s"],
    }
