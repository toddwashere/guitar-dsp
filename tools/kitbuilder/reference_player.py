"""Reference kit player: how a .gspeak kit (formatVersion 2) is meant to play.

This is the behaviour the C++ kit player should match. It is deliberately
small and readable, not fast.

  guitar note g  ->  sound entry with lo <= g <= hi
  playback rate   =  2 ** ((g - entry.root) / 12)           if followPitch
                     (kit transpose and octave folding are already in root,
                     exactly as the app's KeyedPlayer computes it)
                  =  1                                       otherwise
  sustain         :  while the note is held, play loopStart..loopEnd repeatedly
                     (only when kit.play.sustain == "hold"); on release keep
                     looping under a releaseMs fade (default 150 ms). Never
                     jump positions at release: that clicks.
  drum kits       :  entries carry "gm" (GM Level 1 key 35-81). A MIDI drum
                     part plays by gm key; the guitar plays by entry.lo (the
                     guitar-drums-v1 layout). Same samples, two lookups.
"""
from __future__ import annotations

import io
import json
import zipfile

import numpy as np
import soundfile as sf

SR = 44100


class KitPlayer:
    def __init__(self, path):
        z = zipfile.ZipFile(path)
        self.m = json.loads(z.read("manifest.json")).get("pack", None) or json.loads(z.read("manifest.json"))
        self.audio = {}
        for s in self.m["sounds"]:
            if s["file"] not in self.audio:
                x, sr = sf.read(io.BytesIO(z.read(s["file"])), dtype="float64")
                if sr != SR:
                    x = np.interp(np.arange(int(len(x) * SR / sr)) * sr / SR, np.arange(len(x)), x)
                self.audio[s["file"]] = (x, sr)
        self.by_gm = {s["gm"]: s for s in self.m["sounds"] if "gm" in s}

    def entry_for_guitar(self, g):
        for s in self.m["sounds"]:
            if s["lo"] <= g <= s["hi"]:
                return s
        return None

    def render_entry(self, s, g, hold_s, vel=1.0):
        x, sr = self.audio[s["file"]]
        scale = SR / sr if sr != SR else 1.0
        if s["followPitch"]:
            rate = 2 ** ((g - s["root"]) / 12)   # transpose/shift are folded into root
        else:
            rate = 1.0
        sustain = (self.m.get("play") or {}).get("sustain") == "hold" and "loopStart" in s
        n_hold = int(hold_s * SR)
        if sustain:
            ls, le = int(s["loopStart"] * scale), int(s["loopEnd"] * scale)
            rel = int(self.m.get("play", {}).get("releaseMs", 150) / 1000 * SR)
            # attack, then loop ls..le while held and through the release fade
            pos = np.empty(n_hold + rel)
            p = 0.0
            for i in range(n_hold + rel):
                pos[i] = p
                p += rate
                if p >= le:
                    p = ls + (p - le)
            y = np.interp(pos, np.arange(len(x)), x)
            y[n_hold:] *= np.cos(np.linspace(0, np.pi / 2, rel)) ** 2   # release fade, no jump
        else:
            pos = np.arange(0, len(x) - 1, rate)
            y = np.interp(pos, np.arange(len(x)), x)
            # choke on release for melodic decaying sounds (natural release ~0.25 s)
            if self.m.get("kitType") != "drums" and len(y) > n_hold:
                r = min(len(y) - n_hold, int(0.25 * SR))
                y = y[: n_hold + r]
                y[n_hold:] *= np.linspace(1, 0, r) ** 2
        return y * vel

    def play_guitar(self, events, total_s):
        """events: list of (time_s, guitar_note, hold_s, velocity)."""
        out = np.zeros(int(total_s * SR) + SR * 3)
        for t, g, hold, vel in events:
            s = self.entry_for_guitar(g)
            if s is None:
                continue
            y = self.render_entry(s, g, hold, vel)
            i = int(t * SR)
            out[i:i + len(y)] += y[: len(out) - i]
        return out

    def play_gm(self, events, total_s):
        """events: list of (time_s, gm_key, velocity) - e.g. from a MIDI drum track."""
        out = np.zeros(int(total_s * SR) + SR * 3)
        for t, k, vel in events:
            s = self.by_gm.get(k)
            if s is None:
                continue
            y = self.render_entry(s, s["root"], 0.2, vel)
            i = int(t * SR)
            out[i:i + len(y)] += y[: len(out) - i]
        return out
