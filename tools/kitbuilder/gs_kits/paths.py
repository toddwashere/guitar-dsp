"""Where the builder reads sources and writes kits.

  GS_KITS_SRC  CC0 sample libraries (sparse clones, see setup_sources.sh). Default ./src
  GS_KITS_OUT  built kits, demos and previews. Default ./kits_out
build.py also takes --src DIR and --out DIR (they set these before anything is imported).
"""
import os
import tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))   # tools/kitbuilder
SRC = os.path.abspath(os.environ.get("GS_KITS_SRC", "src"))
OUT = os.path.abspath(os.environ.get("GS_KITS_OUT", "kits_out"))
TMP = tempfile.gettempdir()
