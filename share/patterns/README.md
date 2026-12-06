# Built-in MIDI patterns

Preset patterns for MIDI tracks. Pick them from **Add pattern…** in a MIDI track's header. A pattern
is added at the play position, plays at the project tempo, and melodic patterns are transposed to the
project key. Drum patterns switch the track to a drum kit.

- Every pattern here is original. They are written in code by `generate.py` (run
  `python share/patterns/generate.py` to regenerate them), not taken from any product, song or loop
  library.
- Layout: `<Genre>/<Kind>/NN-name.mid`. The genre (Drum & Bass, Jazz, Video Game & Chiptune, …) is a submenu
  of the pattern picker. The kind is one of Drums, Bass, Chords, Melodies or Arpeggios, and orders the
  entries inside a genre. `NN-` only sets the order and isn't shown.
- Every pattern is distinct: `generate.py` stops if two patterns have the same notes (even transposed or
  with other velocities), and checks that every bar of a melody has the right length. Run
  `python share/patterns/generate.py --similar` to list pairs of the same kind that share most notes.
  New patterns go at the end of their genre's section, so existing file names stay the same.
- Melodic patterns are in C major / A minor. Drum patterns use General MIDI drum note numbers.
- Users can add their own `.mid` files to `<user data>/Patterns/<Genre>/<Kind>/` (or just
  `<user data>/Patterns/<Genre>/`), and they appear in the same picker. A file in a `Drums` folder
  counts as a drum pattern.

The patterns are installed to `<app data>/patterns` (see `src/miditrack/CMakeLists.txt`).
