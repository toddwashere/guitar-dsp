"""Score detectors on the prepared benchmark data and write report.md + scores.json.

    uv run --project benchmark python benchmark/score.py [--detector fastlane|glnotes|all] [--quick]
        [--split test|all] [--out DIR] [--save-baseline] [--jobs N]

Full run (default): every prepared clip of the split (GuitarSet player 05 by default; Guitar-TECHS is held-out
material throughout) with both detectors. `--quick`: the fixed subset in benchmark/quick_subset.json with fastlane.
The lab takes are scored in both. Targets come from benchmark/targets.json; the comparison is with
benchmark/baselines/{full,quick}.json. Failing targets never change the exit code: 0 unless the arguments or labels
are invalid (2) or `--save-baseline` refuses (3).
"""

import argparse
from concurrent.futures import ProcessPoolExecutor
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import subprocess
import sys
import time

BENCHMARK = Path(__file__).resolve().parent
sys.path.insert(0, str(BENCHMARK))

import soundfile  # noqa: E402

import detectors  # noqa: E402
import lab  # noqa: E402
import metrics  # noqa: E402
from glnotes_copy.guitarset import PLAYER_SPLIT  # noqa: E402
from label_format import LabelError, load_clip  # noqa: E402
from prepare import SOURCES, cache_dir  # noqa: E402

TARGETS = BENCHMARK / "targets.json"
QUICK_SUBSET = BENCHMARK / "quick_subset.json"
BASELINES = BENCHMARK / "baselines"
DEFAULT_OUT = BENCHMARK / "out"
# Which prepared sources each target is judged on.
TARGET_SOURCES = {
    "tuner": ["guitarset/mic"],  # the only source with a reference pitch contour
    "single_note": ["guitar-techs/singlenotes-di", "guitar-techs/singlenotes-micamp"],  # clean isolated notes
    "chord": ["guitarset/mic"],  # the only source with chord labels
    "draft_tab": ["guitarset/mic", "guitar-techs/di", "guitar-techs/micamp"],  # played music
}
CREDITS = """\
- **GuitarSet 1.1.0** by Qingyang Xi, Rachel M. Bittner, Johan Pauwels, Xuzhou Ye, and Juan P. Bello.
  [Dataset and citation](https://doi.org/10.5281/zenodo.3371780) · [Project](https://guitarset.weebly.com/).
  Licence: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Changes: JAMS annotations converted to the
  benchmark label format (notes, performed chords, pitch contours).
- **Guitar-TECHS** by Hegel Pedroza, Wallace Abreu, Ryan M. Corey, and Iran R. Roman.
  [Dataset and full credits](https://zenodo.org/records/14963133) · [Project and citation](https://guitar-techs.github.io/).
  Licence: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Changes: MIDI converted to note labels and
  shifted by an estimated constant alignment offset.
- **Lab takes**: Todd's own recordings (`apps/ios/test-results/Recordings/`)."""


# ---------------------------------------------------------------------------- data

def clip_split(source, clip):
    if source == "guitarset/mic":
        return PLAYER_SPLIT.get(clip[:2], "unknown")
    return "test"  # Guitar-TECHS P3 and P1 are held-out scoring material


def clip_subsets(source, clip):
    if source == "guitarset/mic" and clip.rsplit("_", 1)[-1] in ("comp", "solo"):
        return ["all", clip.rsplit("_", 1)[-1]]
    return ["all"]


def prepared_clips(cache, split):
    """{source: [(clip, label path, wav path)]} for every prepared clip in the split."""
    found = {}
    for source in SOURCES:
        folder = cache / "labels" / source
        clips = []
        for path in sorted(folder.glob("*.json")) if folder.is_dir() else []:
            if path.name.endswith(".contour.json"):
                continue
            clip = path.stem
            wav = cache / "audio" / source / f"{clip}.wav"
            if wav.is_file() and (split == "all" or clip_split(source, clip) == split):
                clips.append((clip, path, wav))
        if clips:
            found[source] = clips
    return found


def load_contours(label_path):
    path = label_path.with_name(f"{label_path.stem}.contour.json")
    if not path.is_file():
        return None
    strings = json.loads(path.read_text(encoding="utf-8"))["strings"]
    return {int(s): (c["time"], c["hz"]) for s, c in strings.items()}


# ---------------------------------------------------------------------------- per clip (runs in workers)

def raw_stats(label, contours, output, seconds):
    raw = {"clips": 1, "seconds": seconds}
    if label["notes"]:
        raw["notes"] = metrics.note_counts(label["notes"], output.notes)
        raw["pitch"] = metrics.pitch_counts(label["notes"], output.notes)
    if contours is not None and output.f0:
        raw["tuner"] = metrics.tuner_stats(label["notes"], contours, output.f0)
    if label["chords"] and output.chords:
        raw["chord"] = {v: metrics.chord_stats(label["chords"], output.chords, v) for v in metrics.VOCABULARIES}
    return raw


def score_clip(task):
    detector, source, clip, label_path, wav = task
    label = load_clip(label_path)
    output = detectors.run(detector, wav)
    if not output.available:
        return detector, source, clip, None, output.reason
    seconds = soundfile.info(str(wav)).duration
    return detector, source, clip, raw_stats(label, load_contours(label_path), output, seconds), None


def detect_lab(task):
    detector, path = task
    return detector, path, detectors.run(detector, path)


# ---------------------------------------------------------------------------- aggregation

def summarize(raw):
    """Pooled raw counts → reported metrics."""
    out = {"clips": raw["clips"], "seconds": round(raw["seconds"], 1)}
    if "notes" in raw:
        out["notes"] = metrics.note_scores(raw["notes"])
        out["single_note"] = metrics.pitch_scores(raw["pitch"])
    if "tuner" in raw:
        out["tuner"] = metrics.tuner_scores(raw["tuner"])
    if "chord" in raw:
        out["chord"] = {v: metrics.chord_scores(s) for v, s in raw["chord"].items()}
    return out


def target_value(target, pooled):
    feature, metric = target["feature"], target["metric"]
    if feature == "tuner" and "tuner" in pooled:
        return metrics.tuner_scores(pooled["tuner"])[metric]
    if feature == "single_note" and "pitch" in pooled:
        return metrics.pitch_scores(pooled["pitch"])[metric]
    if feature == "chord" and "chord" in pooled:
        return metrics.chord_scores(pooled["chord"]["majmin"])[metric]  # targets are judged on majmin
    if feature == "draft_tab" and "notes" in pooled and metric == "note_onset_50ms_accuracy":
        return metrics.note_scores(pooled["notes"])["f1"]
    return None


def judge(target, value):
    if value is None:
        return "n/a"
    ok = value <= target["value"] if target["comparison"] == "<=" else value >= target["value"]
    return "pass" if ok else "fail"


def judge_targets(targets, raw_by_source):
    judged = {}
    for target in targets:
        sources = [s for s in TARGET_SOURCES[target["feature"]] if s in raw_by_source]
        pooled = {}
        for source in sources:
            pooled = metrics.merge(pooled, raw_by_source[source]["all"])
        value = target_value(target, pooled) if pooled else None
        judged[target["id"]] = {"value": value, "status": judge(target, value), "sources": sources}
    return judged


# ---------------------------------------------------------------------------- run

def git_commit():
    try:
        head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=BENCHMARK, capture_output=True, text=True,
                              timeout=10, check=True).stdout.strip()
        dirty = subprocess.run(["git", "status", "--porcelain", "--", "."], cwd=BENCHMARK.parent,
                               capture_output=True, text=True, timeout=30, check=True).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return "unknown"
    return f"{head}-dirty" if dirty else head


def quick_selection(prepared):
    subset = json.loads(QUICK_SUBSET.read_text(encoding="utf-8"))
    chosen, missing = {}, []
    for item in subset["clips"]:
        match = [c for c in prepared.get(item["source"], []) if c[0] == item["clip"]]
        if match:
            chosen.setdefault(item["source"], []).extend(match)
        else:
            missing.append(f"{item['source']}/{item['clip']}")
    return chosen, missing


def run(args):
    started = time.monotonic()
    targets = json.loads(TARGETS.read_text(encoding="utf-8"))["targets"]
    names = list(detectors.NAMES) if args.detector == "all" else [args.detector]
    cache = cache_dir()
    prepared = prepared_clips(cache, "all" if args.quick else args.split)
    if args.quick:
        selected, missing_clips = quick_selection(prepared)
    else:
        selected, missing_clips = prepared, []
    missing_sources = [s for s in SOURCES if s not in selected]
    expectations = lab.load_expectations(args.lab_expectations)

    tasks = [(d, s, clip, label, wav) for d in names for s, clips in selected.items() for clip, label, wav in clips]
    lab_paths = [lab.audio_path(t) for t in expectations["takes"] if lab.audio_path(t).is_file()]
    lab_tasks = [(d, p) for d in names for p in lab_paths]
    jobs = max(1, args.jobs)
    if jobs == 1:
        clip_results = [score_clip(t) for t in tasks]
        lab_outputs = [detect_lab(t) for t in lab_tasks]
    else:
        with ProcessPoolExecutor(max_workers=jobs) as pool:
            clip_futures = pool.map(score_clip, tasks)
            lab_futures = pool.map(detect_lab, lab_tasks)
            clip_results, lab_outputs = list(clip_futures), list(lab_futures)

    result = {
        "schemaVersion": 1, "mode": "quick" if args.quick else "full", "split": "quick" if args.quick else args.split,
        "date": datetime.now(timezone.utc).isoformat(timespec="seconds"), "gitCommit": git_commit(),
        "glnotesThreshold": detectors.GLNOTES_THRESHOLD, "cache": str(cache),
        "archives": archives(cache), "missingSources": missing_sources, "missingClips": missing_clips,
        "detectors": {},
    }
    for name in names:
        raw_by_source, failed = {}, {}
        for detector, source, clip, raw, reason in clip_results:
            if detector != name:
                continue
            if raw is None:
                failed.setdefault(source, []).append(f"{clip}: {reason}")
                continue
            for subset in clip_subsets(source, clip):
                bucket = raw_by_source.setdefault(source, {})
                bucket[subset] = metrics.merge(bucket.get(subset, {}), raw)
        outputs = {path: out for detector, path, out in lab_outputs if detector == name}
        lab_results = lab.score_lab(expectations, lambda path: outputs[path])
        unavailable = [r["reason"] for r in lab_results if r["status"] == "n/a" and r.get("reason")]
        all_reasons = [r for rs in failed.values() for r in rs] + unavailable
        result["detectors"][name] = {
            "available": bool(raw_by_source) or any(r["status"] in ("pass", "fail") for r in lab_results),
            "reason": all_reasons[0] if all_reasons else None,
            "sources": {s: {sub: summarize(raw) for sub, raw in subs.items()} for s, subs in raw_by_source.items()},
            "failedClips": failed,
            "targets": judge_targets(targets, raw_by_source),
            "lab": lab_results,
        }
    result["elapsedSeconds"] = round(time.monotonic() - started, 1)
    return result, targets


def archives(cache):
    path = cache / "prepared.json"
    return json.loads(path.read_text(encoding="utf-8")).get("archives", {}) if path.is_file() else {}


# ---------------------------------------------------------------------------- report

def fmt(value, kind="ratio"):
    if value is None:
        return "–"
    if kind == "ratio":
        return f"{100 * value:.1f}%"
    if kind == "s":
        return f"{value:.2f} s"
    if kind == "cents":
        return f"{value:.1f} ¢"
    return f"{value:.2f}"


UNIT_KIND = {"cents": "cents", "ratio": "ratio", "s": "s", "per minute": "num"}


def target_cell(target, judged):
    if judged is None or judged["value"] is None:
        return "n/a"
    return f"{fmt(judged['value'], UNIT_KIND[target['unit']])} {judged['status']}"


def goal(target):
    value = target["value"]
    shown = fmt(value, UNIT_KIND[target["unit"]]) if target["unit"] in ("ratio", "s", "cents") else f"{value}/min"
    return f"{'≤' if target['comparison'] == '<=' else '≥'} {shown}"


def load_baseline(mode, baseline_dir):
    path = baseline_dir / f"{mode}.json"
    return json.loads(path.read_text(encoding="utf-8")) if path.is_file() else None


def render_report(result, targets, baseline=None):
    names = list(result["detectors"])
    lines = [
        "# Detection benchmark report", "",
        f"Mode **{result['mode']}** · split {result['split']} · {result['date']} · commit `{result['gitCommit']}` · "
        f"elapsed {result['elapsedSeconds']:.0f} s · glnotes threshold {result['glnotesThreshold']}", "",
    ]
    if result["missingSources"]:
        lines += [f"Missing sources (not prepared or not in this run): {', '.join(result['missingSources'])}. "
                  "Run `benchmark/prepare.py` to add them.", ""]
    if result["missingClips"]:
        lines += [f"Missing quick-subset clips: {', '.join(result['missingClips'])}.", ""]
    lines += ["GuitarSet is a studio acoustic recording and Guitar-TECHS is electric DI / mic'd amp: phone-mic results "
              "will differ (Q08b adds Todd's own takes).", ""]

    lines += ["## Targets (Q09)", "",
              "Each target from `benchmark/targets.json`, judged per detector as pass, fail or n/a (nothing to "
              "measure: no data prepared for it, or the detector does not produce it). Chord targets use the "
              "`majmin` vocabulary.", "",
              "| Target | Goal | Judged on | " + " | ".join(names) + " |",
              "|---|---|---|" + "---|" * len(names)]
    for target in targets:
        cells = [target_cell(target, result["detectors"][n]["targets"].get(target["id"])) for n in names]
        sources = ", ".join(TARGET_SOURCES[target["feature"]])
        lines.append(f"| `{target['id']}` | {goal(target)} | {sources} | " + " | ".join(cells) + " |")
    lines.append("")

    lines += ["## Compared with the saved baseline", ""]
    if baseline is None:
        lines += [f"No saved {result['mode']} baseline yet (`benchmark/baselines/{result['mode']}.json`).", ""]
    else:
        same = (baseline["date"], baseline["gitCommit"]) == (result["date"], result["gitCommit"])
        lines += [("This run is the saved baseline" if same else "Baseline")
                  + f" from {baseline['date']} at commit `{baseline['gitCommit']}`.", "",
                  "| Target | Detector | Now | Baseline |", "|---|---|---|---|"]
        for target in targets:
            for n in names:
                old = baseline.get("targets", {}).get(n, {}).get(target["id"])
                lines.append(f"| `{target['id']}` | {n} | "
                             f"{target_cell(target, result['detectors'][n]['targets'].get(target['id']))} | "
                             f"{target_cell(target, old) if old else 'not in baseline'} |")
        lines.append("")

    for n in names:
        lines += detector_section(n, result["detectors"][n])

    lines += ["## Dataset credits", "", CREDITS, ""]
    return "\n".join(lines)


def detector_section(name, det):
    lines = [f"## Detector: {name}", ""]
    failed = [f"{source}/{problem}" for source, problems in det["failedClips"].items() for problem in problems]
    if failed:
        lines += [f"Clips without results ({len(failed)}, left out of the scores below):", ""]
        lines += [f"- {problem}" for problem in failed[:20]]
        lines += [f"- … and {len(failed) - 20} more"] if len(failed) > 20 else []
        lines.append("")
    elif det["reason"]:
        lines += [f"Problems: {det['reason']}", ""]
    rows = [(s, sub, scores) for s, subs in det["sources"].items() for sub, scores in subs.items()]
    groups = metrics.PATTERN_GROUPS
    lines += ["### Notes (exact pitch, 50 ms onset)", "",
              "| Source | Subset | Clips | Audio | Reference | Detected | Precision | Recall | F1 | "
              + " | ".join(f"Recall {g}" for g in groups) + " |",
              "|---|---|---|---|---|---|---|---|---|" + "---|" * len(groups)]
    for s, sub, sc in rows:
        if "notes" in sc:
            ns = sc["notes"]
            lines.append(f"| {s} | {sub} | {sc['clips']} | {sc['seconds']:.0f} s | {ns['reference']} | "
                         f"{ns['predicted']} | {fmt(ns['precision'])} | {fmt(ns['recall'])} | {fmt(ns['f1'])} | "
                         + " | ".join(f"{fmt(ns['recall_by_group'][g])} ({ns['reference_by_group'][g]})"
                                      for g in groups) + " |")
    lines += ["", "### Single-note pitch (onset-matched, missed notes count as wrong)", "",
              "| Source | Subset | Reference | Pitch + octave | Pitch class only | Octave errors |",
              "|---|---|---|---|---|---|"]
    for s, sub, sc in rows:
        if "single_note" in sc:
            p = sc["single_note"]
            lines.append(f"| {s} | {sub} | {p['reference']} | {fmt(p['pitch_octave_accuracy'])} | "
                         f"{fmt(p['pitch_class_accuracy'])} | {fmt(p['octave_error_rate'])} |")
    lines += ["", "### Tuner (sustained single notes)", "",
              "| Source | Subset | Frames | Median error | 95th percentile | Coverage | Gross (> 50 ¢) |",
              "|---|---|---|---|---|---|---|"]
    tuner_rows = [(s, sub, sc["tuner"]) for s, sub, sc in rows if "tuner" in sc]
    for s, sub, t in tuner_rows:
        lines.append(f"| {s} | {sub} | {t['frames']} | {fmt(t['cents_error_median'], 'cents')} | "
                     f"{fmt(t['cents_error_p95'], 'cents')} | {fmt(t['coverage'])} | {fmt(t['gross_error_rate'])} |")
    if not tuner_rows:
        lines.append("| – | – | – | n/a: no f0 from this detector or no contour data | | | |")
    lines += ["", "### Chords", "",
              "| Source | Subset | Vocabulary | Time accuracy | Change latency (median) | Changes missed | "
              "Flicker / min |", "|---|---|---|---|---|---|---|"]
    chord_rows = [(s, sub, v, c) for s, sub, sc in rows for v, c in sc.get("chord", {}).items()]
    for s, sub, v, c in chord_rows:
        lines.append(f"| {s} | {sub} | {v} | {fmt(c['time_accuracy'])} | {fmt(c['change_latency_s'], 's')} | "
                     f"{fmt(c['change_miss_rate'])} of {c['changes']} | {fmt(c['flicker_per_minute'], 'num')} |")
    if not chord_rows:
        lines.append("| – | – | – | n/a: no chords from this detector or no chord labels | | | |")
    lines += ["", "### Lab takes (sequence checks)", "", "| Take | Status | Details |", "|---|---|---|"]
    for r in det["lab"]:
        details = r.get("reason") or "; ".join(lab_detail(k, c) for k, c in r["checks"].items())
        lines.append(f"| {r['name']} | {r['status']} | {details} |")
    lines.append("")
    return lines


def lab_detail(kind, check):
    if kind == "notes":
        return f"notes {check['status']} ({fmt(check['accuracy'])} of the sequence): {check['detected']}"
    if kind == "chords":
        return f"chords {check['status']}: {check['committed'] or 'none'}"
    return f"stray notes {check['status']}: {check['count']} (≤ {check['limit']})"


# ---------------------------------------------------------------------------- baseline

def baseline_refusal(result, prepared_sources):
    """Why this run cannot become a baseline, or None."""
    if result["mode"] == "quick":
        det = result["detectors"].get("fastlane")
        if det is None or not det["available"]:
            return "the quick baseline needs fastlane results"
        return None
    missing = [n for n in detectors.NAMES if n not in result["detectors"]]
    if missing:
        return f"a full baseline needs --detector all (missing {', '.join(missing)})"
    if not prepared_sources:
        return "a full baseline needs prepared data (run benchmark/prepare.py)"
    for name, det in result["detectors"].items():
        for source in prepared_sources:
            if source not in det["sources"]:
                problem = (det["failedClips"].get(source) or ["no results"])[0]
                return f"{name} produced no results on {source}: {problem}"
    return None


def baseline_document(result):
    return {
        "schemaVersion": 1, "kind": result["mode"], "gitCommit": result["gitCommit"], "date": result["date"],
        "detectors": list(result["detectors"]), "glnotesThreshold": result["glnotesThreshold"],
        "archives": result["archives"], "split": result["split"],
        "targets": {n: d["targets"] for n, d in result["detectors"].items()},
        "scores": {n: {"sources": d["sources"], "lab": d["lab"]} for n, d in result["detectors"].items()},
    }


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--detector", choices=(*detectors.NAMES, "all"),
                        help="default: all for a full run, fastlane for --quick")
    parser.add_argument("--quick", action="store_true", help="the fixed subset in benchmark/quick_subset.json")
    parser.add_argument("--split", choices=("test", "all"), default="test")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--save-baseline", action="store_true")
    parser.add_argument("--baseline-dir", type=Path, default=BASELINES, help=argparse.SUPPRESS)
    parser.add_argument("--lab-expectations", type=Path, default=lab.EXPECTATIONS, help=argparse.SUPPRESS)
    parser.add_argument("--jobs", type=int, default=min(4, os.cpu_count() or 1))
    args = parser.parse_args(argv)
    if args.quick and args.detector not in (None, "fastlane"):
        parser.error("--quick runs the fastlane detector only")
    args.detector = args.detector or ("fastlane" if args.quick else "all")

    try:
        result, targets = run(args)
    except LabelError as error:
        print(f"score: invalid label: {error}", file=sys.stderr)
        return 2
    report = render_report(result, targets, load_baseline(result["mode"], args.baseline_dir))
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "scores.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    (args.out / "report.md").write_text(report, encoding="utf-8")
    print(summary(result, targets))
    print(f"report: {args.out / 'report.md'}")

    if args.save_baseline:
        prepared = [s for s in SOURCES if s not in result["missingSources"]]
        refusal = baseline_refusal(result, prepared)
        if refusal:
            print(f"score: not saving a baseline: {refusal}", file=sys.stderr)
            return 3
        args.baseline_dir.mkdir(parents=True, exist_ok=True)
        path = args.baseline_dir / f"{result['mode']}.json"
        document = baseline_document(result)
        path.write_text(json.dumps(document, indent=2) + "\n", encoding="utf-8")
        report = render_report(result, targets, document)  # the saved report compares with the baseline it became
        (args.out / "report.md").write_text(report, encoding="utf-8")
        if result["mode"] == "full":
            (args.baseline_dir.parent / "report.md").write_text(report, encoding="utf-8")
        print(f"baseline: {path}")
    return 0


def summary(result, targets):
    lines = [f"benchmark {result['mode']}: {result['elapsedSeconds']:.0f} s"]
    for name, det in result["detectors"].items():
        cells = [f"{t['id']}={target_cell(t, det['targets'][t['id']])}" for t in targets]
        lab_cells = [f"{r['name']}={r['status']}" for r in det["lab"]]
        lines.append(f"  {name}: " + ", ".join(cells))
        lines.append(f"  {name} lab: " + ", ".join(lab_cells))
    if result["missingSources"]:
        lines.append(f"  missing sources: {', '.join(result['missingSources'])}")
    return "\n".join(lines)


if __name__ == "__main__":
    sys.exit(main())
