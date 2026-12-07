# Detection quality benchmark

This folder scores note and chord detection on labeled guitar audio against agreed targets, so detection quality is
measured, not guessed. It is the Q08 benchmark and the Q09 targets from
[`docs/plans/Q08-Q09-detection-benchmark.md`](../docs/plans/Q08-Q09-detection-benchmark.md).

## What is here now

- [`labels/FORMAT.md`](labels/FORMAT.md): the common per-clip label format (note events and chord segments).
- `label_format.py`: stdlib-only loader, validator and writer for that format.
- [`targets.json`](targets.json): the seven Q09 accuracy targets (Todd, 2026-12-06).
- `labels/fixtures/`: tiny hand-written synthetic label files (no audio) used by the tests.
- `tests/`: unit tests for the above.

## Running the tests

From the repo root (Python 3 standard library only, no downloads):

```sh
python3 -m unittest discover -s benchmark/tests -t benchmark
```

The repo's local gate does not run these tests yet.

## Coming with gds-016

Dataset preparation (GuitarSet, Guitar-TECHS) and lab-take labels, copied guitar-live-notes code with its MIT notice
and licence credits, scoring (`score.py`), the report, the CLI and its `--quick` subset, baselines, local-CI wiring,
the chord-symbol-to-`chordId` mapping, and the Q08b guided recorder design all come with gds-016.

The label field names follow guitar-live-notes (`~/GIT/guitar-live-notes`) at commit `315df73`; no code from it is
copied yet.
