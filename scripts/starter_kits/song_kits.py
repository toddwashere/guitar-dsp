# Song-flavour instrument kits (G26, 2026-12-10): the guitar plays the notes,
# the kit gives the timbre. Everything is synthesised here (ours, no samples),
# in plain Python (no numpy), so it runs anywhere:
#
#   python3 -I scripts/starter_kits/song_kits.py assets/kits
#
# Sustained kits (pulse, organ, reed, whistle, brass) are made of whole
# cycles at an exact frequency, so the player can loop them seamlessly while
# the string rings. Plucked kits (harpsichord, banjo, sitar, pizzicato, steel
# drum, piano) play out. One sample every 6 semitones, E2..E6.
import json, math, os, random, secrets, string, struct, sys, wave, zipfile

SR = 48000
rng = random.Random(26)
hz = lambda m: 440.0 * 2 ** ((m - 69) / 12)
NOTE = ['C', 'Cs', 'D', 'Ds', 'E', 'F', 'Fs', 'G', 'Gs', 'A', 'As', 'B']
note_name = lambda m: NOTE[m % 12] + str(m // 12 - 1)

def table_for(f, amps):
    """One band-limited cycle: harmonic k has amplitude amps(k) (None = stop)."""
    n = 2048
    t = [0.0] * n
    k = 1
    while k * f < 18000:
        a = amps(k)
        if a is None: break
        if a:
            w = 2 * math.pi * k / n
            for i in range(n): t[i] += a * math.sin(w * i)
        k += 1
    pk = max(abs(v) for v in t) or 1.0
    return [v / pk for v in t]

def exact_freq(f, loop_s=0.4):
    """A frequency whose cycles fit a whole number of samples over the loop."""
    cycles = max(1, round(f * loop_s))
    length = round(cycles * SR / f)
    return cycles * SR / length, length

def render_table(tab, f, n, start_phase=0.0):
    out = [0.0] * n
    inc = f * len(tab) / SR
    ph = start_phase
    L = len(tab)
    for i in range(n):
        j = int(ph); fr = ph - j
        a = tab[j % L]; b = tab[(j + 1) % L]
        out[i] = a + (b - a) * fr
        ph += inc
        if ph >= L: ph -= L
    return out

def sustained(f0, amps, attack_s=0.01, body_s=1.6, chiff=0.0, breath=0.0, bright_attack=None):
    """Attack, then a steady body whose last loop_s seconds are a seamless loop."""
    f, loop_len = exact_freq(f0)
    n = int(body_s * SR)
    n = n - (n % loop_len) + loop_len          # loop region ends exactly at the end
    tab = table_for(f, amps)
    y = render_table(tab, f, n)
    if bright_attack:   # extra harmonics that fade in the first ~0.15 s (brass "blat")
        tb = table_for(f, bright_attack)
        yb = render_table(tb, f, int(0.25 * SR))
        for i, v in enumerate(yb): y[i] += v * 0.7 * math.exp(-i / (0.06 * SR))
    a = max(1, int(attack_s * SR))
    for i in range(min(a, n)): y[i] *= i / a
    if chiff:   # pipe "chiff": a short breathy noise at the start
        lp = 0.0
        for i in range(int(0.05 * SR)):
            lp += 0.25 * (rng.uniform(-1, 1) - lp)
            y[i] += chiff * lp * math.exp(-i / (0.012 * SR))
    loop_start = n - loop_len
    if breath:   # steady breath noise, periodic over the loop so the seam is clean
        raw = [rng.uniform(-1, 1) for _ in range(loop_len)]
        nz, lp = [0.0] * loop_len, 0.0
        for _ in range(2):   # twice round: the filter settles into a periodic state
            for i in range(loop_len):
                lp += 0.15 * (raw[i] - lp); nz[i] = lp
        for i in range(n): y[i] += breath * nz[(i - loop_start) % loop_len]
    return y, loop_start, n

def karplus(f, dur, bright=0.5, decay=0.996, pick_pos=0.13, buzz=0.0, body=None):
    """Plucked string (Karplus-Strong with fractional delay and pick position)."""
    n = int(dur * SR)
    d = SR / f - 0.5   # the two-point average in the loop adds half a sample
    N = int(d) + 2
    buf = [rng.uniform(-1, 1) for _ in range(N)]
    # brightness of the pluck: smooth the noise burst
    for _ in range(int((1 - bright) * 6)):
        buf = [(buf[i - 1] + buf[i] + buf[(i + 1) % N]) / 3 for i in range(N)]
    # pick position: comb out harmonics at 1/pick_pos
    p = max(1, int(pick_pos * N))
    buf = [buf[i] - buf[i - p] for i in range(N)]
    line = buf + [0.0] * 4
    L = len(line)
    out = [0.0] * n
    w = 0
    frac = d - int(d)
    prev = 0.0
    for i in range(n):
        r = (w - int(d)) % L
        r2 = (r - 1) % L
        x = line[r] * (1 - frac) + line[r2] * frac
        if buzz:   # sitar bridge (jawari): the string grazes it, a bright buzz
            if x > buzz: x = buzz + (x - buzz) * 0.3
            elif x < -buzz: x = -buzz + (x + buzz) * 0.3
        y = decay * (0.5 * (x + prev))
        prev = x
        line[w % L] = y
        out[i] = x
        w = (w + 1) % L
    if body: out = body(out)
    return out

def onepole_lp(x, fc):
    a = math.exp(-2 * math.pi * fc / SR); y = 0.0; o = []
    for v in x:
        y = (1 - a) * v + a * y; o.append(y)
    return o

def resonator(x, fc, q, mix):
    """A body resonance (biquad band-pass) mixed in."""
    w = 2 * math.pi * fc / SR; al = math.sin(w) / (2 * q)
    b0, b2, a0, a1, a2 = al, -al, 1 + al, -2 * math.cos(w), 1 - al
    x1 = x2 = y1 = y2 = 0.0; o = []
    for v in x:
        y = (b0 * v + b2 * x2 - a1 * y1 - a2 * y2) / a0
        x2, x1, y2, y1 = x1, v, y1, y
        o.append(v + mix * y)
    return o

def modal(f, dur, partials, strike_ms=2.0):
    """Struck tone: partials [(ratio, amp, decay_s)], soft mallet onset."""
    n = int(dur * SR); out = [0.0] * n
    for ratio, amp, dec in partials:
        fr = f * ratio
        if fr > 18000: continue
        w = 2 * math.pi * fr / SR; k = math.exp(-1 / (dec * SR))
        # recursive sine oscillator: cheap and exact
        s1, s2 = 0.0, -math.sin(w); c = 2 * math.cos(w); e = amp
        for i in range(n):
            s0 = c * s1 - s2; s2, s1 = s1, s0
            out[i] += e * s0; e *= k
    a = max(1, int(strike_ms / 1000 * SR))
    for i in range(min(a, n)): out[i] *= i / a
    return out

def fade_tail(y, s=0.08):
    m = min(len(y) // 3, int(s * SR))
    for i in range(m): y[len(y) - m + i] *= 1 - i / m
    return y

def normalise(y, peak=0.89):
    pk = max(abs(v) for v in y) or 1.0
    return [v / pk * peak for v in y]

def wav_bytes(y):
    import io
    b = io.BytesIO()
    with wave.open(b, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(b''.join(struct.pack('<h', max(-32767, min(32767, int(v * 32767)))) for v in y))
    return b.getvalue()

ROOTS = [40, 46, 52, 58, 64, 70, 76, 82, 88]   # E2 .. E6, every 6 semitones

def zones():
    out = []
    for i, r in enumerate(ROOTS):
        lo = 40 if i == 0 else r - 2
        hi = 88 if i == len(ROOTS) - 1 else ROOTS[i + 1] - 3
        out.append((r, lo, hi))
    return out

# ---- the instruments ------------------------------------------------------

def pulse_amps(duty):
    return lambda k: (2 / (math.pi * k)) * math.sin(math.pi * k * duty)

def nes(m):   # low strings: the 4-bit stepped triangle bass; above: 25% pulse lead
    f0 = hz(m)
    if m < 52:
        f, loop_len = exact_freq(f0)
        n = int(1.6 * SR); n = n - (n % loop_len) + loop_len
        y = []
        for i in range(n):
            ph = (i * f / SR) % 1.0
            tri = 1 - 4 * abs(ph - 0.5)            # -1..1
            y.append(round(tri * 7.5) / 7.5)        # 16 steps, like the chip
        y = onepole_lp(y, 9000)
        return y, n - loop_len, n
    return sustained(f0, pulse_amps(0.25), attack_s=0.002, body_s=1.4)

def pocket(m):   # handheld-console pulse: 12.5% on top, thin and a little dull
    f0 = hz(m)
    y, ls, le = sustained(f0, lambda k: pulse_amps(0.125)(k) * (1.0 if k * f0 < 6000 else 0.5), attack_s=0.002, body_s=1.4)
    return y, ls, le

def organ(m):   # principal 8' + octave 4' + twelfth + fifteenth + a little mixture
    f0 = hz(m)
    stops = {1: 1.0, 2: 0.7, 3: 0.35, 4: 0.45, 6: 0.18, 8: 0.2, 12: 0.08, 16: 0.08}
    return sustained(f0, lambda k: stops.get(k, 0.0), attack_s=0.04, body_s=1.6, chiff=0.35, breath=0.004)

def accordion(m):   # free reed: bright, odd-leaning, nasal
    f0 = hz(m)
    return sustained(f0, lambda k: (1 / k ** 0.9) * (1.0 if k % 2 else 0.55) * (1.4 if 3 <= k <= 6 else 1.0),
                     attack_s=0.03, body_s=1.6, breath=0.006)

def calliope(m):   # steam whistle: fundamental, a touch of 2nd/3rd, lots of breath
    f0 = hz(m)
    return sustained(f0, lambda k: {1: 1.0, 2: 0.12, 3: 0.08, 4: 0.03}.get(k, 0.0), attack_s=0.05, body_s=1.6,
                     chiff=0.5, breath=0.05)

def brass(m):   # 1980s synth brass: saw + pulse, a bright blat that settles
    f0 = hz(m)
    return sustained(f0, lambda k: (1 / k) * (1.0 if k * f0 < 2500 else 2500 / (k * f0)),
                     attack_s=0.03, body_s=1.6, bright_attack=lambda k: 1 / k)

def harpsichord(m):
    f = hz(m)
    y = karplus(f, 2.4, bright=0.95, decay=0.9985 if m < 64 else 0.997, pick_pos=0.08)
    return resonator(y, 2200, 1.5, 0.3), None, None

def banjo(m):
    f = hz(m)
    y = karplus(f, 1.6, bright=0.9, decay=0.992, pick_pos=0.2)
    return resonator(y, 420, 2.5, 0.9), None, None   # the drum-head twang

def sitar(m):
    f = hz(m)
    y = karplus(f, 2.6, bright=0.8, decay=0.9975, pick_pos=0.1, buzz=0.18)
    y = resonator(y, 1800, 3.0, 0.4)
    # a faint drone of sympathetic strings an octave up
    drone = modal(f * 2, 2.6, [(1, 0.05, 1.5), (1.5, 0.03, 1.2)], strike_ms=40)
    return [a + b for a, b in zip(y, drone)], None, None

def pizzicato(m):   # plucked violin/cello section: short, woody
    f = hz(m)
    y = karplus(f, 1.0, bright=0.55, decay=0.990, pick_pos=0.18)
    y = resonator(y, 600 if m < 60 else 1000, 1.2, 0.6)
    return onepole_lp(y, 5000), None, None

def steel_drum(m):   # tuned pan: fundamental, octave, octave+fifth; mellow mallet
    f = hz(m)
    return modal(f, 2.2, [(1, 1.0, 0.9), (2, 0.55, 0.6), (3, 0.3, 0.4), (4.02, 0.12, 0.25), (5.1, 0.05, 0.15)],
                 strike_ms=3), None, None

def felt_piano(m):   # soft, muffled upright with felt on the hammers
    f = hz(m)
    B = 0.0004   # string stiffness: partials go a little sharp
    parts = [(k * math.sqrt(1 + B * k * k), 1 / k ** 1.6, 1.8 / (1 + 0.5 * k)) for k in range(1, 12)]
    y = modal(f, 2.6, parts, strike_ms=6)
    return onepole_lp(y, 2400), None, None

def analog_arp(m):   # 1980s analog synth pluck: saw through a low-pass that snaps shut
    f = hz(m)
    n = int(1.3 * SR)
    tab = table_for(f, lambda k: 1 / k)
    sub = table_for(f / 2, lambda k: 1.0 if k == 1 else 0.0)
    y = render_table(tab, f, n); ys = render_table(sub, f / 2, n)
    out, s1, s2 = [0.0] * n, 0.0, 0.0
    for i in range(n):
        t = i / SR
        fc = 350 + 5200 * math.exp(-t / 0.12)             # filter envelope
        a = math.exp(-2 * math.pi * min(fc, f * 12 + 400) / SR)
        x = y[i] + 0.35 * ys[i]
        s1 = (1 - a) * x + a * s1; s2 = (1 - a) * s1 + a * s2   # 12 dB/oct
        out[i] = s2 * math.exp(-t / 0.5) * min(1.0, i / (0.002 * SR))
    return out, None, None

def poly_lead(m):   # bright 1980s polysynth lead: saw plus a hollow square an octave up
    f0 = hz(m)
    return sustained(f0, lambda k: (1 / k) * (1.0 if k * f0 < 6000 else 6000 / (k * f0))
                     + (0.5 / k if k % 4 == 2 else 0.0), attack_s=0.008, body_s=1.6)

def bhills(m):   # punchy 1980s funk-synth lead: two detuned pulse waves, a filter that blips shut
    f = hz(m)
    n = int(1.2 * SR)
    pa = pulse_amps(0.42)
    ya = render_table(table_for(f * 1.0035, pa), f * 1.0035, n)
    yb = render_table(table_for(f / 1.0035, pa), f / 1.0035, n, start_phase=0.37)
    out, s1, s2 = [0.0] * n, 0.0, 0.0
    for i in range(n):
        t = i / SR
        fc = 1100 + 5200 * math.exp(-t / 0.07)            # the "blip"
        a = math.exp(-2 * math.pi * min(fc, f * 14 + 600) / SR)
        x = 0.5 * (ya[i] + yb[i])
        s1 = (1 - a) * x + a * s1; s2 = (1 - a) * s1 + a * s2
        env = (0.65 + 0.35 * math.exp(-t / 0.12)) * math.exp(-t / 1.4)
        out[i] = s2 * env * min(1.0, i / (0.002 * SR))
    return out, None, None

def whistle(m):   # a person whistling: almost a pure tone, a breath of air; an octave above the guitar
    f0 = hz(m + 12)
    return sustained(f0, lambda k: {1: 1.0, 2: 0.04, 3: 0.015}.get(k, 0.0), attack_s=0.04, body_s=1.6, breath=0.02)

KITS = [
    # name, builder, description, releaseMs, tone
    ("1-Up Pulse", nes, "Console chip lead: 25% pulse on the top strings, the stepped triangle bass on the low ones. Try 1980s platformer themes.", 60, 1.0),
    ("Korobeiniki Pocket Pulse", pocket, "Handheld-console 12.5% pulse. Korobeiniki is the Russian folk song every falling-blocks game borrowed.", 60, 0.9),
    ("Toccata Pipe Organ", organ, "Cathedral pipe organ (principal, octave, mixture). Try Bach: Toccata and Fugue in D minor.", 450, 1.0),
    ("Bach Harpsichord", harpsichord, "Bright plucked harpsichord. Try Bach minuets and preludes.", 150, 1.0),
    ("Mountain King Pizzicato", pizzicato, "Plucked string section. Try Grieg: In the Hall of the Mountain King.", 120, 1.0),
    ("Steel Drum", steel_drum, "Caribbean steel pan. Try calypso, island and holiday tunes.", 200, 1.0),
    ("Sitar", sitar, "Sitar with the buzzing bridge and a faint sympathetic drone.", 200, 1.0),
    ("Banjo", banjo, "Bright five-string banjo twang. Try bluegrass and folk.", 120, 1.0),
    ("Accordion", accordion, "Free-reed accordion. Try a Paris café waltz or a polka.", 120, 0.85),
    ("Calliope", calliope, "Steam calliope whistles: carnival, circus, carousel.", 150, 0.9),
    ("Synth Brass '84", brass, "1980s polysynth brass stabs. Try arena-rock and synth-pop riffs.", 180, 0.8),
    ("Cozy Felt Piano", felt_piano, "Soft felt piano, gentle and muffled. Try calm game and film themes.", 300, 1.0),
    ("Spooky Analog Arp", analog_arp, "Analog synth pluck with a snapping filter. Play quick repeating arpeggios for 1980s sci-fi horror.", 150, 1.0),
    ("Polysynth Lead '85", poly_lead, "Bright 1980s synth-pop lead. Try the big synth hooks of the era.", 150, 0.9),
    ("Beverly Hills Synth", bhills, "Punchy 1980s funk-synth lead: detuned pulse waves with a filter blip. Play short, choppy notes with gaps between them.", 90, 1.0),
    ("Western Whistle", whistle, "A lone whistler, an octave above the guitar. Try spaghetti-western themes.", 150, 1.0),
]

def build(out_dir, only=None):
    for name, fn, desc, rel, tone in KITS:
        if only and name not in only: continue
        sounds, files = [], {}
        for root, lo, hi in zones():
            y, ls, le = fn(root)
            if ls is None:
                y = fade_tail(y)
            # one level across the kit: normalise each to the same peak
            y = normalise(y, 0.8)
            fname = f"sounds/{note_name(root)}.wav"
            files[fname] = wav_bytes(y)
            s = {"name": f"{name} {note_name(root).replace('s', '#')}", "lo": lo, "hi": hi, "root": root,
                 "followPitch": True, "gain": 1.0, "source": "synthesised (scripts/starter_kits/song_kits.py)",
                 "file": fname, "note": note_name(root)}
            if ls is not None: s["loopStart"] = ls; s["loopEnd"] = le
            sounds.append(s)
        sustained_kit = any("loopStart" in s for s in sounds)
        pack = {"id": "gs_" + "".join(secrets.choice(string.ascii_letters + string.digits) for _ in range(16)),
                "name": name, "mode": "kit", "mix": 1.0, "sensitivityDb": -32.0,
                "author": "Guitar Speech (synthesised)", "licence": "guitar-speech-content-1", "version": 1,
                "sounds": sounds, "unmapped": 1, "tone": tone, "wah": 0.0, "glide": False, "glideMs": 12.0,
                "legato": False, "followLevel": False, "letRing": not sustained_kit, "sourceUrl": "",
                "sourceLicence": "CC0", "kitType": "melodic", "category": "Instruments", "description": desc,
                "play": {"sustain": "hold", "releaseMs": rel} if sustained_kit else {"releaseMs": rel}}
        manifest = {"version": 1, "kind": "pack", "savedBy": "guitar-speak pack/1", "pack": pack}
        path = os.path.join(out_dir, name + ".gspeak")
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("manifest.json", json.dumps(manifest, indent=2))
            for fn_, b in files.items(): z.writestr(fn_, b)
        print(f"{name}: {len(sounds)} sounds, {os.path.getsize(path) // 1024} KB")

if __name__ == "__main__":
    build(sys.argv[1] if len(sys.argv) > 1 else ".", set(sys.argv[2:]) or None)
