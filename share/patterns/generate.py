#!/usr/bin/env python3
"""
Audacity: A Digital Audio Editor

daw/main: generates the built-in MIDI pattern library (Standard MIDI Files, format 0).
All generated patterns are original and written here in code; regenerate with:
    python share/patterns/generate.py

Layout: <Genre>/<Kind>/NN-name.mid. The genre is the first sub-folder and becomes a submenu
of a MIDI track's pattern picker; the kind (Drums, Bass, Chords, Pads, Drones, Melodies,
Arpeggios) is the second. Drum patterns switch the track to a drum kit when inserted.

Melodic patterns are in C major / A minor: the app transposes them to the project key when
they are inserted. Drum patterns use General MIDI drum note numbers. Every file is 120 BPM;
the app keeps the beats and plays them at the project tempo.

The sections: the hand-written genres below, mellow.py (mellow and sustained genres and
additions), variations.py (section variants of every hand-written pattern) and groove.py
(recorded drum loops from the Groove MIDI Dataset, CC BY 4.0). library.json is the index.
"""
import os
import sys

sys.dont_write_bytecode = True  # no __pycache__ in the installed library
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from patternlib import *  # noqa: E402,F401,F403

start()

# ================================================================ Drum & Bass
G = "Drum & Bass"
write(G, "Drums", "two-step", drums({
    KICK: "x... .... ..x. ....", SNARE: ".... x... .... x...",
    HAT: "o.o. o.o. o.o. o.o.", OPEN_HAT: ".... .... .... ..o."}), drums=True)
write(G, "Drums", "rolling-break", drums({
    KICK: "x.x. .... ..xx .... | ..x. .... x.x. ....",
    SNARE: ".... x..g .g.. x..g | .g.. x..g .g.. x.g.",
    HAT: "x.o. x.o. x.o. x.o. | x.o. x.o. x.o. x.oo"}), drums=True)
write(G, "Drums", "liquid-roller", drums({
    KICK: "x... .... ..x. ....", SNARE: ".... x... .... x...",
    HAT: "o.go o.go o.go o.go", RIDE: "o... o... o... o..."}), drums=True)
write(G, "Drums", "half-time", drums({
    KICK: "x... .... .... ..x. | x... ..x. .... ....", SNARE: ".... .... x... ....",
    HAT: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Drums", "jungle", drums({
    KICK: "x... ..x. ..x. .... | ..x. .... x..x ....",
    SNARE: ".... x..g .g.. x.g. | .g.. x..g ..g. x.xg",
    HAT: "o.oo o.o. o.oo o.o."}), drums=True)
write(G, "Drums", "snare-roll-build", drums({
    KICK: "x... .... x... .... | x... x... x... x...",
    SNARE: "o.o. o.o. o.o. o.o. | oooo oooo xxxx XXXX"}), drums=True)
write(G, "Bass", "reese-long-notes", bassline("Am F C G", BHOLD))
write(G, "Bass", "rolling-sub", bassline("Am F C G", "R--- --R- --R- O-.."))
write(G, "Bass", "jump-up", bassline("Am Am F G", "R.RR ..R. R.RO .R.."))
write(G, "Bass", "liquid-bassline", bassline("Am9 Fmaj7 Cmaj7 Em7", "R--5 --O- R--3 --5-"))
write(G, "Chords", "liquid-pads", comp("Am9 Fmaj9 Cmaj9 Em7", vel=68))
write(G, "Chords", "minor-stabs", comp("Am7 Am7 Fmaj7 G", "x... ..x. ..x. ....", vel=92))
write(G, "Chords", "dark-atmosphere", comp("Am:8 Fmaj7:4 E:4", vel=66, center=58))
write(G, "Melodies", "liquid-lead",
      mel("E5:1.5 D5:.5 C5:1 A4:1 | G4:1.5 A4:.5 C5:2 | E5:1 G5:1 E5:.5 D5:.5 C5:1 | D5:3 r:1"))
write(G, "Melodies", "half-time-hook",
      mel("A4:.75 C5:.75 E5:.5 D5:1 C5:1 | B4:.75 C5:.75 A4:2.5 | E4:.75 G4:.75 A4:.5 B4:1 C5:1 | B4:1 G4:1 A4:2"))
write(G, "Arpeggios", "liquid-arp", arp("Am9 Fmaj9 Cmaj9 Em7", [0, 1, 2, 3, 4, 3, 2, 1], center=66))
write(G, "Drums", "tech-step", drums({
    KICK: "x... .... ..x. .... | x... .... ..x. ..x.", SNARE: ".... x... .... x...", CLAP: ".... x... .... x...",
    RIDE: "x.x. x.x. x.x. x.x."}), drums=True)
write(G, "Bass", "neuro-sixteenths", bassline("Am Am Bb G", "R.RR .R.O R.bR ..O.", low=28))
write(G, "Melodies", "atmospheric-bells",
      mel("E6:.5 B5:.5 G5:.5 E5:.5 r:2 | D6:.5 A5:.5 F5:.5 D5:.5 r:2 | C6:.5 G5:.5 E5:.5 C5:.5 r:2 | "
          "B5:.5 G5:.5 E5:.5 B4:.5 r:2", vel=76, gate=0.5))
write(G, "Arpeggios", "rolling-minor-arp", arp("Am7 Dm7 Gsus4 Em7", [0, 2, 1, 3, 2, 4, 3, 5], center=62))

# ================================================================ House & EDM
G = "House & EDM"
write(G, "Drums", "four-on-the-floor", drums({
    KICK: "x... x... x... x...", CLAP: ".... x... .... x...",
    HAT: "o... o... o... o...", OPEN_HAT: "..o. ..o. ..o. ..o."}), drums=True)
write(G, "Drums", "deep-house", drums({
    KICK: "x... x... x... x...", RIM: ".... o..o .... o...",
    OPEN_HAT: "..o. ..o. ..o. ..o.", MARACAS: "goog goog goog goog"}), drums=True)
write(G, "Drums", "tech-house", drums({
    KICK: "x... x... x... x...", CLAP: ".... x... .... x...",
    HAT: "xg.g xg.g xg.g xg.g", OPEN_HAT: "..o. ..o. ..o. ..o.", RIM: ".... ..o. .... ...o"}), drums=True)
write(G, "Drums", "uk-garage-two-step", drums({
    KICK: "x... .... ..x. .... | x... ...x ..x. ....", SNARE: ".... x... .... x...",
    HAT: "o.go o.go o.go o.go"}, swing_amt=0.6, swing_unit=0.25), drums=True)
write(G, "Drums", "edm-drop", drums({
    KICK: "x... x... x... x...", CLAP: ".... x... .... x...", SNARE: ".... o... .... o...",
    OPEN_HAT: "..x. ..x. ..x. ..x.",
    CRASH: "x... .... .... .... | .... .... .... ...."}), drums=True)
write(G, "Drums", "build-up", drums({
    KICK: "x... x... x... x...",
    SNARE: "o... o... o... o... | o.o. o.o. o.o. o.o. | oooo oooo oooo oooo | xxxx xxxx XXXX XXXX"}), drums=True)
write(G, "Bass", "offbeat", bassline("Am F C G", "..R. ..R. ..R. ..O."))
write(G, "Bass", "octave-pump", bassline("Am F C G", "R.O. R.O. R.O. R.O."))
write(G, "Bass", "deep-house-groove", bassline("Am7 Am7 Dm7 Dm7", "R..R ..O. ..R. 5.R."))
write(G, "Bass", "rolling-sixteenths", bassline("Am F C G", ".RRR .RRR .RRR .RRR", vel=94))
write(G, "Chords", "piano-house-stabs", comp("Am7 Dm7 Fmaj7 E7", "x..x ..x. ..x. .x..", vel=96, center=66))
write(G, "Chords", "deep-minor-sevenths", comp("Am7 Am7 Dm9 Dm9", "x--. .x-- .... x-..", vel=78))
write(G, "Chords", "supersaw-pulse", comp("Am F C G", "x.x. x.x. x.x. x.x.", vel=78))
write(G, "Chords", "trance-gate", comp("Am F C G", "x-.x x-.x x-.x x-.x", vel=80))
write(G, "Chords", "uplifting-progression", comp("F G Em Am", vel=74))
write(G, "Melodies", "synth-lead-sixteenths",
      mel(" ".join("%s:.25" % p for p in
                   "C5 G5 E5 G5 C5 G5 E5 G5 B4 G5 D5 G5 B4 G5 D5 G5 A4 E5 C5 E5 A4 E5 C5 E5 F4 C5 A4 C5 G4 D5 B4 D5".split()),
          vel=90))
write(G, "Melodies", "pluck-hook",
      mel("A4:.5 C5:.5 E5:.5 A4:.5 G5:.5 E5:.5 D5:.5 C5:.5 | A4:.5 C5:.5 E5:.5 A4:.5 D5:1 C5:1 | "
          "F4:.5 A4:.5 C5:.5 F5:.5 E5:.5 C5:.5 A4:.5 C5:.5 | G4:.5 B4:.5 D5:.5 G5:.5 E5:2", gate=0.6))
write(G, "Arpeggios", "trance-arp", arp("Am F C G", [0, 1, 2, 3, 2, 1], center=64))
write(G, "Arpeggios", "octave-arp", arp("Am F C G", [0, 3, 1, 4, 2, 5, 1, 4], center=60))
write(G, "Bass", "progressive-drive", bassline("Fmaj7 G Am Em", "RRR. RRR. RRR. RRO."))
write(G, "Melodies", "festival-lead",
      mel("A4:.75 C5:.75 E5:.5 D5:.75 C5:.75 A4:.5 | G4:.75 A4:.75 C5:.5 E5:2 | "
          "F5:.75 E5:.75 C5:.5 D5:.75 C5:.75 A4:.5 | G4:.75 E5:.75 D5:.5 C5:2", gate=0.8))
write(G, "Arpeggios", "progressive-pluck", arp("Fmaj7 G Am Em", [0, 2, 3, 1, 2, 4, 3, 2], center=66, gate=0.5))

# ================================================================ Hip-Hop & Trap
G = "Hip-Hop & Trap"
write(G, "Drums", "boom-bap", drums({
    KICK: "x... ...x ..x. .... | x.x. .... ..x. .x..", SNARE: ".... x... .... x...",
    HAT: "o.o. o.o. o.o. o.o.", OPEN_HAT: ".... .... .... ..g."}, swing_amt=0.5, swing_unit=0.25), drums=True)
write(G, "Drums", "classic-beat", drums({
    KICK: "x... ...o ..x. ....", SNARE: ".... x... .... x...", HAT: "o.o. o.o. o.o. o.oo"}), drums=True)
write(G, "Drums", "trap-hi-hats",
      drums({KICK: "x... .... ..x. .x.. | x... .... x.x. ....", SNARE: ".... .... x... ...."})
      + drums({HAT: "o.o.o.o. o.o.o.o. o.o.o.o. gogogogo | o.o.o.o. o.o.o.o. oooooooo o.o.o.o."}, steps=32), drums=True)
write(G, "Drums", "drill",
      drums({KICK: "x... .... ..x. .... | ..x. .... x... ..x.", SNARE: ".... .... x... .... | .... .... x..x ...."})
      + drums({HAT: "o.oo.oo.oo.o"}, steps=12, bars=2), drums=True)
write(G, "Drums", "west-coast", drums({
    KICK: "x... ...x ..x. ....", SNARE: ".... x... .... x...", CLAP: ".... o... .... o...",
    HAT: "o.o. o.o. o.o. o.o."}, swing_amt=0.3, swing_unit=0.25), drums=True)
write(G, "Drums", "half-time", drums({
    KICK: "x... ..o. .... ....", SNARE: ".... .... x... ....", HAT: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Bass", "808-long", bassline("Am Am F G", "R--- ---- ---- R-..", low=28))
write(G, "Bass", "808-bounce", bassline("Am F Dm E", "R--. .R-. R--. R...", low=28))
write(G, "Bass", "boom-bap-bass", bassline("Dm7 G7 Cmaj7 Am7", "R... ..R. ..O. 5...", swing_amt=0.5, swing_unit=0.25))
write(G, "Chords", "dark-piano", comp("Am Am F E", "x--- ---- ..x. x---", vel=82))
write(G, "Chords", "boom-bap-keys", comp("Dm9 G13 Cmaj9 Am9", "x--- --.x --.. ....", vel=74, swing_amt=0.5, swing_unit=0.25))
write(G, "Chords", "trap-strings", comp("Am F C E", vel=70, center=66))
write(G, "Melodies", "trap-bells",
      mel("E5:.5 C5:.5 A4:.5 E5:.5 D5:.25 C5:.25 B4:.5 A4:1 | E5:.5 C5:.5 A4:.5 E5:.5 F5:.5 E5:.5 D5:1 | "
          "C5:.5 B4:.5 A4:.5 B4:.5 C5:.5 D5:.5 E5:1 | G#4:1 B4:1 A4:2", gate=0.7))
write(G, "Melodies", "piano-loop",
      mel("A4:.75 C5:.75 E5:.5 G5:1 E5:1 | D5:.75 F5:.75 A5:.5 G5:2 | C5:.75 E5:.75 G5:.5 B5:1 G5:1 | "
          "A5:1 G5:.5 E5:.5 D5:2", swing_amt=0.5, swing_unit=0.25))
write(G, "Arpeggios", "dark-triplet-arp", arp("Am F Dm E", [0, 1, 2, 3, 2, 1], step=Fraction(1, 3), center=64))
write(G, "Drums", "club-bounce", drums({
    KICK: "x..x ..x. x..x ..x. | x..x ..x. x.x. x.x.", CLAP: ".... x... .... x...",
    HAT: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Bass", "drill-slides", bassline("Am Am Bb G", "R--. ..R- ---. R.O.", low=28))
write(G, "Chords", "soul-sample-chops",
      comp("Fmaj7 Em7 Dm7 Cmaj7/E", "x-.x -.x. ..x- x...", vel=80, swing_amt=0.4, swing_unit=0.25))
write(G, "Melodies", "flute-loop",
      mel("E5:.5 A5:.5 G5:.25 E5:.25 D5:.5 E5:2 | C5:.5 D5:.5 E5:.25 D5:.25 C5:.5 A4:2 | "
          "E5:.5 A5:.5 B5:.25 A5:.25 G5:.5 E5:1 G5:1 | F5:.5 E5:.5 D5:.5 C5:.5 B4:2", vel=84))

# ================================================================ Pop
G = "Pop"
write(G, "Drums", "pop-beat", drums({
    KICK: "x... ..o. x... ....", SNARE: ".... x... .... x...", CLAP: ".... o... .... o...",
    HAT: "o.o. o.o. o.o. o.o.", CRASH: "x... .... .... .... | .... .... .... ...."}), drums=True)
write(G, "Drums", "ballad", drums({
    KICK: "x... .... o.o. ....", RIM: ".... o... .... o...", RIDE: "o... o... o... o..."}), drums=True)
write(G, "Drums", "dance-pop", drums({
    KICK: "x... x... x... x...", CLAP: ".... x... .... x...",
    OPEN_HAT: "..o. ..o. ..o. ..o.", TAMBOURINE: "g.g. g.g. g.g. g.g."}), drums=True)
write(G, "Drums", "acoustic", drums({
    KICK: "x... ..x. x... ....", RIM: ".... o... .... o...", MARACAS: "goog goog goog goog"}), drums=True)
write(G, "Drums", "pop-shuffle", drums({
    KICK: "x... ..x. x... ....", SNARE: ".... x... .... x...", HAT: "o.o. o.o. o.o. o.o."}, swing_amt=1.0), drums=True)
write(G, "Bass", "root-eighths", bassline("C G Am F", "R.R. R.R. R.R. R.R."))
write(G, "Bass", "octave-bounce", bassline("C G Am F", "R.O. R.O. R.O. R.O."))
write(G, "Bass", "syncopated", bassline("C G Am F", "R..R ..R. R..R ..O."))
write(G, "Bass", "passing-tones", bassline("C G Am F", "R--- ---- 5--- N---"))
write(G, "Chords", "I-V-vi-IV", comp("C G Am F"))
write(G, "Chords", "vi-IV-I-V", comp("Am F C G"))
write(G, "Chords", "I-vi-IV-V", comp("C Am F G", "x--- x--- x--- x-x-"))
write(G, "Chords", "IV-V-iii-vi", comp("F G Em Am", "x--x --x- --x- -x--"))
write(G, "Chords", "piano-eighths", comp("C G/B Am F", "x.x. x.x. x.x. x.x.", vel=78))
write(G, "Melodies", "call-and-response",
      mel("G4:.5 A4:.5 C5:1 r:2 | B4:.5 A4:.5 G4:1 r:2 | G4:.5 A4:.5 C5:.5 E5:.5 D5:1 C5:1 | B4:1 C5:3"))
write(G, "Melodies", "chorus-hook",
      mel("E5:1 E5:.5 D5:.5 C5:1 D5:1 | E5:1.5 G5:.5 E5:2 | C5:1 C5:.5 D5:.5 E5:1 C5:1 | D5:3 r:1"))
write(G, "Arpeggios", "up-down", arp("C G Am F", [0, 1, 2, 3, 2, 1], center=72))
write(G, "Arpeggios", "broken", arp("C G Am F", [0, 2, 1, 3], center=72))
write(G, "Bass", "pumping-eighths", bassline("C F Am G", "R.R. R.R. R.RO .R.."))
write(G, "Chords", "borrowed-iv", comp("C Em F Fm", "x-.x x-.x x-.x x-x-"))
write(G, "Melodies", "pre-chorus-climb",
      mel("C5:.5 D5:.5 E5:1 E5:.5 F5:.5 G5:1 | A5:.5 G5:.5 F5:1 E5:.5 D5:.5 C5:1 | "
          "D5:.5 E5:.5 F5:1 G5:.5 A5:.5 B5:1 | C6:1 B5:1 G5:2"))
write(G, "Arpeggios", "plucked-sixteenths", arp("C Em F Fm", [0, 1, 2, 3, 2, 1, 2, 1], center=68, gate=0.5))

# ================================================================ Rock
G = "Rock"
write(G, "Drums", "rock-beat", drums({
    KICK: "x... o... x.o. o...", SNARE: ".... x... .... x...", HAT: "xoxo xoxo xoxo xoxo"}), drums=True)
write(G, "Drums", "driving-eighths", drums({
    KICK: "x... x... x.x. x...", SNARE: ".... x... .... x...", HAT: "x.x. x.x. x.x. x.x."}), drums=True)
write(G, "Drums", "half-time", drums({
    KICK: "x... ..x. x... ....", SNARE: ".... .... x... ....", RIDE: "x.o. x.o. x.o. x.o."}), drums=True)
write(G, "Drums", "punk", drums({
    KICK: "x... x... x... x...", SNARE: "..x. ..x. ..x. ..x.", HAT: "x.x. x.x. x.x. x.x.",
    CRASH: "x... .... .... .... | .... .... .... ...."}), drums=True)
write(G, "Drums", "floor-tom-groove", drums({
    KICK: "x... .... x... ....", FLOOR_TOM: "o.o. o.o. o.o. o.o.", SNARE: ".... x... .... x..."}), drums=True)
write(G, "Drums", "tom-fill", drums({
    HIGH_TOM: "xxxx .... .... ....", MID_TOM: ".... xxxx .... ....",
    LOW_TOM: ".... .... xxxx ....", SNARE: ".... .... .... XXXX"}), drums=True)
write(G, "Bass", "driving-eighths", bassline("Am F C G", "R.R. R.R. R.R. R.R."))
write(G, "Bass", "root-fifth", bassline("C F G F", "R... .... 5... R.5."))
write(G, "Bass", "walk-up", bassline("A5 F5 G5 E5", "R.R. R.R. R.R. R.N.", low=28))
write(G, "Chords", "power-chords", comp("A5 F5 G5 E5", "x.x. x.x. x.x. x.x.", center=52, vel=96))
write(G, "Chords", "I-IV-V-IV", comp("C F G F", "x--- --x- x--- --x-"))
write(G, "Chords", "minor-rock", comp("Am G F G", "x--- x--- x--- x-x-"))
write(G, "Chords", "mixolydian-anthem", comp("C Bb F C", "x--- ---- x--- x---"))
write(G, "Melodies", "pentatonic-riff",
      mel("A3:.5 A3:.5 C4:.5 A3:.5 D4:.5 A3:.5 E4:.5 D4:.5 | A3:.5 A3:.5 C4:.5 A3:.5 G3:.5 A3:.5 C4:.5 D4:.5 | "
          "A3:.5 A3:.5 C4:.5 A3:.5 D4:.5 A3:.5 E4:.5 D4:.5 | E4:.5 D4:.5 C4:.5 A3:.5 G3:1 A3:1", gate=0.8))
write(G, "Melodies", "solo-lick",
      mel("A4:.25 C5:.25 D5:.25 E5:.25 G5:.5 E5:.5 D5:.25 C5:.25 A4:.5 G4:1 | A4:2 r:2"))
write(G, "Arpeggios", "ballad-picking", arp("C G/B Am F", [0, 1, 2, 1, 3, 1, 2, 1], step=0.5, center=58))
write(G, "Drums", "four-floor-rock", drums({
    KICK: "x... x... x... x...", SNARE: ".... x... .... x...", RIDE: "x.o. x.o. x.o. x.o.",
    CRASH: "x... .... .... .... | .... .... .... ...."}), drums=True)
write(G, "Chords", "garage-power-riff", comp("A5 C5 D5 F5:2 E5:2", "x.xx .x.x x.xx .x.x", center=50, vel=98))
write(G, "Melodies", "power-ballad-solo",
      mel("E5:1.5 G5:.5 A5:1 G5:.5 E5:.5 | D5:.25 E5:.25 D5:.5 C5:1 A4:2 | "
          "C5:.5 D5:.5 E5:.5 G5:.5 A5:.5 C6:.5 D6:1 | E6:2 D6:.5 C6:.5 A5:1"))
write(G, "Arpeggios", "chorus-guitar-arp", arp("Am Fmaj7 Dm7 E7sus4", [0, 2, 3, 1, 2, 3], center=62, gate=0.8))

# ================================================================ Country
G = "Country"
write(G, "Drums", "train-beat", drums({
    KICK: "x... .... x... ....", SNARE: "Xgog Xgog Xgog Xgog"}), drums=True)
write(G, "Drums", "two-step", drums({
    KICK: "x... .... x... ....", RIM: ".... o... .... o...", HAT: "..o. ..o. ..o. ..o."}), drums=True)
write(G, "Drums", "shuffle", drums({
    KICK: "x... .... x... ....", SNARE: ".... x... .... x...", HAT: "o.o. o.o. o.o. o.o."}, swing_amt=1.0), drums=True)
write(G, "Drums", "waltz", drums({
    KICK: "x... .... ....", RIM: ".... o... o...", HAT: "o.o. o.o. o.o."}, steps=12, beats=3, bars=4),
      drums=True, beats_per_bar=3)
write(G, "Bass", "boom-chick", bassline("C F G C", "R... .... 5... ...."))
write(G, "Bass", "walk-up", bassline("C F G C", "R--- 5--- 6--- N---"))
write(G, "Bass", "waltz-bass", bassline("C C F C G G C C", ["R-----------", "5-----------"], beats=3),
      beats_per_bar=3)
write(G, "Chords", "boom-chick-comp", comp("C F G C", ".... x-.. .... x-..", center=64))
write(G, "Chords", "I-IV-V", comp("C C F C G F C G", "x-.x x-.x x-.x x-.x", vel=76))
write(G, "Chords", "waltz-comp", comp("C C F C G G C C", "....x-..x-..", beats=3, center=64), beats_per_bar=3)
write(G, "Chords", "ii-V-I", comp("D7 G7 C C", "x--- --x- x--- --x-"))
write(G, "Melodies", "pentatonic-lick",
      mel("D5:.25 E5:.75 G5:.5 E5:.5 D5:.5 C5:.5 A4:1 | C5:.5 D5:.5 E5:.5 G5:.5 A5:1 G5:1 | "
          "E5:.5 D5:.5 C5:1 D5:.5 E5:.5 C5:1 | G4:.5 A4:.5 C5:3"))
write(G, "Melodies", "fiddle-line",
      mel("G4:.5 A4:.5 C5:.5 D5:.5 E5:.5 D5:.5 C5:.5 A4:.5 | G4:.5 C5:.5 E5:.5 G5:.5 E5:.5 C5:.5 D5:1 | "
          "F5:.5 E5:.5 D5:.5 C5:.5 A4:.5 C5:.5 D5:.5 E5:.5 | C5:2 r:2"))
write(G, "Arpeggios", "banjo-roll", arp("C F G C", [0, 2, 4, 0, 2, 4, 0, 4], center=64, vel=78))
write(G, "Bass", "train-bass", bassline("C C F G", "R.5. R.5. R.5. R.5."))
write(G, "Melodies", "chicken-pickin",
      mel("G4:.25 r:.25 C5:.25 E5:.25 r:.25 G5:.25 E5:.5 D5:.25 r:.25 C5:.25 D5:.25 E5:.5 r:.5 | "
          "A4:.25 r:.25 C5:.25 F5:.25 r:.25 A5:.25 F5:.5 E5:.25 r:.25 D5:.25 C5:.25 D5:1", gate=0.5))
write(G, "Arpeggios", "travis-pick", arp("C C F G", [0, 3, 1, 3, 0, 3, 2, 3], step=0.5, center=55, vel=76))

# ================================================================ Jazz
G = "Jazz"
write(G, "Drums", "swing-ride", drums({
    RIDE: "x..x.ox..x.o", PEDAL_HAT: "...x.....x..", KICK: "g..g..g..g.."}, steps=12, bars=2), drums=True)
write(G, "Drums", "ballad-brushes", drums({
    SNARE: "g.g. g.g. g.g. g.g.", RIDE: "o... o..o o... o..o", PEDAL_HAT: ".... o... .... o..."},
    swing_amt=1.0), drums=True)
write(G, "Drums", "up-tempo-comping", drums({
    RIDE: "x..x.ox..x.o", PEDAL_HAT: "...x.....x..", KICK: "g..g..g..g..",
    SNARE: ".....g....x. | ..g.....g..o"}, steps=12), drums=True)
write(G, "Drums", "jazz-waltz", drums({
    RIDE: "x..x.ox..", PEDAL_HAT: "...x..x..", KICK: "g........"}, steps=9, beats=3, bars=4),
      drums=True, beats_per_bar=3)
write(G, "Drums", "fusion-sixteenths", drums({
    KICK: "x... ..x. ..x. .x..", SNARE: ".... x..g .g.. x..g", HAT: "xooo xooo xooo xooo"}), drums=True)
write(G, "Bass", "walking-ii-V-I", walking("Dm7 G7 Cmaj7 Cmaj7"), tags=("-dark", "cheerful"))
write(G, "Bass", "walking-turnaround", walking("Cmaj7 Am7 Dm7 G7"))
write(G, "Bass", "two-feel", bassline("Cmaj7 Am7 Dm7 G7", "R--- ---- 5--- ----", vel=90))
write(G, "Bass", "minor-walking", walking("Bm7b5 E7 Am7 Am7"))
write(G, "Chords", "ii-V-I", comp("Dm7 G7 Cmaj7 Cmaj7", vel=78))
write(G, "Chords", "charleston-comping", comp("Cmaj7 Am7 Dm7 G7", "x--- --x- .... ....", vel=78, swing_amt=1.0))
write(G, "Chords", "minor-ii-V", comp("Bm7b5 E7 Am7 Am7", "x--- ---- ..x- ....", vel=76, swing_amt=1.0))
write(G, "Chords", "I-vi-ii-V", comp("Cmaj7:2 A7:2 Dm7:2 G7:2 Em7:2 A7:2 Dm7:2 G7:2", "x--.x--.", vel=76, swing_amt=1.0))
write(G, "Chords", "modal-vamp", comp("Dm11 Dm11 G13 G13", "x--- --.x ---- ----", vel=72))
write(G, "Melodies", "bebop-line",
      mel("D5:.5 E5:.5 F5:.5 A5:.5 C6:.5 A5:.5 G#5:.5 A5:.5 | B5:.5 G5:.5 F5:.5 D5:.5 B4:.5 C5:.5 D5:.5 F5:.5 | "
          "E5:.5 D#5:.5 E5:.5 G5:.5 B5:1 A5:.5 G5:.5 | E5:2 r:2", swing_amt=1.0, gate=0.85))
write(G, "Melodies", "ballad-melody",
      mel("E5:1.5 D5:.5 C5:1 A4:1 | B4:2 G4:2 | C5:1.5 D5:.5 E5:1 G5:1 | F5:1 E5:1 D5:2", vel=84))
write(G, "Arpeggios", "ninth-arpeggios", arp("Dm9 G13 Cmaj9 Am9", [0, 1, 2, 3, 4, 3, 2, 1], step=Fraction(1, 3), center=62))
write(G, "Chords", "tritone-substitution", comp("Dm7 Db7 Cmaj7 Cmaj7", "x--- --.x ---- ----", vel=74, swing_amt=1.0))
write(G, "Melodies", "modal-dorian-line",
      mel("D5:.5 E5:.5 F5:.5 G5:.5 A5:1 C6:.5 B5:.5 | A5:.5 G5:.5 E5:.5 F5:.5 D5:2 | "
          "A4:.5 C5:.5 D5:.5 E5:.5 G5:.5 A5:.5 B5:.5 D6:.5 | C6:.5 A5:.5 G5:.5 E5:.5 D5:2", swing_amt=1.0, gate=0.85))
write(G, "Arpeggios", "shell-voicing-arp", arp("Dm7 G7 Cmaj7 A7", [0, 3, 1, 2], step=0.5, center=55, vel=76, swing_amt=1.0))

# ================================================================ Funk & Soul
G = "Funk & Soul"
write(G, "Drums", "funk-groove", drums({
    KICK: "x..o ..o. ..x. .o..", SNARE: ".... x..o .o.. x...",
    HAT: "xooo xooo xooo xooo", OPEN_HAT: ".... .... .... ..o."}), drums=True)
write(G, "Drums", "disco", drums({
    KICK: "x... x... x... x...", SNARE: ".... x... .... x...",
    OPEN_HAT: "..o. ..o. ..o. ..o.", HAT: "o... o... o... o..."}), drums=True)
write(G, "Drums", "ghost-note-funk", drums({
    KICK: "x..x ...x ..x. ..x.", SNARE: "g..g x.g. g.go x.g.", HAT: "xoxo xoxo xoxo xoxo"}), drums=True)
write(G, "Drums", "motown", drums({
    KICK: "x... .... x.x. ....", SNARE: ".... x... .... x...", TAMBOURINE: ".... x... .... x...",
    HAT: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Drums", "breakbeat", drums({
    KICK: "x.x. .... ..x. .... | ..x. ..x. ..x. ....", SNARE: ".... x... .... x... | .... x..g .g.. x...",
    HAT: "x.x. x.x. x.x. x.x."}), drums=True)
write(G, "Bass", "syncopated-funk", bassline("C G Am F", "R..R ..O. R..5 ..7."))
write(G, "Bass", "slap-octaves", bassline("Am7 Am7 D9 D9", "R..O .R.O ..R. O.RO"))
write(G, "Bass", "disco-octaves", bassline("Fmaj7 Em7 Dm7 Cmaj7", "R.O. R.O. R.O. R.O."))
write(G, "Bass", "motown-melodic", bassline("C Am F G", "R..5 O..5 R..3 ..5."))
write(G, "Chords", "ninth-stabs", comp("Am7 Am7 D9 D9", "x..x ..x. ..x. .x..", vel=90, center=66))
write(G, "Chords", "soul-progression", comp("Cmaj7 Dm7 Em7 Dm7", "x--- ..x- ..x- x---", vel=76))
write(G, "Chords", "disco-offbeats", comp("Fmaj7 Em7 Dm7 Cmaj7", "..x- ..x- ..x- ..x-", vel=82))
write(G, "Chords", "clav-sixteenths", comp("Am7 Am7 D9 D9", "x.ox .xo. x.ox .xo.", vel=86, center=66))
write(G, "Melodies", "horn-line",
      mel("A4:.5 C5:.25 D5:.25 E5:.5 G5:.5 r:.5 E5:.5 D5:.5 C5:.5 | A4:1 r:1 G4:.5 A4:1.5 | "
          "A4:.5 C5:.25 D5:.25 E5:.5 G5:.5 r:.5 A5:.5 G5:.5 E5:.5 | F#5:.5 G5:.5 E5:1 D5:1 r:1", gate=0.75))
write(G, "Melodies", "funk-riff",
      mel(" ".join(["A3:.25 r:.25 A3:.25 C4:.25 r:.5 D4:.25 D#4:.25 E4:.5 G4:.25 A4:.25 r:.5 G4:.25 E4:.25"] * 2), gate=0.7))
write(G, "Bass", "octave-pops", bassline("Em7 Em7 A7 A7", "R..G O.gR ..O. gRO.", vel=104))
write(G, "Melodies", "soul-strings", mel("C5:2 D5:1 E5:1 | F5:3 E5:.5 D5:.5 | E5:2 G5:1 A5:1 | G5:4", vel=76))
write(G, "Arpeggios", "wah-guitar-sixteenths",
      arp("Am7 Am7 D9 D9", [0, None, 2, 1, None, 3, 2, None], center=64, gate=0.5, vel=84))

# ================================================================ R&B
G = "R&B"
write(G, "Drums", "slow-jam", drums({
    KICK: "x... ...x .x.. ....", SNARE: ".... .... x... ....", HAT: "o.o. o.o. o.o. oooo"},
    swing_amt=0.4, swing_unit=0.25), drums=True)
write(G, "Drums", "nineties", drums({
    KICK: "x..x ...x ..x. ....", SNARE: ".... x... .... x...", HAT: "o.oo o.oo o.oo o.oo"},
    swing_amt=0.5, swing_unit=0.25), drums=True)
write(G, "Drums", "neo-soul", drums({
    KICK: "x... ..x. ..x. .x..", SNARE: ".... x..g .... x.g.", HAT: "o.go o.go o.go o.go"},
    swing_amt=0.7, swing_unit=0.25), drums=True)
write(G, "Drums", "new-jack-swing", drums({
    KICK: "x..x ..x. ..x. .x..", SNARE: ".... x... .... x...", HAT: "x.oo x.oo x.oo x.oo"},
    swing_amt=0.9, swing_unit=0.25), drums=True)
write(G, "Drums", "modern", drums({
    KICK: "x... .... x.x. ....", CLAP: ".... x... .... x...", HAT: "ogog ogog ogoo oooo"}), drums=True)
write(G, "Bass", "smooth-groove", bassline("Fmaj9 Em9 Dm9 Cmaj9", "R--. 5-.O -..R .3-."))
write(G, "Bass", "neo-soul-lazy", bassline("Dm9 G13 Cmaj9 Am9", "R--- --.3 --5. ....", swing_amt=0.6, swing_unit=0.25))
write(G, "Bass", "slow-jam-sub", bassline("Am9 Dm9 Gsus4 Cmaj7", "R--- ---- R--- 5---", low=28))
write(G, "Chords", "neo-soul-ninths", comp("Fmaj9 Em9 Dm9 Cmaj9", "x--- --x- --x- ----", vel=72))
write(G, "Chords", "ballad", comp("Cmaj7 Am9 Dm9 G13", vel=70))
write(G, "Chords", "slow-jam-keys", comp("Am9 Dm9 Gsus4 Cmaj7", "x--x --x- ---- ----", vel=72))
write(G, "Chords", "gospel-turnaround", comp("C:2 C7/E:2 F:2 F#dim7:2 C/G:2 A7:2 Dm7:2 G7:2", "x-----x-", vel=78))
write(G, "Melodies", "vocal-run",
      mel("E5:.25 D5:.25 C5:.25 A4:.25 C5:1 r:.5 G4:.25 A4:.25 C5:.5 D5:.5 | E5:.75 D5:.25 C5:.5 D5:.5 E5:2"))
write(G, "Melodies", "hook",
      mel("A4:.5 C5:.5 D5:.75 E5:.25 D5:.5 C5:.5 A4:1 | G4:.5 A4:.5 C5:1 D5:.5 E5:1.5 | "
          "A4:.5 C5:.5 D5:.75 E5:.25 D5:.5 C5:.5 A4:1 | G4:1 E4:1 A4:2"))
write(G, "Arpeggios", "electric-piano-sixteenths", arp("Fmaj9 Em9 Dm9 Cmaj9", [0, 2, 4, 1, 3, 2, 4, 3], vel=74))
write(G, "Bass", "trap-soul-808", bassline("Am9 Fmaj7 Dm9 E7", "R--- ---. ..R- R...", low=28))
write(G, "Chords", "trap-soul-pads", comp("Am9 Fmaj7 Dm9 E7", "x--- ---- ---- ..x-", vel=68))
write(G, "Melodies", "falsetto-hook",
      mel("A5:.5 G5:.5 E5:.5 G5:1 E5:.25 D5:.25 C5:1 | D5:.5 E5:.5 G5:.5 A5:.5 G5:2 | "
          "A5:.5 G5:.5 E5:.5 G5:1 E5:.25 D5:.25 C5:1 | D5:.75 C5:.25 A4:3", vel=82))

# ================================================================ Latin
G = "Latin"
write(G, "Drums", "reggaeton", drums({
    KICK: "x... x... x... x...", SNARE: "...x ..x. ...x ..x.", HAT: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Drums", "bossa-nova", drums({
    KICK: "x..x x..x x..x x..x", RIM: "x..x ..x. ..x. .x.. | ..x. .x.. x..x ....",
    HAT: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Drums", "samba", drums({
    KICK: "o... x... o... x...", TAMBOURINE: "xoox xoox xoox xoox", RIM: "..o. .o.. o.o. .o.."}), drums=True)
write(G, "Drums", "salsa", drums({
    CLAVES: "x..x ..x. ..x. x...", COWBELL: "x.o. x.o. x.o. x.o.",
    CONGA_MUTE: "g... x... g... g...", CONGA_HI: ".... .... .... x.x.", KICK: ".... ..x. .... ..x."}), drums=True)
write(G, "Drums", "cumbia", drums({
    GUIRO_LONG: "x... x... x... x...", GUIRO_SHORT: "..oo ..oo ..oo ..oo",
    KICK: "x... .... x... ....", CONGA_HI: ".... ..x. .... ..x."}), drums=True)
write(G, "Drums", "cha-cha", drums({
    COWBELL: "x... x... x... x...", KICK: "x... .... x... ....", CONGA_HI: ".... .... .... o.x.",
    GUIRO_LONG: "x... x... x... x..."}), drums=True)
write(G, "Bass", "tumbao", bassline("C G7 C G7", ".... ..R- .... 5---"))
write(G, "Bass", "bossa-bass", bassline("Cmaj7 Cmaj7 Dm7 G7", "R--- --5- R--- --5-"))
write(G, "Bass", "reggaeton-bass", bassline("Am F C G", "R--R --R- R--R --R-"))
write(G, "Bass", "cumbia-bass", bassline("C G7 G7 C", "R... 5... R... 5..."))
write(G, "Chords", "bossa-comping", comp("Cmaj7 A7 Dm7 G7", "x..x ..x. ..x. .x..", vel=74))
write(G, "Chords", "reggaeton-chords", comp("Am F C G", "x--x --x- x--x --x-", vel=80))
write(G, "Chords", "andalusian-cadence", comp("Am G F E", "x-x- xxx- x-x- xxx-", vel=84, center=60))
write(G, "Melodies", "trumpet-line",
      mel("E5:.5 E5:.25 F5:.25 G5:.5 E5:.5 r:.5 C5:.5 D5:.5 E5:.5 | F5:.75 E5:.25 D5:.5 C5:.5 B4:1 r:1 | "
          "E5:.5 E5:.25 F5:.25 G5:.5 E5:.5 r:.5 C6:.5 B5:.5 A5:.5 | G5:.75 F5:.25 E5:.5 D5:.5 C5:2", gate=0.8))
write(G, "Melodies", "phrygian-melody",
      mel("A4:.5 Bb4:.5 A4:.5 G#4:.5 A4:1 C5:1 | B4:.5 C5:.5 B4:.5 A4:.5 G#4:2 | "
          "F4:.5 G#4:.5 A4:.5 Bb4:.5 C5:1 Bb4:1 | A4:4"))
write(G, "Arpeggios", "montuno", arp("C G7 G7 C", [3, None, 1, 2, None, 4, 2, None], center=64, vel=86))
write(G, "Drums", "bachata", drums({
    BONGO_HI: "x.oo x.oo x.oo x.ox", BONGO_LO: "...x ...x ...x ....", GUIRO_SHORT: "x.xx x.xx x.xx x.xx",
    KICK: "x... .... x... ...."}), drums=True)
write(G, "Bass", "tango-marcato", bassline("Am E7 Am E7", "R... R... R... R.b.", vel=96))
write(G, "Melodies", "tango-violin",
      mel("E5:.5 r:.25 E5:.25 F5:.5 E5:.5 D#5:.5 E5:.5 C6:1 | B5:.5 r:.25 B5:.25 C6:.5 B5:.5 G#5:.5 A5:.5 F5:1 | "
          "E5:.5 r:.25 E5:.25 F5:.5 E5:.5 D#5:.5 E5:.5 A5:1 | G#5:.5 B5:.5 D6:.5 B5:.5 A5:2", gate=0.7))

# ================================================================ Reggae
G = "Reggae"
write(G, "Drums", "one-drop", drums({
    KICK: ".... .... x... ....", RIM: ".... .... x... ....", HAT: "o.o. o.o. o.o. o.o."},
    swing_amt=0.6), drums=True)
write(G, "Drums", "rockers", drums({
    KICK: "x... .... x... ....", SNARE: ".... x... .... x...", HAT: "o.oo .o.o o.oo .o.o"}), drums=True)
write(G, "Drums", "steppers", drums({
    KICK: "x... x... x... x...", RIM: ".... .... x... ....", HAT: "..o. ..o. ..o. ..o."}), drums=True)
write(G, "Drums", "dancehall", drums({
    KICK: "x... ..x. x... ....", SNARE: "...x ..x. ...x ..x.", HAT: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Drums", "ska", drums({
    KICK: "x... .... x... ....", SNARE: ".... x... .... x...", HAT: "..x. ..x. ..x. ..x."}), drums=True)
write(G, "Bass", "one-drop-bass", bassline("Am Dm Am Em", "R--- ..5. O-.. 3.5."))
write(G, "Bass", "dub-bass", bassline("Am G F G", "R--- --.R 5--- ....", low=28))
write(G, "Bass", "steppers-bass", bassline("Am Dm Am Em", "R... R... O... R.5."))
write(G, "Chords", "skank", comp("Am Dm Am Em", ".... x... .... x...", vel=84, center=66))
write(G, "Chords", "ska-upstrokes", comp("C F G F", "..x. ..x. ..x. ..x.", vel=84, center=66))
write(G, "Chords", "organ-bubble", comp("Am Dm Am Em", ".xx. .xx. .xx. .xx.", vel=70, center=60))
write(G, "Melodies", "melodica-dub",
      mel("E5:1 D5:.5 C5:.5 A4:2 | G4:.5 A4:.5 C5:1 D5:2 | E5:1 G5:.5 E5:.5 D5:1 C5:1 | A4:4"))
write(G, "Melodies", "ska-horns",
      mel("G5:.5 G5:.5 E5:.5 G5:.5 A5:1 G5:1 | F5:.5 F5:.5 D5:.5 F5:.5 G5:1 F5:1 | "
          "E5:.5 E5:.5 C5:.5 E5:.5 F5:.5 E5:.5 D5:.5 C5:.5 | D5:2 C5:2", gate=0.6))
write(G, "Bass", "rockers-bass", bassline("Am G F G", "R.R. ..R. 5... R.O.", low=30))
write(G, "Chords", "lovers-rock", comp("Cmaj7 Am7 Dm7 G7", ".... x-.. .... x-.x", vel=74, center=64))
write(G, "Arpeggios", "picked-skank", arp("Am Dm Am Em", [None, None, 0, None, None, 2, None, 4], center=64, gate=0.4))

# ================================================================ Classical
G = "Classical"
write(G, "Drums", "military-march", drums({
    SNARE: "X.oo X.oo X.oo Xooo | X.oo X.oo X.X. XXXX", KICK: "x... .... x... ...."}), drums=True)
write(G, "Drums", "waltz-percussion", drums({
    KICK: "x... .... ....", RIM: ".... o... o...", TAMBOURINE: ".... g... g..."}, steps=12, beats=3, bars=4),
      drums=True, beats_per_bar=3)
write(G, "Bass", "baroque-continuo",
      mel("C3:.5 E3:.5 G3:.5 C4:.5 B2:.5 D3:.5 G3:.5 B3:.5 | A2:.5 C3:.5 E3:.5 A3:.5 E2:.5 G#2:.5 B2:.5 E3:.5 | "
          "F2:.5 A2:.5 C3:.5 F3:.5 C3:.5 E3:.5 G3:.5 C4:.5 | G2:.5 B2:.5 D3:.5 G3:.5 C3:2", vel=84))
write(G, "Bass", "pedal-point", bassline("C C F/C G/C", "R--- ---- R--- ----", low=36, vel=84))
write(G, "Chords", "chorale-cadence", comp("C Am Dm G C F G C", vel=72))
write(G, "Chords", "circle-of-fifths", comp("Am Dm G C F Bdim E Am", vel=72))
write(G, "Chords", "waltz-oom-pah-pah",
      comp("C C G7 G7 G7 G7 C C", "....x-..x-..", beats=3, center=64, vel=70)
      + bassline("C C G7 G7 G7 G7 C C", ["R---........", "5---........"], beats=3, low=36, vel=84),
      beats_per_bar=3)
write(G, "Chords", "romantic-plagal", comp("C Am/C Fm/C C", vel=70))
write(G, "Melodies", "minuet",
      mel("E5:1 G5:.5 F5:.5 E5:.5 D5:.5 | C5:1 E5:1 G5:1 | F5:1 A5:.5 G5:.5 F5:.5 E5:.5 | D5:2 r:1 | "
          "E5:1 C5:.5 D5:.5 E5:.5 F5:.5 | G5:1.5 A5:.5 G5:1 | F5:.5 E5:.5 D5:1 B4:1 | C5:3", vel=84, bar=3),
      beats_per_bar=3)
write(G, "Melodies", "andante-theme",
      mel("E5:1.5 F5:.5 G5:1 E5:1 | C6:2 B5:1 r:1 | A5:1 G5:.5 F5:.5 E5:1 D5:1 | C5:3 r:1", vel=82))
write(G, "Arpeggios", "alberti-bass", arp("C F G7 C", [0, 2, 1, 2], step=0.5, center=52, vel=74))
write(G, "Arpeggios", "broken-chord-prelude", arp("C Dm7/C G7/B C", [0, 1, 2, 3, 4, 5, 4, 3], center=60, vel=74))
write(G, "Arpeggios", "harp-sweep",
      arp("Fmaj7 G Em7 Am", [0, 1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1], center=58, vel=70))
write(G, "Drums", "timpani-roll", drums({
    FLOOR_TOM_LO: "oooo oooo xxxx xxxx | xxxx XXXX XXXX X...", KICK: ".... .... .... .... | .... .... .... x..."}),
      drums=True)
write(G, "Chords", "baroque-suspensions", comp("C G/B Am Em/G F C/E Dm7 G7sus4:2 G7:2", vel=70))
write(G, "Melodies", "baroque-sequence",
      mel("C5:.25 D5:.25 E5:.25 C5:.25 D5:.25 E5:.25 F5:.25 D5:.25 E5:.25 F5:.25 G5:.25 E5:.25 F5:.25 G5:.25 A5:.25 F5:.25 | "
          "G5:.25 A5:.25 B5:.25 G5:.25 A5:.25 B5:.25 C6:.25 A5:.25 B5:.5 G5:.5 C6:1", vel=82))
write(G, "Arpeggios", "nocturne-left-hand",
      arp("Am E/G# Am/G D/F# Dm/F Am/E E7 Am", [0, 2, 4, 5, 4, 2], step=Fraction(1, 3), beats=2, center=50, vel=70))

# ================================================================ Ambient & Cinematic
G = "Ambient & Cinematic"
write(G, "Drums", "epic-toms", drums({
    FLOOR_TOM: "X..x ..x. X..x ..x.", LOW_TOM: ".... ..o. .... .ox.", KICK: "x... .... x... x..."}), drums=True)
write(G, "Drums", "heartbeat", drums({KICK: "x..o .... .... ...."}, bars=2), drums=True)
write(G, "Drums", "trailer-build", drums({
    FLOOR_TOM: "x... x... x... x... | x.x. x.x. x.x. x.x. | xxxx xxxx xxxx xxxx | XXXX XXXX XXXX XXXX",
    SNARE: ".... .... .... .... | .... .... .... .... | .... .... .... .... | oooo ooox xxxX XXXX"}), drums=True)
write(G, "Drums", "soft-percussion", drums({
    MARACAS: "g.o. g.o. g.o. g.o.", RIM: ".... ..o. .... ..o."}), drums=True)
write(G, "Bass", "drone", bassline("Am:8 F:8", BHOLD, vel=80))
write(G, "Bass", "ostinato", bassline("Am Am F G", "R.RR R.RR R.RR R.RR", vel=90))
write(G, "Bass", "low-swells", bassline("Am:8 Fmaj7:8 C:8 G:8", BHOLD, vel=76, low=28))
write(G, "Chords", "epic-minor", comp("Am:8 F:8 C:8 G:8", vel=74, center=60))
write(G, "Chords", "floating-pads", comp("Cadd9 Gsus4 Am7 Fmaj7", vel=64, center=66))
write(G, "Chords", "suspense", comp("Am:8 Bb/A:8", vel=64, center=58))
write(G, "Chords", "heroic", comp("F G Am Am", "x--- ---- x--- x---", vel=82))
write(G, "Melodies", "slow-theme", mel("A4:2 C5:1 E5:1 | D5:3 C5:1 | B4:2 G4:1 B4:1 | A4:4", vel=80))
write(G, "Melodies", "ambient-piano-notes",
      mel("E5:1.5 r:.5 A4:1 G5:1 | r:2 C5:2 | D5:1.5 r:.5 E5:2 | r:4", vel=70))
write(G, "Arpeggios", "string-ostinato", arp("Am Am F G", [0, 1, 0, 2, 0, 1, 0, 2], center=62, vel=78))
write(G, "Arpeggios", "slow-wide-arp", arp("Cadd9 Gsus4 Am7 Fmaj7", [0, 2, 4, 6, 5, 3, 1, 3], step=0.5, center=55, vel=70))
write(G, "Drums", "taiko-ensemble", drums({
    FLOOR_TOM_LO: "X... ..x. x... X... | X... ..x. x.x. XXXX", LOW_TOM: "..o. o... ..o. .o..",
    RIM: "x.x. x.x. x.x. x.x."}), drums=True)
write(G, "Chords", "lydian-wonder", comp("C:8 D/C:8", vel=64, center=64))
write(G, "Melodies", "music-box",
      mel("E6:.5 C6:.5 G5:.5 C6:.5 D6:1 B5:1 | C6:.5 A5:.5 E5:.5 A5:.5 B5:1 G5:1 | "
          "A5:.5 F5:.5 C5:.5 F5:.5 G5:1 E5:1 | F5:.5 D5:.5 B4:.5 D5:.5 C5:2", vel=70, gate=0.5))
write(G, "Arpeggios", "pulsing-strings", arp("Dm:8 Bb:8 F:8 C:8", [0, 0, 1, 1, 2, 2, 1, 1], step=0.5, center=60, vel=72))

# ================================================================ Lo-fi
G = "Lo-fi"
write(G, "Drums", "lazy-boom-bap", drums({
    KICK: "o... ...o ..o. ....", SNARE: ".... o... .... o...", HAT: "g.g. g.g. g.g. g.g."},
    swing_amt=0.6, swing_unit=0.25), drums=True)
write(G, "Drums", "rim-chill", drums({
    KICK: "x... ..x. ..x. ....", RIM: ".... o... .... o...", HAT: "o.g. o.g. o.g. o.gg"},
    swing_amt=0.5, swing_unit=0.25), drums=True)
write(G, "Drums", "jazzhop", drums({
    KICK: "x..x .... ..x. ....", SNARE: ".... x..g .... x...", RIDE: "o.o. o.o. o.o. o.o."},
    swing_amt=0.7), drums=True)
write(G, "Drums", "sleepy", drums({
    KICK: "x... .... ..x. ....", SNARE: ".... .... o... ....", HAT: "g... g... g... g..."},
    swing_amt=0.6), drums=True)
write(G, "Bass", "mellow", bassline("Fmaj7 Em7 Dm7 Cmaj7", "R--- ..5. R-.. 3...", vel=86, swing_amt=0.6, swing_unit=0.25))
write(G, "Bass", "round-sub", bassline("Dm9 G7 Cmaj7 Am7", "R--- ---- R--- 5-N-", vel=86))
write(G, "Chords", "lazy-sevenths", comp("Fmaj7 Em7 Dm7 Cmaj7", "x--- ---- ..x- ----", vel=68, swing_amt=0.6, swing_unit=0.25))
write(G, "Chords", "ii-V-I-vi", comp("Dm9 G7 Cmaj9 Am7", "x--- --x- ---- ----", vel=68))
write(G, "Chords", "dreamy-minor", comp("Am9 Dm9 Em7 Am9", "x--- ---- --x- ----", vel=66))
write(G, "Chords", "relative-minor-turn", comp("Cmaj9 Bm7b5 E7 Am9", vel=64))
write(G, "Melodies", "soft-keys",
      mel("E5:.75 G5:.25 A5:1 G5:.5 E5:.5 D5:1 | C5:.75 D5:.25 E5:2 r:1 | A4:.75 C5:.25 D5:1 E5:.5 G5:.5 E5:1 | D5:3 r:1",
          vel=72, swing_amt=0.6))
write(G, "Melodies", "jazzy-guitar-lick",
      mel("A4:.5 C5:.5 E5:.5 G5:.5 F#5:.25 G5:.25 E5:1 r:.5 | D5:.5 E5:.5 C5:1 A4:2", vel=74, swing_amt=0.6))
write(G, "Arpeggios", "dreamy-arp", arp("Fmaj7 Em7 Dm7 Cmaj7", [0, 1, 2, 3, 4, 3, 2, 1], step=0.5, vel=66, swing_amt=0.6))
write(G, "Drums", "dusty-shuffle", drums({
    KICK: "x... ..x. .x.. ....", SNARE: ".... x... .... x..g", RIDE: "o..o o..o o..o o..o"},
    swing_amt=0.7, swing_unit=0.25), drums=True)
write(G, "Melodies", "rhodes-melody",
      mel("C5:.75 E5:.25 G5:1 B5:.5 A5:.5 G5:1 | F5:.75 E5:.25 D5:1 E5:2 | "
          "A4:.75 C5:.25 E5:1 G5:.5 F5:.5 E5:1 | D5:4", vel=70, swing_amt=0.6))

# ================================================================ Metal
G = "Metal"
write(G, "Drums", "double-kick", drums({
    KICK: "xoxo xoxo xoxo xoxo", SNARE: ".... X... .... X...", RIDE: "x.x. x.x. x.x. x.x."}), drums=True)
write(G, "Drums", "blast-beat", drums({
    KICK: "x.x. x.x. x.x. x.x.", SNARE: ".x.x .x.x .x.x .x.x", RIDE: "x.x. x.x. x.x. x.x."}), drums=True)
write(G, "Drums", "thrash", drums({
    KICK: "x... x... x... x...", SNARE: "..x. ..x. ..x. ..x.", HAT: "x.x. x.x. x.x. x.x."}), drums=True)
write(G, "Drums", "breakdown", drums({
    KICK: "x..x ..x. ..x. .x..", SNARE: ".... .... X... ....", CHINA: "x... x... x... x..."}), drums=True)
write(G, "Drums", "gallop", drums({
    KICK: "x.xx x.xx x.xx x.xx", SNARE: ".... x... .... x...", RIDE: "x... x... x... x..."}), drums=True)
write(G, "Drums", "djent-groove", drums({
    KICK: "x..x .x.. x.xx ..x. | x.x. .x.. x..x .x..", SNARE: ".... X... .... X...",
    HAT: "x.x. x.x. x.x. x.x."}), drums=True)
write(G, "Bass", "chug-sixteenths", bassline("Am Am F G", "RRRR .RRR R.RR RRRR", low=28))
write(G, "Bass", "gallop-bass", bassline("Am Am F G", "R.RR R.RR R.RR R.RR", low=28))
write(G, "Bass", "breakdown-bass", bassline("Am Am Bb Bb", "R..R ..R. ..R. .R..", low=28))
write(G, "Chords", "power-chord-chugs", comp("A5 A5 F5 G5", "xxxx .xxx x.xx xx-.", center=50, vel=100))
write(G, "Chords", "phrygian-power-chords", comp("A5 Bb5 A5 C5:2 Bb5:2", "x-x- x-x- x-x- x-x-", center=50, vel=100))
write(G, "Chords", "harmonic-minor-epic", comp("Am F Dm E", "x--- ---- x--- x---", vel=84))
write(G, "Melodies", "low-riff",
      mel("A2:.25 A2:.25 C3:.25 A2:.25 A2:.25 D3:.25 A2:.25 D#3:.25 E3:.5 A2:.25 A2:.25 G3:.5 F3:.5 | "
          "A2:.25 A2:.25 C3:.25 A2:.25 A2:.25 D3:.25 A2:.25 C3:.25 Bb2:1 A2:1", vel=104, gate=0.8))
write(G, "Melodies", "harmonic-minor-lead",
      mel("A4:.25 B4:.25 C5:.25 D5:.25 E5:.5 F5:.5 G#5:.5 A5:.5 G#5:.25 F5:.25 E5:.5 | "
          "D5:.25 C5:.25 B4:.25 C5:.25 D5:.5 E5:.5 B4:2"))
write(G, "Arpeggios", "sweep-arpeggios", arp("Am Dm E Am", [0, 1, 2, 3, 4, 5, 4, 3, 2, 1, 0, 1], step=Fraction(1, 6), center=64))
write(G, "Drums", "groove-metal", drums({
    KICK: "xx.. x.xx ..x. xx..", SNARE: ".... .... X... ....", RIDE_BELL: "x.x. x.x. x.x. x.x."}), drums=True)
write(G, "Melodies", "tremolo-picking",
      mel(" ".join("%s:.25" % p for p in ("E5 " * 4 + "F5 " * 4 + "E5 " * 4 + "D5 " * 4 +
                                          "C5 " * 4 + "B4 " * 4 + "C5 " * 4 + "A4 " * 4).split()), gate=0.8))
write(G, "Arpeggios", "neoclassical-arp",
      arp("Am Dm G C F Bdim E E7", [0, 1, 2, 3, 2, 1], step=Fraction(1, 6), beats=2, center=64))

# ================================================================ Blues
G = "Blues"
shuffle_notes = []
for beat in range(8):
    shuffle_notes += [(beat, 0.2, HAT, 100), (beat + 2 / 3, 0.15, HAT, 70)]
    shuffle_notes.append((beat, 0.3, KICK if beat % 2 == 0 else SNARE, 115 if beat % 2 == 0 else 110))
write(G, "Drums", "shuffle", shuffle_notes, drums=True)
write(G, "Drums", "slow-blues", drums({
    HAT: "xooxooxooxoo", KICK: "x.....x.....", SNARE: "...x.....x.."}, steps=12, bars=2), drums=True)
write(G, "Drums", "texas-shuffle", drums({
    RIDE: "x.ox.ox.ox.o", KICK: "x.....x.....", SNARE: "...x.....x.."}, steps=12, bars=2), drums=True)
write(G, "Drums", "boogie", drums({
    KICK: "x..x..x..x..", SNARE: "...x.....x..", HAT: "x.ox.ox.ox.o"}, steps=12, bars=2), drums=True)
TWELVE_BAR = "C7 F7 C7 C7 F7 F7 C7 C7 G7 F7 C7 G7"
write(G, "Bass", "boogie-woogie", bassline(TWELVE_BAR, "R.3. 5.6. 7.6. 5.3.", swing_amt=1.0))
write(G, "Bass", "walking-shuffle", walking(TWELVE_BAR))
write(G, "Bass", "minor-blues-bass",
      bassline("Am7 Am7 Am7 Am7 Dm7 Dm7 Am7 Am7 E7 Dm7 Am7 E7", "R--. R-5. O--. 5-3.", swing_amt=1.0))
triplet_comp = [(0, 0.6), (2 / 3, 0.3), (1, 0.6), (5 / 3, 0.3), (2, 0.6), (8 / 3, 0.3), (3, 0.6), (11 / 3, 0.3)]
twelve = []
for i, symbol in enumerate("C7 C7 C7 C7 F7 F7 C7 C7 G7 F7 C7 G7".split()):
    for offset, ln in triplet_comp:
        twelve += [(i * 4 + offset, ln, p, 80) for p in voicing(symbol, None, 62)]
write(G, "Chords", "twelve-bar", twelve)
write(G, "Chords", "quick-change", comp(TWELVE_BAR, "x--- --x- .... ....", vel=78, swing_amt=1.0))
write(G, "Chords", "minor-blues", comp("Am7 Am7 Am7 Am7 Dm7 Dm7 Am7 Am7 Fmaj7 E7 Am7 E7", "x--- ---- ..x- ....", vel=76))
write(G, "Melodies", "blues-lick",
      mel("C5:.5 Eb5:.5 F5:.5 F#5:.5 G5:1 Eb5:.5 C5:.5 | Bb4:.5 C5:1.5 r:2", swing_amt=1.0))
write(G, "Melodies", "call-lick",
      mel("G5:.5 Bb5:.5 G5:.5 F5:.5 Eb5:.5 C5:.5 r:1 | C5:.5 Eb5:.5 E5:.5 G5:.5 A5:1 G5:1", swing_amt=1.0))
write(G, "Chords", "jump-blues-stabs", comp(TWELVE_BAR, "..x. ..x. ..x. ..x.", vel=84, center=66, swing_amt=1.0))
write(G, "Melodies", "turnaround-lick",
      mel("G5:1/3 F#5:1/3 F5:1/3 E5:1/3 Eb5:1/3 D5:1/3 C5:1 Bb4:1 | A4:1/3 C5:1/3 Eb5:1/3 E5:2/3 C5:1/3 G4:1 G4:1"))
write(G, "Arpeggios", "slow-blues-triplets", arp("C7 F7 C7 G7", [0, 2, 3, 1, 2, 3], step=Fraction(1, 3), center=60, vel=74))

# ================================================================ Video Game & Chiptune
G = "Video Game & Chiptune"
write(G, "Drums", "chip-beat", drums({
    KICK: "x..x ..x. x..x ..x.", SNARE: ".... x... .... x..x", HAT: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Drums", "boss-battle", drums({
    KICK: "x.x. x.x. x.x. x.x. | x.x. x.x. x... ....",
    SNARE: "..x. ..x. ..x. ..x. | ..x. ..x. .... ....",
    HIGH_TOM: ".... .... .... .... | .... .... xx.. ....",
    MID_TOM: ".... .... .... .... | .... .... ..xx ....",
    LOW_TOM: ".... .... .... .... | .... .... .... xxXX",
    CRASH: "x... .... .... .... | .... .... .... ...."}), drums=True)
write(G, "Drums", "hero-march", drums({
    SNARE: "x.oo x... x.oo x.o. | x.oo x... x.oo xxxx", KICK: "x... x... x... x...",
    CRASH: "x... .... .... .... | .... .... .... ...."}), drums=True)
write(G, "Drums", "puzzle-bounce", drums({
    KICK: "x... .... ..x. ....", CLAP: ".... x... .... x...", TAMBOURINE: "..o. ..o. ..o. ..o."},
    swing_amt=0.8), drums=True)
write(G, "Drums", "dungeon-crawl", drums({
    KICK: "x..x .... x... ....", RIM: "..x. ..x. ..x. .x..", FLOOR_TOM_LO: ".... .... .... ..oo"}), drums=True)
write(G, "Bass", "octave-runner", bassline("Am F G E", "R.O. R.O. R.OR O.O."))
write(G, "Bass", "walking-eighths", bassline("C G/B Am Em/G F C/E Dm G", "R.5.O.5.", beats=2))
write(G, "Bass", "boss-pulse", bassline("Am Bb Am G#dim", "RRO. RRO. RRO. ROb.", low=28))
write(G, "Chords", "heroic-fanfare", comp("C Ab:2 Bb:2 C F/C:2 G/C:2", "X--x --x- x--- ----", vel=88))
write(G, "Chords", "level-select", comp("Cmaj7 Am7 Fmaj7 G7sus4", "x..x ..x. ..x. x...", vel=78, center=66))
write(G, "Chords", "castle-minor", comp("Am:2 Dm/A:2 E/G#:2 Am:2 F:2 Dm:2 E7:4", "x-.x x-.x", vel=80))
write(G, "Melodies", "overworld-adventure",
      mel("C5:.5 G4:.5 C5:.5 E5:.5 G5:1 E5:.5 C5:.5 | D5:.5 F5:.5 A5:1 G5:.5 F5:.5 E5:1 | "
          "C5:.5 E5:.5 G5:.5 C6:.5 B5:.5 A5:.5 G5:.5 E5:.5 | F5:.5 D5:.5 B4:.5 D5:.5 C5:2", gate=0.75))
write(G, "Melodies", "dungeon-theme",
      mel("A4:.5 r:.5 E5:.5 r:.5 D#5:.5 E5:.5 r:1 | A4:.5 r:.5 F5:.5 r:.5 E5:.5 D5:.5 r:1 | "
          "C5:.5 B4:.5 A4:.5 G#4:.5 A4:.5 C5:.5 B4:.5 G#4:.5 | A4:2 r:2", gate=0.6))
write(G, "Melodies", "victory-fanfare",
      mel("G4:1/3 C5:1/3 E5:1/3 G5:1.5 E5:.5 G5:1 | A5:1/3 G5:1/3 F5:1/3 E5:1 D5:1 G5:1 | C6:3 r:1", gate=0.85))
write(G, "Melodies", "shop-jingle",
      mel("E5:.5 G5:.5 C6:.5 G5:.5 A5:.5 G5:.5 E5:1 | F5:.5 A5:.5 D6:.5 A5:.5 B5:.5 A5:.5 G5:1 | "
          "E5:.5 G5:.5 C6:.5 E6:.5 D6:.5 C6:.5 A5:.5 B5:.5 | C6:1 G5:1 C5:2", gate=0.7))
write(G, "Melodies", "game-over", mel("C5:1 B4:1 Bb4:1 A4:1 | Ab4:1 G4:1 F#4:1 F4:1 | E4:2 C4:2 | r:4", vel=84))
write(G, "Melodies", "space-shooter",
      mel("A5:.25 E5:.25 A4:.25 E5:.25 C6:.25 E5:.25 B5:.25 E5:.25 A5:.5 G5:.5 E5:1 | "
          "F5:.25 C5:.25 F4:.25 C5:.25 A5:.25 C5:.25 G5:.25 C5:.25 F5:.5 E5:.5 D5:1 | "
          "G5:.25 D5:.25 G4:.25 D5:.25 B5:.25 D5:.25 A5:.25 D5:.25 G5:.5 F5:.5 E5:1 | "
          "E5:.25 G#5:.25 B5:.25 E6:.25 D6:.5 B5:.5 G#5:1 A5:1", gate=0.7))
write(G, "Arpeggios", "chip-chord-arp", arp("C Am F G", [0, 1, 2], step=0.125, center=72, gate=0.95))
write(G, "Arpeggios", "puzzle-arp", arp("Cmaj7 Em7 Fmaj7 G7", [0, 2, 1, 3, 2, 4, 3, 5], center=70))
write(G, "Arpeggios", "boss-arp", arp("Am Bb Am E", [0, 1, 2, 1, 3, 2, 4, 3], center=60, vel=88))

# ================================================================ Synthwave & 80s
G = "Synthwave & 80s"
write(G, "Drums", "outrun-drive", drums({
    KICK: "x... x... x... x...", SNARE: ".... X... .... X...", HAT: "x.x. x.x. x.x. x.x.",
    MARACAS: ".o.o .o.o .o.o .o.o", CRASH: "x... .... .... .... | .... .... .... ...."}), drums=True)
write(G, "Drums", "slow-retro", drums({
    KICK: "x... .... ..x. ....", SNARE: ".... .... X... ....", CLAP: ".... .... X... ....",
    HAT: "o.o. o.o. o.o. o.o.", FLOOR_TOM: ".... .... .... .... | .... .... .... .oxx"}), drums=True)
write(G, "Drums", "drum-machine-pop", drums({
    KICK: "x..x ..x. x... ..x.", CLAP: ".... x... .... x...", HAT: "x.x. x.xx x.x. x.x.",
    COWBELL: "..o. .... ..o. ...."}), drums=True)
write(G, "Drums", "electronic-tom-fill", drums({
    SNARE: "x... .... .... ....", HIGH_TOM: "..xx x... .... ....", MID_TOM: ".... .xxx .... ....",
    LOW_TOM: ".... .... xxx. ....", FLOOR_TOM: ".... .... ...x xx..", KICK: ".... .... .... ..xx"}), drums=True)
write(G, "Bass", "octave-pulse", bassline("Dm Bb C Am", "RORO RORO RORO RORO"))
write(G, "Bass", "night-drive", bassline("Fmaj7 G Em7 Am", "R.RO .RR. R.RO .R5."))
write(G, "Chords", "neon-pads", comp("Fmaj7 Am7 Dm9 Em7", vel=66, center=64))
write(G, "Chords", "retro-stabs", comp("Dm Bb C Am", "x..x ..x. ..x. ....", vel=86, center=64))
write(G, "Chords", "power-ballad", comp("C G/B Am G F C/E Dm G", "x--- x-x- x--- x-x-", vel=76))
write(G, "Melodies", "sunset-lead",
      mel("A4:1 C5:.5 E5:1.5 D5:1 | C5:.5 D5:.5 E5:1 G5:1 E5:1 | F5:1.5 E5:.5 D5:1 C5:1 | D5:1.5 E5:.5 C5:2"))
write(G, "Melodies", "eighties-sax",
      mel("E5:.75 G5:.25 A5:1.5 G5:.5 E5:.5 D5:.5 | C5:.25 D5:.25 E5:.5 D5:.5 C5:.5 A4:2 | "
          "G4:.5 A4:.5 C5:.5 D5:.5 E5:1 G5:.5 A5:.5 | C6:1.5 B5:.25 A5:.25 G5:2", vel=88))
write(G, "Arpeggios", "sequencer-sixteenths", arp("Dm Bb C Am", [0, 3, 1, 3, 2, 3, 1, 3], center=57, gate=0.6))
write(G, "Arpeggios", "two-octave-sweep", arp("Fmaj7 G Am Am", [0, 1, 2, 3, 4, 5, 6, 7], center=60, gate=0.7))

# ================================================================ Techno
G = "Techno"
write(G, "Drums", "peak-time", drums({
    KICK: "x... x... x... x...", CLAP: ".... x... .... x...", HAT: "..x. ..x. ..x. ..x.",
    RIDE: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Drums", "minimal", drums({
    KICK: "x... x... x... x...", RIM: "...o ..o. .o.. ...o | ..o. ...o .... .o..",
    HAT: "..o. ..o. ..o. ..og"}), drums=True)
write(G, "Drums", "rumble", drums({
    KICK: "x... x... x... x...", FLOOR_TOM_LO: ".go. .go. .go. .go.", HAT: "..x. ..x. ..x. ..x.",
    CLAP: ".... .... .... x..."}), drums=True)
write(G, "Drums", "industrial", drums({
    KICK: "x... x... x..x x...", SNARE: ".... x... .... x..o", HAT: "xoxx xoxx xoxx xoxx",
    CHINA: "x... .... .... .... | .... .... .... ...."}), drums=True)
write(G, "Drums", "broken-techno", drums({
    KICK: "x... ..x. ..x. x... | x... ..x. .... x.x.", CLAP: ".... x... .... x...",
    HAT: "o.oo o.oo o.oo o.oo"}), drums=True)
write(G, "Bass", "acid-line",
      mel("A2:.25 A2:.25 A3:.25 A2:.25 C3:.25 A2:.25 G3:.25 A2:.25 E3:.25 A2:.25 A3:.25 C3:.25 D#3:.25 E3:.25 A2:.25 G2:.25 | "
          "A2:.25 A2:.25 A3:.25 A2:.25 C3:.25 A2:.25 G3:.25 A2:.25 C4:.25 A3:.25 G3:.25 E3:.25 D3:.25 C3:.25 D3:.25 E3:.25",
          vel=100, gate=0.55))
write(G, "Bass", "offbeat-roll", bassline("Am:16", "..RR ..RR ..RR ..RG", vel=96))
write(G, "Bass", "sub-pulse", bassline("Am:8 G:4 F:4", "R... ..R. R... ..R.", low=28))
write(G, "Chords", "dub-chord-stab", comp("Am7:16", "..x. .... ..x. ..x. | .... ..x. .... x...", vel=84, center=60))
write(G, "Chords", "detroit-strings", comp("Dm9 Em7 Fmaj7 Em7", vel=66, center=64))
write(G, "Melodies", "hypnotic-dotted-lead",
      mel("E5:.75 A5:.75 E5:.5 G5:.75 E5:.75 D5:.5 | E5:.75 A5:.75 E5:.5 C6:.75 B5:.75 G5:.5", gate=0.5))
write(G, "Arpeggios", "polymeter-arp", arp("Am:16", [0, 3, 2, 4, 1], center=57, gate=0.5))
write(G, "Arpeggios", "rising-sequence", arp("Am Am C Dm", [0, 1, 2, 3, 4, 5, 6, 7], center=52, gate=0.5))

# ================================================================ Afrobeats & Amapiano
G = "Afrobeats & Amapiano"
write(G, "Drums", "afrobeats", drums({
    KICK: "x... ..x. ..x. ....", CLAP: ".... x... .... x...", RIM: "..x. ..x. ...x ..x.",
    MARACAS: "x.ox x.ox x.ox x.ox", CONGA_HI: ".... .... .x.. ..x."}), drums=True)
write(G, "Drums", "amapiano", drums({
    KICK: "x... .... x... ....", RIM: ".... ..x. .... x.x. | .... ..x. ..x. x...",
    MARACAS: "xoxo xoxo xoxo xoxo", CLAP: ".... x... .... x..."}, swing_amt=0.3, swing_unit=0.25), drums=True)
write(G, "Drums", "highlife-bell", drums({
    COWBELL: "x.x.xx.x.x.x", KICK: "x.....x.....", CONGA_HI: "...x.....x.x", CONGA_LO: "......x.....",
    MARACAS: "xooxooxooxoo"}, steps=12, bars=2), drums=True)
write(G, "Drums", "afro-house", drums({
    KICK: "x... x... x... x...", CONGA_HI: "..x. ..xx ..x. .x..", CONGA_LO: "x... .... x..x ....",
    HAT: "..o. ..o. ..o. ..o."}), drums=True)
write(G, "Bass", "log-drum",
      mel("D2:.75 D2:.75 F2:.5 r:.5 A2:.5 D2:1 | G2:.75 G2:.75 B2:.5 r:.5 D3:.5 G2:1 | "
          "C2:.75 C2:.75 E2:.5 r:.5 G2:.5 C2:.5 C3:.5 | A2:.75 A2:.75 C3:.5 r:.5 E3:.5 A2:1", vel=104, gate=0.6))
write(G, "Bass", "afrobeats-bass", bassline("Fmaj7 G Em7 Am7", "R..R ..R. ..5. R..."))
write(G, "Bass", "highlife-bass", bassline("C F C G", "R..5 ..R. 3..5 .R.."))
write(G, "Chords", "afro-guitar-skank", comp("Fmaj7 G Em7 Am7", ".x.x ..x. .x.. x.x.", vel=74, center=68))
write(G, "Chords", "amapiano-keys", comp("Dm9 Em7 Fmaj9 Em7", "x-.x -.x- ..x- ....", vel=72))
write(G, "Melodies", "highlife-guitar",
      mel("E5:.25 G5:.25 C6:.25 G5:.25 E5:.5 D5:.5 C5:.5 D5:.5 E5:1 | "
          "F5:.25 A5:.25 C6:.25 A5:.25 F5:.5 E5:.5 D5:.5 E5:.5 F5:1 | "
          "E5:.25 G5:.25 C6:.25 G5:.25 E5:.5 G5:.5 A5:.5 G5:.5 E5:1 | D5:.5 B4:.5 G4:.5 B4:.5 C5:2", gate=0.7))
write(G, "Melodies", "afrobeat-horns",
      mel("A4:.5 r:.25 A4:.25 C5:.5 D5:.5 r:.5 E5:.25 D5:.25 C5:.5 A4:.5 | G4:.5 A4:1.5 r:2", gate=0.7))
write(G, "Arpeggios", "palm-wine-picking", arp("C F C G", [0, 3, 1, 4, 2, 4, 1, 3], center=64, vel=78))

# ================================================================ Gospel
G = "Gospel"
write(G, "Drums", "gospel-shuffle", drums({
    KICK: "x.....x..x.. | x..x..x.....", SNARE: "..gX.g..gX.g", PEDAL_HAT: "x..x..x..x..",
    TAMBOURINE: "...x.....x.."}, steps=12), drums=True)
write(G, "Drums", "praise-break", drums({
    KICK: "x..x ..x. x..x ..x.", SNARE: "..x. x.xx ..x. x.xx", RIDE: "x.x. x.x. x.x. x.x.",
    CRASH: "x... .... .... .... | .... .... .... ...."}), drums=True)
write(G, "Drums", "sunday-ballad", drums({
    KICK: "x.......x.x.", RIM: "...x.....x..", RIDE: "o.oo.oo.oo.o"}, steps=12, bars=2), drums=True)
write(G, "Bass", "walk-up-turnaround", bassline("C:2 Am7:2 Dm7:2 G7:2 C:2 C7:2 F:2 Fm6:2", "R---5-N-"))
write(G, "Bass", "shout-bass", bassline("C7 F7 C7 G7", "R.3. 5.6. O.6. 5.N."))
write(G, "Chords", "two-five-ninths", comp("Em7:2 A7b9:2 Dm9:2 G7b9:2 Cmaj9:2 A7#9:2 Dm9:2 G13:2", "x----.x-", vel=76))
write(G, "Chords", "church-plagal", comp("C:2 F/C:2 C:2 Fm6/C:2 C:2 F/C:2 G/F:2 C/E:2", "x-.xx---", vel=74))
write(G, "Chords", "passing-diminished", comp("C C#dim7 Dm7 D#dim7 Em7 A7 Dm7 G7", "x--- --x- x--- ----", vel=74))
write(G, "Melodies", "gospel-riff",
      mel("C5:.25 D5:.25 Eb5:.25 E5:.25 G5:.5 A5:.5 G5:.5 E5:.5 C5:1 | A4:.5 C5:.5 D5:.25 Eb5:.25 E5:.5 D5:.5 C5:1.5"))
write(G, "Melodies", "call-to-worship",
      mel("G4:1 C5:1.5 D5:.5 E5:1 | D5:.5 C5:.5 A4:1 C5:2 | E5:1 G5:1.5 E5:.5 D5:1 | C5:4", vel=84))
write(G, "Arpeggios", "organ-triplets", arp("C F/C G/C C", [0, 1, 2, 3, 2, 1], step=Fraction(1, 3), center=62, vel=74))

# ================================================================ Folk & Celtic
G = "Folk & Celtic"
write(G, "Drums", "bodhran-jig", drums({
    FLOOR_TOM: "X.ox.oX.ox.o", LOW_TOM: "..g..g..g..g", KICK: "x.....x....."}, steps=12, bars=2), drums=True)
write(G, "Drums", "stomp-clap", drums({
    KICK: "x... ..x. x... ....", CLAP: ".... x... .... x...", TAMBOURINE: "o.o. o.o. o.o. o.o."}), drums=True)
write(G, "Drums", "reel-brushes", drums({
    SNARE: "xg.g og.g xg.g og.g", KICK: "x... .... x... ....", TAMBOURINE: "..o. ..o. ..o. ..o."}), drums=True)
write(G, "Bass", "drone-fifths", bassline("Am:16", "R" + "-" * 31 + "L" + "-" * 31, vel=80))
write(G, "Bass", "modal-root-fifth", bassline("Am G Am Em", "R... 5... R... 5..."))
write(G, "Chords", "folk-strum", comp("Am C G Am", "x-x- .xx- .xx. x-..", vel=78))
write(G, "Chords", "dorian-chords", comp("Am7 D Am7 D/F#", "x--- --x- ---- x---", vel=72))
write(G, "Chords", "jig-comp", comp("C F C G", "x-.x-.x-.x-.", vel=76, steps_per_beat=3))
write(G, "Melodies", "jig-tune", mel(eighths(
    "E5 C5 C5 G4 C5 E5 D5 B4 G4 B4 D5 F5 | E5 C5 C5 G4 C5 E5 F5 A5 F5 E5 D5 C5 | "
    "D5 B4 G4 B4 D5 G5 E5 C5 A4 C5 E5 A5 | G5 F5 E5 D5 C5 B4 C5:2/3 D5:1/3 C5:1"), gate=0.85))
write(G, "Melodies", "reel-tune", mel(eighths(
    "A4 E5 E5 D5 E5 A5 E5 D5 | C5 B4 A4 B4 C5 D5 E5 G5 | A5 G5 E5 D5 E5 A4 A4 G4 | E4 G4 A4 B4 C5 B4 A4:1",
    ".5"), gate=0.85))
write(G, "Melodies", "slow-air",
      mel("A4:1.5 B4:.5 C5:1 E5:1 | D5:2 C5:.5 B4:.5 A4:1 | G4:1.5 A4:.5 C5:1 D5:1 | E5:3 r:1", vel=80))
write(G, "Arpeggios", "fingerpicking", arp("C G/B Am Em/G F C/E Dm G", [0, 4, 2, 5, 1, 4, 2, 5], beats=2, center=58, vel=74))
write(G, "Arpeggios", "harp-triplets", arp("Am G C Em", [0, 2, 4, 3, 1, 2], step=Fraction(1, 3), center=60, vel=72))

# ---------------------------------------------------------------- the rest of the library
import mellow  # noqa: E402
import driving  # noqa: E402

mellow.generate()
driving.generate()
import variations  # noqa: E402

variations.generate()

import groove  # noqa: E402

GROOVE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".ai", "datasets", "groove-download",
                      "extracted", "groove")
if "--groove" in sys.argv:
    GROOVE = sys.argv[sys.argv.index("--groove") + 1]
if "--without-groove" in sys.argv:
    print("groove: left out (--without-groove): the recorded drum loops are missing from this library")
elif os.path.exists(os.path.join(GROOVE, "info.csv")):
    groove.generate(GROOVE)
else:
    sys.exit("The Groove MIDI Dataset is missing (%s). Download groove-v1.0.0-midionly.zip from "
             "https://magenta.tensorflow.org/datasets/groove and unzip it there, pass --groove <folder>, or "
             "--without-groove to leave the recorded drum loops out." % os.path.normpath(GROOVE))
finish()
