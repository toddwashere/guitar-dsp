# Basic Pitch live proof of concept (2026-12-04)

Can Spotify's Basic Pitch (Apache-2.0, <17K parameters, 225 KB ONNX) find
the notes for Speak Kits live?

- `bp_stream.py`: runs the model every 23 ms on the last 2 s of audio and keeps,
  for each allowed look-ahead (0-93 ms), only what it could have known by then.
  Saves raw onset/note outputs (`bpraw_*.npz`).
- `bp_rules.py`: tries decision rules and thresholds on those outputs; scores
  against the offline Basic Pitch transcription (`tools/riff_eval/reference`).
- `oracle.py`: the older onset/CQT reference.

Results on five real takes (One, Final Countdown sweeps, Bm fingerpicking,
Nothing Else Matters, Karma Police):

| Look-ahead | Best F1 | Precision / recall | Delay (median) |
|---|---|---|---|
| 12 ms | 40 | 45% / 37% | ~120 ms |
| 46 ms | 44 | 42% / 47% | ~150 ms (peak rule: 77 ms at F1 43) |
| 93 ms (full thresholds) | 62 | 89% / 48% | ~156 ms |
| our Let notes ring v2 | 34 | 42% / 29% | ~45-60 ms |

Conclusion: the stock model is built for whole files; right at "now" it is
unsure, so a live version needs a model trained to decide with little
look-ahead (a causal variant trained on guitar, e.g. GuitarSet).
