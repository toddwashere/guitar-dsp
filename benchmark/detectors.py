"""Detectors under test, all producing one DetectorOutput.

- `fastlane`: the Python fast-lane reference, imported in place from apps/ios/prototypes/fastlane_reference.py.
  Notes from `note_events`, chords from `chord_stream`, f0 from `yin` on the newest 4096 samples every 2048-sample
  hop (time = window end, the convention `chord_stream` uses).
- `glnotes`: guitar-live-notes' packaged model through its CLI (`glnotes detect`), notes only, as a reference row.
  Root from $GLNOTES_ROOT (default ~/GIT/guitar-live-notes). Missing or failing → "not available", never a crash.
"""

from dataclasses import dataclass, field
import importlib.util
import os
from pathlib import Path
import subprocess

import soundfile

BENCHMARK = Path(__file__).resolve().parent
FASTLANE_PATH = BENCHMARK.parent / "apps" / "ios" / "prototypes" / "fastlane_reference.py"
GLNOTES_THRESHOLD = 0.82  # guitar-live-notes' max-validation-F1 operating point (reports/RESULTS.md)
GLNOTES_TIMEOUT = 900
F0_WINDOW = 4096
F0_HOP = 2048
NAMES = ("fastlane", "glnotes")
# Sample rates each detector is valid at. The fast lane is tuned at 48 kHz and the prepared data is 44.1/48 kHz;
# glnotes accepts its HOST_RATES (guitar-live-notes src/glnotes/stream.py). Anything else → "not available".
SUPPORTED_RATES = {"fastlane": (44100, 48000), "glnotes": (16000, 44100, 48000, 88200, 96000)}


def unsupported_rate(name, path):
    """The not-available result when `path`'s sample rate is outside `name`'s supported rates, else None."""
    rate = soundfile.info(str(path)).samplerate
    if rate in SUPPORTED_RATES[name]:
        return None
    supported = ", ".join(str(r) for r in SUPPORTED_RATES[name])
    return not_available(f"{name} does not support {rate} Hz audio (supported: {supported} Hz)")


@dataclass
class DetectorOutput:
    notes: list = field(default_factory=list)  # [(onset s, midi)]
    chords: list = field(default_factory=list)  # [(time s, label or None)]
    f0: list = field(default_factory=list)  # [(time s, Hz or None)]
    available: bool = True
    reason: str | None = None


def not_available(reason):
    return DetectorOutput(available=False, reason=f"not available: {reason}")


def load_audio(path):
    """Mono float64 in −1..1 and the sample rate."""
    samples, rate = soundfile.read(str(path), dtype="float64", always_2d=True)
    return samples.mean(axis=1), rate


_fastlane_module = None


def fastlane_module():
    global _fastlane_module
    if _fastlane_module is None:
        spec = importlib.util.spec_from_file_location("fastlane_reference", FASTLANE_PATH)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        _fastlane_module = module
    return _fastlane_module


def fastlane(path):
    unsupported = unsupported_rate("fastlane", path)
    if unsupported:
        return unsupported
    reference = fastlane_module()
    x, sr = load_audio(path)
    f0 = []
    for end in range(F0_WINDOW, len(x) + 1, F0_HOP):
        hz, _ = reference.yin(x[end - F0_WINDOW:end], sr)
        f0.append((end / sr, float(hz) if hz else None))
    return DetectorOutput(
        notes=[(float(t), int(m)) for t, m in reference.note_events(x, sr)],
        chords=[(float(t), label) for t, label in reference.chord_stream(x, sr)],
        f0=f0,
    )


def glnotes_root():
    return Path(os.environ.get("GLNOTES_ROOT") or Path.home() / "GIT" / "guitar-live-notes").expanduser()


def glnotes_executable():
    return glnotes_root() / ".venv" / "bin" / "glnotes"


def glnotes(path, threshold=GLNOTES_THRESHOLD):
    exe = glnotes_executable()
    if not (exe.is_file() and os.access(exe, os.X_OK)):
        return not_available(f"{exe} not found")
    unsupported = unsupported_rate("glnotes", path)
    if unsupported:
        return unsupported
    command = [str(exe), "detect", str(path), "--model-dir", str(glnotes_root() / "exports"),
               "--threshold", str(threshold)]
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=GLNOTES_TIMEOUT, check=False)
    except (OSError, subprocess.TimeoutExpired) as error:
        return not_available(f"glnotes detect failed: {error}")
    if result.returncode != 0:
        tail = (result.stderr.strip().splitlines() or ["no output"])[-1]
        return not_available(f"glnotes detect exited {result.returncode}: {tail}")
    lines = result.stdout.strip().splitlines()
    if not lines or lines[0].strip() != "time,midi":
        return not_available("glnotes detect output has no time,midi header")
    notes = []
    try:
        for line in lines[1:]:
            t, midi = line.split(",")
            notes.append((float(t), int(midi)))
    except ValueError:
        return not_available(f"glnotes detect output has an unreadable row: {line!r}")
    return DetectorOutput(notes=notes)


DETECTORS = {"fastlane": fastlane, "glnotes": glnotes}


def run(name, path):
    """A detector that raises on a clip (a bug in the detector under test) yields a failed result, not a crash."""
    try:
        return DETECTORS[name](path)
    except Exception as error:  # noqa: BLE001 - any detector bug is a measured outcome
        return DetectorOutput(available=False, reason=f"{name} failed on {Path(path).name}: "
                                                      f"{type(error).__name__}: {error}")
