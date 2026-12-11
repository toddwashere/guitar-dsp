"""Shared helpers for building Guitar Speech kits (.gspeak).

Kit file layout follows D22.7 (mobile-port-design part 2, §22):
    manifest.json + sounds/<file>.wav inside a zip renamed .gspeak.
Extensions added here are documented in README.md ("Manifest v2 fields").
"""
from __future__ import annotations

import hashlib
import io
import json
import math
import os
import re
import zipfile
from dataclasses import dataclass, field
from typing import Optional

import numpy as np
import soundfile as sf
from scipy import signal

SR = 44100
# Licence on every shipped kit (assets/licences); keep in step with
# kGuitarSpeechContentLicence in src/app/PackStore.h.
GUITAR_SPEECH_CONTENT_LICENCE = "guitar-speech-content-1"
GUITAR_LO = 40   # E2, open low E
GUITAR_HI = 86   # D6, 22nd fret high E
NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
FLAT_TO_SHARP = {"Db": "C#", "Eb": "D#", "Gb": "F#", "Ab": "G#", "Bb": "A#"}


# --------------------------------------------------------------------- notes
def midi_to_name(m: int) -> str:
    """Scientific pitch, middle C (60) = C4."""
    return f"{NOTE_NAMES[m % 12]}{m // 12 - 1}"


def midi_to_file_name(m: int) -> str:
    """D22.7: sharps are 's' (safe in file names and URLs)."""
    return midi_to_name(m).replace("#", "s")


def name_to_midi(n: str) -> int:
    m = re.fullmatch(r"([A-Ga-g])([#sb]?)(-?\d)", n)
    if not m:
        raise ValueError(n)
    letter, acc, octv = m.group(1).upper(), m.group(2), int(m.group(3))
    name = letter + {"s": "#", "#": "#", "b": "b", "": ""}[acc]
    name = FLAT_TO_SHARP.get(name, name)
    if name == "Cb":
        return (octv + 1) * 12 - 1
    if name == "E#":
        name = "F"
    if name == "B#":
        return (octv + 2) * 12
    return (octv + 1) * 12 + NOTE_NAMES.index(name)


NOTE_TOKEN = re.compile(r"(?:^|[_\-\s])([A-G](?:#|s|b)?-?\d)(?=$|[_\-\s.])")


def note_in_filename(fname: str) -> Optional[int]:
    base = os.path.basename(fname)
    for tok in NOTE_TOKEN.findall(base):
        try:
            return name_to_midi(tok)
        except ValueError:
            continue
    return None


def hz(m: float) -> float:
    return 440.0 * 2 ** ((m - 69) / 12)


# --------------------------------------------------------------------- audio
def load(path: str, sr: int = SR) -> np.ndarray:
    x, fs = sf.read(path, always_2d=True, dtype="float64")
    x = x.mean(axis=1)
    if fs != sr:
        g = math.gcd(fs, sr)
        x = signal.resample_poly(x, sr // g, fs // g)
    return x


def resample_ratio(x: np.ndarray, ratio: float) -> np.ndarray:
    """Varispeed: ratio>1 raises pitch (shorter)."""
    if abs(ratio - 1) < 1e-6:
        return x.copy()
    n = int(len(x) / ratio)
    t = np.arange(n) * ratio
    return np.interp(t, np.arange(len(x)), x)


def pitch_shift_varispeed(x: np.ndarray, semis: float) -> np.ndarray:
    return resample_ratio(x, 2 ** (semis / 12))


def db(x: float) -> float:
    return 20 * math.log10(max(x, 1e-12))


def undb(d: float) -> float:
    return 10 ** (d / 20)


def envelope(x: np.ndarray, win: int = 512) -> np.ndarray:
    k = np.ones(win) / win
    return np.sqrt(np.convolve(x * x, k, mode="same"))


def trim(x: np.ndarray, start_db: float = -45, end_db: float = -60, preroll_ms: float = 1.5,
         max_s: Optional[float] = None, fade_ms: float = 30, sr: int = SR) -> np.ndarray:
    """Trim leading silence (relative to peak) and the tail; fade the end."""
    if len(x) == 0:
        return x
    pk = np.max(np.abs(x)) + 1e-12
    a = np.abs(x) / pk
    on = np.argmax(a > undb(start_db))
    on = max(0, on - int(preroll_ms * sr / 1000))
    x = x[on:]
    env = envelope(x, 256) / pk
    above = np.nonzero(env > undb(end_db))[0]
    end = (above[-1] + 1) if len(above) else len(x)
    x = x[:end]
    if max_s is not None and len(x) > max_s * sr:
        x = x[: int(max_s * sr)]
        fade_ms = max(fade_ms, min(400, 0.15 * max_s * 1000))
    f = min(len(x), int(fade_ms * sr / 1000))
    if f > 1:
        x = x.copy()
        x[-f:] *= np.cos(np.linspace(0, np.pi / 2, f)) ** 2
    if preroll_ms > 0:
        p = min(len(x), int(preroll_ms * sr / 1000))
        if p > 1:
            x[:p] *= np.linspace(0, 1, p)
    return x


def fade_in(x: np.ndarray, ms: float, sr: int = SR) -> np.ndarray:
    n = min(len(x), int(ms * sr / 1000))
    if n > 1:
        x = x.copy()
        x[:n] *= np.sin(np.linspace(0, np.pi / 2, n)) ** 2
    return x


def rms_window(x: np.ndarray, start_s: float = 0.0, dur_s: float = 0.4, sr: int = SR) -> float:
    s = int(start_s * sr)
    seg = x[s: s + int(dur_s * sr)]
    if len(seg) == 0:
        seg = x
    return float(np.sqrt(np.mean(seg ** 2)) + 1e-12)


def biquad(kind: str, f0: float, q: float = 0.707, gain_db: float = 0.0, sr: int = SR):
    """RBJ cookbook biquad coefficients (b, a)."""
    A = 10 ** (gain_db / 40)
    w0 = 2 * math.pi * f0 / sr
    cw, sw = math.cos(w0), math.sin(w0)
    alpha = sw / (2 * q)
    if kind == "lp":
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]; a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "hp":
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]; a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "bp":
        b = [alpha, 0, -alpha]; a = [1 + alpha, -2 * cw, 1 - alpha]
    elif kind == "peak":
        b = [1 + alpha * A, -2 * cw, 1 - alpha * A]; a = [1 + alpha / A, -2 * cw, 1 - alpha / A]
    elif kind == "highshelf":
        sq = 2 * math.sqrt(A) * alpha
        b = [A * ((A + 1) + (A - 1) * cw + sq), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sq)]
        a = [(A + 1) - (A - 1) * cw + sq, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sq]
    elif kind == "lowshelf":
        sq = 2 * math.sqrt(A) * alpha
        b = [A * ((A + 1) - (A - 1) * cw + sq), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - sq)]
        a = [(A + 1) + (A - 1) * cw + sq, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - sq]
    else:
        raise ValueError(kind)
    return np.array(b) / a[0], np.array(a) / a[0]


def filt(x: np.ndarray, kind: str, f0: float, q: float = 0.707, gain_db: float = 0.0, sr: int = SR):
    f0 = min(f0, sr * 0.45)
    b, a = biquad(kind, f0, q, gain_db, sr)
    return signal.lfilter(b, a, x)


def softclip(x: np.ndarray, drive: float = 1.0) -> np.ndarray:
    return np.tanh(x * drive) / math.tanh(drive)


from numba import njit


@njit(cache=True)
def _env_follow(lvl, a_a, a_r):
    env = np.empty_like(lvl)
    e = 0.0
    for i in range(len(lvl)):
        v = lvl[i]
        c = a_a if v > e else a_r
        e = c * e + (1 - c) * v
        env[i] = e
    return env


def compress(x: np.ndarray, thresh_db: float = -18, ratio: float = 4, attack_ms: float = 3,
             release_ms: float = 80, makeup_db: float = 0, sr: int = SR) -> np.ndarray:
    """Simple feed-forward peak compressor (vectorised-ish)."""
    env = _env_follow(np.abs(x).astype(np.float64), math.exp(-1 / (attack_ms * sr / 1000)),
                      math.exp(-1 / (release_ms * sr / 1000)))
    env_db = 20 * np.log10(env + 1e-9)
    over = np.maximum(0, env_db - thresh_db)
    gain_db = -over * (1 - 1 / ratio) + makeup_db
    return x * 10 ** (gain_db / 20)


def detect_pitch(x: np.ndarray, sr: int = SR, fmin: float = 25, fmax: float = 4200) -> Optional[float]:
    """Median YIN-ish pitch over the steady part of a note; returns MIDI float."""
    x = x / (np.max(np.abs(x)) + 1e-12)
    start = int(0.08 * sr)
    seg_len = 4096 if fmin >= 50 else 8192
    ests = []
    for s in range(start, min(len(x) - seg_len, start + int(0.8 * sr)), seg_len // 2):
        f = x[s: s + seg_len]
        if np.sqrt(np.mean(f * f)) < 0.01:
            continue
        tau_max = int(sr / fmin)
        tau_min = int(sr / fmax)
        if tau_max >= seg_len // 2:
            tau_max = seg_len // 2 - 1
        w = seg_len // 2
        # difference function via FFT autocorrelation
        d = np.zeros(tau_max + 1)
        x0 = f[:w]
        for tau in range(1, tau_max + 1):
            diff = x0 - f[tau: tau + w]
            d[tau] = np.dot(diff, diff)
        cmnd = np.ones_like(d)
        cs = np.cumsum(d[1:])
        cmnd[1:] = d[1:] * np.arange(1, len(d)) / (cs + 1e-12)
        cand = np.nonzero(cmnd[tau_min:] < 0.15)[0]
        if len(cand) == 0:
            tau = tau_min + int(np.argmin(cmnd[tau_min:]))
            if cmnd[tau] > 0.4:
                continue
        else:
            tau = tau_min + cand[0]
            while tau + 1 < len(cmnd) and cmnd[tau + 1] < cmnd[tau]:
                tau += 1
        if 1 <= tau < len(cmnd) - 1:
            a, b, c = cmnd[tau - 1], cmnd[tau], cmnd[tau + 1]
            den = a - 2 * b + c
            tau = tau + (0.5 * (a - c) / den if abs(den) > 1e-12 else 0)
        ests.append(69 + 12 * math.log2(sr / tau / 440))
        if len(ests) >= 6:
            break
    if not ests:
        return None
    return float(np.median(ests))


# --------------------------------------------------------------------- loops
def make_loop(x: np.ndarray, start_frac: float = 0.35, end_frac: float = 0.85,
              xfade_ms: float = 120, sr: int = SR, period_hint: Optional[float] = None):
    """Find a seamless sustain loop and crossfade it in place.

    Returns (audio, loop_start, loop_end) where playback may jump from
    loop_end back to loop_start. Audio after loop_end is the natural release.
    """
    n = len(x)
    ls0, le0 = int(n * start_frac), int(n * end_frac)
    if le0 - ls0 < int(0.25 * sr):
        return x, None, None
    xf = int(xfade_ms * sr / 1000)
    xf = min(xf, (le0 - ls0) // 3)
    # Pick end at a rising zero crossing near le0; then search start candidates
    # near ls0 whose neighbourhood best matches the end neighbourhood.
    def zc_near(i, span):
        lo, hi = max(1, i - span), min(n - 1, i + span)
        seg = x[lo:hi]
        z = np.nonzero((seg[:-1] <= 0) & (seg[1:] > 0))[0]
        if len(z) == 0:
            return i
        return lo + z[np.argmin(np.abs(lo + z - i))]
    le = zc_near(le0, 2000)
    win = min(2048, xf)
    ref = x[le - win: le]
    best, best_i = 1e18, ls0
    span = int(0.15 * sr)
    lo, hi = max(xf + win, ls0 - span), min(le - int(0.2 * sr), ls0 + span)
    for i in range(lo, hi):
        if not (x[i - 1] <= 0 < x[i]):
            continue
        c = x[i - win: i]
        d = np.sum((c - ref) ** 2)
        if d < best:
            best, best_i = d, i
    ls = best_i
    # crossfade: the last xf samples before le blend into the xf samples before ls
    y = x.copy()
    t = np.linspace(0, 1, xf)
    g_out, g_in = np.cos(t * np.pi / 2), np.sin(t * np.pi / 2)
    y[le - xf: le] = x[le - xf: le] * g_out + x[ls - xf: ls] * g_in
    return y, int(ls), int(le)


# --------------------------------------------------------------------- kits
def stable_id(slug: str) -> str:
    """D21.27: gs_ + 16 alphanumerics, deterministic so rebuilds keep the ID."""
    alphabet = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
    h = int.from_bytes(hashlib.sha256(("guitar-speak-kit:" + slug).encode()).digest(), "big")
    out = []
    for _ in range(16):
        h, r = divmod(h, 62)
        out.append(alphabet[r])
    return "gs_" + "".join(out)


@dataclass
class Sound:
    name: str
    audio: np.ndarray
    note: int                 # guitar note this sound sits on (MIDI)
    lo: int
    hi: int
    root: int                 # pitch of the recording (MIDI)
    follow_pitch: bool = True
    gain: float = 1.0
    source: str = ""
    file_stem: Optional[str] = None
    gm: Optional[int] = None  # GM percussion key (drum kits)
    loop: Optional[tuple] = None
    sr: int = SR
    extra: dict = field(default_factory=dict)


@dataclass
class Kit:
    slug: str
    name: str
    kit_type: str             # "drums" | "melodic"
    category: str
    description: str
    licence: str
    source_url: str
    author: str = "Guitar Speech"
    credits: str = ""
    unmapped: int = 1         # 0 guitar, 1 nearest pitched, 2 nearest as is, 3 silent
    gm_program: Optional[int] = None
    gs_drum_kit: Optional[int] = None
    transpose: int = 0
    play: dict = field(default_factory=dict)
    tags: list = field(default_factory=list)
    sounds: list = field(default_factory=list)
    budget_mb: float = 3.0
    version: int = 1


def wav_bytes(x: np.ndarray, sr: int) -> bytes:
    pk = np.max(np.abs(x)) if len(x) else 0
    if pk > 0.999:
        x = x * (0.999 / pk)
    buf = io.BytesIO()
    sf.write(buf, x.astype(np.float32), sr, format="WAV", subtype="PCM_16")
    return buf.getvalue()


def write_kit(kit: Kit, out_dir: str) -> dict:
    os.makedirs(out_dir, exist_ok=True)
    used = {}
    entries = []
    files = {}
    shared = {}
    for s in kit.sounds:
        if id(s.audio) in shared:
            fname = shared[id(s.audio)]
            e = {"name": s.name, "note": int(s.note), "lo": int(s.lo), "hi": int(s.hi), "root": int(s.root),
                 "followPitch": bool(s.follow_pitch), "gain": 1.0, "source": s.source, "file": fname}
            if s.loop and s.loop[0] is not None:
                e["loopStart"], e["loopEnd"] = int(s.loop[0]), int(s.loop[1])
            e.update(s.extra)
            entries.append(e)
            continue
        stem = s.file_stem or (midi_to_file_name(s.root) if s.follow_pitch else re.sub(r"[^A-Za-z0-9]+", "-", s.name).strip("-").lower())
        base = stem
        k = 2
        while base in used:
            base = f"{stem}-{k}"; k += 1
        used[base] = True
        fname = f"sounds/{base}.wav"
        shared[id(s.audio)] = fname
        files[fname] = wav_bytes(s.audio * s.gain, s.sr)
        e = {
            "name": s.name,
            "note": int(s.note), "lo": int(s.lo), "hi": int(s.hi), "root": int(s.root),
            "followPitch": bool(s.follow_pitch),
            "gain": 1.0,
            "source": s.source,
            "file": fname,
        }
        if s.gm is not None:
            e["gm"] = int(s.gm)
        if s.loop and s.loop[0] is not None:
            e["loopStart"], e["loopEnd"] = int(s.loop[0]), int(s.loop[1])
        e.update(s.extra)
        entries.append(e)
    # The app's real schema (PackStore::toVar): {"kind":"pack","pack":{...}}.
    # transpose and octave-fold shift are folded into root, because the app's
    # player plays rate = 2^((note - root)/12); the recording's real pitch is
    # kept as "recordedRoot". Extra fields are ignored by today's app.
    for e in entries:
        real = e["root"]
        app_root = real - kit.transpose - e.get("shift", 0) if e["followPitch"] else e["root"]
        e["recordedRoot"] = real
        e["root"] = int(app_root)
        e["note"] = midi_to_name(int(app_root))
        e.pop("shift", None)
    play = kit.play or {}
    # `licence` is the right granted for the shipped kit. Keep the incoming
    # source right separately so attribution/provenance is not rewritten.
    source_licence = kit.licence
    inner = {
        "id": stable_id(kit.slug),
        "name": kit.name,
        "mode": "kit",
        "mix": 1.0,
        "sensitivityDb": -32.0,
        "author": kit.author,
        "licence": GUITAR_SPEECH_CONTENT_LICENCE,
        "sourceLicence": "CC0" if source_licence == "CC0-1.0" else source_licence,
        "version": kit.version,
        "sounds": entries,
        "unmapped": kit.unmapped,
        "tone": play.get("tone", 1.0),
        "wah": 0.0,
        "glide": bool(play.get("glide", False)),
        "glideMs": play.get("glideMs", 12.0),
        "legato": bool(play.get("legato", False)),
        "followLevel": bool(play.get("followLevel", False)),
        "letRing": bool(play.get("letRing", False)),
        "sourceUrl": kit.source_url,
        # extensions (kit format v2 notes, ignored by older builds)
        "formatVersion": 2,
        "kitType": kit.kit_type,
        "category": kit.category,
        "description": kit.description,
        "credits": kit.credits,
        "tags": kit.tags,
        "transpose": kit.transpose,
        "play": play,
    }
    if kit.gm_program is not None:
        inner["gmProgram"] = kit.gm_program
    if kit.gs_drum_kit is not None:
        inner["gsDrumKit"] = kit.gs_drum_kit
    if kit.kit_type == "drums":
        inner["drumMap"] = "gm1"
        inner["layout"] = "guitar-drums-v1"
    manifest = {"version": 1, "kind": "pack", "savedBy": "guitar-speak kitbuilder/2", "pack": inner}
    path = os.path.join(out_dir, kit.name.replace("/", "-") + ".gspeak")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.writestr("manifest.json", json.dumps(manifest, indent=2))
        for f, b in files.items():
            z.writestr(f, b)
    size = os.path.getsize(path)
    return {"name": kit.name, "slug": kit.slug, "path": path, "bytes": size, "sounds": len(entries),
            "budget_mb": kit.budget_mb, "kitType": kit.kit_type, "category": kit.category,
            "licence": kit.licence, "gmProgram": kit.gm_program, "gsDrumKit": kit.gs_drum_kit}
