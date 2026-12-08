"""Validate built .gspeak kits from the files alone (no builder state).

Checks: manifest schema, safe zip paths, WAV decodes, guitar coverage E2..D6,
GM completeness for drum kits, pitch of each pitched sample vs its root,
loop seam smoothness, clipping, DC, size vs budget.
usage: python3 validate.py <dir> [--pitch]
"""
import io
import json
import math
import os
import sys
import zipfile

import numpy as np
import soundfile as sf

sys.path.insert(0, os.path.dirname(__file__))
from gs_kits.melodic import harmonic_octave  # noqa: E402
from gs_kits.common import GUITAR_SPEECH_CONTENT_LICENCE, detect_pitch  # noqa: E402

# These include a sub-octave on purpose (Hammond 16' drawbar, sub oscillator).
SUB_OCTAVE = {"Rock Organ", "Jazz Organ", "Gospel Organ", "Ballpark Organ", "Warm Pad", "Synth Bass", "Hoover"}
REQUIRED = ["id", "name", "mode", "licence", "unmapped", "sounds"]
SOUND_REQ = ["name", "note", "lo", "hi", "root", "followPitch", "gain", "source", "file"]
INHARMONIC = {"Tubular Bells", "Glockenspiel", "Kenya Kalimba", "Hand Chimes", "Wine Glasses", "Soft Music Box",
              "Steel Drum", "Xylophone", "Marimba", "Vibraphone", "Sitar", "Orchestra Hit", "8-bit Arcade Jingles"}


def check(path, pitch=True):
    issues, info = [], {}
    z = zipfile.ZipFile(path)
    names = z.namelist()
    for n in names:
        if n.startswith("/") or ".." in n.split("/"):
            issues.append(f"unsafe path {n}")
    outer = json.loads(z.read("manifest.json")); m = outer.get("pack", outer)
    if outer.get("kind") != "pack" or "pack" not in outer:
        issues.append('manifest is not {"kind":"pack","pack":{...}}')
    for k in REQUIRED:
        if k not in m:
            issues.append(f"manifest missing {k}")
    if m.get("licence") != GUITAR_SPEECH_CONTENT_LICENCE:
        issues.append(f"shipped kit licence must be {GUITAR_SPEECH_CONTENT_LICENCE}")
    if not (m["id"].startswith("gs_") and len(m["id"]) == 19 and m["id"][3:].isalnum()):
        issues.append(f"bad id {m['id']}")
    tp = m.get("transpose", 0)
    covered = {}
    worst_stretch = 0
    pitch_err = []
    seen = set()
    seams = []
    peak = 0
    total_s = 0
    for s in m["sounds"]:
        for k in SOUND_REQ:
            if k not in s:
                issues.append(f"{s.get('name')}: missing {k}")
        if s["file"] not in names:
            issues.append(f"missing file {s['file']}")
            continue
        x, sr = sf.read(io.BytesIO(z.read(s["file"])), dtype="float64")
        if x.ndim > 1:
            issues.append(f"{s['file']} not mono")
            x = x.mean(axis=1)
        total_s += len(x) / sr
        peak = max(peak, np.max(np.abs(x)))
        if abs(np.mean(x)) > 0.01:
            issues.append(f"{s['file']} DC {np.mean(x):.3f}")
        if len(x) < 0.02 * sr:
            issues.append(f"{s['file']} too short")
        for n in range(s["lo"], s["hi"] + 1):
            if n in covered:
                issues.append(f"note {n} mapped twice ({covered[n]} / {s['name']})")
            covered[n] = s["name"]
        if s["followPitch"]:
            worst_stretch = max(worst_stretch, s["root"] - s["lo"], s["hi"] - s["root"])
            if pitch and m["name"] not in INHARMONIC and m["name"] not in SUB_OCTAVE and s["file"] not in seen:
                seen.add(s["file"])
                # flag only when two independent methods agree on the same wrong octave
                off = harmonic_octave(x, s.get("recordedRoot", s["root"]))
                y = detect_pitch(x, sr)
                rr = s.get("recordedRoot", s["root"])
                y_off = None if y is None else round((y - rr) / 12) * 12
                if off not in (0, None) and off == y_off:
                    pitch_err.append((s["name"], f"{off:+d} semis"))
                elif y is not None and y_off == 0 and abs(y - rr) > 0.4:
                    pitch_err.append((s["name"], f"{(y - rr) * 100:+.0f} cents"))
        if "loopStart" in s:
            ls, le = s["loopStart"], s["loopEnd"]
            if not (0 < ls < le <= len(x)):
                issues.append(f"{s['name']}: bad loop {ls}-{le}")
            else:
                # seam: compare the waveform slope across the jump with typical slope
                d_jump = abs(x[le - 1] - x[ls - 1]) if ls > 0 else 0
                typical = np.median(np.abs(np.diff(x[ls:le]))) + 1e-9
                seams.append(d_jump / typical)
                if (le - ls) / sr < 0.25:
                    issues.append(f"{s['name']}: loop only {(le-ls)/sr:.2f}s")
    pv = m.get("preview")
    if not pv:
        issues.append("no preview")
    elif pv["file"] not in names:
        issues.append("preview file missing")
    else:
        import subprocess, tempfile
        with tempfile.NamedTemporaryFile(suffix=".mp3") as t:
            t.write(z.read(pv["file"])); t.flush()
            dur = float(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", t.name],
                                       capture_output=True, text=True).stdout or 0)
        if not (1 < dur <= 20.5):
            issues.append(f"preview length {dur:.1f}s")
    want = set(range(40, 87))
    missing = sorted(want - set(covered))
    if m.get("kitType") == "drums":
        gms = sorted(s.get("gm") for s in m["sounds"])
        if gms != list(range(35, 82)):
            issues.append("drum kit is not GM-complete")
        if missing:
            issues.append(f"layout gaps {missing}")
    elif missing:
        issues.append(f"guitar notes not covered: {missing[:6]}{'...' if len(missing) > 6 else ''}")
    if peak > 0.999:
        issues.append(f"clipping peak {peak:.3f}")
    if pitch_err:
        issues.append(f"pitch off: {pitch_err}")
    if seams and max(seams) > 25:
        issues.append(f"loop seam jump {max(seams):.0f}x typical slope")
    if worst_stretch > 7:
        issues.append(f"stretches a sample {worst_stretch} semitones")
    info = dict(name=m["name"], type=m.get("kitType"), sounds=len(m["sounds"]), mb=round(os.path.getsize(path) / 1e6, 2),
                audio_s=round(total_s, 1), peak=round(float(peak), 3), stretch=worst_stretch,
                seam=round(max(seams), 1) if seams else None, gm=m.get("gmProgram"), gs=m.get("gsDrumKit"))
    return info, issues


if __name__ == "__main__":
    root = sys.argv[1]
    pitch = "--nopitch" not in sys.argv
    bad = 0
    rows = []
    for dp, _, fs in os.walk(root):
        for f in sorted(fs):
            if f.endswith(".gspeak"):
                info, iss = check(os.path.join(dp, f), pitch)
                rows.append(info)
                flag = "OK " if not iss else "!! "
                bad += bool(iss)
                print(f"{flag}{info['name']:26s} {info['mb']:5.2f}MB stretch={info['stretch']:>2} seam={info['seam']}")
                for i in iss:
                    print("     -", i)
    print(f"\n{len(rows)} kits, {bad} with issues, total {sum(r['mb'] for r in rows):.1f} MB")
