"""Our own synthesis engines (no samples, no licence questions).

Every function returns mono float64 audio at SR. All randomness is seeded so
rebuilding a kit gives byte-identical sounds.
"""
from __future__ import annotations

import math

import numpy as np
from numba import njit

from .common import SR, filt, hz, softclip, undb

TWO_PI = 2 * np.pi


def rng(seed):
    return np.random.default_rng(seed)


def t_axis(dur, sr=SR):
    return np.arange(int(dur * sr)) / sr


def exp_env(dur, decay, sr=SR):
    """Exponential decay; `decay` = time to fall 60 dB."""
    t = t_axis(dur, sr)
    return np.exp(-t * 6.91 / max(decay, 1e-4))


def adsr(dur, a, d, s, r, sr=SR):
    n = int(dur * sr)
    env = np.zeros(n)
    na, nd, nr = int(a * sr), int(d * sr), int(r * sr)
    ns = max(0, n - na - nd - nr)
    seg = []
    seg.append(np.linspace(0, 1, max(na, 1), endpoint=False))
    seg.append(1 - (1 - s) * (1 - np.exp(-np.linspace(0, 5, max(nd, 1)))))
    seg.append(np.full(ns, s))
    seg.append(s * np.exp(-np.linspace(0, 6, max(nr, 1))))
    e = np.concatenate(seg)[:n]
    env[: len(e)] = e
    return env


def phase_from_freq(f, sr=SR):
    return np.cumsum(f) / sr


def osc_sine(f, sr=SR, ph0=0.0):
    f = np.asarray(f, float)
    return np.sin(TWO_PI * (phase_from_freq(f, sr) + ph0))


@njit(cache=True)
def _polyblep(t, dt):
    if t < dt:
        t /= dt
        return t + t - t * t - 1.0
    if t > 1.0 - dt:
        t = (t - 1.0) / dt
        return t * t + t + t + 1.0
    return 0.0


@njit(cache=True)
def _saw(freq, sr, ph0):
    n = len(freq)
    out = np.empty(n)
    ph = ph0
    for i in range(n):
        dt = freq[i] / sr
        out[i] = 2.0 * ph - 1.0 - _polyblep(ph, dt)
        ph += dt
        if ph >= 1.0:
            ph -= 1.0
    return out


@njit(cache=True)
def _pulse(freq, duty, sr, ph0):
    n = len(freq)
    out = np.empty(n)
    ph = ph0
    for i in range(n):
        dt = freq[i] / sr
        du = duty[i]
        v = 1.0 if ph < du else -1.0
        v += _polyblep(ph, dt)
        t2 = ph - du
        if t2 < 0:
            t2 += 1.0
        v -= _polyblep(t2, dt)
        out[i] = v
        ph += dt
        if ph >= 1.0:
            ph -= 1.0
    return out


def osc_saw(f, sr=SR, ph0=0.0):
    return _saw(np.asarray(f, float) * np.ones(1), sr, ph0)


def osc_pulse(f, duty=0.5, sr=SR, ph0=0.0):
    f = np.asarray(f, float) * np.ones(1)
    d = np.broadcast_to(np.asarray(duty, float), f.shape).astype(np.float64).copy()
    return _pulse(f, d, sr, ph0)


@njit(cache=True)
def _ladder(x, cutoff, res, sr):
    """Huovilainen-ish 4-pole ladder (cheap tanh), cutoff per sample (Hz)."""
    n = len(x)
    y = np.empty(n)
    s1 = s2 = s3 = s4 = 0.0
    for i in range(n):
        fc = cutoff[i]
        if fc > 0.45 * sr:
            fc = 0.45 * sr
        g = 1.0 - math.exp(-2.0 * math.pi * fc / sr)
        u = x[i] - res * 4.0 * s4
        u = math.tanh(u)
        s1 += g * (u - s1)
        s2 += g * (s1 - s2)
        s3 += g * (s2 - s3)
        s4 += g * (s3 - s4)
        y[i] = s4
    return y


def ladder(x, cutoff, res=0.0, sr=SR):
    c = np.broadcast_to(np.asarray(cutoff, float), x.shape).copy()
    return _ladder(x.astype(np.float64), c, float(res), sr)


@njit(cache=True)
def _svf_bp_varying(x, fc, q, sr):
    n = len(x)
    y = np.empty(n)
    low = band = 0.0
    for i in range(n):
        f = 2.0 * math.sin(math.pi * min(fc[i], 0.2 * sr) / sr)
        high = x[i] - low - band / q
        band += f * high
        low += f * band
        y[i] = band
    return y


def noise(n, seed):
    return rng(seed).uniform(-1, 1, n)


def norm(x, peak=0.9):
    m = np.max(np.abs(x)) + 1e-12
    return x * (peak / m)


# ============================================================ drum voices
def kick_808(dur=1.4, f_end=48.0, f_start=130.0, sweep=0.035, decay=1.1, click=0.15, seed=1):
    t = t_axis(dur)
    f = f_end + (f_start - f_end) * np.exp(-t / sweep)
    x = osc_sine(f) * exp_env(dur, decay)
    c = filt(noise(len(t), seed), "hp", 2000) * exp_env(dur, 0.006) * click
    return norm(softclip(x * 1.2 + c, 1.3))


def kick_909(dur=0.7, seed=2):
    t = t_axis(dur)
    f = 52 + 180 * np.exp(-t / 0.018) + 30 * np.exp(-t / 0.12)
    x = osc_sine(f) * exp_env(dur, 0.55)
    x = softclip(x * 2.2, 1.0)
    c = filt(noise(len(t), seed), "bp", 4000, 0.8) * exp_env(dur, 0.012) * 0.5
    return norm(x + c)


def snare_808(dur=0.45, tone=(185, 330), snappy=0.8, seed=3):
    t = t_axis(dur)
    body = osc_sine(np.full(len(t), tone[0])) * exp_env(dur, 0.18) + 0.6 * osc_sine(np.full(len(t), tone[1])) * exp_env(dur, 0.1)
    n = filt(filt(noise(len(t), seed), "hp", 1800), "lp", 9000) * exp_env(dur, 0.26) * snappy
    return norm(body * 0.7 + n)


def snare_909(dur=0.5, seed=4):
    t = t_axis(dur)
    f = 190 + 60 * np.exp(-t / 0.02)
    body = osc_sine(f) * exp_env(dur, 0.12) + 0.5 * osc_sine(f * 1.65) * exp_env(dur, 0.08)
    n = filt(noise(len(t), seed), "hp", 1200) * exp_env(dur, 0.32)
    return norm(softclip(body * 0.9 + n * 1.0, 1.4))


def clap(dur=0.6, seed=5, bursts=(0, 0.011, 0.022, 0.033), tail=0.28, f=1150):
    t = t_axis(dur)
    n = noise(len(t), seed)
    env = np.zeros(len(t))
    for b in bursts:
        i = int(b * SR)
        k = np.arange(len(t) - i)
        env[i:] += np.exp(-k / SR / 0.0045) * (1 if b < bursts[-1] else 0)
    i = int(bursts[-1] * SR)
    k = np.arange(len(t) - i)
    env[i:] += np.exp(-k / SR * 6.91 / tail)
    x = filt(n * env, "bp", f, 1.2)
    x = filt(x, "hp", 600)
    return norm(x)


# TR-808 metallic oscillator bank (six square waves), used for hats/cymbal/cowbell.
METAL_808 = (205.3, 304.4, 369.6, 522.7, 540.0, 800.0)


def metal(dur, freqs=METAL_808, scale=1.0, bp=8000, hp=6000, seed=6):
    t = t_axis(dur)
    x = np.zeros(len(t))
    r = rng(seed)
    for fr in freqs:
        x += osc_pulse(np.full(len(t), fr * scale), 0.5, ph0=r.uniform())
    x = filt(x, "bp", bp, 0.9)
    x = filt(x, "hp", hp)
    return x


def hat(decay=0.05, dur=None, open_=False, flavour="808", seed=7):
    dur = dur or (decay * 2.2 + 0.02)
    if flavour == "808":
        x = metal(dur, seed=seed) * 0.8 + filt(noise(int(dur * SR), seed), "hp", 7000) * 0.25
    else:  # 909-ish: noise dominated
        x = filt(noise(int(dur * SR), seed), "hp", 7500) + 0.35 * metal(dur, scale=1.31, seed=seed)
        x = filt(x, "peak", 10500, 1.2, 4)
    e = exp_env(dur, decay)
    if open_:
        e = np.minimum(1, e * 1.0)
    return norm(x * e)


def cymbal(dur=2.4, decay=1.8, flavour="808", bright=1.0, seed=8):
    if flavour == "808":
        x = metal(dur, scale=1.0, bp=7000 * bright, hp=4500, seed=seed)
        x += filt(noise(int(dur * SR), seed + 1), "hp", 6000) * 0.4
    else:
        x = filt(noise(int(dur * SR), seed), "hp", 4000) + 0.5 * metal(dur, scale=1.6, bp=9000, hp=5000, seed=seed)
    e = exp_env(dur, decay) * (1 - 0.3 * exp_env(dur, 0.02))
    return norm(x * e)


def ride(dur=2.2, bell=False, seed=9):
    t = t_axis(dur)
    x = metal(dur, scale=1.8, bp=6500, hp=3500, seed=seed) * 0.5
    partials = [(1.0, 1.0), (2.76, 0.5), (5.4, 0.35), (8.93, 0.2)]
    f0 = 650 if bell else 420
    for r_, a in partials:
        x += a * osc_sine(np.full(len(t), f0 * r_)) * (0.8 if bell else 0.25)
    x += filt(noise(len(t), seed), "hp", 7000) * 0.15
    return norm(x * exp_env(dur, 1.6 if not bell else 1.2))


def tom(freq=110, dur=0.8, decay=0.55, bend=0.35, noise_amt=0.15, seed=10):
    t = t_axis(dur)
    f = freq * (1 + bend * np.exp(-t / 0.04))
    x = osc_sine(f) * exp_env(dur, decay)
    x += filt(noise(len(t), seed), "bp", freq * 6, 1.0) * exp_env(dur, 0.03) * noise_amt
    return norm(x)


def conga_808(freq, dur=0.5, decay=0.3):
    t = t_axis(dur)
    f = freq * (1 + 0.1 * np.exp(-t / 0.01))
    return norm(osc_sine(f) * exp_env(dur, decay))


def rimshot_808(dur=0.12, seed=11):
    t = t_axis(dur)
    x = osc_sine(np.full(len(t), 1700)) * 0.6 + osc_sine(np.full(len(t), 455)) * 0.6
    x = filt(x, "hp", 300) * exp_env(dur, 0.04)
    return norm(softclip(x * 2, 1.0))


def claves(freq=2500, dur=0.15):
    return norm(osc_sine(np.full(int(dur * SR), freq)) * exp_env(dur, 0.09))


def cowbell_808(dur=0.6):
    t = t_axis(dur)
    x = osc_pulse(np.full(len(t), 540.0)) + osc_pulse(np.full(len(t), 800.0))
    x = filt(x, "bp", 2640, 3.5) + filt(x, "bp", 800, 2) * 0.6
    e = 0.6 * exp_env(dur, 0.05) + 0.4 * exp_env(dur, 0.45)
    return norm(x * e)


def agogo(freq=900, dur=0.6):
    t = t_axis(dur)
    x = osc_sine(np.full(len(t), freq)) + 0.5 * osc_sine(np.full(len(t), freq * 2.32)) + 0.25 * osc_sine(np.full(len(t), freq * 4.1))
    return norm(x * exp_env(dur, 0.45))


def shaker(dur=0.14, decay=0.07, hp=5000, seed=12):
    n = int(dur * SR)
    t = t_axis(dur)
    env = (1 - np.exp(-t / 0.008)) * exp_env(dur, decay)
    return norm(filt(noise(n, seed), "hp", hp) * env)


def cabasa(dur=0.25, seed=13):
    t = t_axis(dur)
    env = np.sin(np.pi * np.minimum(t / dur, 1)) ** 2
    return norm(filt(noise(len(t), seed), "hp", 6000) * env)


def tambourine(dur=0.5, seed=14):
    t = t_axis(dur)
    jingles = np.zeros(len(t))
    r = rng(seed)
    for f in r.uniform(5000, 9500, 10):
        jingles += osc_sine(np.full(len(t), f), ph0=r.uniform()) * r.uniform(0.3, 1)
    jingles = jingles * filt(noise(len(t), seed), "lp", 300) * 6  # rattle-modulated
    x = filt(jingles + filt(noise(len(t), seed + 1), "hp", 6000), "hp", 3000)
    return norm(x * exp_env(dur, 0.35))


def whistle(dur=0.25, freq=2600, vib=28, seed=15):
    t = t_axis(dur)
    f = freq * (1 + 0.012 * np.sin(TWO_PI * vib * t))
    x = osc_sine(f) + 0.08 * filt(noise(len(t), seed), "bp", freq, 2)
    env = adsr(dur, 0.01, 0.02, 0.9, 0.04)
    return norm(x * env)


def guiro(dur=0.35, scrapes=8, seed=16):
    t = t_axis(dur)
    env = np.zeros(len(t))
    for k in range(scrapes):
        c = (k + 0.5) / scrapes * dur * 0.9
        env += np.exp(-((t - c) / 0.006) ** 2)
    x = filt(noise(len(t), seed), "bp", 3200, 1.5) * env
    return norm(x)


def woodblock(freq=1050, dur=0.2):
    t = t_axis(dur)
    x = osc_sine(np.full(len(t), freq)) + 0.3 * osc_sine(np.full(len(t), freq * 2.7))
    return norm(x * exp_env(dur, 0.07))


def cuica(open_=True, dur=0.4):
    t = t_axis(dur)
    if open_:
        f = 420 + 380 * np.sin(np.pi * np.minimum(t / (dur * 0.8), 1))
    else:
        f = 650 - 250 * (t / dur)
    x = osc_sine(f) + 0.4 * osc_sine(2 * f) + 0.2 * osc_sine(3 * f)
    return norm(x * adsr(dur, 0.01, 0.05, 0.7, dur * 0.35))


def triangle_bell(dur=1.6, muted=False):
    if muted:
        dur = 0.25
    t = t_axis(dur)
    x = np.zeros(len(t))
    for r_, a in [(1, 1), (2.72, 0.7), (5.1, 0.5), (8.2, 0.35), (11.5, 0.2)]:
        x += a * osc_sine(np.full(len(t), 1500 * r_))
    return norm(x * exp_env(dur, 0.12 if muted else 1.4))


def vibraslap(dur=1.0, seed=17):
    t = t_axis(dur)
    rate = 28 * (1 - 0.4 * t / dur)
    clicks = (np.sin(TWO_PI * np.cumsum(rate) / SR) > 0.97).astype(float)
    x = filt(clicks + 0.2 * noise(len(t), seed) * clicks, "bp", 2800, 3) + 0.0
    return norm(x * exp_env(dur, 0.9))


def timbale(freq=520, dur=0.6, seed=18):
    t = t_axis(dur)
    shell = sum(a * osc_sine(np.full(len(t), freq * r_)) for r_, a in [(1, 1), (1.58, 0.6), (2.3, 0.4), (3.1, 0.3)])
    x = shell * exp_env(dur, 0.45) + filt(noise(len(t), seed), "hp", 2000) * exp_env(dur, 0.02) * 0.7
    return norm(x)


def bongo(freq=420, dur=0.35, seed=19):
    t = t_axis(dur)
    f = freq * (1 + 0.15 * np.exp(-t / 0.01))
    x = osc_sine(f) * exp_env(dur, 0.18) + filt(noise(len(t), seed), "bp", freq * 4) * exp_env(dur, 0.01) * 0.3
    return norm(x)


# ------------------------------------------------------------- chip voices
@njit(cache=True)
def _lfsr_noise(n, period, short):
    out = np.empty(n)
    reg = 1
    c = 0
    v = 1.0
    for i in range(n):
        c += 1
        if c >= period:
            c = 0
            tap = 6 if short else 1
            fb = (reg & 1) ^ ((reg >> tap) & 1)
            reg = (reg >> 1) | (fb << 14)
            v = 1.0 if (reg & 1) else -1.0
        out[i] = v
    return out


def chip_noise(dur, period=8, short=False):
    return _lfsr_noise(int(dur * SR), int(period), short)


def quantize_vol(env, steps=15):
    return np.round(env * steps) / steps


def chip_triangle(f):
    """NES-style 4-bit (32-step) triangle."""
    ph = phase_from_freq(np.asarray(f, float)) % 1.0
    tri = 1 - 4 * np.abs(ph - 0.5)
    return np.round(tri * 7.5) / 7.5


def chip_pulse(f, duty=0.25):
    ph = phase_from_freq(np.asarray(f, float)) % 1.0
    return np.where(ph < duty, 1.0, -1.0)


# ============================================================ melodic voices
DRAWBARS = (0.5, 1.5, 1, 2, 3, 4, 5, 6, 8)  # footage ratios vs 8'


def organ_tone(midi, dur, bars=(8, 8, 8, 8, 8, 8, 8, 8, 8), perc=None, click=0.25,
               leslie="fast", drive=0.0, vibrato=0.0, seed=20, sr=SR):
    """Tonewheel organ: 9 drawbars (0..8), optional percussion, key click,
    rotary speaker (horn + drum, amplitude + doppler), optional overdrive."""
    t = t_axis(dur, sr)
    f0 = hz(midi)
    r = rng(seed + midi)
    tone = np.zeros(len(t))
    for ratio, b in zip(DRAWBARS, bars):
        if b <= 0:
            continue
        f = f0 * ratio
        while f > 6000:  # tonewheel foldback
            f /= 2
        amp = undb(-3 * (8 - b)) if b > 0 else 0
        # tonewheels are near-sines with slight 3rd harmonic
        ph = r.uniform()
        w = osc_sine(np.full(len(t), f), ph0=ph) + 0.03 * osc_sine(np.full(len(t), 3 * f), ph0=ph)
        tone += amp * w
    if vibrato:
        tone = tone  # chorus-vibrato approximated by Leslie below
    if perc:
        harm, dec = perc  # e.g. (3, 0.25)
        tone += 0.9 * osc_sine(np.full(len(t), f0 * harm)) * exp_env(dur, dec * 6.9 / 5)
    key = filt(noise(len(t), seed), "bp", 2500, 0.7) * exp_env(dur, 0.012) * click
    x = tone / 6 + key
    # attack/release declick
    x *= adsr(dur, 0.004, 0.01, 1, 0.03, sr)
    if drive > 0:
        x = softclip(x * (1 + drive * 4), 1 + drive * 2) * 0.8
    if leslie:
        rate_h, rate_d = (6.7, 5.8) if leslie == "fast" else (0.8, 0.67)
        lo = filt(x, "lp", 800)
        hi = x - lo
        ph_h = TWO_PI * rate_h * t
        ph_d = TWO_PI * rate_d * t + 1.3
        # doppler via modulated delay
        def mod_delay(sig, ph, depth_ms):
            d = (depth_ms / 1000 * sr) * (1 + np.sin(ph)) / 2 + 2
            idx = np.arange(len(sig)) - d
            return np.interp(idx, np.arange(len(sig)), sig, left=0)
        hi_l = mod_delay(hi, ph_h, 0.35) * (0.75 + 0.25 * np.sin(ph_h))
        lo_l = mod_delay(lo, ph_d, 0.25) * (0.85 + 0.15 * np.sin(ph_d))
        x = hi_l + lo_l
    return x


def saw_lead(midi, dur, detune=0.08, cutoff_mul=8, res=0.25, env_amt=4, glide=0, sub=0.0, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    x = osc_saw(np.full(len(t), f * 2 ** (detune / 12))) + osc_saw(np.full(len(t), f * 2 ** (-detune / 12)), ph0=0.37)
    if sub:
        x += sub * osc_pulse(np.full(len(t), f / 2), 0.5)
    fenv = 1 + env_amt * np.exp(-t / 0.25)
    cut = np.minimum(f * cutoff_mul * fenv, 16000)
    y = ladder(x * 0.5, cut, res)
    return y * adsr(dur, 0.005, 0.2, 0.85, 0.08)


def square_lead(midi, dur, duty=0.5, cutoff_mul=10, vib=True, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi) * (1 + (0.004 * np.sin(TWO_PI * 5.5 * t) * np.clip((t - 0.3) / 0.4, 0, 1) if vib else 0))
    x = osc_pulse(f, duty) * 0.6
    y = ladder(x, np.minimum(hz(midi) * cutoff_mul * (1 + 2 * np.exp(-t / 0.15)), 15000), 0.1)
    return y * adsr(dur, 0.004, 0.1, 0.9, 0.06)


def supersaw(midi, dur, voices=7, spread=0.32, attack=0.25, cutoff=9000, seed=21, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    r = rng(seed + midi)
    offs = np.linspace(-1, 1, voices) * spread
    x = np.zeros(len(t))
    for i, o in enumerate(offs):
        amp = 1.0 if i == voices // 2 else 0.6
        x += amp * osc_saw(np.full(len(t), f * 2 ** (o / 12)), ph0=r.uniform())
    x = filt(x, "hp", f * 0.8)
    x = ladder(x / voices, np.full(len(t), cutoff), 0.05)
    return x * adsr(dur, attack, 0.4, 0.9, 0.3)


def warm_pad(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    x = osc_saw(np.full(len(t), f * 2 ** (0.06 / 12))) + osc_saw(np.full(len(t), f * 2 ** (-0.07 / 12)), ph0=0.5)
    x += 0.5 * osc_pulse(np.full(len(t), f / 2), 0.5)
    lfo = 1 + 0.25 * np.sin(TWO_PI * 0.35 * t)
    y = ladder(x * 0.4, np.minimum(f * 4 * lfo, 6000), 0.15)
    return y * adsr(dur, 0.6, 0.5, 0.85, 0.5)


def synth_bass(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    x = osc_saw(np.full(len(t), f)) + 0.6 * osc_pulse(np.full(len(t), f / 2), 0.5)
    cut = np.minimum(f * 3 + 2200 * np.exp(-t / 0.12), 12000)
    y = ladder(x * 0.6, cut, 0.3)
    return softclip(y * 1.5, 1.2) * adsr(dur, 0.003, 0.3, 0.7, 0.05)


def bass_808(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    fr = f * (1 + 0.6 * np.exp(-t / 0.025))
    x = osc_sine(fr) * exp_env(dur, 3.2)
    x = softclip(x * 1.8, 1.4)
    c = filt(noise(len(t), midi), "hp", 1500) * exp_env(dur, 0.005) * 0.1
    return (x + c) * adsr(dur, 0.002, 0.05, 1, 0.08)


def acid_303(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    x = osc_saw(np.full(len(t), f))
    cut = f * 1.5 + 2800 * np.exp(-t / 0.18)
    y = ladder(x * 0.7, cut, 0.82)
    return softclip(y * 2.0, 1.5) * adsr(dur, 0.003, 0.2, 0.75, 0.05)


def reese(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    x = osc_saw(np.full(len(t), f * 2 ** (0.18 / 12))) + osc_saw(np.full(len(t), f * 2 ** (-0.18 / 12)), ph0=0.3)
    y = ladder(x * 0.5, np.full(len(t), min(f * 6, 2500)), 0.2)
    return softclip(y * 1.6, 1.3) * adsr(dur, 0.01, 0.1, 0.95, 0.15)


def fm_epiano(midi, dur, bright=1.0, sr=SR):
    """DX7 'E.Piano 1'-style: two carrier/modulator pairs (1:1 body, 1:14 tine)."""
    t = t_axis(dur, sr)
    f = hz(midi)
    key_scale = np.clip(1.2 - (midi - 48) / 60, 0.4, 1.3)
    m1 = osc_sine(np.full(len(t), f)) * (1.8 * bright * key_scale) * exp_env(dur, 1.6)
    body = np.sin(TWO_PI * f * t + m1) * exp_env(dur, 3.6 - (midi - 40) / 30)
    m2 = osc_sine(np.full(len(t), 14 * f)) * (2.2 * bright) * exp_env(dur, 0.25)
    tine = np.sin(TWO_PI * f * t + m2) * exp_env(dur, 0.7) * 0.35
    x = body + tine
    # slight tremolo-free; release declick
    return x * adsr(dur, 0.002, 0.05, 1, 0.1)


def theremin(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    vib = 0.009 * np.sin(TWO_PI * 5.6 * t) * np.clip((t - 0.15) / 0.5, 0, 1)
    f = hz(midi) * (1 + vib)
    ph = phase_from_freq(f, sr)
    x = np.sin(TWO_PI * ph) + 0.12 * np.sin(TWO_PI * 2 * ph) + 0.06 * np.sin(TWO_PI * 3 * ph)
    x = np.tanh(1.3 * x)
    return x * adsr(dur, 0.12, 0.2, 0.9, 0.25)


@njit(cache=True)
def _ks(n, period, decay, seed_buf, buzz, bridge):
    out = np.zeros(n)
    N = len(seed_buf)
    buf = seed_buf.copy()
    idx = 0
    prev = 0.0
    for i in range(n):
        v = buf[idx]
        nxt = buf[(idx + 1) % N]
        avg = decay * (0.5 * v + 0.5 * nxt)
        # jawari bridge: soft clip of the travelling wave against a curved bridge
        if bridge > 0:
            if avg > bridge:
                avg = bridge + (avg - bridge) * buzz
            elif avg < -bridge:
                avg = -bridge + (avg + bridge) * buzz
        buf[idx] = avg
        out[i] = v
        idx = (idx + 1) % N
    return out


def sitar(midi, dur, sr=SR, seed=22):
    f = hz(midi)
    N = max(2, int(round(sr / f)))
    r = rng(seed + midi)
    exc = r.uniform(-1, 1, N)
    x = _ks(int(dur * sr), N, 0.9985, exc, 0.25, 0.12)
    # buzz brightens: emphasise upper partials + sympathetic shimmer
    x = x + 0.6 * filt(np.abs(x) - np.mean(np.abs(x)), "hp", 2500)
    t = t_axis(dur, sr)
    sym = np.zeros(len(t))
    for k in (12, 19, 24):  # sympathetic strings at octave/fifth
        sym += osc_sine(np.full(len(t), f * 2 ** (k / 12) / 2)) * 0.05
    sym *= (1 - exp_env(dur, 0.6)) * exp_env(dur, 3.0)
    y = filt(x + sym, "peak", 3000, 1.0, 4)
    return np.tanh(2.5 * y / (np.max(np.abs(y)) + 1e-9)) / np.tanh(2.5)   # tame the pluck spike


def steel_drum(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    x = np.zeros(len(t))
    for r_, a, d in [(1, 1, 1.6), (2, 0.55, 1.1), (3, 0.3, 0.7), (4.02, 0.18, 0.5), (5.03, 0.08, 0.35)]:
        x += a * osc_sine(np.full(len(t), f * r_)) * exp_env(dur, d)
    # soft "ping" attack with a quick pitch blip
    x += 0.2 * osc_sine(f * 2 * (1 + 0.05 * np.exp(-t / 0.01))) * exp_env(dur, 0.08)
    return x * adsr(dur, 0.004, 0.02, 1, 0.05)


def music_box(midi, dur, tame=True, sr=SR):
    """Comb tine (clamped bar). Untamed partials 1 : 5.4 : 14.2 ring hard;
    the tamed voice keeps them quiet and softens the strike."""
    t = t_axis(dur, sr)
    f = hz(midi)
    parts = [(1, 1.0, 2.6), (5.40, 0.10 if tame else 0.45, 0.5), (14.2, 0.02 if tame else 0.25, 0.2), (2.0, 0.08, 1.2)]
    x = np.zeros(len(t))
    for r_, a, d in parts:
        if f * r_ < sr * 0.45:
            x += a * osc_sine(np.full(len(t), f * r_)) * exp_env(dur, d)
    click = filt(noise(len(t), midi), "bp", 3500, 1) * exp_env(dur, 0.004) * (0.03 if tame else 0.15)
    x = x + click
    x *= adsr(dur, 0.003 if tame else 0.0005, 0.01, 1, 0.05)
    if tame:
        x = filt(x, "highshelf", 4000, 0.7, -6)
        x = filt(x, "peak", 3000, 1.0, -3)
    return x


def chip_lead(midi, dur, duty=0.25, vib_delay=0.25, sr=SR):
    t = t_axis(dur, sr)
    vib = 0.01 * np.sin(TWO_PI * 6 * t) * (t > vib_delay)
    f = hz(midi) * (1 + vib)
    x = chip_pulse(f, duty)
    env = quantize_vol(adsr(dur, 0.002, 0.15, 0.7, 0.05))
    return x * env * 0.5


def chip_bass(midi, dur, sr=SR):
    f = np.full(int(dur * sr), hz(midi))
    x = chip_triangle(f)
    return x * adsr(dur, 0.001, 0.0, 1, 0.02) * 0.6


def brass_synth(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    x = osc_saw(np.full(len(t), f * 2 ** (0.05 / 12))) + osc_saw(np.full(len(t), f * 2 ** (-0.05 / 12)), ph0=0.4)
    fenv = adsr(dur, 0.08, 0.3, 0.6, 0.2)
    y = ladder(x * 0.5, np.minimum(f * (1.5 + 5 * fenv), 14000), 0.1)
    return y * adsr(dur, 0.05, 0.2, 0.9, 0.15)


def hoover(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi) * 2 ** (-np.exp(-t / 0.08) * 0.5)  # dive into the note
    x = np.zeros(len(t))
    for o in (-0.25, -0.1, 0.0, 0.12, 0.27):
        x += osc_pulse(f * 2 ** (o / 12), 0.2 + 0.15 * np.sin(TWO_PI * 0.7 * t + o * 9))
    x += 0.7 * osc_saw(f / 2)
    y = ladder(x * 0.25, np.full(len(t), min(hz(midi) * 10, 9000)), 0.15)
    return y * adsr(dur, 0.02, 0.3, 0.9, 0.2)


def pluck(midi, dur, sr=SR):
    t = t_axis(dur, sr)
    f = hz(midi)
    x = osc_saw(np.full(len(t), f * 2 ** (0.07 / 12))) + osc_saw(np.full(len(t), f * 2 ** (-0.07 / 12)), ph0=0.2)
    cut = f * 1.2 + 7000 * np.exp(-t / 0.06)
    y = ladder(x * 0.5, cut, 0.15)
    return y * exp_env(dur, 0.9)


def church_organ(midi, dur, sr=SR, seed=40):
    """Pipe organ principal chorus: 8' + 4' + 2' + mixture (2 2/3', 1 1/3'),
    a breathy 'chiff' on the attack, slow wind-in, in a stone-church reverb."""
    t = t_axis(dur, sr)
    f0 = hz(midi)
    r = rng(seed + midi)
    ranks = [(1, 1.0), (2, 0.55), (4, 0.3), (3, 0.22), (6, 0.12), (8, 0.1)]
    x = np.zeros(len(t))
    for ratio, a in ranks:
        f = f0 * ratio
        if f > 9000:
            continue
        # principal pipes: fundamental + soft harmonics, slight detune between ranks
        det = 1 + r.uniform(-0.0008, 0.0008)
        ph = r.uniform()
        x += a * (osc_sine(np.full(len(t), f * det), ph0=ph) + 0.25 * osc_sine(np.full(len(t), 2 * f * det), ph0=ph)
                  + 0.1 * osc_sine(np.full(len(t), 3 * f * det), ph0=ph))
    chiff = filt(noise(len(t), seed + midi), "bp", min(f0 * 4, 7000), 2.0) * exp_env(dur, 0.06) * 0.35
    wind = filt(noise(len(t), seed + 1), "bp", min(f0 * 2, 5000), 1.0) * 0.01
    x = x / 2.5 + chiff + wind
    x *= adsr(dur, 0.035, 0.05, 1, 0.12, sr)
    return x


def with_reverb(fn, decay=2.2, mix=0.3, damp=5000):
    from scipy import signal as _sig

    def g(midi, dur, **kw):
        x = fn(midi, dur, **kw)
        n = int(decay * SR)
        rr = np.random.default_rng(7)
        ir = rr.normal(size=n) * np.exp(-np.arange(n) / SR * 6.91 / decay)
        ir = filt(ir, "lp", damp)
        ir /= np.sqrt(np.sum(ir ** 2))
        wet = _sig.fftconvolve(x, ir)[: len(x)]
        return x * (1 - mix) + wet * mix * 0.7
    return g
