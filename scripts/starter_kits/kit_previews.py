# Listening previews and "Try:" hints for the bundled kits (G26 batch 5).
# Plain Python plus the `lame` command; no numpy.
#
#   python3 -I scripts/starter_kits/kit_previews.py assets/kits [kit name...]
#
# For each kit: play a short phrase through it the way a guitar would (each
# note picks its zone, follow-pitch sounds are re-pitched, sustained sounds
# loop and then fade), encode it as mono 96 kbps MP3, and store it inside the
# .gspeak as preview.mp3 (manifest "preview"), which the ▶ in the Sounds list
# plays. Pitched kits also get "try": the phrase as frets on one string.
#
# Phrases are original, or public-domain melodies (Grieg, Bach / Petzold,
# Rimsky-Korsakov, Joplin, the folk song Korobeiniki). Kit names may nod to a
# film or game genre, but no phrase follows a copyrighted theme: keep it that
# way when adding one. Effect kits play each of their sounds once.
#
# The kit generators (song_kits.py, sampled_kits.py, demogorgon.py) rewrite
# kits from scratch: run this script again afterwards.
import io, json, math, os, struct, subprocess, sys, tempfile, time, wave, zipfile

SR = 44100
FIXED_TIME = (2026, 12, 11, 0, 0, 0)   # zip entry times: re-runs don't change unchanged kits
MAX_S = 20.0

# Phrases: (tempo bpm, [(midi, beats), ...]); midi None = rest. These are the
# guitar's notes (a kit that sounds an octave up still gets guitar notes).
ORIGINAL_UP = (120, [(45, .5), (48, .5), (50, .5), (52, 1), (50, .5), (48, .5), (45, 1.5)])
PHRASES = {
    "Mountain King Pizzicato": (150, [(40, .5), (42, .5), (43, .5), (45, .5), (47, .5), (43, .5), (47, 1),
                                      (46, .5), (42, .5), (46, 1), (45, .5), (41, .5), (45, 1)]),
    "Mountain King Bassoon":   (130, [(40, .5), (42, .5), (43, .5), (45, .5), (47, .5), (43, .5), (47, 1),
                                      (46, .5), (42, .5), (46, 1), (45, .5), (41, .5), (45, 1)]),
    "Toccata Pipe Organ":      (70,  [(69, .25), (67, .25), (69, 1.5), (None, .5), (67, .25), (65, .25), (64, .25),
                                      (62, .25), (61, 1), (62, 2)]),
    "Bach Harpsichord":        (110, [(62, .5), (55, .25), (57, .25), (59, .25), (60, .25), (62, .5), (55, .5), (55, .5),
                                      (64, .5), (60, .25), (62, .25), (64, .25), (66, .25), (67, .5)]),
    "Bumblebee Solo Violin":   (160, [(64, .25), (63, .25), (62, .25), (61, .25), (62, .25), (61, .25), (60, .25), (59, .25),
                                      (60, .25), (59, .25), (58, .25), (57, .25), (58, .25), (57, .25), (56, .25), (55, .25), (52, 1)]),
    "Korobeiniki Pocket Pulse": (140, [(64, 1), (59, .5), (60, .5), (62, 1), (60, .5), (59, .5), (57, 1), (57, .5), (60, .5),
                                       (64, 1), (62, .5), (60, .5), (59, 1.5)]),
    "Ragtime Honky-Tonk Piano": (100, [(62, .25), (63, .25), (64, .25), (72, .5), (64, .25), (72, .5), (64, .25), (72, 1.25),
                                       (72, .25), (74, .25), (75, .25), (76, .25), (72, .25), (74, .25), (76, .5), (71, .25), (74, .5), (72, 1)]),
    "Shark Cellos":            (100, [(40, .5), (43, .5), (40, .5), (46, 1), (45, .5), (43, .5), (40, 1.5)]),
    "Spooky Analog Arp":       (140, [(45, .25), (52, .25), (57, .25), (60, .25), (64, .25), (60, .25), (57, .25), (52, .25),
                                      (45, .25), (52, .25), (57, .25), (60, .25), (64, .25), (60, .25), (57, .25), (52, .25), (45, 1)]),
    "Polysynth Lead '85":      (130, [(64, .5), (64, .5), (66, .5), (69, 1), (71, .5), (69, .5), (66, 1), (64, 1.5)]),
    "Synth Brass '84":         (120, [(52, .75), (52, .25), (None, .5), (55, .5), (57, 1), (None, .5), (52, .5), (59, 1.5)]),
    "Beverly Hills Synth":     (118, [(60, .5), (None, .25), (63, .25), (65, .5), (60, .25), (67, .5), (65, .25), (63, .5), (60, 1)]),
    "Western Whistle":         (80,  [(57, 1), (60, .5), (62, .5), (64, 2), (62, .5), (60, .5), (57, 2)]),
    "Ocarina":                 (100, [(64, .5), (62, .5), (60, 1), (62, .5), (64, .5), (67, 1), (64, .5), (62, .5), (60, 2)]),
    "Sneaky Tenor Sax":        (100, [(52, .5), (55, .5), (57, .5), (58, .25), (57, .25), (55, .5), (52, 1), (50, .5), (52, 1.5)]),
    "Heroic French Horn":      (90,  [(45, .5), (49, .5), (52, 1), (52, .5), (54, .5), (56, 1), (57, 2)]),
    "1-Up Pulse":              (150, [(59, .25), (62, .25), (67, .25), (71, .5), (67, .25), (62, .25), (71, 1)]),
    "Steel Drum":              (120, [(60, .5), (64, .5), (67, .5), (64, .25), (62, .25), (60, .5), (67, .5), (64, 1)]),
    "Calliope":                (150, [(67, .75), (66, .25), (67, .5), (64, .5), (60, 1), (62, .5), (64, .5), (62, .5), (60, 1.5)]),
}

STRINGS = [("low E", 40), ("A", 45), ("D", 50), ("G", 55), ("B", 59), ("high E", 64)]


def tab(notes):
    """The phrase as frets: on one string when it fits in frets 0-12 (the string
    with the lowest frets), else string+fret per note (A0 D2 G4...)."""
    ns = [n for n, _ in notes if n is not None][:10]
    if not ns: return None
    best = None
    for name, open_note in STRINGS:
        fr = [n - open_note for n in ns]
        if min(fr) >= 0 and max(fr) <= 12 and (best is None or max(fr) < best[1]):
            best = (name, max(fr), fr)
    if best:
        return f"{best[0]} string: " + " ".join(str(f) for f in best[2])
    short = {"low E": "E", "A": "A", "D": "D", "G": "G", "B": "B", "high E": "e"}
    out = []
    for n in ns:   # lowest string that reaches the note within 7 frets
        for name, open_note in STRINGS:
            if 0 <= n - open_note <= 7 or (name == "high E" and n >= open_note):
                out.append(f"{short[name]}{n - open_note}"); break
    return " ".join(out)


def fit_range(notes, lo, hi):
    """Shift the phrase by octaves so its notes land on the kit's notes."""
    ns = [n for n, _ in notes if n is not None]
    for k in (0, 12, -12, 24, -24):
        if all(lo <= n + k <= hi for n in ns):
            return [(None if n is None else n + k, b) for n, b in notes]
    return notes


sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sampled_kits import read_wav   # any PCM / float WAV -> mono floats, rate


def render_note(sound, y, sr, midi, dur):
    """One note as the kit would play it, at SR: re-pitched if it follows pitch, looped while held."""
    rate = (2 ** ((midi - sound["root"]) / 12) if sound.get("followPitch") else 1.0) * sr / SR
    ls, le = sound.get("loopStart"), sound.get("loopEnd")
    looped = ls is not None and le is not None and le > ls
    tail = 0.15 if looped else 1.4
    n = int((dur + tail) * SR)
    out, pos = [], 0.0
    g = float(sound.get("gain", 1.0))
    for _ in range(n):
        if looped and pos >= le: pos -= (le - ls)
        j = int(pos)
        if j + 1 >= len(y): break
        out.append((y[j] + (y[j + 1] - y[j]) * (pos - j)) * g)
        pos += rate
    hold = int(dur * SR)
    if looped:
        rel = int(0.12 * SR)
        for i in range(hold, len(out)): out[i] *= max(0.0, 1 - (i - hold) / rel)
    else:   # one-shots: fade the last 0.3 s instead of cutting (long stingers)
        f = min(len(out), int(0.3 * SR))
        for i in range(f): out[len(out) - 1 - i] *= i / f
    return out


def zone(sounds, midi):
    for s in sounds:
        if s["lo"] <= midi <= s["hi"]: return s
    return None


def build_events(pack, sounds):
    """[(start s, midi, dur s)] and the hint text (None for effect kits)."""
    name = pack["name"]
    pitched = pack.get("kitType") == "melodic" or all(s.get("followPitch") for s in sounds)
    if "riff" in pack:            # riff kits play their riff whatever you pluck
        notes = [(m, .5) for m in pack["riff"][:16]]
        tempo, hint = 160, "each pluck plays the next riff note"
        evs, t = [], 0.0
        for m, b in notes:
            d = b * 60 / tempo; evs.append((t, m, d)); t += d
        # the riff player starts each note on a pluck; the zone is the riff note's
        return evs, hint
    if pitched:
        tempo, notes = PHRASES.get(name, ORIGINAL_UP)
        notes = fit_range(notes, min(s["lo"] for s in sounds), max(s["hi"] for s in sounds))
        evs, t = [], 0.0
        while t < 5.0:                      # short phrases play twice
            for m, b in notes:
                d = b * 60 / tempo
                if m is not None: evs.append((t, m, d))
                t += d
            t += 0.25
        return evs, tab(notes)
    # Effect kits: every sound once, low to high, at its own note.
    evs, t = [], 0.0
    for s in sorted(sounds, key=lambda s: s["lo"]):
        if t > MAX_S - 2.5: break
        evs.append((t, s["lo"], 0.6)); t += 0.8
    return evs, None   # effect kits: the fret chart on screen already shows where each sound is


def render(path):
    z = zipfile.ZipFile(path)
    m = json.loads(z.read("manifest.json")); pack = m.get("pack", m)
    sounds = pack["sounds"]
    audio = {s["file"]: read_wav(z.read(s["file"])) for s in sounds}
    evs, hint = build_events(pack, sounds)
    total = max(t + d for t, _, d in evs) + 1.8
    mix = [0.0] * int(min(total, MAX_S) * SR)
    for t, midi, d in evs:
        s = zone(sounds, midi)
        if s is None: continue
        y, sr = audio[s["file"]]
        note = render_note(s, y, sr, midi, d)
        o = int(t * SR)
        for i, v in enumerate(note):
            if o + i >= len(mix): break
            mix[o + i] += v
    # Fade the end; normalise so peaks land near -4 dBFS, with a soft knee above half scale.
    f = int(0.3 * SR)
    for i in range(min(f, len(mix))): mix[len(mix) - 1 - i] *= i / f
    pk = max(abs(v) for v in mix) or 1.0
    k = 0.7 / pk
    def knee(x):   # continuous: straight up to 0.5, then a tanh curve
        a = abs(x)
        return x if a <= 0.5 else math.copysign(0.5 + 0.3 * math.tanh((a - 0.5) / 0.3), x)
    mix = [knee(v * k) for v in mix]
    return mix, len(mix) / SR, hint, m


def encode_mp3(mix):
    with tempfile.TemporaryDirectory() as d:
        wav_p, mp3_p = os.path.join(d, "p.wav"), os.path.join(d, "p.mp3")
        with wave.open(wav_p, "wb") as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
            w.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, int(v * 32767)))) for v in mix))
        subprocess.run(["lame", "--quiet", "-m", "m", "-b", "96", wav_p, mp3_p], check=True)
        return open(mp3_p, "rb").read()


def add_preview(path):
    mix, secs, hint, m = render(path)
    data = encode_mp3(mix)
    if "pack" not in m: raise ValueError(f"{path}: no pack in manifest")
    pack = m["pack"]
    pack["preview"] = {"file": "preview.mp3", "seconds": round(secs, 1), "format": "mp3"}
    if hint: pack["try"] = hint
    else: pack.pop("try", None)
    tmp = path + ".tmp"
    with zipfile.ZipFile(path) as zin, zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as zout:
        zout.writestr(zipfile.ZipInfo("manifest.json", date_time=FIXED_TIME), json.dumps(m, indent=2), compress_type=zipfile.ZIP_DEFLATED)
        for item in zin.infolist():
            if item.filename in ("manifest.json", "preview.mp3"): continue
            zout.writestr(item, zin.read(item.filename))
        zout.writestr(zipfile.ZipInfo("preview.mp3", date_time=FIXED_TIME), data, compress_type=zipfile.ZIP_STORED)
    os.replace(tmp, path)
    return secs, len(data), hint


if __name__ == "__main__":
    folder = sys.argv[1]
    only = set(sys.argv[2:])
    for f in sorted(os.listdir(folder)):
        if not f.endswith(".gspeak") or (only and f[:-7] not in only): continue
        secs, n, hint = add_preview(os.path.join(folder, f))
        print(f"{f[:-7]:28s} {secs:5.1f}s {n // 1024:4d} KB  try: {hint}")
