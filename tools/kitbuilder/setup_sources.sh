#!/bin/bash
# Clones the CC0 sample libraries the sampled kits are built from, as blobless
# sparse clones under ${GS_KITS_SRC:-./src}. Nothing big downloads here except
# Virtuosity Drums' Samples folder: build.py fetches the other libraries' files
# one by one as it needs them (fetch.sh).
set -euo pipefail
SRC="${GS_KITS_SRC:-src}"
mkdir -p "$SRC"
clone() {   # url dir [sparse folder]
  if [ -d "$SRC/$2/.git" ]; then echo "have $2"; return; fi
  git clone --filter=blob:none --sparse "$1" "$SRC/$2"
  if [ $# -ge 3 ]; then git -C "$SRC/$2" sparse-checkout set "$3"; fi
}
clone https://github.com/sgossner/VCSL.git VCSL
clone https://github.com/sgossner/VSCO-2-CE.git VSCO-2-CE
clone https://github.com/sfzinstruments/virtuosity_drums.git virtuosity_drums Samples
echo "sources ready in $SRC"
