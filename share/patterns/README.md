# Built-in MIDI patterns

Preset patterns for MIDI tracks. Pick them from **Add pattern…** in a MIDI track's header. A pattern
is added at the play position, plays at the project tempo, and melodic patterns are transposed to the
project key. Drum patterns switch the track to a drum kit.

- Every pattern here is original. They are written in code by `generate.py` (run
  `python share/patterns/generate.py` to regenerate them), not taken from any product or library.
- Sub-folders are the categories shown in the app (Drums, Chords, Bass, Arpeggios, Melodies).
- Melodic patterns are in C major / A minor. Drum patterns use General MIDI drum note numbers.
- Users can add their own `.mid` files to `<user data>/Patterns/<Category>/`, and they appear in the
  same list.

The patterns are installed to `<app data>/patterns` (see `src/miditrack/CMakeLists.txt`).
