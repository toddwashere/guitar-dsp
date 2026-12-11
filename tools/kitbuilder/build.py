"""Build Guitar Speech kits.  usage: python3 build.py [drums|melodic|all] [name-filter]"""
import json, os, sys, time
# --src DIR / --out DIR (or GS_KITS_SRC / GS_KITS_OUT): set before gs_kits is imported.
for flag, env in (("--src", "GS_KITS_SRC"), ("--out", "GS_KITS_OUT")):
    if flag in sys.argv:
        i = sys.argv.index(flag)
        os.environ[env] = sys.argv[i + 1]
        del sys.argv[i:i + 2]
from gs_kits import drums
from gs_kits.paths import OUT

def run(fns, flt):
    rep = []
    for fn in fns:
        if flt and flt not in fn.__name__:
            continue
        t = time.time()
        kit = fn()
        from gs_kits.common import write_kit
        sub = "Drums" if kit.kit_type == "drums" else "Instruments"
        r = write_kit(kit, os.path.join(OUT, sub))
        import add_previews
        add_previews.add_preview(r["path"])
        r["bytes"] = os.path.getsize(r["path"])
        r["secs"] = round(time.time() - t, 1)
        print(f"{r['name']:34s} {r['sounds']:3d} sounds {r['bytes']/1e6:6.2f} MB (budget {r['budget_mb']}) {r['secs']}s", flush=True)
        rep.append(r)
    return rep

if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    flt = sys.argv[2] if len(sys.argv) > 2 else None
    rep = []
    if what in ("drums", "all"):
        rep += run(drums.ALL_DRUM_KITS, flt)
    if what in ("melodic", "all"):
        from gs_kits import melodic
        rep += run(melodic.ALL_MELODIC_KITS, flt)
    os.makedirs(OUT, exist_ok=True)
    old = {}
    p = os.path.join(OUT, "report.json")
    if os.path.exists(p):
        old = {r["slug"]: r for r in json.load(open(p))}
    for r in rep:
        old[r["slug"]] = r
    json.dump(list(old.values()), open(p, "w"), indent=1)
