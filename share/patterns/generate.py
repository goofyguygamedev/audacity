#!/usr/bin/env python3
"""
Audacity: A Digital Audio Editor

daw/main: generates the built-in MIDI pattern library (Standard MIDI Files, format 0).
All patterns are original and written here in code; regenerate with:
    python share/patterns/generate.py
Melodic patterns are in C major / A minor: the app transposes them to the project key when
they are inserted. Drum patterns use General MIDI drum note numbers and play on a drum kit.
Every file is 120 BPM; the app replaces the tempo with the project's when inserting.
"""
import os
import struct

TPQ = 480
HERE = os.path.dirname(os.path.abspath(__file__))

# General MIDI drum notes
KICK, SNARE, RIM, CLAP, HAT, OPEN_HAT, PEDAL_HAT = 36, 38, 37, 39, 42, 46, 44
LOW_TOM, MID_TOM, HIGH_TOM, CRASH, RIDE, SHAKER, COWBELL = 45, 47, 50, 49, 51, 70, 56


def vlq(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(out))


def write(category, filename, notes, channel=0):
    """notes: (start_beats, length_beats, pitch, velocity)"""
    events = []
    for start, length, pitch, vel in notes:
        events.append((round(start * TPQ), 1, bytes([0x90 | channel, pitch, vel])))
        events.append((round((start + length) * TPQ), 0, bytes([0x80 | channel, pitch, 0])))
    events.sort(key=lambda e: (e[0], e[1]))
    data = b"\x00\xFF\x51\x03" + (500000).to_bytes(3, "big")  # 120 BPM
    data += b"\x00\xFF\x58\x04\x04\x02\x18\x08"                # 4/4
    now = 0
    for tick, _, msg in events:
        data += vlq(tick - now) + msg
        now = tick
    data += b"\x00\xFF\x2F\x00"
    folder = os.path.join(HERE, category)
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, filename), "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, TPQ))
        f.write(b"MTrk" + struct.pack(">I", len(data)) + data)


# ---------------------------------------------------------------- drums (2 bars each)
def grid(bars, steps, hits):
    """hits: {note: (string of 16 chars per bar: x=accent, o=normal, .=rest)}"""
    out = []
    for note, pattern in hits.items():
        pattern = pattern.replace(" ", "")
        for bar in range(bars):
            for s, ch in enumerate(pattern[:steps]):
                if ch in "xo":
                    out.append((bar * 4 + s * 4 / steps, 0.2, note, 118 if ch == "x" else 82))
    return out


DRUMS = {
    "01-rock-beat.mid": {KICK: "x...o...x.o.o...", SNARE: "....x.......x...", HAT: "xoxoxoxoxoxoxoxo"},
    "02-pop-beat.mid": {KICK: "x.....o.x.......", SNARE: "....x.......x...", CLAP: "....o.......o...", HAT: "o.o.o.o.o.o.o.o."},
    "03-funk-groove.mid": {KICK: "x..o..o...x..o..", SNARE: "....x..o.o..x...", HAT: "xoooxoooxoooxooo", OPEN_HAT: "..............o."},
    "04-hip-hop-beat.mid": {KICK: "x......o..x.....", SNARE: "....x.......x...", HAT: "o.o.o.o.o.o.o.oo"},
    "05-house-four-on-the-floor.mid": {KICK: "x...x...x...x...", CLAP: "....x.......x...", OPEN_HAT: "..o...o...o...o.", HAT: "o.o.o.o.o.o.o.o."},
    "06-trap-hats.mid": {KICK: "x.........x..o..", SNARE: "........x.......", HAT: "oooooooooooooooo"},
    "07-reggaeton.mid": {KICK: "x...x...x...x...", SNARE: "...o..o....o..o.", HAT: "o.o.o.o.o.o.o.o."},
    "08-half-time.mid": {KICK: "x.....o.....o...", SNARE: "........x.......", HAT: "o.o.o.o.o.o.o.o."},
    "09-ballad.mid": {KICK: "x.......o.o.....", RIM: "....o.......o...", RIDE: "o...o...o...o..."},
    "10-disco.mid": {KICK: "x...x...x...x...", SNARE: "....x.......x...", OPEN_HAT: "..o...o...o...o.", HAT: "o...o...o...o..."},
}
for name, hits in DRUMS.items():
    notes = grid(2, 16, hits)
    notes.append((0, 0.5, CRASH, 100))
    write("Drums", name, notes, channel=9)

# Triplet-feel shuffle and a 3/4 waltz, written directly
shuffle = []
for beat in range(8):
    shuffle += [(beat, 0.2, HAT, 100), (beat + 2 / 3, 0.15, HAT, 70)]
    if beat % 2 == 0:
        shuffle.append((beat, 0.3, KICK, 115))
    else:
        shuffle.append((beat, 0.3, SNARE, 110))
write("Drums", "11-shuffle.mid", shuffle, channel=9)

waltz = []
for bar in range(4):
    b = bar * 3
    waltz += [(b, 0.3, KICK, 115), (b + 1, 0.2, HAT, 85), (b + 2, 0.2, HAT, 85), (b + 1, 0.2, RIM, 70), (b + 2, 0.2, RIM, 70)]
write("Drums", "12-waltz-3-4.mid", waltz, channel=9)

fill = []
for i, note in enumerate([HIGH_TOM] * 4 + [MID_TOM] * 4 + [LOW_TOM] * 4 + [SNARE] * 4):
    fill.append((i * 0.25, 0.2, note, 80 + i * 2))
fill.append((4, 0.5, CRASH, 120))
fill.append((4, 0.5, KICK, 120))
write("Drums", "13-tom-fill.mid", fill, channel=9)

# ---------------------------------------------------------------- chords (C major / A minor)
def chord_track(progression, beats_per_chord=4, voicing_len=None, rhythm=None, vel=88):
    notes = []
    length = voicing_len or beats_per_chord - 0.1
    for i, chord in enumerate(progression):
        start = i * beats_per_chord
        hits = rhythm or [(0, length)]
        for offset, ln in hits:
            for p in chord:
                notes.append((start + offset, ln, p, vel))
    return notes


C, Dm, Em, F, G, Am = [60, 64, 67], [62, 65, 69], [64, 67, 71], [53, 57, 60], [55, 59, 62], [57, 60, 64]
G7, Cmaj7, Dm7, Fmaj7, Am7, E7 = [55, 59, 62, 65], [60, 64, 67, 71], [62, 65, 69, 72], [53, 57, 60, 64], [57, 60, 64, 67], [56, 59, 62, 64]
C7, F7 = [60, 64, 67, 70], [53, 57, 60, 63]

write("Chords", "01-pop-I-V-vi-IV.mid", chord_track([C, G, Am, F]))
write("Chords", "02-sad-vi-IV-I-V.mid", chord_track([Am, F, C, G]))
write("Chords", "03-jazz-ii-V-I.mid", chord_track([Dm7, G7, Cmaj7, Cmaj7]))
write("Chords", "04-fifties-I-vi-IV-V.mid", chord_track([C, Am, F, G]))
write("Chords", "05-minor-i-VI-III-VII.mid", chord_track([Am, F, C, G], rhythm=[(0, 1.4), (1.5, 0.4), (2, 1.9)]))
write("Chords", "06-twelve-bar-blues.mid",
      chord_track([C7, C7, C7, C7, F7, F7, C7, C7, G7, F7, C7, G7], rhythm=[(0, 0.6), (2 / 3 + 0.0, 0.3), (1, 0.6), (5 / 3, 0.3), (2, 0.6), (8 / 3, 0.3), (3, 0.6), (11 / 3, 0.3)], vel=80))
write("Chords", "07-offbeat-stabs.mid", chord_track([Am7, Dm7, Fmaj7, E7], rhythm=[(0.5, 0.25), (1.5, 0.25), (2.5, 0.25), (3.5, 0.25)], vel=95))
write("Chords", "08-pulsing-eighths.mid", chord_track([C, G, Am, F], rhythm=[(i * 0.5, 0.4) for i in range(8)], vel=78))

# ---------------------------------------------------------------- bass
def bass_line(roots, figure, vel=100):
    """figure: (offset_beats, length, semitones above root)"""
    notes = []
    for i, root in enumerate(roots):
        for offset, ln, iv in figure:
            notes.append((i * 4 + offset, ln, root + iv, vel))
    return notes


ROOTS_POP = [36, 43, 45, 41]  # C G A F
write("Bass", "01-root-eighths.mid", bass_line(ROOTS_POP, [(i * 0.5, 0.45, 0) for i in range(8)]))
write("Bass", "02-octave-bounce.mid", bass_line(ROOTS_POP, [(i * 0.5, 0.4, 12 if i % 2 else 0) for i in range(8)]))
write("Bass", "03-syncopated-funk.mid",
      bass_line(ROOTS_POP, [(0, 0.4, 0), (0.75, 0.2, 0), (1.5, 0.3, 12), (2, 0.4, 0), (2.75, 0.2, 7), (3.5, 0.4, 10)]))
write("Bass", "04-walking.mid", bass_line([36, 41, 43, 36], [(0, 0.9, 0), (1, 0.9, 4), (2, 0.9, 7), (3, 0.9, 9)], vel=92))
write("Bass", "05-house-offbeat.mid", bass_line([45, 41, 36, 43], [(0.5, 0.4, 0), (1.5, 0.4, 0), (2.5, 0.4, 0), (3.5, 0.4, 12)]))
write("Bass", "06-long-roots.mid", bass_line(ROOTS_POP, [(0, 3.8, 0)], vel=96))

# ---------------------------------------------------------------- arpeggios (16ths over C G Am F)
def arp(chords, order, step=0.25, vel=84):
    notes = []
    for i, chord in enumerate(chords):
        tones = chord + [chord[0] + 12]
        seq = [tones[j] for j in order]
        n = int(4 / step)
        for k in range(n):
            notes.append((i * 4 + k * step, step * 0.9, seq[k % len(seq)] + 12, vel + (10 if k % 4 == 0 else 0)))
    return notes


PROG = [C, G, Am, F]
write("Arpeggios", "01-up.mid", arp(PROG, [0, 1, 2, 3]))
write("Arpeggios", "02-down.mid", arp(PROG, [3, 2, 1, 0]))
write("Arpeggios", "03-up-down.mid", arp(PROG, [0, 1, 2, 3, 2, 1]))
write("Arpeggios", "04-broken.mid", arp(PROG, [0, 2, 1, 3]))
write("Arpeggios", "05-eighth-note-pulse.mid", arp(PROG, [0, 1, 2, 1], step=0.5, vel=80))

# ---------------------------------------------------------------- melodies (original motifs)
def melody(pitches_lengths, vel=96):
    t, out = 0.0, []
    for p, ln in pitches_lengths:
        if p is not None:
            out.append((t, ln * 0.92, p, vel))
        t += ln
    return out


write("Melodies", "01-pentatonic-riff.mid",
      melody([(72, 0.5), (69, 0.5), (67, 1), (64, 0.5), (67, 0.5), (69, 1), (72, 0.5), (74, 0.5), (76, 1), (74, 0.5), (72, 1.5),
              (69, 0.5), (67, 0.5), (64, 1), (62, 0.5), (64, 0.5), (67, 2), (None, 2)]))
write("Melodies", "02-call-and-response.mid",
      melody([(67, 0.5), (69, 0.5), (72, 1), (None, 2), (71, 0.5), (69, 0.5), (67, 1), (None, 2),
              (67, 0.5), (69, 0.5), (72, 0.5), (76, 0.5), (74, 1), (72, 1), (71, 1), (72, 3)]))
write("Melodies", "03-minor-hook.mid",
      melody([(69, 0.75), (72, 0.75), (76, 0.5), (74, 1), (72, 1), (71, 0.75), (72, 0.75), (69, 2.5),
              (64, 0.75), (67, 0.75), (69, 0.5), (71, 1), (72, 1), (71, 1), (69, 3)]))
write("Melodies", "04-synth-lead-sixteenths.mid",
      melody([(p, 0.25) for p in [72, 79, 76, 79, 72, 79, 76, 79, 71, 79, 74, 79, 71, 79, 74, 79,
                                  69, 76, 72, 76, 69, 76, 72, 76, 65, 72, 69, 72, 67, 74, 71, 74]], vel=90))

print("patterns written to", HERE)
