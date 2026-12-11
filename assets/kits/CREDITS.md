# Starter Speak Kits: credits

All sounds in these kits are released under **CC0 1.0** (public domain
dedication). No attribution is legally required, but we credit them gladly.

| Kit | Sounds from | Source |
|---|---|---|
| Harmon Trumpet | Versilian Studios, VSCO 2 Community Edition (harmon-muted trumpet sustains) | https://github.com/sgossner/VSCO-2-CE |
| Wah-Wah Voice | Versilian Studios, VSCO 2 Community Edition (tenor trombone sustains), with the app's live plunger "wah" | https://github.com/sgossner/VSCO-2-CE |
| Trombone | Versilian Studios, VSCO 2 Community Edition (old trombone, vibrato) | https://github.com/sgossner/VSCO-2-CE |
| Harmonica | Versilian Community Sample Library (Hohner Special 20 in C, vibrato) | https://github.com/sgossner/VCSL |
| Party Hits | Versilian Community Sample Library (clap, cowbell, vibraslap, toy train whistle, ratchet, agogo) | https://github.com/sgossner/VCSL |
| Comedy Tour | VCSL (snare, tom, cymbals, flexatone, slapstick, gong, woodblock, ball whistle, anvil) and VSCO 2 CE (tenor trombone, reshaped into the sad trombone); slide whistles and boing synthesised by Guitar Speech | https://github.com/sgossner/VCSL |
| Comedy Tour (audience) | BigSoundBank.com, CC0 / public domain: #1020 Field cricket, #2103 Delirious laughter 13, #2479 Applause concert bar 1 (sources in scripts/starter_kits/sources/bigsoundbank) | https://bigsoundbank.com |
| Comedy Tour (game show) | VCSL glockenspiel and woodblock, VSCO 2 CE trumpets; buzzer and beeps synthesised | https://github.com/sgossner/VCSL |
| Theremin | Synthesised by Guitar Speech | (ours) |
| 8-bit Arcade | Synthesised by Guitar Speech (original jingles) | (ours) |
| Sci-Fi UFO | Synthesised by Guitar Speech | (ours) |
| Cartoon Foley | Synthesised by Guitar Speech; VCSL woodblock and flexatone | https://github.com/sgossner/VCSL |
| Horror Stingers | VCSL bowed cymbal, gong scrape, glockenspiel, crash; VSCO 2 CE upright piano; drones, heartbeat, creak, wind and shriek synthesised | https://github.com/sgossner/VCSL |
| Music Box | VCSL glockenspiel | https://github.com/sgossner/VCSL |
| Kalimba | VCSL Kenyan kalimba (mbira) | https://github.com/sgossner/VCSL |
| Kalimba Riff | VCSL Kenyan kalimba (mbira), same samples; the riff is original | https://github.com/sgossner/VCSL |
| Sports Arena | VSCO 2 CE organ (sampled by Simon Dalzell of Ivy Audio; redistribution granted by Versilian Studios); VCSL claps, drums and ball whistle; BigSoundBank #2479 applause; air horn and buzzer synthesised. "Charge!" is a traditional US Army bugle call (public domain). | https://github.com/sgossner/VSCO-2-CE |
| Slide Whistle | Synthesised by Guitar Speech | (ours) |
| Sci-Fi Zaps | Versilian Studios, VSCO 2 CE (Miscellania: zaps, alien, bubbles, siren, glass) | https://github.com/sgossner/VSCO-2-CE |

Versilian asks that the samples not be sold on their own; we don't. The kits
are rebuilt with `scripts/starter_kits/prep.py` (select, trim, check pitch
with YIN; both libraries name notes with C3 = middle C, so roots are the file
name + 12) and `tools/kit_builder` (writes the .gspeak through PackStore).

## Song-flavour kits (G26, 2026-12-10)

Synthesised from scratch by `scripts/starter_kits/song_kits.py` (no samples; ours, CC0 in spirit): 1-Up Pulse,
Korobeiniki Pocket Pulse, Toccata Pipe Organ, Bach Harpsichord, Mountain King Pizzicato, Steel Drum, Sitar, Banjo,
Accordion, Calliope, Synth Brass '84, Cozy Felt Piano, and (2026-12-11) Spooky Analog Arp, Polysynth Lead '85,
Western Whistle, Beverly Hills Synth. Names that mention a piece refer only to public-domain
works (Bach, Grieg, the folk song Korobeiniki); no melodies are included.

## Sampled song-flavour kits (G26, 2026-12-11)

Built by `scripts/starter_kits/sampled_kits.py` from CC0 recordings: each file is pitch-measured (median of
several windows), retuned to its exact note, and sustained instruments get a crossfaded loop.

| Kit | Source | Library |
|---|---|---|
| Mountain King Bassoon | VSCO 2 CE bassoon sustains | https://github.com/sgossner/VSCO-2-CE |
| Heroic French Horn | VSCO 2 CE French horn sustains (loudest layer) | https://github.com/sgossner/VSCO-2-CE |
| Shark Cellos | VSCO 2 CE cello section spiccato | https://github.com/sgossner/VSCO-2-CE |
| Bumblebee Solo Violin | VSCO 2 CE solo violin, arco with vibrato | https://github.com/sgossner/VSCO-2-CE |
| Ragtime Honky-Tonk Piano | VSCO 2 CE upright piano, doubled 7 cents flat and sharp | https://github.com/sgossner/VSCO-2-CE |
| Ocarina | VCSL ocarina (typical), sustains | https://github.com/sgossner/VCSL |
| Sneaky Tenor Sax | VCSL tenor saxophone, non-vibrato | https://github.com/sgossner/VCSL |
| FM Piano '89 | VCSL Yamaha TX81Z "FM Piano" | https://github.com/sgossner/VCSL |

Names mention only public-domain works (Grieg, Rimsky-Korsakov, Joplin) or generic descriptions; no melodies
are included.
