# Song-flavour kits from real recordings (G26, 2026-12-11): CC0 samples from
# VSCO 2 CE and VCSL (github.com/sgossner). Plain Python, no numpy.
#
#   python3 -I scripts/starter_kits/sampled_kits.py <libs dir with VSCO-2-CE/ and VCSL/> assets/kits [kit name...]
#
# For each kit: pick recordings about every 4-6 semitones, measure each one's
# real pitch (file names number octaves differently between libraries), retune
# it to the exact note, trim, normalise, and for sustained instruments bake a
# crossfaded loop so a held string keeps the note going.
import io, json, math, os, re, secrets, string, struct, subprocess, sys, wave, zipfile

NOTE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
NAMES = ['C', 'Cs', 'D', 'Ds', 'E', 'F', 'Fs', 'G', 'Gs', 'A', 'As', 'B']
note_name = lambda m: NAMES[m % 12] + str(m // 12 - 1)
hz = lambda m: 440.0 * 2 ** ((m - 69) / 12)

def parse_note(fname):
    m = re.search(r'_([A-G])(#|b)?(-?\d)(?=[_.])', fname)
    if not m: return None
    pc = NOTE[m.group(1)] + (1 if m.group(2) == '#' else -1 if m.group(2) == 'b' else 0)
    return pc % 12, int(m.group(3))

def read_wav(b):
    """Mono float samples and rate from WAV bytes (PCM 16/24/32 or float32, any channels)."""
    if b[:4] != b'RIFF' or b[8:12] != b'WAVE': raise ValueError('not a WAV')
    i, fmt, data = 12, None, None
    while i + 8 <= len(b):
        cid, size = b[i:i + 4], struct.unpack('<I', b[i + 4:i + 8])[0]
        body = b[i + 8:i + 8 + size]
        if cid == b'fmt ': fmt = body
        elif cid == b'data': data = body
        i += 8 + size + (size & 1)
    tag, ch, sr = struct.unpack('<HHI', fmt[:8]); bits = struct.unpack('<H', fmt[14:16])[0]
    if tag == 0xFFFE: tag = struct.unpack('<H', fmt[24:26])[0]
    w = bits // 8; n = len(data) // (w * ch); out = [0.0] * n
    if tag == 3 and bits == 32:
        vals = struct.unpack('<%df' % (n * ch), data[:n * ch * 4])
        for k in range(n): out[k] = sum(vals[k * ch:(k + 1) * ch]) / ch
    elif bits == 16:
        vals = struct.unpack('<%dh' % (n * ch), data[:n * ch * 2])
        for k in range(n): out[k] = sum(vals[k * ch:(k + 1) * ch]) / (ch * 32768.0)
    elif bits == 24:
        for k in range(n):
            s = 0
            for c in range(ch):
                o = (k * ch + c) * 3
                v = data[o] | (data[o + 1] << 8) | (data[o + 2] << 16)
                if v & 0x800000: v -= 1 << 24
                s += v
            out[k] = s / (ch * 8388608.0)
    elif bits == 32:
        vals = struct.unpack('<%di' % (n * ch), data[:n * ch * 4])
        for k in range(n): out[k] = sum(vals[k * ch:(k + 1) * ch]) / (ch * 2147483648.0)
    else: raise ValueError('unsupported WAV: tag %d bits %d' % (tag, bits))
    return out, sr

def wav_bytes(y, sr):
    b = io.BytesIO()
    with wave.open(b, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr)
        w.writeframes(b''.join(struct.pack('<h', max(-32767, min(32767, int(v * 32767)))) for v in y))
    return b.getvalue()

def detect_hz(y, sr, t0, lo_hz=40.0, hi_hz=2200.0):
    """YIN-style pitch over a 60 ms window starting at t0."""
    n = int(0.06 * sr); s = y[int(t0 * sr):int(t0 * sr) + 2 * n]
    if len(s) < 2 * n: s = y[-2 * n:]
    lmin, lmax = int(sr / hi_hz), min(n - 1, int(sr / lo_hz))
    d = [0.0] * (lmax + 2)
    for lag in range(lmin, lmax + 2):
        acc = 0.0
        for i in range(0, n, 2):
            e = s[i] - s[i + lag]; acc += e * e
        d[lag] = acc
    # cumulative mean normalised difference; first dip under 0.15, else the minimum
    run, cm = 0.0, [1.0] * (lmax + 2)
    for lag in range(1, lmax + 2):
        run += d[lag]
        cm[lag] = d[lag] * lag / run if run > 0 else 1.0
    best = None
    for lag in range(max(lmin, 2), lmax + 1):
        if cm[lag] < 0.15 and cm[lag] <= cm[lag - 1] and cm[lag] <= cm[lag + 1]: best = lag; break
    if best is None: best = min(range(max(lmin, 2), lmax + 1), key=lambda l: cm[l])
    a, b, c = d[best - 1], d[best], d[best + 1]
    den = a - 2 * b + c
    return sr / (best + (0.5 * (a - c) / den if den else 0.0))

def resample(y, ratio):
    """Read y at `ratio` speed (ratio > 1 raises the pitch), linear interpolation."""
    n = int(len(y) / ratio) - 1; out = [0.0] * max(0, n); pos = 0.0
    for i in range(len(out)):
        j = int(pos); f = pos - j
        out[i] = y[j] + (y[j + 1] - y[j]) * f
        pos += ratio
    return out

def trim_start(y, thresh=0.02):
    pk = max(abs(v) for v in y) or 1.0
    for i, v in enumerate(y):
        if abs(v) > thresh * pk: return y[max(0, i - 64):]
    return y

def normalise(y, peak=0.8):
    pk = max(abs(v) for v in y) or 1.0
    return [v / pk * peak for v in y]

def bake_loop(y, sr, f, start_frac=0.45, max_s=3.0, xfade_s=0.12):
    """Cut to at most max_s and bake a crossfaded sustain loop over whole cycles."""
    y = y[:int(max_s * sr)]
    n = len(y)
    ls = int(n * start_frac)
    period = sr / f
    span = (n - int(0.05 * sr)) - ls
    cycles = max(4, int(span / period))
    le = ls + int(round(cycles * period))
    if le > n - 1: le = ls + int(round((cycles - 1) * period))
    x = min(int(xfade_s * sr), (le - ls) // 3)
    out = y[:le]
    for i in range(x):   # the end of the loop fades into what precedes its start
        w = (i + 1) / x
        out[le - x + i] = out[le - x + i] * (1 - w) + y[ls - x + i] * w
    return out, ls, le

def fade_out(y, sr, s=0.08):
    m = min(len(y) // 3, int(s * sr))
    for i in range(m): y[len(y) - m + i] *= 1 - i / m
    return y

def honky(y, sr):
    """Honky-tonk: two copies 7 cents flat and 7 cents sharp (a badly tuned unison, centred on the note)."""
    up, dn = resample(y, 2 ** (7 / 1200)), resample(y, 2 ** (-7 / 1200))
    n = min(len(up), len(dn))
    return [up[i] + dn[i] for i in range(n)]

# name, repo, path regex, sustained?, octave shift (kit plays this many semitones
# above the guitar), max seconds, description, releaseMs, process
KITS = [
    ("Mountain King Bassoon", "VSCO-2-CE", r"Woodwinds/Bassoon/sus/.*_v2_1\.wav$", True, 0, 3.0,
     "Real bassoon. Try Grieg: In the Hall of the Mountain King, as written.", 150, None),
    ("Heroic French Horn", "VSCO-2-CE", r"Brass/F Horn/sus/.*_v3_1\.wav$", True, 0, 3.0,
     "Real French horn. Try heroic film fanfares and space-opera marches.", 220, None),
    ("Shark Cellos", "VSCO-2-CE", r"Strings/Cello Section/spic/.*_v2_RR1\.wav$", False, 0, 1.2,
     "Short, low cello section. Two slow alternating notes and everyone knows the shark is coming.", 120, None),
    ("Bumblebee Solo Violin", "VSCO-2-CE", r"Strings/Solo Violin/Arco Vib/.*_f\.wav$", True, 12, 3.0,
     "Real solo violin, an octave above the guitar. Try Rimsky-Korsakov: Flight of the Bumblebee.", 150, None),
    ("Ocarina", "VCSL", r"Ocarina, Typical/Sustains/Sus/[^/]*\.wav$", True, 12, 3.0,
     "Real clay ocarina, an octave above the guitar. Try adventure-game lullabies and folk tunes.", 150, None),
    ("Sneaky Tenor Sax", "VCSL", r"Tenor Saxophone/Non-Vibrato/.*_vl3_rr1\.wav$", True, 0, 3.0,
     "Real tenor saxophone. Try sneaky detective and lounge themes.", 150, None),
    ("FM Piano '89", "VCSL", r"TX81Z/FM Piano/.*_vl2\.wav$", False, 0, 2.5,
     "A real Yamaha TX81Z FM synth: the bell-like electric piano of 16-bit consoles.", 200, None),
    ("Ragtime Honky-Tonk Piano", "VSCO-2-CE", r"Keys/Upright Nr1/.*_mf_RR1\.wav$", False, 0, 3.0,
     "Detuned saloon upright. Try Joplin: The Entertainer, Maple Leaf Rag.", 250, honky),
]

def pick_files(paths, guitar_lo=40, guitar_hi=88, shift=0, spacing=3):
    """One recording every `spacing`+ semitones (by file name), within reach of the guitar's range."""
    cands = []
    for p in paths:
        pn = parse_note(os.path.basename(p))
        if pn: cands.append((pn[0] + 12 * (pn[1] + 1), p))   # nominal MIDI (octave may be off by one)
    best = {}   # one file per note: the loudest take (highest velocity/dynamic in the name)
    for m, p in cands:
        if m not in best or p > best[m]: best[m] = p
    cands = sorted(best.items())
    out, last = [], -99
    for m, p in cands:
        if m - last >= spacing: out.append((m, p)); last = m
    return out

def build_kit(libs, out_dir, spec):
    name, repo, rx, sustained, shift, max_s, desc, rel, process = spec
    allp = subprocess.run(['git', '-C', os.path.join(libs, repo), 'ls-tree', '-r', '--name-only', 'HEAD'],
                          capture_output=True, text=True).stdout.split('\n')
    paths = [p for p in allp if re.search(rx, p)]
    chosen = pick_files(paths)
    loaded = []
    for nominal, p in chosen:
        b = subprocess.run(['git', '-C', os.path.join(libs, repo), 'show', 'HEAD:' + p], capture_output=True, timeout=600).stdout
        y, sr = read_wav(b)
        y = trim_start(y)
        if len(y) < sr * 0.15: continue
        # Median over several windows: one window can land on a vibrato peak.
        dur = len(y) / sr
        ts = [min(dur * 0.7, 0.15 + 0.12 * k) for k in range(8)]
        fs = sorted(detect_hz(y, sr, t) for t in ts)
        f = math.exp(sum(math.log(v) for v in fs[2:6]) / 4)
        loaded.append((nominal, p, y, sr, f))
    # Libraries number octaves differently: take the octave offset most files agree on.
    # The detector can lock onto an overtone, so it only sets the fine tuning.
    offs = [12 * round((69 + 12 * math.log2(f / 440.0) - nominal) / 12) for nominal, _, _, _, f in loaded]
    offset = max(set(offs), key=offs.count) if offs else 0
    samples = []
    for nominal, p, y, sr, f in loaded:
        midi = nominal + offset
        det = 69 + 12 * math.log2(f / 440.0)
        det -= 12 * round((det - midi) / 12)          # fold the measurement into the right octave
        cents = 100 * (det - midi)
        if abs(cents) > 60:
            print(f"  skip {os.path.basename(p)}: measured {f:.1f} Hz, {cents:+.0f} c from {note_name(midi)}"); continue
        y = resample(y, 2 ** (-cents / 1200))   # retune to the exact note
        if process: y = process(y, sr)
        samples.append((midi, y, sr, os.path.basename(p), cents))
    if not samples: raise SystemExit(f"{name}: no usable samples")
    samples.sort(key=lambda s: s[0])
    print(f"  {name}: octave offset {offset:+d} vs file names")
    sounds, files = [], {}
    roots = [s[0] - shift for s in samples]   # the guitar note that plays each sample at its own pitch
    for i, (midi, y, sr, src, cents) in enumerate(samples):
        root = roots[i]
        lo = 40 if i == 0 else (roots[i - 1] + root) // 2 + 1
        hi = 88 if i == len(samples) - 1 else (root + roots[i + 1]) // 2
        if hi < lo: continue
        y = normalise(y)
        s = {"name": f"{name} {note_name(midi).replace('s', '#')}", "lo": lo, "hi": hi, "root": root,
             "followPitch": True, "gain": 1.0, "source": f"{repo}: {src} (retuned {-cents:+.0f} c)",
             "file": f"sounds/{note_name(midi)}.wav", "note": note_name(midi)}
        if sustained:
            y, ls, le = bake_loop(y, sr, hz(midi), max_s=max_s)
            s["loopStart"], s["loopEnd"] = ls, le
        else:
            y = fade_out(y[:int(max_s * sr)], sr)
        files[s["file"]] = wav_bytes(y, sr)
        sounds.append(s)
    pack = {"id": "gs_" + "".join(secrets.choice(string.ascii_letters + string.digits) for _ in range(16)),
            "name": name, "mode": "kit", "mix": 1.0, "sensitivityDb": -32.0,
            "author": "Versilian Studios (VSCO 2 CE)" if repo == "VSCO-2-CE" else "Versilian Community Sample Library (VCSL)",
            "licence": "guitar-speech-content-1", "version": 1, "sounds": sounds, "unmapped": 1, "tone": 1.0,
            "wah": 0.0, "glide": False, "glideMs": 12.0, "legato": False, "followLevel": False,
            "letRing": not sustained, "sourceUrl": f"https://github.com/sgossner/{repo}", "sourceLicence": "CC0",
            "kitType": "melodic", "category": "Instruments", "description": desc,
            "play": {"sustain": "hold", "releaseMs": rel} if sustained else {"releaseMs": rel}}
    path = os.path.join(out_dir, name + ".gspeak")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("manifest.json", json.dumps({"version": 1, "kind": "pack", "savedBy": "guitar-speak pack/1", "pack": pack}, indent=2))
        for k, v in files.items(): z.writestr(k, v)
    print(f"{name}: {len(sounds)} sounds ({', '.join(s['note'] for s in sounds)}), {os.path.getsize(path) // 1024} KB")

if __name__ == "__main__":
    libs, out = sys.argv[1], sys.argv[2]
    only = set(sys.argv[3:])
    for spec in KITS:
        if not only or spec[0] in only: build_kit(libs, out, spec)
