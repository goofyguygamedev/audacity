# Built-in MIDI patterns

Preset patterns for MIDI tracks: about 4,300 of them in 30 genres. Pick them from **Add pattern…** in a MIDI
track's header. A pattern is added at the play position and plays at the project tempo. Melodic patterns are
transposed to the project key, and drum patterns switch the track to a drum kit.

- Regenerate everything with `python share/patterns/generate.py`. It writes every genre folder again and
  `library.json`, the index. The output is the same on every run.
- Layout: `<Genre>/<Kind>/NN-name.mid`. The genre (Drum & Bass, Jazz, Video Game & Chiptune, …) is a submenu
  of the pattern picker. The kind is one of Drums, Bass, Chords, Pads, Drones, Melodies or Arpeggios, and
  orders the entries inside a genre. `NN-` only sets the order and isn't shown.
- Melodic patterns are in C major / A minor. Drum patterns use General MIDI drum note numbers.
- Users can add their own `.mid` files to `<user data>/Patterns/<Genre>/<Kind>/` (or just
  `<user data>/Patterns/<Genre>/`), and they appear in the same picker. A file in a `Drums` folder
  counts as a drum pattern.

## Where the patterns come from

| File | What it writes |
|---|---|
| `generate.py` | The hand-written genres (the original 377 patterns; their files never change). |
| `mellow.py` | The mellow and sustained part: Chill & Downtempo, Neo-Soul, Bossa Nova, Dream Pop, New Age & Meditation, Cinematic Underscore, Lullaby & Music Box (3/4), Singer-Songwriter, plus mellow additions to six older genres. Pads, drones, soft keys, held bass, ringing arpeggios, long-note melodies, soft drums. |
| `driving.py` | Big sets for Drum & Bass, Video Game & Chiptune and Classical (energetic and mellow), and more melodic patterns for every other original genre. |
| `variations.py` | Section variants of the hand-written patterns: soft, intro, chorus, fill, half-time and ride drums; held and pulsing chords; held and half-note bass; slow melodies; ringing and falling arpeggios. |
| `groove.py` | "Live …" drum loops: human performances from the Groove MIDI Dataset (Google, CC BY 4.0, see `LICENSE-groove-midi.txt`), cut into 1–2 bar loops. The dataset isn't in the repository: download `groove-v1.0.0-midionly.zip` from https://magenta.tensorflow.org/datasets/groove and unzip it into `.ai/datasets/groove-download/extracted`, or pass `--groove <folder>` (`--without-groove` leaves them out). |
| `patternlib.py` | The helpers: note builders (drums, comp, bassline, mel, arp), tags and the file and index writers. |

Everything except the "Live" loops is original and written in code, not taken from any product, song or loop
library. Melodies in `mellow.py` and `driving.py` are generated from progressions with a fixed seed.

## Distinct patterns

- No two patterns may have the same notes, even transposed or with other velocities. A hand-written
  repeat stops the generator.
- Generated patterns (mellow, driving, variations, live loops) are skipped when they repeat a pattern or
  share 85 % or more of their notes with one of the same genre and kind (`SIMILAR` in `patternlib.py`). The
  summary prints how many were skipped. Live loops are also compared with each other on a 16th-note grid.
- `python share/patterns/generate.py --similar` lists pairs of the same kind that share most notes.
- New hand-written patterns go at the end of their genre's section, so existing file names stay the same.

## The index

`library.json` is the index the app uses for browsing and search. For each file it stores the role (drums,
bass, keys, pad, lead, arp…), the length in bars, the beats per bar, the tags, the source (generated or
recorded) and, for most new patterns, a suggested sound (GM bank and program, used by previews).

Tags are descriptor pairs: relaxed/intense, sparse/busy, sustained/rhythmic, dark/cheerful, single/ensemble,
acoustic/electronic, plus "fill" and "human". Most come from the notes. The app uses the same rules for
user files, see `src/miditrack/patterntags.h`. `write(..., tags=("relaxed", "-dark"))` adds or removes
tags, and `role=` and `sound=(bank, program)` set the rest. Don't edit `library.json` by hand: regenerate it.

The patterns are installed to `<app data>/patterns` (see `src/miditrack/CMakeLists.txt`).
