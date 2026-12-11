# Demo riff

`riff/` is the take the recorder bar loads when you have not recorded one yet,
so any sound can be heard without a guitar plugged in (plan G26).

- `riff/guitar.wav` — mono WAV, the dry guitar. The current file is a
  **placeholder** made by plucked-string synthesis (an E-minor arpeggio riff,
  9.6 s). Replace it with a real DI recording: mono, 48 kHz, 16- or 24-bit,
  peaks around -6 dBFS, 5-15 s, single notes with clear plucks (every sound
  triggers on plucks).
- `riff/take.json` — `recordedWith` is the label shown on the bar;
  `playFrom` / `playTo` (seconds) set the loop region (0, 0 = all of it).
