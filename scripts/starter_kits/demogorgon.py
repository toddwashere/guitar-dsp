# Demogorgon: a dark analog-style arpeggio synth Speak Kit (CC0, synthesised here).
#
# The sound of an early-80s analog polysynth arpeggio: two detuned sawtooths and
# a square sub-octave, a 4-pole resonant low-pass whose cutoff snaps open on each
# pluck and closes down, slow analog pitch drift, light chorus, a dark echo and a
# long dark room. Rendered at its true pitch on 7 roots across the neck (every
# 7 semitones, so the app never shifts a sound more than 3-4 semitones), so the
# filter colour stays the same from the low E to the 24th fret.
#
# Writes assets/kits/Demogorgon.gspeak directly, in the same layout PackStore::save
# writes (manifest.json + 24-bit mono sounds/<note>.wav, levelled the way
# tools/kit_builder does). Also writes a short preview WAV.
#
#   python3 scripts/starter_kits/demogorgon.py <out dir> [preview.wav]
import json, sys, io, zipfile, time, numpy as np, soundfile as sf
from scipy.signal import butter, sosfilt

SR = 48000
NAME = 'Demogorgon'
ROOTS = [40, 47, 54, 61, 68, 75, 82]          # E2 B2 F#3 C#4 G#4 D#5 A#5
LO, HI = 40, 88
DUR = 3.4                                      # note body ~1.3 s + echo/room tail
rng = np.random.default_rng(1983)
T = lambda d: np.arange(int(d * SR)) / SR
hz = lambda m: 440 * 2 ** ((m - 69) / 12)
NAMES = ['C', 'Cs', 'D', 'Ds', 'E', 'F', 'Fs', 'G', 'Gs', 'A', 'As', 'B']
PRETTY = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
note_file = lambda m: NAMES[m % 12] + str(m // 12 - 1)
note_pretty = lambda m: PRETTY[m % 12] + str(m // 12 - 1)

def saw(f):
    """Band-limited sawtooth (additive up to 18 kHz) for a frequency array f."""
    ph = 2 * np.pi * np.cumsum(f) / SR
    kmax = int(18000 / np.max(f))
    y = np.zeros_like(ph)
    for k in range(1, kmax + 1):
        y += np.sin(k * ph) / k
    return y * (2 / np.pi)

def square(f):
    ph = 2 * np.pi * np.cumsum(f) / SR
    kmax = int(18000 / np.max(f))
    y = np.zeros_like(ph)
    for k in range(1, kmax + 1, 2):
        y += np.sin(k * ph) / k
    return y * (4 / np.pi)

def ladder(x, fc, res):
    """4-pole Moog-style low-pass with a cutoff per sample (Huovilainen-lite)."""
    g = 1 - np.exp(-2 * np.pi * np.clip(fc, 20, 0.45 * SR) / SR)
    y = np.empty_like(x); s1 = s2 = s3 = s4 = 0.0
    for i in range(len(x)):
        gi = g[i]
        u = np.tanh(x[i] - res * s4)
        s1 += gi * (u - s1); s2 += gi * (s1 - s2); s3 += gi * (s2 - s3); s4 += gi * (s3 - s4)
        y[i] = s4
    return y

def voice(m):
    f0 = hz(m); t = T(DUR); n = len(t)
    # slow analog drift + a tiny pitch "settle" on the attack
    drift = 1 + 0.0015 * np.sin(2 * np.pi * 0.37 * t + rng.uniform(0, 6)) + 0.0008 * np.sin(2 * np.pi * 1.3 * t)
    settle = 1 + 0.004 * np.exp(-t * 40)
    f = f0 * drift * settle
    osc = 0.5 * saw(f * 2 ** (7 / 1200)) + 0.5 * saw(f * 2 ** (-7 / 1200)) + 0.32 * square(f / 2)
    osc += 0.02 * rng.standard_normal(n)                      # a breath of noise
    # filter: snaps open on the pluck and closes over ~0.4 s; tracks the key a little
    base = 650 * (f0 / 130.8) ** 0.55
    fc = base * (1 + 4.2 * np.exp(-t / 0.22) + 0.35 * np.exp(-t / 1.2))
    y = ladder(osc * 0.6, fc, 2.3)
    y = np.tanh(1.6 * y) / np.tanh(1.6)
    # amp: instant attack, decay to a held level, then fade (the note body)
    amp = np.minimum(1, t / 0.004) * (0.55 + 0.45 * np.exp(-t / 0.35))
    amp *= np.clip((1.35 - t) / 0.45, 0, 1) ** 1.5
    return y * amp

def chorus(y, depth_ms=2.2, rate=0.6):
    t = T(len(y) / SR); d = (6 + depth_ms * np.sin(2 * np.pi * rate * t)) * SR / 1000
    idx = np.arange(len(y)) - d
    return 0.78 * y + 0.32 * np.interp(idx, np.arange(len(y)), y, left=0)

def echo(y, ms=345, fb=0.33, wet=0.28):
    d = int(ms * SR / 1000); out = y.copy(); tap = y.copy()
    lp = butter(1, 2200, fs=SR, output='sos')
    for k in range(1, 6):
        tap = sosfilt(lp, tap) * fb if k > 1 else sosfilt(lp, tap)
        seg = np.zeros_like(y); seg[d * k:] = tap[:len(y) - d * k]; out += wet * seg
    return out

def room(y, tail=2.6, wet=0.30):
    n = int(tail * SR); tt = np.arange(n) / SR
    ir = rng.standard_normal(n) * np.exp(-tt * 6.9 / tail)
    ir = sosfilt(butter(2, 2800, fs=SR, output='sos'), ir)
    ir[:int(0.012 * SR)] = 0                                  # pre-delay
    w = np.convolve(y, ir)[:len(y)]
    return y + wet * w / (np.max(np.abs(w)) + 1e-12) * np.max(np.abs(y))

def level(v, spec_gain=0.7, target=-14.0):
    """Same levelling as tools/kit_builder: loudest 300 ms to -14 dB, peak cap 0.95."""
    w = int(0.3 * SR); c = np.cumsum(np.concatenate([[0], v.astype(np.float64) ** 2]))
    best = np.max((c[w:] - c[:-w]) / w); loud = 10 * np.log10(best + 1e-12)
    g = min(10 ** ((target - loud) / 20), 0.95 / max(1e-6, np.max(np.abs(v))))
    return float(g * spec_gain / 0.8)

def hash64(s):
    r = 0
    for c in s: r = (r * 101 + ord(c)) & ((1 << 64) - 1)
    return r

def id_from_seed(seed):   # Pack::idFromSeed
    A = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789'
    a, b = hash64(seed), hash64(seed + '#gs'); s = 'gs_'
    for i in range(16):
        if i < 8: s += A[a % 62]; a //= 62
        else: s += A[b % 62]; b //= 62
    return s

def build(out_dir, preview=None):
    sounds, wavs = [], {}
    for i, r in enumerate(ROOTS):
        y = room(echo(chorus(voice(r))))
        fo = int(0.25 * SR); y[-fo:] *= np.linspace(1, 0, fo)
        y = (y / np.max(np.abs(y)) * 0.89).astype(np.float32)
        lo = LO if i == 0 else (ROOTS[i - 1] + r) // 2 + 1
        hi = HI if i == len(ROOTS) - 1 else (r + ROOTS[i + 1]) // 2
        fn = 'sounds/%s.wav' % note_file(r)
        sounds.append(dict(name='Demogorgon ' + note_pretty(r), lo=lo, hi=hi, root=r, followPitch=True,
                           gain=level(y), source='synthesised (detuned saws + sub, resonant low-pass, echo, room)',
                           file=fn, note=note_file(r)))
        wavs[fn] = y
        print('%-16s %3d-%-3d %.1f s' % (sounds[-1]['name'], lo, hi, len(y) / SR))
    pack = dict(id=id_from_seed('starter/' + NAME), name=NAME, mode='kit', mix=1.0, sensitivityDb=-32.0,
                author='Guitar Speech (synthesised)', licence='guitar-speech-content-1', sourceLicence='CC0', version=1, sounds=sounds,
                unmapped=1, tone=0.9, wah=0.0, glide=False, glideMs=12.0, legato=False,
                followLevel=False, letRing=True, sourceUrl='')
    manifest = dict(version=1, kind='pack', savedBy='guitar-speak pack/1', pack=pack)
    path = '%s/%s.gspeak' % (out_dir, NAME)
    with zipfile.ZipFile(path, 'w') as z:
        z.writestr('manifest.json', json.dumps(manifest, indent=2), compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
        for fn, y in wavs.items():
            b = io.BytesIO(); sf.write(b, y, SR, subtype='PCM_24', format='WAV')
            z.writestr(fn, b.getvalue(), compress_type=zipfile.ZIP_STORED)
    print('wrote', path, pack['id'])
    if preview:
        render_preview(sounds, wavs, preview)

def render_preview(sounds, wavs, path):
    """An original A-minor / F arpeggio (not any existing tune), played the way the
    app does: nearest root, re-pitched, notes left to ring."""
    pat = [57, 60, 64, 69, 64, 60] * 2 + [53, 57, 60, 65, 60, 57] * 2 + [57, 60, 64, 69, 72, 69, 64, 60]
    step = 0.16; out = np.zeros(int((len(pat) * step + 3.5) * SR))
    for k, m in enumerate(pat):
        s = next(s for s in sounds if s['lo'] <= m <= s['hi'])
        y = wavs[s['file']]; r = 2 ** ((m - s['root']) / 12)
        x = np.interp(np.arange(0, len(y) - 1, r), np.arange(len(y)), y) * s['gain']
        i = int(k * step * SR); n = min(len(x), len(out) - i); out[i:i + n] += x[:n]
    sf.write(path, (out / np.max(np.abs(out)) * 0.9).astype(np.float32), SR, subtype='PCM_24')
    print('preview', path)

if __name__ == '__main__':
    t0 = time.time()
    build(sys.argv[1] if len(sys.argv) > 1 else 'assets/kits', sys.argv[2] if len(sys.argv) > 2 else None)
    print('%.0f s' % (time.time() - t0))
