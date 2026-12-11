#!/usr/bin/env python3
"""B03: the product is Guitar Speech. Fails if the old name comes back in any
tracked file, or inside a bundled .gspeak kit's manifest.

Not checked (each for a reason):
  docs/plans/DECISIONS.md    the decision log is append-only history
  docs/factory/              other agents' task records
  docs/plans/B03-*.md, docs/research/gui-002-b03-*.md
                             the rename plan and inventory, which name the old name on purpose
Internal identifiers without the space (GuitarSpeak types, the guitarspeak
document UTI, GUITAR_SPEAK_* variables) wait for F06 (D42) and aren't matched.

Run: python3 -I scripts/ci/check_name.py   (also a ctest: product_name_check)
"""
import json, os, re, subprocess, sys, zipfile

OLD = re.compile("Guitar" + " Speak(?![a-z])")   # spelled apart so this file passes
SKIP = (re.compile(r"(^|/)DECISIONS\.md$"), re.compile(r"^docs/factory/"),
        re.compile(r"^docs/plans/B03-"), re.compile(r"^docs/research/gui-002-b03-"))

def main(root):
    files = subprocess.run(["git", "-C", root, "ls-files", "-z"], capture_output=True, check=True).stdout.decode().split("\0")
    bad = []
    for f in files:
        if not f or any(s.search(f) for s in SKIP): continue
        p = os.path.join(root, f)
        if not os.path.isfile(p): continue
        if f.endswith(".gspeak"):
            try:
                with zipfile.ZipFile(p) as z:
                    if OLD.search(z.read("manifest.json").decode("utf-8", "replace")): bad.append(f + " (manifest.json)")
            except (zipfile.BadZipFile, KeyError):
                pass
            continue
        with open(p, "rb") as fh: data = fh.read()
        if b"\0" in data[:4096]: continue   # binary
        for n, line in enumerate(data.decode("utf-8", "replace").splitlines(), 1):
            if OLD.search(line): bad.append(f"{f}:{n}: {line.strip()[:100]}")
    if bad:
        print(f"Old product name found in {len(bad)} place(s); it's Guitar Speech now:")
        for b in bad: print("  " + b)
        return 1
    print("product name check: OK")
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))))
