"""Fetch GuitarSet 1.1.0 archives and parse per-string note annotations.

Copied from guitar-live-notes src/glnotes/guitarset.py at commit 315df73 (MIT, see LICENSE and SOURCE.md).
Kept: Archive, zenodo_archive, the archive constants, PLAYER_SPLIT, checksum, fetch_archive, index_members,
parse_notes. Removed: prepare_manifest, read_split, load_audio, main (the benchmark writes its own labels).
"""

from dataclasses import dataclass
import hashlib
import math
from pathlib import Path, PurePosixPath
from shutil import copyfileobj
from tempfile import NamedTemporaryFile
from urllib.request import urlopen
from zipfile import ZipFile


@dataclass(frozen=True)
class Archive:
    name: str
    url: str
    md5: str


def zenodo_archive(name: str, md5: str) -> Archive:
    return Archive(name, f"https://zenodo.org/records/3371780/files/{name}?download=1", md5)


ANNOTATIONS = zenodo_archive("annotation.zip", "b39b78e63d3446f2e54ddb7a54df9b10")
MONO_AUDIO = zenodo_archive("audio_mono-mic.zip", "275966d6610ac34999b58426beb119c3")
PLAYER_SPLIT = {
    "00": "train", "01": "train", "02": "train", "03": "train",
    "04": "validation", "05": "test",
}


def checksum(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, lambda: hashlib.md5(usedforsecurity=False)).hexdigest()


def fetch_archive(archive: Archive, directory: Path) -> Path:
    """Reuse verified files and publish replacements only after checksum verification."""
    directory.mkdir(parents=True, exist_ok=True)
    destination = directory / archive.name
    if destination.is_file() and checksum(destination) == archive.md5:
        return destination

    with NamedTemporaryFile(dir=directory, suffix=".part", delete=False) as output:
        temporary = Path(output.name)
    try:
        with urlopen(archive.url, timeout=60) as response, temporary.open("wb") as output:
            copyfileobj(response, output, length=1024 * 1024)
        actual = checksum(temporary)
        if actual != archive.md5:
            raise ValueError(f"{archive.name} checksum mismatch: expected {archive.md5}, got {actual}")
        temporary.replace(destination)
    finally:
        temporary.unlink(missing_ok=True)
    return destination


def index_members(archive: ZipFile, suffix: str) -> dict[str, str]:
    members = {}
    for member in archive.namelist():
        path = PurePosixPath(member)
        if "__MACOSX" in path.parts or path.name.startswith(".") or not path.name.endswith(suffix):
            continue
        track_id = path.name.removesuffix(suffix)
        if track_id in members:
            raise ValueError(f"duplicate track {track_id} in {archive.filename}")
        members[track_id] = member
    return members


def parse_notes(document: dict, track_id: str) -> list[dict]:
    notes = []
    strings = set()
    for annotation in document["annotations"]:
        if annotation["namespace"] != "note_midi":
            continue
        string = int(annotation["annotation_metadata"]["data_source"])
        if string not in range(6) or string in strings:
            raise ValueError(f"{track_id}: invalid or duplicate string {string}")
        strings.add(string)
        for observation in annotation["data"]:
            onset = float(observation["time"])
            offset = onset + float(observation["duration"])
            midi = float(observation["value"])
            if not all(map(math.isfinite, (onset, offset, midi))) or onset < 0 or offset < onset:
                raise ValueError(f"{track_id}: invalid note on string {string}")
            notes.append({"onset": onset, "offset": offset, "midi": midi, "string": string})
    if strings != set(range(6)):
        raise ValueError(f"{track_id}: expected note annotations for all six strings")
    return sorted(notes, key=lambda note: (note["onset"], note["midi"], note["string"]))
