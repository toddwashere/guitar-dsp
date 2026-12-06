"""Render a short demo of every kit through the reference player -> mp3."""
import json, os, subprocess, sys
import numpy as np, soundfile as sf
from reference_player import KitPlayer, SR

from gs_kits.paths import OUT as KITS_OUT, TMP
OUT = os.path.join(KITS_OUT, "demos")
B = 60 / 100  # beat at 100 bpm


def drum_groove():
    ev = []
    for bar in range(2):
        t0 = bar * 4 * B
        for i in range(8):
            ev.append((t0 + i * B / 2, 42 if i != 7 else 46, 0.7))
        for b in (0, 2.5):
            ev.append((t0 + b * B, 36, 1.0))
        for b in (1, 3):
            ev.append((t0 + b * B, 38, 0.95))
    ev.append((0, 49, 0.9))
    t0 = 8 * B  # fill
    for i, k in enumerate([50, 50, 48, 48, 45, 45, 43, 41]):
        ev.append((t0 + i * B / 2, k, 0.9))
    t0 = 12 * B
    ev += [(t0, 36, 1.0), (t0, 49, 1.0), (t0 + B, 51, 0.7), (t0 + 1.5 * B, 51, 0.6), (t0 + 2 * B, 53, 0.8),
           (t0 + 2 * B, 38, 0.9), (t0 + 3 * B, 39, 0.9)]
    t0 = 16 * B  # latin bar
    lat = [60, 61, 62, 63, 64, 56, 75, 70, 67, 68, 65, 66, 54, 69, 76, 77]
    for i, k in enumerate(lat):
        ev.append((t0 + i * B / 4, k, 0.8))
    t0 = 20 * B
    ev += [(t0, 36, 1), (t0, 57, 0.9), (t0, 81, 0.7)]
    return ev, 22 * B


def melodic_phrase(kit):
    ev, t = [], 0.0
    for g in (40, 47, 52, 56, 59, 64):      # arpeggio E2..E4
        ev.append((t, g, B / 2 * 0.9, 0.9)); t += B / 2
    t += B / 2
    for g, d in ((64, 0.5), (66, 0.5), (68, 0.5), (71, 2.6)):   # melody, long hold tests the loop
        ev.append((t, g, d * B * 0.95 if d < 1 else d, 0.9)); t += d * B if d < 1 else d + 0.2
    for g in (76, 79, 81, 83, 86):          # high run
        ev.append((t, g, B / 2 * 0.9, 0.8)); t += B / 2
    t += B / 2
    for g in (40, 47, 52, 56, 59, 64):      # E major chord, held
        ev.append((t, g, 2.2, 0.55))
    t += 2.6
    return ev, t


def arcade_phrase():
    ev, t = [], 0.0
    for g in range(40, 48):
        ev.append((t, g, 0.3, 0.9)); t += 0.75 if g != 40 else 2.2
    for g in (60, 64, 67, 72, 71, 67, 64, 67):
        ev.append((t, g, B / 2 * 0.9, 0.9)); t += B / 2
    return ev, t + 1


def finish(y):
    y = y[: int(np.nonzero(np.abs(y) > 1e-4)[0][-1]) + int(0.3 * SR)]
    pk = np.max(np.abs(y)) + 1e-9
    y = np.tanh(y / pk * 1.2) / np.tanh(1.2) * 0.89
    return y


def render(path):
    p = KitPlayer(path)
    m = p.m
    if m.get("kitType") == "drums":
        ev, T = drum_groove()
        y = p.play_gm(ev, T)
    elif m["name"].startswith("8-bit Arcade"):
        ev, T = arcade_phrase()
        y = p.play_guitar(ev, T)
    else:
        ev, T = melodic_phrase(m)
        y = p.play_guitar(ev, T)
    y = finish(y)
    os.makedirs(OUT, exist_ok=True)
    wav = os.path.join(TMP, "gs_kits_demo.wav")
    sf.write(wav, y, SR)
    mp3 = os.path.join(OUT, os.path.basename(path).replace(".gspeak", ".mp3"))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav, "-ac", "1", "-b:a", "96k", mp3], check=True)
    return mp3, len(y) / SR


if __name__ == "__main__":
    root = KITS_OUT
    flt = sys.argv[1] if len(sys.argv) > 1 else ""
    for sub in ("Drums", "Instruments"):
        for f in sorted(os.listdir(os.path.join(root, sub))):
            if f.endswith(".gspeak") and flt in f:
                mp3, d = render(os.path.join(root, sub, f))
                print(f"{f:36s} {d:5.1f}s  {os.path.getsize(mp3)//1024} KB")
