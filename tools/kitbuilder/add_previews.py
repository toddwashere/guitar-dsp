"""Embed a listening preview in every kit and write a copy beside it.

Inside the kit:  preview.mp3  (mono, 96 kbps, <= 20 s), and in manifest.json
    "preview": {"file": "preview.mp3", "seconds": 12.4, "format": "mp3"}
Beside the kit:  <Kit name>.preview.mp3 - the copy a download server lists, so
    a user can hear a kit before downloading it.
The preview is rendered through reference_player.py, i.e. exactly how the kit
is meant to play (drum groove from GM notes; arpeggio, held note, high run and
chord for instruments).
"""
import json, os, shutil, subprocess, sys, zipfile
import soundfile as sf
import audition

MAX_S = 20.0


def add_preview(path):
    mp3, secs = audition.render(path)          # writes demos/<name>.mp3
    if secs > MAX_S:
        raise RuntimeError(f"{path}: preview {secs:.1f}s > {MAX_S}s")
    data = open(mp3, "rb").read()
    tmp = path + ".tmp"
    with zipfile.ZipFile(path) as zin, zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zout:
        m = json.loads(zin.read("manifest.json"))
        m.setdefault("pack", m)["preview"] = {"file": "preview.mp3", "seconds": round(secs, 1), "format": "mp3"}
        zout.writestr("manifest.json", json.dumps(m, indent=2))
        for item in zin.infolist():
            if item.filename in ("manifest.json", "preview.mp3"):
                continue
            zout.writestr(item, zin.read(item.filename))
        zout.writestr(zipfile.ZipInfo("preview.mp3", date_time=__import__("time").localtime()[:6]), data, compress_type=zipfile.ZIP_STORED)  # already compressed
    os.replace(tmp, path)
    shutil.copy(mp3, path[:-len(".gspeak")] + ".preview.mp3")
    return secs, len(data)


if __name__ == "__main__":
    root = sys.argv[1] if len(sys.argv) > 1 else __import__("gs_kits.paths", fromlist=["OUT"]).OUT
    for sub in ("Drums", "Instruments"):
        d = os.path.join(root, sub)
        for f in sorted(os.listdir(d)):
            if f.endswith(".gspeak"):
                secs, n = add_preview(os.path.join(d, f))
                print(f"{f:36s} {secs:5.1f}s {n // 1024:4d} KB")
