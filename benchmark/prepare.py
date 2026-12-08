"""Prepare benchmark datasets: GuitarSet 1.1.0 (mono mic) and Guitar-TECHS (P3 music, P1 single notes).

    uv run --project benchmark python benchmark/prepare.py [--glnotes-data DIR] [--split test|all]

Archives come from `--glnotes-data` (default ~/GIT/guitar-live-notes/data when it exists), then the cache, then a
Zenodo download. Every archive's MD5 is checked before use. Output, in the cache folder ($GUITAR_SPEECH_BENCH_CACHE,
default ~/.cache/guitar-speech-bench):

    labels/<source>/<clip>.json           schema-v1 labels (benchmark/labels/FORMAT.md)
    labels/guitarset/mic/<clip>.contour.json   GuitarSet per-string pitch contours (voiced points only)
    audio/<source>/<clip>.wav             the clip audio, copied from the archive
    prepared.json                         archives used (name → MD5)

Existing valid output is left as is, so re-running is cheap.
"""

import argparse
from io import BytesIO
import json
import os
from pathlib import Path
import sys
from zipfile import ZipFile

BENCHMARK = Path(__file__).resolve().parent
sys.path.insert(0, str(BENCHMARK))

import soundfile  # noqa: E402

from glnotes_copy.guitar_techs import MUSIC, SINGLES, alignment_seconds, midi_notes  # noqa: E402
from glnotes_copy.guitarset import (  # noqa: E402
    ANNOTATIONS, MONO_AUDIO, PLAYER_SPLIT, checksum, fetch_archive, index_members, parse_notes,
)
from label_format import LabelError, dump_clip, load_clip  # noqa: E402

DEFAULT_CACHE = Path.home() / ".cache" / "guitar-speech-bench"
DEFAULT_GLNOTES_DATA = Path.home() / "GIT" / "guitar-live-notes" / "data"
PERFORMED_CHORDS = "Semi-automatic chord transcription with manual verification"
SOURCES = ("guitarset/mic", "guitar-techs/di", "guitar-techs/micamp",
           "guitar-techs/singlenotes-di", "guitar-techs/singlenotes-micamp")
TECHS_PATHS = {"directinput": "di", "micamp": "micamp"}


class PrepareError(RuntimeError):
    pass


def cache_dir():
    return Path(os.environ.get("GUITAR_SPEECH_BENCH_CACHE") or DEFAULT_CACHE).expanduser()


def find_archive(archive, glnotes_data, cache):
    """Return a verified local copy of `archive`, downloading into the cache only if none exists."""
    places = []
    if glnotes_data is not None:
        places += [glnotes_data / "guitarset", glnotes_data / "guitar-techs", glnotes_data]
    places.append(cache / "archives")
    for place in places:
        path = place / archive.name
        if path.is_file():
            actual = checksum(path)
            if actual != archive.md5:
                raise PrepareError(f"{archive.name}: MD5 mismatch at {path} (expected {archive.md5}, got {actual})")
            return path
    print(f"downloading {archive.name} from Zenodo ...", flush=True)
    try:
        return fetch_archive(archive, cache / "archives")
    except ValueError as error:  # fetch_archive's checksum mismatch
        raise PrepareError(f"{archive.name}: MD5 mismatch after download ({error})") from error


# ---------------------------------------------------------------------------- GuitarSet

def guitarset_label(document, clip):
    """One JAMS document → (v1 label, contour sidecar). Chords: the performed track, symbols verbatim."""
    notes = parse_notes(document, clip)
    performed = [a for a in document["annotations"]
                 if a["namespace"] == "chord" and a["annotation_metadata"].get("data_source") == PERFORMED_CHORDS]
    if len(performed) != 1:
        raise PrepareError(f"{clip}: expected one performed chord annotation, found {len(performed)}")
    chords, last_end = [], 0.0
    for observation in performed[0]["data"]:
        start = max(float(observation["time"]), last_end)  # float sums can overlap by a hair
        end = float(observation["time"]) + float(observation["duration"])
        if end - start > 1e-9:
            chords.append({"start": start, "end": end, "symbol": observation["value"], "chordId": None})
            last_end = end
    strings = {}
    for annotation in document["annotations"]:
        if annotation["namespace"] != "pitch_contour":
            continue
        data = annotation["data"]
        points = [(t, v["frequency"]) for t, v in zip(data["time"], data["value"])
                  if v.get("voiced") and v.get("frequency", 0) > 0]
        if points:
            strings[str(int(annotation["annotation_metadata"]["data_source"]))] = {
                "time": [t for t, _ in points], "hz": [h for _, h in points]}
    label = {"schemaVersion": 1, "clip": clip, "source": "guitarset/mic", "notes": notes, "chords": chords}
    return label, {"clip": clip, "strings": strings}


def _is_prepared(label_path, *others):
    if not label_path.is_file() or not all(p.is_file() for p in others):
        return False
    try:
        load_clip(label_path)
    except (LabelError, OSError, ValueError):
        return False
    return True


def prepare_guitarset(annotations, audio, cache, split):
    labels_dir = cache / "labels" / "guitarset" / "mic"
    audio_dir = cache / "audio" / "guitarset" / "mic"
    labels_dir.mkdir(parents=True, exist_ok=True)
    audio_dir.mkdir(parents=True, exist_ok=True)
    count = 0
    with ZipFile(annotations) as jams_zip, ZipFile(audio) as wav_zip:
        jams = index_members(jams_zip, ".jams")
        wavs = index_members(wav_zip, "_mic.wav")
        for clip in sorted(jams):
            if split != "all" and PLAYER_SPLIT.get(clip[:2]) != split:
                continue
            if clip not in wavs:
                raise PrepareError(f"guitarset: no audio for {clip}")
            label_path = labels_dir / f"{clip}.json"
            contour_path = labels_dir / f"{clip}.contour.json"
            wav_path = audio_dir / f"{clip}.wav"
            count += 1
            if _is_prepared(label_path, contour_path, wav_path):
                continue
            with jams_zip.open(jams[clip]) as stream:
                label, contour = guitarset_label(json.load(stream), clip)
            wav_path.write_bytes(wav_zip.read(wavs[clip]))
            contour_path.write_text(json.dumps(contour) + "\n", encoding="utf-8")
            dump_clip(label, label_path)
    return count


# ---------------------------------------------------------------------------- Guitar-TECHS

def guitar_techs_label(midi_content, audio, rate, clip, source):
    """MIDI notes (no string), shifted by guitar-live-notes' alignment estimate; notes moved before 0 s dropped."""
    notes = midi_notes(midi_content)
    shift = alignment_seconds(audio, rate, notes)
    aligned = [{"onset": n["onset"] + shift, "offset": n["offset"] + shift, "midi": n["midi"], "string": None}
               for n in notes if n["onset"] + shift >= 0]
    return {"schemaVersion": 1, "clip": clip, "source": source, "notes": aligned, "chords": []}


def _techs_take(archive, midi_member, audio_member, clip, source, cache):
    label_path = cache / "labels" / source / f"{clip}.json"
    wav_path = cache / "audio" / source / f"{clip}.wav"
    if _is_prepared(label_path, wav_path):
        return
    label_path.parent.mkdir(parents=True, exist_ok=True)
    wav_path.parent.mkdir(parents=True, exist_ok=True)
    content = archive.read(audio_member)
    with BytesIO(content) as stream:
        channels, rate = soundfile.read(stream, dtype="float32", always_2d=True)
    label = guitar_techs_label(archive.read(midi_member), channels.mean(axis=1), rate, clip, source)
    wav_path.write_bytes(content)
    dump_clip(label, label_path)


def prepare_guitar_techs(music, singles, cache):
    count = 0
    with ZipFile(music) as archive:
        for index in range(1, 13):
            take = f"{index:02}"
            for path, short in TECHS_PATHS.items():
                _techs_take(archive, f"P3_music/midi/midi_{take}.mid",
                            f"P3_music/audio/{path}/{path}_{take}.wav", f"P3_{take}", f"guitar-techs/{short}", cache)
                count += 1
    with ZipFile(singles) as archive:
        for path, short in TECHS_PATHS.items():
            _techs_take(archive, "P1_singlenotes/midi/midi_allsinglenotes.mid",
                        f"P1_singlenotes/audio/{path}/{path}_allsinglenotes.wav", "P1_allsinglenotes",
                        f"guitar-techs/singlenotes-{short}", cache)
            count += 1
    return count


def record_archives(cache, archives):
    path = cache / "prepared.json"
    data = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {"archives": {}}
    data["archives"].update({a.name: a.md5 for a in archives})
    path.write_text(json.dumps(data, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--glnotes-data", type=Path,
                        default=DEFAULT_GLNOTES_DATA if DEFAULT_GLNOTES_DATA.is_dir() else None,
                        help="guitar-live-notes data folder holding already-downloaded archives")
    parser.add_argument("--split", choices=("test", "all"), default="test",
                        help="GuitarSet players to prepare: test (player 05, the default) or all")
    parser.add_argument("--dataset", choices=("guitarset", "guitar-techs", "all"), default="all")
    args = parser.parse_args(argv)
    cache = cache_dir()
    glnotes_data = args.glnotes_data.expanduser() if args.glnotes_data else None
    try:
        if args.dataset in ("guitarset", "all"):
            used = (ANNOTATIONS, MONO_AUDIO)
            paths = [find_archive(a, glnotes_data, cache) for a in used]
            print(f"guitarset/mic: {prepare_guitarset(*paths, cache, args.split)} clips", flush=True)
            record_archives(cache, used)
        if args.dataset in ("guitar-techs", "all"):
            used = (MUSIC, SINGLES)
            paths = [find_archive(a, glnotes_data, cache) for a in used]
            print(f"guitar-techs: {prepare_guitar_techs(*paths, cache)} takes", flush=True)
            record_archives(cache, used)
    except (PrepareError, LabelError) as error:
        print(f"prepare: {error}", file=sys.stderr)
        return 1
    print(f"prepared into {cache}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
