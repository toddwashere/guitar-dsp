"""Upgrade .gspeak kits written by the early kitbuilder (flat manifest, before
2026-12-05) to the app's schema, {"version":1,"kind":"pack","pack":{...}},
using the same rules as gs_kits/common.py write_kit. Audio and preview entries
are copied byte for byte. Kits already in the app schema are left alone.

    python3 upgrade_manifest.py <kit.gspeak> [...]
"""
import json
import os
import sys
import tempfile
import zipfile

NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def note_name(m):
    return f"{NAMES[m % 12]}{m // 12 - 1}"


def upgrade(m):
    if "pack" in m:
        return None
    transpose = int(m.get("transpose", 0) or 0)
    play = m.get("play") or {}
    sounds = []
    for s in m["sounds"]:
        s = dict(s)
        real = int(s["root"])
        if "recordedRoot" not in s:
            s["recordedRoot"] = real
            if s.get("followPitch", True):
                s["root"] = real - transpose - int(s.pop("shift", 0))
        s.pop("shift", None)
        s["note"] = note_name(int(s["root"]))
        sounds.append(s)
    inner = {
        "id": m["id"], "name": m["name"], "mode": "kit",
        "mix": 1.0, "sensitivityDb": -32.0,
        "author": m.get("author", ""),
        "licence": "CC0" if m.get("licence") == "CC0-1.0" else m.get("licence", ""),
        "version": m.get("version", 1),
        "sounds": sounds,
        "unmapped": m.get("unmapped", 0),
        "tone": play.get("tone", 1.0), "wah": 0.0,
        "glide": bool(play.get("glide", False)), "glideMs": play.get("glideMs", 12.0),
        "legato": bool(play.get("legato", False)),
        "followLevel": bool(play.get("followLevel", False)),
        "letRing": bool(play.get("letRing", False)),
        "sourceUrl": m.get("sourceUrl", ""),
    }
    for k in ("formatVersion", "kitType", "category", "description", "credits", "tags", "transpose",
              "play", "gmProgram", "gsDrumKit", "drumMap", "layout", "preview"):
        if k in m:
            inner[k] = m[k]
    return {"version": 1, "kind": "pack", "savedBy": "guitar-speak kitbuilder/2", "pack": inner}


def main(paths):
    for path in paths:
        with zipfile.ZipFile(path) as z:
            new = upgrade(json.loads(z.read("manifest.json")))
            if new is None:
                print(f"ok (already current)  {path}")
                continue
            fd, tmp = tempfile.mkstemp(suffix=".gspeak", dir=os.path.dirname(path) or ".")
            os.close(fd)
            with zipfile.ZipFile(tmp, "w") as out:
                out.writestr("manifest.json", json.dumps(new, indent=2), compress_type=zipfile.ZIP_DEFLATED)
                for info in z.infolist():
                    if info.filename != "manifest.json":
                        out.writestr(info, z.read(info.filename), compress_type=info.compress_type)
        os.replace(tmp, path)
        print(f"upgraded  {path}")


if __name__ == "__main__":
    main(sys.argv[1:])
