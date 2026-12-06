"""Drum kits: every kit is complete on the General MIDI Level 1 percussion map
(keys 35-81, 47 sounds) so any kit can play any GM drum part, and a guitar
layout turns guitar notes into those GM keys.
"""
from __future__ import annotations

import glob
import os

import numpy as np
from scipy import signal

from . import synth as S
from .common import (SR, Kit, Sound, compress, filt, load, midi_to_name, pitch_shift_varispeed,
                     softclip, trim)

# ---------------------------------------------------------------- GM Level 1
GM_DRUMS = {
    35: "Acoustic Bass Drum", 36: "Bass Drum 1", 37: "Side Stick", 38: "Acoustic Snare",
    39: "Hand Clap", 40: "Electric Snare", 41: "Low Floor Tom", 42: "Closed Hi-Hat",
    43: "High Floor Tom", 44: "Pedal Hi-Hat", 45: "Low Tom", 46: "Open Hi-Hat",
    47: "Low-Mid Tom", 48: "Hi-Mid Tom", 49: "Crash Cymbal 1", 50: "High Tom",
    51: "Ride Cymbal 1", 52: "Chinese Cymbal", 53: "Ride Bell", 54: "Tambourine",
    55: "Splash Cymbal", 56: "Cowbell", 57: "Crash Cymbal 2", 58: "Vibraslap",
    59: "Ride Cymbal 2", 60: "Hi Bongo", 61: "Low Bongo", 62: "Mute Hi Conga",
    63: "Open Hi Conga", 64: "Low Conga", 65: "High Timbale", 66: "Low Timbale",
    67: "High Agogo", 68: "Low Agogo", 69: "Cabasa", 70: "Maracas",
    71: "Short Whistle", 72: "Long Whistle", 73: "Short Guiro", 74: "Long Guiro",
    75: "Claves", 76: "Hi Wood Block", 77: "Low Wood Block", 78: "Mute Cuica",
    79: "Open Cuica", 80: "Mute Triangle", 81: "Open Triangle",
}

# Roland GS / GM2 drum-set program numbers (1-based) used by most GM modules.
GS_KITS = {1: "Standard", 9: "Room", 17: "Power", 25: "Electronic", 26: "TR-808",
           33: "Jazz", 41: "Brush", 49: "Orchestra", 57: "SFX"}

# Guitar note -> GM key. "guitar-drums-v1": the core kit sits in first position
# (frets 0-4) with every open string a main voice; Latin percussion climbs the
# high E string. All 47 GM sounds are reachable (E2..D6).
GUITAR_DRUM_LAYOUT = {
    # low E string, frets 0-4
    40: 36, 41: 35, 42: 37, 43: 41, 44: 43,
    # A string
    45: 38, 46: 40, 47: 39, 48: 45, 49: 47,
    # D string
    50: 42, 51: 44, 52: 46, 53: 48, 54: 50,
    # G string, frets 0-3
    55: 51, 56: 53, 57: 59, 58: 54,
    # B string
    59: 49, 60: 57, 61: 55, 62: 52, 63: 56,
    # high E string, frets 0-22: Latin & hand percussion
    64: 60, 65: 61, 66: 62, 67: 63, 68: 64, 69: 65, 70: 66, 71: 67, 72: 68,
    73: 69, 74: 70, 75: 71, 76: 72, 77: 73, 78: 74, 79: 75, 80: 76, 81: 77,
    82: 78, 83: 79, 84: 80, 85: 81, 86: 58,
}
assert sorted(GUITAR_DRUM_LAYOUT.values()) == list(range(35, 82))
GM_TO_GUITAR = {v: k for k, v in GUITAR_DRUM_LAYOUT.items()}

STRINGS = [("E", 40), ("A", 45), ("D", 50), ("G", 55), ("B", 59), ("e", 64)]


def guitar_position(note):
    """Lowest-fret position for a note in standard tuning (for docs)."""
    best = None
    for s, open_ in STRINGS:
        fret = note - open_
        if 0 <= fret <= 22 and (best is None or fret < best[1]):
            best = (s, fret)
    return best


# Level of each sound in the kit mix (peak, before kit normalisation).
def role_level(gm):
    if gm in (35, 36):
        return 0.95
    if gm in (38, 40, 39, 37):
        return 0.85
    if gm in (42, 44):
        return 0.5
    if gm == 46:
        return 0.55
    if gm in (49, 57, 55, 52):
        return 0.6
    if gm in (51, 59, 53):
        return 0.5
    if gm in (41, 43, 45, 47, 48, 50):
        return 0.8
    return 0.6


MAX_LEN = {"kick": 0.9, "snare": 0.8, "tom": 1.3, "hat": 0.35, "ohat": 1.4, "cym": 2.8,
           "ride": 2.4, "perc": 0.8, "long": 1.4}


def length_class(gm):
    if gm in (35, 36):
        return "kick"
    if gm in (37, 38, 39, 40):
        return "snare"
    if gm in (41, 43, 45, 47, 48, 50):
        return "tom"
    if gm in (42, 44):
        return "hat"
    if gm == 46:
        return "ohat"
    if gm in (49, 52, 55, 57):
        return "cym"
    if gm in (51, 53, 59):
        return "ride"
    if gm in (58, 72, 74, 79, 81, 65, 66):
        return "long"
    return "perc"


def make_drum_kit(slug, name, sounds_by_gm, description, licence, source_url, gs=None,
                  category="Drums", tags=None, credits="", budget_mb=3.5, sources=None, sr=SR):
    kit = Kit(slug=slug, name=name, kit_type="drums", category=category, description=description,
              licence=licence, source_url=source_url, credits=credits, unmapped=3,
              gs_drum_kit=gs, tags=tags or [], budget_mb=budget_mb,
              play={"followPitch": "off", "chokeGroups": [[42, 44, 46], [78, 79], [80, 81]]})
    for gm in range(35, 82):
        x = sounds_by_gm[gm]
        x = filt(x, "hp", 18)  # DC block (pulse waves, asymmetric hits)
        x = trim(x, start_db=-40, end_db=-58, preroll_ms=0.5, max_s=MAX_LEN[length_class(gm)])
        x = x / (np.max(np.abs(x)) + 1e-12) * role_level(gm)
        if sr != SR:
            x = signal.resample_poly(x, sr // 50, SR // 50) if (sr % 50 == 0) else signal.resample_poly(x, sr, SR)
        note = GM_TO_GUITAR[gm]
        src = (sources or {}).get(gm, "")
        kit.sounds.append(Sound(name=GM_DRUMS[gm], audio=x, note=note, lo=note, hi=note, root=note,
                                follow_pitch=False, gm=gm, source=src, sr=sr,
                                file_stem=f"gm{gm:02d}-" + GM_DRUMS[gm].lower().replace(" ", "-")))
    return kit


# ------------------------------------------------------------ processing
def simple_reverb(x, decay=0.5, mix=0.25, seed=0, damp=6000):
    n = int(decay * SR)
    r = np.random.default_rng(seed)
    ir = r.normal(size=n) * np.exp(-np.arange(n) / SR * 6.91 / decay)
    ir = filt(ir, "lp", damp)
    ir /= np.sqrt(np.sum(ir ** 2))
    wet = signal.fftconvolve(x, ir)
    dry = np.concatenate([x, np.zeros(len(wet) - len(x))])
    return dry * (1 - mix) + wet * mix * 0.6


def lofi(x, bits=10, rate=16000, lp=6500):
    step = SR / rate
    idx = (np.floor(np.arange(len(x)) / step) * step).astype(int)
    y = x[np.clip(idx, 0, len(x) - 1)]
    q = 2 ** (bits - 1)
    y = np.round(y * q) / q
    return filt(filt(y, "lp", lp), "hp", 60)


# ----------------------------------------------------- synthesized kits
def kit_808():
    s = {}
    s[36] = S.kick_808(decay=1.0)
    s[35] = S.kick_808(f_end=42, decay=1.4)
    s[37] = S.rimshot_808()
    s[38] = S.snare_808()
    s[39] = S.clap()
    s[40] = S.snare_808(tone=(220, 380), snappy=1.1, seed=31)
    for gm, f in zip((41, 43, 45, 47, 48, 50), (80, 95, 110, 130, 150, 175)):
        s[gm] = S.tom(freq=f, decay=0.5, bend=0.15, noise_amt=0.05)
    s[42] = S.hat(decay=0.045)
    s[44] = S.hat(decay=0.03, seed=8)
    s[46] = S.hat(decay=0.45, dur=1.0, open_=True)
    s[49] = S.cymbal(decay=1.9)
    s[57] = S.cymbal(decay=1.5, bright=1.25, seed=81)
    s[55] = S.cymbal(decay=0.8, bright=1.5, seed=82)
    s[52] = filt(S.cymbal(decay=1.3, bright=0.8, seed=83), "peak", 3000, 1.0, 8)
    s[51] = S.ride()
    s[59] = S.ride(seed=91)
    s[53] = S.ride(bell=True)
    s[54] = S.tambourine()
    s[56] = S.cowbell_808()
    s[58] = S.vibraslap()
    s[60], s[61] = S.conga_808(470, decay=0.2), S.conga_808(380, decay=0.22)
    s[62], s[63], s[64] = S.conga_808(330, dur=0.2, decay=0.08), S.conga_808(310, decay=0.3), S.conga_808(220, decay=0.35)
    s[65], s[66] = S.timbale(620), S.timbale(470)
    s[67], s[68] = S.agogo(1000), S.agogo(760)
    s[69] = S.cabasa()
    s[70] = S.shaker()
    s[71], s[72] = S.whistle(0.18), S.whistle(0.6)
    s[73], s[74] = S.guiro(0.18, 4), S.guiro(0.45, 10)
    s[75] = S.claves()
    s[76], s[77] = S.woodblock(1150), S.woodblock(850)
    s[78], s[79] = S.cuica(False), S.cuica(True)
    s[80], s[81] = S.triangle_bell(muted=True), S.triangle_bell()
    return make_drum_kit("drums-808", "808 Drum Machine", s,
                         "Classic analog drum machine sounds, synthesized from scratch. Kick, snare, clap, "
                         "hats, cowbell, congas and claves in the TR-808 style; the rest of the GM set "
                         "in the same voice.", "CC0-1.0", "", gs=26, category="Drums / Electronic",
                         tags=["808", "hip-hop", "trap", "electronic"], budget_mb=1.8,
                         sources={k: "synthesized" for k in s})


def kit_909():
    s = {}
    s[36] = S.kick_909()
    s[35] = S.kick_909(dur=0.9, seed=3)
    s[37] = S.rimshot_808()
    s[38] = S.snare_909()
    s[40] = S.snare_909(seed=41)
    s[39] = S.clap(tail=0.22, f=1300, seed=6)
    for gm, f in zip((41, 43, 45, 47, 48, 50), (75, 90, 105, 125, 145, 170)):
        s[gm] = S.tom(freq=f, decay=0.4, bend=0.6, noise_amt=0.25, seed=gm)
    s[42] = S.hat(decay=0.05, flavour="909")
    s[44] = S.hat(decay=0.035, flavour="909", seed=9)
    s[46] = S.hat(decay=0.5, dur=1.1, open_=True, flavour="909")
    s[49] = S.cymbal(decay=2.0, flavour="909")
    s[57] = S.cymbal(decay=1.6, flavour="909", seed=84)
    s[55] = S.cymbal(decay=0.7, flavour="909", seed=85)
    s[52] = filt(S.cymbal(decay=1.2, flavour="909", seed=86), "peak", 2500, 1.2, 9)
    s[51] = S.ride(seed=92)
    s[59] = S.ride(seed=93)
    s[53] = S.ride(bell=True, seed=94)
    rest = kit_808_rest()
    s.update({k: v for k, v in rest.items() if k not in s})
    return make_drum_kit("drums-909", "909 Electronic", s,
                         "Punchy house/techno drum machine kit in the TR-909 style, synthesized from scratch.",
                         "CC0-1.0", "", gs=25, category="Drums / Electronic",
                         tags=["909", "house", "techno", "electronic"], budget_mb=1.8,
                         sources={k: "synthesized" for k in s})


def kit_808_rest():
    s = {}
    s[54] = S.tambourine(seed=24)
    s[56] = S.cowbell_808()
    s[58] = S.vibraslap(seed=27)
    s[60], s[61] = S.bongo(480), S.bongo(360)
    s[62], s[63], s[64] = S.conga_808(330, dur=0.2, decay=0.08), S.conga_808(310, decay=0.3), S.conga_808(220, decay=0.35)
    s[65], s[66] = S.timbale(620), S.timbale(470)
    s[67], s[68] = S.agogo(1000), S.agogo(760)
    s[69] = S.cabasa()
    s[70] = S.shaker()
    s[71], s[72] = S.whistle(0.18), S.whistle(0.6)
    s[73], s[74] = S.guiro(0.18, 4), S.guiro(0.45, 10)
    s[75] = S.claves()
    s[76], s[77] = S.woodblock(1150), S.woodblock(850)
    s[78], s[79] = S.cuica(False), S.cuica(True)
    s[80], s[81] = S.triangle_bell(muted=True), S.triangle_bell()
    return s


def kit_chip():
    """8-bit console drums: LFSR noise, pulse and triangle with pitch sweeps."""
    s = {}

    def tri_drop(f0, f1, dur, dec):
        t = S.t_axis(dur)
        f = f1 + (f0 - f1) * np.exp(-t / 0.03)
        return S.chip_triangle(f) * S.quantize_vol(S.exp_env(dur, dec))

    def noise_hit(dur, dec, period=4, short=False):
        return S.chip_noise(dur, period, short) * S.quantize_vol(S.exp_env(dur, dec))

    def pulse_blip(f0, f1, dur, dec, duty=0.25):
        t = S.t_axis(dur)
        f = f1 + (f0 - f1) * np.exp(-t / 0.02)
        return S.chip_pulse(f, duty) * S.quantize_vol(S.exp_env(dur, dec))

    s[36] = tri_drop(220, 45, 0.35, 0.25)
    s[35] = tri_drop(180, 38, 0.4, 0.3)
    s[37] = pulse_blip(1600, 1200, 0.06, 0.05, 0.125)
    s[38] = noise_hit(0.25, 0.18, 6) * 0.8 + tri_drop(260, 150, 0.25, 0.08) * 0.5
    s[40] = noise_hit(0.22, 0.15, 3) + np.pad(pulse_blip(400, 200, 0.2, 0.06) * 0.4, (0, int(0.22 * SR) - int(0.2 * SR)))
    s[39] = noise_hit(0.2, 0.12, 10)
    for gm, f in zip((41, 43, 45, 47, 48, 50), (90, 110, 130, 160, 190, 230)):
        s[gm] = tri_drop(f * 2.2, f, 0.35, 0.25)
    s[42] = noise_hit(0.06, 0.04, 1)
    s[44] = noise_hit(0.05, 0.03, 2)
    s[46] = noise_hit(0.5, 0.35, 1)
    s[49] = noise_hit(1.4, 1.1, 1)
    s[57] = noise_hit(1.2, 0.9, 2)
    s[55] = noise_hit(0.6, 0.45, 1)
    s[52] = noise_hit(1.0, 0.8, 1, short=True)
    s[51] = noise_hit(1.0, 0.8, 1, short=True) * 0.6 + pulse_blip(2200, 2200, 1.0, 0.6, 0.5) * 0.25
    s[59] = noise_hit(0.9, 0.7, 2, short=True) * 0.6
    s[53] = pulse_blip(1760, 1760, 0.8, 0.6, 0.5)
    s[54] = noise_hit(0.3, 0.2, 1, short=True)
    s[56] = pulse_blip(800, 800, 0.3, 0.2, 0.5) + pulse_blip(540, 540, 0.3, 0.2, 0.5)
    s[58] = noise_hit(0.8, 0.7, 12, short=True)
    for gm, f in zip((60, 61, 62, 63, 64), (520, 400, 360, 330, 250)):
        s[gm] = tri_drop(f * 1.6, f, 0.25, 0.15)
    s[65], s[66] = pulse_blip(900, 620, 0.3, 0.2, 0.5), pulse_blip(700, 470, 0.35, 0.25, 0.5)
    s[67], s[68] = pulse_blip(1000, 1000, 0.25, 0.2, 0.125), pulse_blip(760, 760, 0.25, 0.2, 0.125)
    s[69] = noise_hit(0.15, 0.1, 1, short=True)
    s[70] = noise_hit(0.09, 0.06, 1)
    s[71] = pulse_blip(2600, 2600, 0.15, 0.3, 0.5)
    t = S.t_axis(0.5)
    s[72] = S.chip_pulse(2600 * (1 + 0.02 * np.sin(2 * np.pi * 25 * t)), 0.5) * 0.6
    s[73] = noise_hit(0.15, 0.2, 20) * (np.sin(2 * np.pi * 30 * S.t_axis(0.15)) > 0)
    s[74] = noise_hit(0.4, 0.5, 20) * (np.sin(2 * np.pi * 25 * S.t_axis(0.4)) > 0)
    s[75] = pulse_blip(2500, 2500, 0.08, 0.06, 0.5)
    s[76], s[77] = pulse_blip(1200, 1150, 0.1, 0.07, 0.25), pulse_blip(880, 840, 0.1, 0.07, 0.25)
    t = S.t_axis(0.3)
    s[78] = S.chip_pulse(700 - 300 * t / 0.3, 0.25) * S.quantize_vol(S.exp_env(0.3, 0.25))
    t = S.t_axis(0.45)
    s[79] = S.chip_pulse(400 + 400 * np.sin(np.pi * t / 0.45), 0.25) * S.quantize_vol(S.exp_env(0.45, 0.5))
    s[80] = pulse_blip(3000, 3000, 0.12, 0.1, 0.5)
    s[81] = pulse_blip(3000, 3000, 1.0, 0.9, 0.5)
    return make_drum_kit("drums-8bit", "8-bit Drums", s,
                         "Retro game-console drums: noise, pulse and triangle channels with 4-bit volume steps.",
                         "CC0-1.0", "", gs=None, category="Drums / Electronic",
                         tags=["8-bit", "chiptune", "retro", "game"], budget_mb=1.2,
                         sources={k: "synthesized" for k in s})


# ----------------------------------------------------- sampled kits (CC0)
from .paths import SRC
V_ROOT = os.path.join(SRC, "virtuosity_drums", "Samples")
VCSL = os.path.join(SRC, "VCSL")
VSCO = os.path.join(SRC, "VSCO-2-CE")


def vfile(mic, art, layer="hi"):
    """Pick a Virtuosity sample: 'hi' = loudest-but-one downloaded, 'lo' = softer."""
    import re as _re
    files = [p for p in glob.glob(f"{V_ROOT}/{mic}/*/{mic}_{art}_vl*.flac")
             if _re.search(rf"{mic}_{art}_vl\d+(_rr1)?\.flac$", p)]
    files.sort(key=lambda p: int(_re.search(r"_vl(\d+)", p).group(1)))
    if not files:
        raise FileNotFoundError(f"{mic} {art}")
    return files[-1] if layer == "hi" else files[0]


def pfile(pattern):
    files = sorted(glob.glob(f"{V_ROOT}/perc/**/{pattern}", recursive=True))
    if not files:
        raise FileNotFoundError(pattern)
    return files[len(files) // 2]


def vcsl(pattern):
    files = sorted(glob.glob(f"{VCSL}/**/{pattern}", recursive=True))
    if not files:
        raise FileNotFoundError(pattern)
    return files[len(files) // 2]


def vsco(pattern):
    files = sorted(glob.glob(f"{VSCO}/**/{pattern}", recursive=True))
    if not files:
        raise FileNotFoundError(pattern)
    return files[len(files) // 2]


def ps(x, semis):
    return pitch_shift_varispeed(x, semis)


def perc_common(src):
    """Latin/hand percussion shared by the acoustic kits (Virtuosity perc + VCSL)."""
    L = lambda p: load(pfile(p))
    s = {}
    s[54] = L("Tamb1_Shake*"); src[54] = "Virtuosity Drums (CC0)"
    s[56] = L("Cowbell1_Normal*")
    s[58] = L("Vibraslap1_1_Hit_71_127*")
    s[60] = L("BongoH_Hit1*"); s[61] = L("BongoL_Hit1*")
    s[62] = L("Conga_17_HitHM1_71_127*"); s[63] = L("Conga_22_HitN_51_100*")
    s[64] = L("Tumba_24_HitN_71_100*")
    s[67] = L("Agogo_High*"); s[68] = L("Agogo_Low*")
    s[69] = L("Cabasa1_Rub*")
    s[70] = L("LShaker_Shake1D*")
    s[71] = load(f"{V_ROOT}/perc/close/whistle/Close_BallWhistle_Short-001.wav")
    s[72] = load(f"{V_ROOT}/perc/close/whistle/Close_BallWhistle_Long-001.wav")
    s[73] = L("Guiro_Fast*"); s[74] = L("Guiro_Med*")
    s[75] = L("Claves1_Hit*")
    s[80] = L("Triangle1_HitM*"); s[81] = L("Triangle1_Hit_*")
    for k in list(s):
        src.setdefault(k, "Virtuosity Drums (CC0)")
    wb = load(vcsl("wood_click_f_rr1.wav"))
    s[76], s[77] = wb, ps(wb, -4)
    src[76] = src[77] = "VCSL (CC0)"
    s[78], s[79] = S.cuica(False), S.cuica(True)
    src[78] = src[79] = "synthesized"
    return s


def kit_virtuosity(slug, name, mic, layer, gs, description, tags, post=None, perc_post=None,
                   blend=None, budget=3.5, sr=SR):
    src = {}
    V = lambda art, m=mic: load(vfile(m, art, layer))

    def blend_art(art):
        x = V(art)
        if blend and art.split("_")[0] in blend:
            for m2, g in blend[art.split("_")[0]]:
                y = load(vfile(m2, art, layer))
                n = min(len(x), len(y))
                x = x[:n] + g * y[:n]
        return x

    s = {}
    s[36] = blend_art("kick_snoff")
    s[35] = ps(load(vfile(mic, "kick_snoff", "lo")), -2)
    s[37] = V("snare_crossstick")
    s[38] = blend_art("snare_center")
    s[40] = blend_art("snare_rimshot")
    lt, ht = V("ltom_center"), V("htom_center")
    s[41], s[43], s[45] = ps(lt, -5), ps(lt, -2.5), lt
    s[47], s[48], s[50] = ps(ht, -2), ht, ps(ht, 3)
    s[42] = V("hh_closed"); s[44] = V("hh_pedal"); s[46] = V("hh_open")
    s[49] = V("crash_crash"); s[57] = V("crash_sizzle")
    s[55] = ps(V("crash_crash"), 5)
    s[52] = filt(ps(V("crash_sizzle"), 3), "peak", 2800, 1.2, 7)
    s[51] = V("ride_ride"); s[53] = V("ride_bell"); s[59] = V("flatride_ride")
    tim = filt(V("snareoff_center"), "hp", 250)
    s[65], s[66] = ps(tim, 7), ps(tim, 3)
    for k in s:
        src[k] = "Virtuosity Drums (CC0)"
    perc = perc_common(src)
    if perc_post:
        perc = {k: perc_post(v) for k, v in perc.items()}
    s.update(perc)
    clapx = load(vcsl("Clap_rr1.wav"))
    s[39] = clapx if not perc_post else perc_post(clapx)
    src[39] = "VCSL (CC0)"
    if post:
        s = {k: post(k, v) for k, v in s.items()}
    return make_drum_kit(slug, name, s, description, "CC0-1.0",
                         "https://github.com/sfzinstruments/virtuosity_drums",
                         gs=gs, category="Drums / Acoustic", tags=tags, budget_mb=budget,
                         credits="Virtuosity Drums by Versilian Studios & Karoryfer (CC0); VCSL by Versilian Studios (CC0)",
                         sources=src, sr=sr)


def kit_acoustic():
    return kit_virtuosity("drums-acoustic", "Acoustic Studio Kit", "mid", "hi", 1,
                          "A real acoustic drum kit (Virtuosity Drums) with close kick and snare mics blended in, "
                          "plus real Latin percussion.", ["acoustic", "rock", "pop"],
                          blend={"kick": [("kickmic", 0.7)], "snare": [("snaremic", 0.5)]})


def kit_room():
    rv = lambda x: simple_reverb(x, decay=0.6, mix=0.3, seed=3)
    return kit_virtuosity("drums-room", "Room Kit", "room", "hi", 9,
                          "The same acoustic kit heard from the room mics: bigger, more natural space.",
                          ["acoustic", "room", "indie"], perc_post=rv)


def kit_power():
    def post(gm, x):
        if gm in (35, 36, 37, 38, 40, 41, 43, 45, 47, 48, 50):
            x = compress(x / (np.max(np.abs(x)) + 1e-9), thresh_db=-20, ratio=5, attack_ms=8, release_ms=120, makeup_db=8)
            x = softclip(x, 1.6)
        return x
    return kit_virtuosity("drums-power", "Power Rock Kit", "mid", "hi", 17,
                          "Big rock drums: close mics plus overheads, compressed and driven.",
                          ["rock", "power", "metal"], post=post,
                          blend={"kick": [("kickmic", 1.0), ("oh", 0.3)], "snare": [("snaremic", 0.9), ("oh", 0.4)],
                                 "ltom": [("oh", 0.3)], "htom": [("oh", 0.3)]})


def kit_jazz():
    return kit_virtuosity("drums-jazz", "Jazz Kit", "mid", "lo", 33,
                          "Played softly: a light touch on the same acoustic kit, made for swing and ballads.",
                          ["jazz", "soft", "acoustic"])


def kit_lofi():
    lf = lambda x: lofi(x, bits=10, rate=14000, lp=5500)
    return kit_virtuosity("drums-lofi", "Lo-Fi Kit", "lofi", "hi", None,
                          "Crunchy, dusty drums for lo-fi hip-hop: the kit's vintage mic, bit-crushed and filtered.",
                          ["lo-fi", "hip-hop", "vintage"], perc_post=lf, budget=2.5, sr=22050,
                          post=lambda gm, x: lofi(x, bits=11, rate=16000, lp=7000))


def kit_orchestra():
    src = {}
    s = {}
    bd = sorted(glob.glob(f"{VSCO}/Percussion/BDrumNewhit_v*_rr1_Sum.wav"))
    s[36] = load(bd[-2]); s[35] = load(bd[len(bd) // 2])
    s[38] = load(vsco("Snare2-HitSN_v7_rr1_Sum.wav")); s[40] = load(vsco("Snare2-HitNS_v5_rr1_Sum.wav"))
    s[37] = load(vfile("mid", "snare_crossstick"))
    s[39] = load(vcsl("Clap_rr1.wav"))
    timp = [load(p) for p in sorted(glob.glob(f"{VSCO}/Percussion/Timpani/Timpani*_Hit_v3_rr1_Sum.wav"))]
    from .common import detect_pitch
    timp.sort(key=lambda x: detect_pitch(x, fmin=40, fmax=400) or 0)
    timp = timp + [ps(timp[-1], 3)]
    for gm, x in zip((41, 43, 45, 47, 48, 50), timp):
        s[gm] = x
    s[42] = load(vfile("mid", "hh_closed", "lo")); s[44] = load(vfile("mid", "hh_pedal", "lo")); s[46] = load(vfile("mid", "hh_open", "lo"))
    s[49] = load(vsco("cymbal-crash1_mf_rr1.wav")); s[57] = load(vsco("cymbal-crash1_ff_rr1.wav"))
    s[55] = load(vsco("cymbal-crashshort_v1.wav"))
    s[52] = load(vsco("gongHit_f.wav"))
    s[51] = load(vsco("susCymb1-hitstick_f_rr1.wav")); s[59] = load(vsco("susCymb1-hit_f_rr1.wav"))
    s[53] = load(vsco("susCymb1-hit-bell_mf.wav"))
    s[54] = load(vsco("Tamb1-Hit_v2_rr1_Sum.wav"))
    s[56] = load(vsco("Cowbell1_Hit_v3_rr1_Sum.wav"))
    s[75] = load(vsco("Claves1_Hit_v2_rr1_Sum.wav"))
    s[65], s[66] = S.timbale(620), S.timbale(470)
    s[80] = load(vsco("Triangle3-HitM_v2_rr1_Sum.wav")); s[81] = load(vsco("Triangle3-Hit_v2_rr1_Sum.wav"))
    for k in s:
        src[k] = "VSCO 2 CE (CC0)"
    src[37] = src[42] = src[44] = src[46] = "Virtuosity Drums (CC0)"; src[39] = "VCSL (CC0)"
    perc = perc_common(src)
    for k, v in perc.items():
        if k not in s:
            s[k] = v
    s = {k: (simple_reverb(v, decay=1.4, mix=0.25, seed=k) if k not in (52,) else v) for k, v in s.items()}
    return make_drum_kit("drums-orchestra", "Orchestra Percussion", s,
                         "Concert percussion on the drum map: bass drum, concert snares, timpani as toms, "
                         "clash and suspended cymbals, gong, triangle.", "CC0-1.0",
                         "https://github.com/sgossner/VSCO-2-CE", gs=49, category="Drums / Orchestral",
                         tags=["orchestra", "cinematic", "timpani"], budget_mb=3.5,
                         credits="VSCO 2 Community Edition, VCSL, Virtuosity Drums (all CC0)", sources=src)


ALL_DRUM_KITS = [kit_acoustic, kit_room, kit_power, kit_jazz, kit_lofi, kit_808, kit_909, kit_chip, kit_orchestra]
