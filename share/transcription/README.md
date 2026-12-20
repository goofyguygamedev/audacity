# Note recognition data

`basic-pitch.weights` (143 KB) is what **Convert to MIDI** uses to hear notes. It holds the 35,699 weights
of [Spotify Basic Pitch](https://github.com/spotify/basic-pitch) (ICASSP 2022 model), Copyright 2022 Spotify AB,
under the Apache License 2.0 (`basic-pitch.license.txt`), which is compatible with GPLv3.

The values are unchanged. `extract_weights.py` copies them out of Basic Pitch's `nmp.onnx` into a plain list of
floats, and `src/songtomidi/internal/pitchmodel.cpp` runs the network, so no ONNX runtime is needed.
