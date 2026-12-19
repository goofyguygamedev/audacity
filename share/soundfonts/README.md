# Built-in SoundFonts

daw/main (ADR-0025, ADR-0026). The only SoundFonts that ship with the app. Everything else is an optional
download in the **Sound packs** window (see `share/soundpacks`). Both are made entirely by synthesis and contain
no recorded samples, so they are CC0 1.0.

- `Synth-Drum-Kits.sf3` has 19 original drum kits (General MIDI drum presets, bank 128, programs 24–44),
  made entirely by synthesis with `share/soundpacks/tools/build_synthkits.py`. They contain no recorded
  samples. CC0 1.0 (see `Synth-Drum-Kits.license.txt`).
- `Synth-Orchestra.sf3` (42.5 MB) has 77 original, deliberately odd instruments, one per General MIDI program
  of their family (bank 0), made with `share/soundpacks/tools/build_synthorchestra.py`. They are not copies of
  real instruments: talking organs, rubber-band basses, bubble clarinets, laser harpsichords... CC0 1.0 (see
  `Synth-Orchestra.license.txt`).
  - Keys: Glass Grand 0, Rubber Piano 1, Music Box Grand 2, Wobbly Tape Piano 3, Space Tines 4, Crystal Ball Keys 5, Laser Harpsichord 6, Thumb Cloud 7
  - Organs: Bubble Organ 16, Talking Organ 17, Fuzz Pipes 18, Glass Cathedral 19, Kazoo Organ 20, Squeezebox Robot 21, Wah Harmonica 22, Warped Record Organ 23
  - Guitars: Bendy Nylon 24, Buzz Sitar Steel 25, Cosmic Jazz Box 26, Chorus Glass Guitar 27, Banjo Bot 28, Quack Fuzz 29, Chainsaw Guitar 30, Harmonic Glitter 31
  - Basses: Boing Bass 32, Rubber Band Bass 33, Gulp Bass 34, Whale Fretless 35, Laser Slap 36, Wobble Bass 37, Acid Squelch 38, Crunchy Sub 39
  - Strings: Singing Saw 40, Glass Viola 41, Tin Can Cello 42, Grumble Bow 43, Hummingbird Tremolo 44, Raindrop Pizzicato 45, Star Harp 46
  - Ensembles and voices: Swarm Strings 48, Glacier 49, Tape Strings 50, Arp Strings 51, Morph Choir 52, Robot Choir 53, Ghost Voices 54, Power Chord Stabs 55
  - Brass: Kazoo Trumpet 56, Elephant Trombone 57, Burp Tuba 58, Wah-Wah Mute 59, Alien Horn 60, Fanfare Bot 61, Laser Brass 62, Bubble Brass 63
  - Reeds: Duck Sax 64, Breath Ghost Sax 65, Growl Tenor 66, Bit Bari 67, Snake Charmer 68, Bagpipe Drones 69, Frog Bassoon 70, Bubble Clarinet 71
  - Pipes: Bird Warble 72, Wind Flute 73, Slide Whistle 74, Bottle Hoot 75, Breath Bamboo 77, Space Ocarina 79
  - Synth leads: Chip Arp 80, Supersaw Sparkle 81, Theremin 82, Bit Crunch Lead 83, Fold Lead 84, Talkbox Lead 85, Ring Bell Lead 86, Trance Gate Lead 87

To rebuild them (numpy needed; about 3 min for the orchestra):

```
python share/soundpacks/tools/build_synthkits.py <out>
.\.ai\scripts\sf3pack.ps1 "<out>\Synth Drum Kits.sf2" share\soundfonts\Synth-Drum-Kits.sf3 --quality 0.3 --name "Synth Drum Kits"
python share/soundpacks/tools/build_synthorchestra.py <out>
.\.ai\scripts\sf3pack.ps1 "<out>\Synth Orchestra.sf2" share\soundfonts\Synth-Orchestra.sf3 --quality 0.8 --name "Synth Orchestra"
```

They install to `<app data>/soundfonts`. A drum-only SoundFont is never chosen as the default SoundFont
(`chooseDefaultSoundFont`), so when nothing else is installed melodic tracks start on Synth Orchestra.
