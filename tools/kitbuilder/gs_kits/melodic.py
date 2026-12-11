"""Melodic kits: synthesized instruments (ours) and CC0 sampled instruments.

Every melodic kit:
  * covers the whole guitar (E2..D6) after its `transpose`;
  * tags `gmProgram` (GM Level 1, 1-based) so an imported MIDI channel can pick it;
  * has sustain loops (loopStart/loopEnd) on sustained sounds, for the planned
    "instrument behaviour" (hold while the string rings).
"""
from __future__ import annotations

import collections
import os
import re
import subprocess

import numpy as np

from . import synth as S
from .common import (GUITAR_HI, GUITAR_LO, SR, Kit, Sound, detect_pitch, fade_in, filt, load,
                     make_loop, midi_to_name, note_in_filename, pitch_shift_varispeed, rms_window,
                     trim, undb)

from .paths import HERE, SRC, TMP
REPOS = {"VCSL": ("sgossner/VCSL", "VCSL (CC0)"), "VSCO": ("sgossner/VSCO-2-CE", "VSCO 2 CE (CC0)")}
REPO_DIR = {"VCSL": f"{SRC}/VCSL", "VSCO": f"{SRC}/VSCO-2-CE"}

# App settings follow the built-in kits' conventions: sampled instruments keep
# glide/followLevel off (Harmonica, Trombone); one expressive voice gets glide +
# followLevel + legato (Theremin, Slide Whistle); decaying sounds let ring
# (Kalimba, Music Box). "sustain"/"attackMs" are for the planned loop support.
SUSTAIN_PLAY = {"followPitch": "start", "sustain": "hold", "attackMs": 25}
DECAY_PLAY = {"followPitch": "start", "sustain": "natural", "attackMs": 0, "letRing": True}


# ===================================================================== synth kits
def roots_for(lo, hi, step):
    r = list(range(lo, hi + 1, step))
    if r[-1] < hi - step // 2:
        r.append(hi)
    return r


def zones(roots, lo, hi):
    """Contiguous key zones: each root covers notes nearest to it."""
    out = []
    for i, r in enumerate(roots):
        z_lo = lo if i == 0 else (roots[i - 1] + r) // 2 + 1
        z_hi = hi if i == len(roots) - 1 else (r + roots[i + 1]) // 2
        out.append((z_lo, z_hi))
    return out


def finish_melodic(kit, items, sustained, level_window=(0.05, 0.45), loudness_match=True,
                   stretch_dn=4, stretch_up=5):
    """items: list of (root_midi, audio) in sounding pitch.

    Normalises level, removes DC, makes sustain loops, and maps every guitar
    note E2..D6 to a sample. Notes beyond the instrument's natural range
    (lowest root - stretch_dn .. highest root + stretch_up) are folded by
    octaves into it (sound entry gets "shift": +/-12k), the way a player
    would move to another octave, instead of stretching a sample too far.
    """
    items = sorted(items, key=lambda it: it[0])
    roots = [r for r, _ in items]
    nat_lo, nat_hi = roots[0] - stretch_dn, roots[-1] + stretch_up
    if nat_hi - nat_lo < 12:
        nat_hi = nat_lo + 12
    zs = zones(roots, nat_lo, nat_hi)
    levels = [rms_window(x, *level_window) for _, x in items]
    ref = np.median(levels)
    prepared = []
    for (root, x), lvl in zip(items, levels):
        x = filt(x, "hp", 18)                       # DC / sub-sonic block
        if loudness_match:
            x = x * min(4.0, ref / lvl)
        loop = None
        if sustained and len(x) > 1.0 * SR:
            x, ls, le = make_loop(x)
            loop = (ls, le) if ls is not None else None
        prepared.append((root, x, loop))
    # Kit level: loudness first (median RMS of the note bodies -> -17 dBFS),
    # capped so no sample peaks above -1 dBFS. Keeps kits equally loud.
    pk = max(np.max(np.abs(x)) for _, x, _ in prepared)
    body = np.median([rms_window(x, *level_window) for _, x, _ in prepared])
    g = min(undb(-17) / body, 0.89 / pk)
    prepared = [(r, x * g, lp) for r, x, lp in prepared]
    # guitar note -> (zone index, octave shift)
    runs = []
    for g in range(GUITAR_LO, GUITAR_HI + 1):
        snd, shift = g + kit.transpose, 0
        while snd < nat_lo:
            snd += 12; shift += 12
        while snd > nat_hi:
            snd -= 12; shift -= 12
        idx = next(i for i, (a, b) in enumerate(zs) if a <= snd <= b)
        if runs and runs[-1][0] == idx and runs[-1][1] == shift:
            runs[-1][3] = g
        else:
            runs.append([idx, shift, g, g])
    folded = False
    for idx, shift, g_lo, g_hi in runs:
        root, x, loop = prepared[idx]
        note = min(max(root - kit.transpose - shift, g_lo), g_hi)
        extra = {}
        if shift:
            extra["shift"] = shift
            folded = True
        kit.sounds.append(Sound(name=midi_to_name(root) + (f" ({shift:+d})" if shift else ""), audio=x,
                                note=int(note), lo=int(g_lo), hi=int(g_hi), root=int(root), follow_pitch=True,
                                source=kit.credits or "synthesized", loop=loop, extra=extra,
                                file_stem=None))
    if folded:
        kit.play = dict(kit.play, fold="octave", naturalRange=[int(nat_lo), int(nat_hi)])
    return kit


def synth_kit(slug, name, fn, dur, sustained, gm, category, description, tags, step=6, transpose=0,
              budget=2.0, kwargs=None, play=None):
    kit = Kit(slug=slug, name=name, kit_type="melodic", category=category, description=description,
              licence="CC0-1.0", source_url="", unmapped=1, gm_program=gm, transpose=transpose,
              play=play or (SUSTAIN_PLAY if sustained else DECAY_PLAY), tags=tags, budget_mb=budget,
              credits="Synthesized by Guitar Speech")
    lo, hi = GUITAR_LO + transpose, GUITAR_HI + transpose
    items = []
    for r in roots_for(lo + 2, hi - 2, step):
        x = fn(r, dur, **(kwargs or {}))
        x = trim(x, start_db=-60, end_db=-62, preroll_ms=0, fade_ms=40)
        items.append((r, x))
    return finish_melodic(kit, items, sustained)


ORGAN_DESC = "Tonewheel organ synthesized from 9 drawbars with key click and a rotary speaker."


def organ_kits():
    return [
        lambda: synth_kit("organ-ballpark", "Ballpark Organ", S.organ_tone, 2.2, True, 17, "Organ",
                          "The stadium sound: bright, nearly full drawbars and a fast rotary speaker. "
                          "Play \"Charge!\" on the B and high E strings. " + ORGAN_DESC,
                          ["organ", "ballpark", "stadium", "fun"],
                          kwargs=dict(bars=(6, 8, 8, 8, 6, 8, 6, 6, 8), leslie="fast", click=0.3)),
        lambda: synth_kit("organ-rock", "Rock Organ", S.organ_tone, 2.2, True, 19, "Organ",
                          "Driven B3-style rock organ (888000000 + overdrive) through a fast rotary. " + ORGAN_DESC,
                          ["organ", "rock", "hammond"],
                          kwargs=dict(bars=(8, 8, 8, 0, 0, 0, 0, 0, 0), leslie="fast", drive=0.6, click=0.35)),
        lambda: synth_kit("organ-jazz", "Jazz Organ", S.organ_tone, 2.2, True, 18, "Organ",
                          "Soft 888000000 with 3rd-harmonic percussion and a slow rotary. " + ORGAN_DESC,
                          ["organ", "jazz", "hammond"],
                          kwargs=dict(bars=(8, 8, 8, 0, 0, 0, 0, 0, 0), perc=(3, 0.3), leslie="slow", click=0.2)),
        lambda: synth_kit("organ-gospel", "Gospel Organ", S.organ_tone, 2.2, True, 17, "Organ",
                          "Full drawbars (888888888) with 2nd-harmonic percussion, fast rotary. " + ORGAN_DESC,
                          ["organ", "gospel", "church"],
                          kwargs=dict(bars=(8, 8, 8, 8, 8, 8, 8, 8, 8), perc=(2, 0.4), leslie="fast", drive=0.2)),
        lambda: synth_kit("organ-church", "Church Organ", S.with_reverb(S.church_organ), 2.6, True, 20, "Organ",
                          "Pipe organ principal chorus (8', 4', 2' and mixture) with a breathy attack, "
                          "in a stone-church reverb.", ["organ", "church", "pipe", "wedding"], budget=2.0),
        lambda: synth_kit("organ-combo", "60s Combo Organ", S.organ_tone, 2.0, True, 17, "Organ",
                          "Thin, reedy 60s combo organ without a rotary speaker (garage rock, surf).",
                          ["organ", "60s", "combo", "garage"],
                          kwargs=dict(bars=(0, 0, 8, 6, 0, 6, 0, 4, 6), leslie=None, drive=0.35, click=0.05)),
    ]


def synth_kits():
    K = []
    K += organ_kits()
    K += [
        lambda: synth_kit("synth-saw-lead", "Saw Lead", S.saw_lead, 2.0, True, 82, "Synth / Lead",
                          "Classic two-oscillator sawtooth lead with a resonant filter sweep.", ["synth", "lead", "80s"]),
        lambda: synth_kit("synth-square-lead", "Square Lead", S.square_lead, 2.0, True, 81, "Synth / Lead",
                          "Hollow square-wave lead with delayed vibrato.", ["synth", "lead"]),
        lambda: synth_kit("synth-supersaw", "Supersaw", S.supersaw, 2.4, True, 91, "Synth / Pad",
                          "Seven detuned saws: trance stabs, EDM chords, huge pads.", ["synth", "supersaw", "edm", "trance"]),
        lambda: synth_kit("synth-warm-pad", "Warm Pad", S.warm_pad, 2.6, True, 90, "Synth / Pad",
                          "Slow-attack analog pad with a gently moving filter.", ["synth", "pad", "ambient"]),
        lambda: synth_kit("synth-bass", "Synth Bass", S.synth_bass, 1.6, True, 39, "Synth / Bass",
                          "Saw + sub-octave square bass with a plucky filter. Plays an octave below your guitar.",
                          ["synth", "bass"], transpose=-12),
        lambda: synth_kit("synth-808-bass", "808 Bass", S.bass_808, 3.0, False, 39, "Synth / Bass",
                          "Long, booming 808 sub bass for hip-hop and trap. Plays an octave below your guitar.",
                          ["808", "bass", "trap", "hip-hop"], transpose=-12, budget=2.5),
        lambda: synth_kit("synth-acid", "Acid Bass", S.acid_303, 1.2, True, 40, "Synth / Bass",
                          "Squelchy TB-303-style resonant saw. Try it with the Wah slider.", ["acid", "303", "bass"],
                          transpose=-12),
        lambda: synth_kit("synth-reese", "Reese Bass", S.reese, 2.0, True, 40, "Synth / Bass",
                          "Two detuned saws phasing against each other: drum & bass, dubstep.", ["reese", "bass", "dnb"],
                          transpose=-12),
        lambda: synth_kit("synth-fm-epiano", "FM Electric Piano", S.fm_epiano, 3.0, False, 6, "Keys",
                          "Bell-like 80s FM electric piano (the DX7 'E.Piano 1' sound family).",
                          ["electric piano", "fm", "80s", "ballad"], step=5, budget=2.6),
        lambda: synth_kit("synth-brass", "Synth Brass", S.brass_synth, 2.0, True, 63, "Synth / Brass",
                          "Fat analog brass with a swelling filter (\"Jump\"-style stabs).", ["synth", "brass", "80s"]),
        lambda: synth_kit("synth-hoover", "Hoover", S.hoover, 2.0, True, None, "Synth / Lead",
                          "The rave 'hoover': detuned pulse-width-modulated stack that dives into each note.",
                          ["rave", "hoover", "90s"]),
        lambda: synth_kit("synth-pluck", "Synth Pluck", S.pluck, 1.6, False, None, "Synth / Lead",
                          "Short bright pluck for arpeggios and trance riffs.", ["synth", "pluck", "trance"]),
        lambda: synth_kit("theremin", "Sine Theremin", S.theremin, 2.4, True, None, "Sci-Fi",
                          "Eerie sine-wave theremin with slow attack and wide vibrato. Bends and slides sound great.",
                          ["theremin", "sci-fi", "horror"], transpose=12,
                          play=dict(SUSTAIN_PLAY, followPitch="continuous", glide=True, followLevel=True, glideMs=70.0, legato=True)),
        lambda: synth_kit("sitar", "Sitar", S.sitar, 3.0, False, 105, "World",
                          "Buzzing plucked sitar with sympathetic-string shimmer (physical model).",
                          ["sitar", "india", "psychedelic"], step=5, budget=2.6),
        lambda: synth_kit("steel-drum", "Steel Drum", S.steel_drum, 2.0, False, 115, "World",
                          "Caribbean steel pan: tuned harmonic partials and a soft ping.", ["steel drum", "calypso", "island"],
                          transpose=12),
        lambda: synth_kit("music-box", "Soft Music Box", S.music_box, 2.6, False, 11, "Bells",
                          "Gentle music box: soft strike, quiet upper partials, one octave up (not two). "
                          "Replaces the piercing version.", ["music box", "lullaby", "bells"], transpose=12),
        lambda: synth_kit("chip-lead", "8-bit Lead", S.chip_lead, 1.6, True, 81, "8-bit",
                          "Game-console 25% pulse lead with delayed vibrato and 4-bit volume steps.",
                          ["8-bit", "chiptune", "game"], step=6, budget=1.0),
        lambda: synth_kit("chip-square", "8-bit Square", S.chip_lead, 1.6, True, 81, "8-bit",
                          "Game-console 50% square lead.", ["8-bit", "chiptune", "game"], kwargs={"duty": 0.5}, budget=1.0),
        lambda: synth_kit("chip-bass", "8-bit Bass", S.chip_bass, 1.2, True, 39, "8-bit",
                          "4-bit triangle bass from the console's bass channel. Plays an octave below your guitar.",
                          ["8-bit", "chiptune", "bass"], transpose=-12, budget=1.0),
    ]
    K.append(arcade_kit)
    return K


def game_over_jingle():
    """Original 'game over' jingle (our own melody): slow descending pulse
    phrase ending on a low triangle thud."""
    seq = [(76, 0.18), (72, 0.18), (67, 0.18), (64, 0.36), (65, 0.14), (63, 0.14), (62, 0.5)]
    parts = []
    for m, d in seq:
        parts.append(S.chip_pulse(np.full(int(d * SR), S.hz(m)), 0.5) * S.quantize_vol(S.exp_env(d, d * 3)) * 0.5)
    tail = S.chip_triangle(np.full(int(0.6 * SR), S.hz(38))) * S.quantize_vol(S.exp_env(0.6, 0.6)) * 0.7
    return np.concatenate(parts + [tail])


def arcade_sfx():
    def sweep(f0, f1, dur, duty=0.5, curve=1.0):
        t = S.t_axis(dur)
        f = f0 * (f1 / f0) ** ((t / dur) ** curve)
        return S.chip_pulse(f, duty) * S.quantize_vol(S.exp_env(dur, dur * 1.2)) * 0.5
    coin = np.concatenate([S.chip_pulse(np.full(int(0.07 * SR), S.hz(83)), 0.5),
                           S.chip_pulse(np.full(int(0.35 * SR), S.hz(88)), 0.5) * S.quantize_vol(S.exp_env(0.35, 0.4))]) * 0.45
    jump = sweep(S.hz(55), S.hz(79), 0.22, 0.25, 0.6)
    power = np.concatenate([S.chip_pulse(np.full(int(0.05 * SR), S.hz(m)), 0.25) * 0.45 for m in
                            [60, 64, 67, 72, 76, 79, 84, 88] * 2])
    oneup = np.concatenate([S.chip_pulse(np.full(int(0.09 * SR), S.hz(m)), 0.5) * 0.45 for m in [76, 79, 88, 84, 86, 91]])
    hit = S.chip_noise(0.4, 6) * S.quantize_vol(S.exp_env(0.4, 0.35)) * 0.6
    laser = sweep(S.hz(96), S.hz(60), 0.25, 0.125, 0.5)
    fall = sweep(S.hz(84), S.hz(40), 0.9, 0.5, 1.0)
    return [("Game Over", game_over_jingle()), ("Coin", coin), ("Jump", jump), ("Power Up", power),
            ("1-Up", oneup), ("Hit", hit), ("Laser", laser), ("Fall", fall)]


def arcade_kit():
    """8-bit Arcade: sound effects on the first frets of the low E string
    (E2..B2), the 25% pulse lead on everything above."""
    kit = Kit(slug="chip-arcade", name="8-bit Arcade Jingles", kit_type="melodic", category="8-bit",
              description="Game sound effects on the low E string (E2 Game Over, F2 Coin, F#2 Jump, G2 Power Up, "
                          "G#2 1-Up, A2 Hit, A#2 Laser, B2 Fall) and the 8-bit lead from C3 up. "
                          "All synthesized; the Game Over jingle is an original melody.",
              licence="CC0-1.0", source_url="", unmapped=1, gm_program=81, play=SUSTAIN_PLAY,
              tags=["8-bit", "arcade", "sfx", "game", "fun"], budget_mb=1.0, credits="Synthesized by Guitar Speech")
    for i, (nm, x) in enumerate(arcade_sfx()):
        n = GUITAR_LO + i
        x = trim(filt(x, "hp", 18), start_db=-60, end_db=-62, preroll_ms=0, fade_ms=20)
        kit.sounds.append(Sound(name=nm, audio=x / (np.max(np.abs(x)) + 1e-9) * 0.8, note=n, lo=n, hi=n, root=n,
                                follow_pitch=False, source="synthesized"))
    lead_lo = GUITAR_LO + 8
    for r, (z_lo, z_hi) in zip(roots_for(lead_lo + 2, GUITAR_HI - 2, 6),
                               zones(roots_for(lead_lo + 2, GUITAR_HI - 2, 6), lead_lo, GUITAR_HI)):
        x = trim(filt(S.chip_lead(r, 1.6), "hp", 18), start_db=-60, end_db=-62, preroll_ms=0)
        x, ls, le = make_loop(x)
        kit.sounds.append(Sound(name=midi_to_name(r), audio=x / (np.max(np.abs(x)) + 1e-9) * 0.7, note=r, lo=z_lo,
                                hi=z_hi, root=r, follow_pitch=True, source="synthesized", loop=(ls, le)))
    return kit


# ===================================================================== sample kits
_TREE = {}


def tree(repo):
    if repo not in _TREE:
        out = subprocess.run(["git", "-C", REPO_DIR[repo], "ls-tree", "-r", "--name-only", "HEAD"],
                             capture_output=True, text=True, check=True).stdout.split("\n")
        _TREE[repo] = [p for p in out if p.lower().endswith((".wav", ".flac"))]
    return _TREE[repo]


def fetch(repo, paths):
    missing = [p for p in paths if not os.path.exists(os.path.join(REPO_DIR[repo], p))]
    if not missing:
        return
    lst = os.path.join(TMP, "gs_kits_fetch_list.txt")
    open(lst, "w").write("\n".join(missing))
    subprocess.run([os.path.join(HERE, "fetch.sh"), REPO_DIR[repo], lst], check=False)


def pick_files(repo, folder, include=None, exclude=None, prefer=()):
    """One file per note: filter by regex, then prefer files containing tokens in order."""
    by_note = collections.defaultdict(list)
    for p in tree(repo):
        if not p.startswith(folder.rstrip("/") + "/"):
            continue
        b = os.path.basename(p)
        if include and not re.search(include, b):
            continue
        if exclude and re.search(exclude, b):
            continue
        n = note_in_filename(b)
        if n is None:
            continue
        by_note[n].append(p)

    def score(p):
        b = os.path.basename(p)
        for i, tok in enumerate(prefer):
            if re.search(tok, b):
                return i
        return len(prefer)
    return {n: sorted(v, key=lambda p: (score(p), p))[0] for n, v in by_note.items()}


def choose_roots(notes, lo, hi, step):
    """Choose sample notes every ~`step` semitones covering [lo, hi]."""
    notes = sorted(notes)
    chosen = []
    below = [n for n in notes if n <= lo]
    start = below[-1] if below else notes[0]
    chosen.append(start)
    for n in notes:
        if n > chosen[-1] and n - chosen[-1] >= step:
            if n > hi and chosen[-1] >= hi:
                break
            chosen.append(n)
    above = [n for n in notes if n >= hi]
    if chosen[-1] < hi and above and above[0] not in chosen:
        chosen.append(above[0])
    return chosen


def harmonic_octave(x, named, sr=SR):
    """Which octave of `named` (-24..+24) best explains the spectrum: mean magnitude
    of the first 8 harmonics (a sub-octave leaves half its slots empty, an
    octave-up candidate misses the odd harmonics)."""
    n = 1 << 15
    seg = x[int(0.12 * sr): int(0.12 * sr) + n]
    if len(seg) < 4096:
        seg = x[:n]
    seg = seg * np.hanning(len(seg))
    X = np.abs(np.fft.rfft(seg, n))
    f = np.fft.rfftfreq(n, 1 / sr)
    best, best_off = -1, None
    scores = {}
    for off in (-24, -12, 0, 12, 24):
        f0 = 440 * 2 ** ((named + off - 69) / 12)
        if f0 < 25 or f0 * 2 > sr / 2:
            continue
        mags = []
        for h in range(1, 9):
            fh = f0 * h
            if fh > sr * 0.45:
                break
            lo, hi = np.searchsorted(f, fh * 0.985), np.searchsorted(f, fh * 1.015)
            mags.append(X[lo:hi + 1].max() if hi > lo else 0)
        scores[off] = np.mean(mags) if mags else 0
    if not scores:
        return None
    return max(scores, key=scores.get)


def yin_octave(samples):
    votes = []
    for named, x in samples:
        d = detect_pitch(x)
        if d is not None:
            votes.append(round((d - named) / 12) * 12)
    return collections.Counter(votes).most_common(1)[0][0] if votes else 0


def octave_offset(samples, label):
    """Vote the library's octave convention by comparing detected pitch with names."""
    votes = []
    cents = {}
    for named, x in samples:
        d = harmonic_octave(x, named)
        if d is None:
            continue
        off = d
        votes.append(off)
        cents[named] = (d - named - off) * 100
    off = collections.Counter(votes).most_common(1)[0][0] if votes else 0
    return off, cents, len(votes)


def sample_kit(slug, name, repo, sources, gm, category, description, tags, transpose=0, sustained=False,
               step=4, max_s=3.0, start_db=-40, budget=3.0, attack_fade_ms=0, tune=True, octave=None,
               extra_proc=None, note_override=None):
    """sources: list of (folder, include, exclude, prefer[, note_lo, note_hi]) merged by note range."""
    lo, hi = GUITAR_LO + transpose, GUITAR_HI + transpose
    real = {}
    offs = []
    for src in sources:
        folder, inc, exc, pref = src[:4]
        n_lo, n_hi = (src[4], src[5]) if len(src) > 4 else (-999, 999)
        files = pick_files(repo, folder, inc, exc, pref)
        if not files:
            raise RuntimeError(f"{name}: no files in {folder}")
        # Each folder may name octaves differently: hear a few probes first.
        names = sorted(files)
        probes = sorted({names[len(names) // 4], names[len(names) // 2], names[3 * len(names) // 4]})
        fetch(repo, [files[n] for n in probes])
        o = octave[len(offs)] if isinstance(octave, list) else octave
        if o is None or o == "yin":
            off = yin_octave([(n, load(os.path.join(REPO_DIR[repo], files[n]))) for n in probes])
        else:
            off = o
        offs.append(off)
        for n, p in files.items():
            if n_lo <= n + off <= n_hi:   # ranges are in sounding pitch
                real.setdefault(n + off, p)
    off = offs if len(offs) > 1 else offs[0]
    roots = choose_roots(list(real), lo, hi, step)
    fetch(repo, [real[r] for r in roots])
    items = []
    tuned = {}
    for r in roots:
        x = load(os.path.join(REPO_DIR[repo], real[r]))
        if extra_proc:
            x = extra_proc(x)
        x = trim(x, start_db=start_db, end_db=-60, preroll_ms=2, max_s=max_s, fade_ms=60)
        if attack_fade_ms:
            x = fade_in(x, attack_fade_ms)
        if tune:
            d = detect_pitch(x)
            if d is not None and abs(d - r) < 0.6:
                c = (d - r) * 100
                tuned[r] = round(c, 1)
                if abs(c) > 6:
                    x = pitch_shift_varispeed(x, -(d - r))
        items.append((r, x))
    credit = REPOS[repo][1]
    kit = Kit(slug=slug, name=name, kit_type="melodic", category=category, description=description,
              licence="CC0-1.0", source_url=f"https://github.com/{REPOS[repo][0]}", unmapped=1, gm_program=gm,
              transpose=transpose, play=SUSTAIN_PLAY if sustained else DECAY_PLAY, tags=tags, budget_mb=budget,
              credits=credit)
    kit.build_notes = {"octaveOffset": off, "roots": [midi_to_name(r) for r in roots], "tuningCents": tuned}
    finish_melodic(kit, items, sustained)
    for s in kit.sounds:
        s.source = f"{credit}: {os.path.basename(real[s.root])}"
    return kit


V, C = "VSCO", "VCSL"


def sample_kits():
    K = []
    add = lambda f: K.append(f)
    # ---- strings
    add(lambda: sample_kit("strings-section", "String Section", V, [
        ("Strings/Cello Section/susvib", None, None, [r"_v3_"], -999, 54),
        ("Strings/Viola Section/susvib", None, None, [r"_v2_"], 55, 64),
        ("Strings/Violin Section/susVib", None, None, [r"_v2", r"_v1"], 65, 999)],
        49, "Orchestral", "Lush string section (cellos low, violas middle, violins high), with vibrato.",
        ["strings", "orchestra", "cinematic"], sustained=True, step=5, max_s=3.0, attack_fade_ms=40, octave=[12, 12, 12]))
    add(lambda: sample_kit("strings-pizz", "Pizzicato Strings", V, [
        ("Strings/Violin Section/Pizz", r"_rr1", None, [r"_v2_"]),
        ("Strings/Viola Section/pizz", None, None, [r"_v2", r"rr1"])],
        46, "Orchestral", "Plucked string section.", ["strings", "pizzicato", "orchestra"], step=4, max_s=1.2, octave=[12, 12]))
    add(lambda: sample_kit("violin", "Violin", V, [("Strings/Solo Violin/Arco Vib", r"_f\.wav", None, [])],
                           41, "Orchestral", "Solo violin with expressive vibrato, an octave above your guitar.",
                           ["violin", "strings", "solo"], transpose=12, sustained=True, step=4, max_s=3.0,
                           attack_fade_ms=30, octave=0))
    add(lambda: sample_kit("cello", "Cello Section", V, [("Strings/Cello Section/susvib", r"_v3_", None, [])],
                           43, "Orchestral", "Warm cello section; the cello's range matches the guitar's.",
                           ["cello", "strings"], sustained=True, step=4, max_s=3.0, attack_fade_ms=40, octave=12))
    # ---- brass
    add(lambda: sample_kit("trumpet", "Trumpet", V, [("Brass/Trumpet/sus", r"_v3_", None, [])],
                           57, "Brass", "Bright solo trumpet.", ["trumpet", "brass", "solo"],
                           sustained=True, step=4, max_s=2.6, octave=12))
    add(lambda: sample_kit("brass-section", "Brass Section", V, [
        ("Brass/Tenor Trombone/sus", None, None, [r"_v3_", r"_v2_"], -999, 57),
        ("Brass/F Horn/sus", None, None, [r"_v3_", r"_v2_"], 58, 64),
        ("Brass/Trumpet/sus", r"_v3_", None, [], 65, 999)],
        62, "Brass", "Trombones low, horns middle, trumpets high.", ["brass", "section", "horns"],
        sustained=True, step=5, max_s=2.6, octave=[12, 12, 12]))
    add(lambda: sample_kit("french-horn", "French Horn", V, [("Brass/F Horn/sus", None, None, [r"_v3_", r"_v2_"])],
                           61, "Brass", "Noble, round French horn: cinematic and heroic.", ["horn", "brass", "cinematic"],
                           sustained=True, step=4, max_s=2.6, octave=12))
    add(lambda: sample_kit("brass-stabs", "Brass Stabs", V, [("Brass/Trumpet/stac", r"_v3_rr1", None, [])],
                           57, "Brass", "Short punchy trumpet hits for funk and ska.", ["brass", "stab", "funk"],
                           step=4, max_s=0.8, octave=12))
    # ---- woodwinds
    add(lambda: sample_kit("flute", "Flute", V, [("Woodwinds/Flute/susvib", None, None, [r"_v1_1"])],
                           74, "Woodwinds", "Breathy concert flute with vibrato, an octave above your guitar.",
                           ["flute", "woodwind"], transpose=12, sustained=True, step=4, max_s=3.0, attack_fade_ms=30, octave=12))
    add(lambda: sample_kit("clarinet", "Clarinet", V, [("Woodwinds/Clarinet/susLong", r"_v2_", None, [])],
                           72, "Woodwinds", "Smooth, woody clarinet.", ["clarinet", "woodwind", "jazz"],
                           sustained=True, step=4, max_s=3.0, octave=12))
    add(lambda: sample_kit("oboe", "Oboe", V, [("Woodwinds/Oboe/Vib", r"_v3_", None, [])],
                           69, "Woodwinds", "Reedy oboe with vibrato, an octave above your guitar.",
                           ["oboe", "woodwind"], transpose=12, sustained=True, step=4, max_s=3.0, octave=12))
    add(lambda: sample_kit("tenor-sax", "Tenor Sax", C, [("Aerophones/Reed Aerophones/Tenor Saxophone/Vibrato", None, None,
                                                           [r"var1", r"var2", r"var"])],
                           67, "Woodwinds", "Breathy tenor saxophone with vibrato; its range matches the guitar.",
                           ["sax", "jazz", "blues"], sustained=True, step=4, max_s=3.0, octave=12))
    add(lambda: sample_kit("harmonica", "Blues Harmonica", C, [("Aerophones/Free Aerophones/Harmonica-Hohner-Special20-C/Sustains/Normal",
                                                                 None, None, [])],
                           23, "Woodwinds", "Hohner Special 20 harmonica, an octave above your guitar.",
                           ["harmonica", "blues", "folk"], transpose=12, sustained=True, step=3, max_s=3.0, octave=12))
    add(lambda: sample_kit("ocarina", "Ocarina", C, [("Aerophones/Edge-blown Aerophones/Ocarina, Typical/Sustains/SusVib",
                                                       None, None, [])],
                           80, "Woodwinds", "Pure, hollow ocarina, an octave above your guitar.", ["ocarina", "fantasy", "game"],
                           transpose=12, sustained=True, step=3, max_s=2.6, octave="yin"))
    # ---- mallets & bells
    add(lambda: sample_kit("marimba", "Marimba", C, [("Idiophones/Struck Idiophones/Marimba", r"_loud_", None, [r"_01"])],
                           13, "Mallets", "Warm wooden marimba.", ["marimba", "mallets"], step=4, max_s=2.0, tune=False, octave=12))
    add(lambda: sample_kit("vibraphone", "Vibraphone", C, [("Idiophones/Struck Idiophones/Vibraphone/Hard Mallets", None, None,
                                                            [r"_v3_", r"_v2_", r"rr1"])],
                           12, "Mallets", "Cool jazz vibraphone.", ["vibes", "jazz", "mallets"], step=4, max_s=3.0, tune=False, octave=12))
    add(lambda: sample_kit("xylophone", "Xylophone", C, [("Idiophones/Struck Idiophones/Xylophone/Hard Mallets", r"_ff_", None, [])],
                           14, "Mallets", "Bright xylophone, an octave above your guitar.", ["xylophone", "cartoon", "mallets"],
                           transpose=12, step=5, max_s=1.2, tune=False, octave=12))
    add(lambda: sample_kit("glockenspiel", "Glockenspiel", C, [("Idiophones/Struck Idiophones/Glockenspiel", r"_medium_", None, [])],
                           10, "Bells", "Sparkling glockenspiel, two octaves above your guitar (softer than a music box).",
                           ["glockenspiel", "bells", "christmas"], transpose=24, step=5, max_s=2.0, tune=False, octave=12))
    add(lambda: sample_kit("tubular-bells", "Tubular Bells", C, [("Idiophones/Struck Idiophones/Tubular Bells 1", r"_ff_", None, [])],
                           15, "Bells", "Church-style tubular bells (chimes), an octave above your guitar.",
                           ["bells", "chimes", "church"], transpose=12, step=3, max_s=3.5, tune=False, octave=12))
    add(lambda: sample_kit("kalimba", "Kenya Kalimba", C, [("Idiophones/Plucked Idiophones/Kalimba, Kenya", None, None, [])],
                           109, "World", "Thumb piano, an octave above your guitar.", ["kalimba", "mbira", "africa"],
                           transpose=12, step=3, max_s=2.0, tune=False, octave="yin"))
    add(lambda: sample_kit("harp", "Concert Harp", C, [("Chordophones/Composite Chordophones/Concert Harp", r"_f1", None, [])],
                           47, "Orchestral", "Concert harp: glissandos and arpeggios.", ["harp", "orchestra", "dreamy"],
                           step=4, max_s=3.0, octave=0))
    add(lambda: sample_kit("wine-glasses", "Wine Glasses", C, [("Idiophones/Friction Idiophones/Wine Glasses/Sustains/Slow", None, None, [])],
                           None, "Fun", "Singing wine glasses (rubbed rims), an octave above your guitar.",
                           ["glass", "eerie", "fun"], transpose=12, sustained=True, step=3, max_s=3.0, tune=False, octave="yin"))
    add(lambda: sample_kit("hand-chimes", "Hand Chimes", C, [("Idiophones/Struck Idiophones/Hand Chimes", None, None, [])],
                           None, "Bells", "Soft handbell chimes, an octave above your guitar.", ["bells", "chimes", "christmas"],
                           transpose=12, step=3, max_s=3.0, tune=False, octave="yin"))
    # ---- keys
    add(lambda: sample_kit("harpsichord", "Harpsichord", C, [("Chordophones/Zithers/Harpsichord, English/Sustains/Normal", r"_rr1", None, [])],
                           7, "Keys", "Baroque harpsichord.", ["harpsichord", "baroque"], step=4, max_s=2.5, octave=12))
    add(lambda: sample_kit("grand-piano", "Grand Piano", C, [("Chordophones/Zithers/Grand Piano, Steinway B/Sus", r"_vl3_rr1", None, [])],
                           1, "Keys", "Steinway B grand piano.", ["piano", "grand"], step=4, max_s=3.0, budget=3.5, octave=0))
    add(lambda: sample_kit("fm-piano-tx81z", "FM Piano (TX81Z)", C, [("Electrophones/TX81Z/FM Piano", r"_vl2", None, [])],
                           6, "Keys", "Real Yamaha TX81Z FM piano: glassy 80s/90s digital keys.", ["fm", "piano", "90s"],
                           step=6, max_s=2.5, budget=2.0, octave="yin"))
    return K


def orchestra_hit():
    """Orchestra hit: strings spiccato + trumpet staccato + timpani layered (VSCO, CC0)."""
    kit = Kit(slug="orchestra-hit", name="Orchestra Hit", kit_type="melodic", category="Orchestral",
              description="The classic 80s/90s 'orchestra stab': strings, brass and timpani hit together.",
              licence="CC0-1.0", source_url="https://github.com/sgossner/VSCO-2-CE", unmapped=1, gm_program=56,
              play=DECAY_PLAY, tags=["orchestra hit", "stab", "80s", "hip-hop"], budget_mb=1.5,
              credits="VSCO 2 CE (CC0)")
    st = pick_files("VSCO", "Strings/Violin Section/Spic", r"_v2_rr1", None, [])
    br = pick_files("VSCO", "Brass/Trumpet/stac", r"_v3_rr1", None, [])
    # Detect each library's octave offset (VSCO section strings/trumpet are named an octave low).
    roots = []
    for target in (52, 60, 68, 76):
        s_n = min(st, key=lambda n: abs(n + 12 - target))
        b_n = min(br, key=lambda n: abs(n + 12 - target))
        roots.append((target, s_n, b_n))
    fetch("VSCO", [st[s] for _, s, _ in roots] + [br[b] for _, _, b in roots] +
          ["Percussion/Timpani/Timpani3_Hit_v3_rr1_Sum.wav", "Percussion/cymbal-crash1_ff_rr1.wav"])
    timp = load(f"{REPO_DIR['VSCO']}/Percussion/Timpani/Timpani3_Hit_v3_rr1_Sum.wav")
    items = []
    for target, s_n, b_n in roots:
        a = load(os.path.join(REPO_DIR["VSCO"], st[s_n]))
        b = load(os.path.join(REPO_DIR["VSCO"], br[b_n]))
        a = pitch_shift_varispeed(trim(a, max_s=1.0), target - (s_n + 12))
        b = pitch_shift_varispeed(trim(b, max_s=1.0), target - (b_n + 12))
        a8 = pitch_shift_varispeed(a, 12)
        n = int(0.9 * SR)
        mix = np.zeros(n)
        for layer, g in ((a, 1.0), (a8, 0.5), (b, 0.9), (trim(timp, max_s=0.9), 0.6)):
            layer = layer[:n]
            mix[: len(layer)] += g * layer / (np.max(np.abs(layer)) + 1e-9)
        items.append((target, trim(mix, max_s=0.9)))
    finish_melodic(kit, items, False)
    return kit


ALL_MELODIC_KITS = []


def _collect():
    fns = synth_kits() + sample_kits() + [orchestra_hit]
    out = []
    for i, f in enumerate(fns):
        if f.__name__ == "<lambda>":
            consts = [c for c in f.__code__.co_consts if isinstance(c, str)]
            f.__name__ = consts[0] if consts else f"kit{i}"
        out.append(f)
    return out


ALL_MELODIC_KITS = _collect()
