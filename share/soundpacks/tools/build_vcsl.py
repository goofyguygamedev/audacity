"""daw/main: builds three optional sound packs from the Versilian Community Sample Library (VCSL, CC0).

    python build_vcsl.py <VCSL folder> <output folder>

Writes SF2 files; compress them with daw_sf3pack (.ai/scripts/sf3pack.ps1). Only the instruments
listed here are used (the VCSL repo can be checked out sparsely with just these folders).
"""

import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # works under python -I too

import packtools  # noqa: E402
import sf2write  # noqa: E402

# VCSL names notes with middle C as C3 (60), one octave below the C4 = 60 that note_number reads:
# the pitch check found nearly every instrument an octave above its file names
NAME_OCTAVE_SHIFT = 12

# (pack, preset name, bank, program, folder, include, exclude, options)
# Release-trigger samples are left out (SoundFonts can't play them on key-up).
INSTRUMENTS = [
    # ---- Mallets & Bells
    ('mallets', 'Vibraphone', 0, 11, 'Idiophones/Struck Idiophones/Vibraphone', r'^Soft Mallets/', None, dict(release=1.2)),
    ('mallets', 'Vibraphone Hard', 1, 11, 'Idiophones/Struck Idiophones/Vibraphone', r'^Hard Mallets/', None, dict(release=1.2)),
    ('mallets', 'Bowed Vibraphone', 0, 92, 'Idiophones/Struck Idiophones/Vibraphone', r'^Bowed/', None,
     dict(loop=True, attack=0.25, release=1.5, spread=10)),
    ('mallets', 'Marimba', 0, 12, 'Idiophones/Struck Idiophones/Marimba', None, None, dict(release=0.6)),
    ('mallets', 'Xylophone', 0, 13, 'Idiophones/Struck Idiophones/Xylophone', r'^Medium Mallets/', None, dict(release=0.4)),
    ('mallets', 'Glockenspiel', 0, 9, 'Idiophones/Struck Idiophones/Glockenspiel', None, None, dict(release=1.5)),
    ('mallets', 'Tubular Bells', 0, 14, 'Idiophones/Struck Idiophones/Tubular Bells 1', None, None, dict(release=2.5)),
    ('mallets', 'Hand Chimes', 1, 14, 'Idiophones/Struck Idiophones/Hand Chimes', None, None, dict(release=2.0)),
    ('mallets', 'Wine Glasses', 0, 93, 'Idiophones/Friction Idiophones/Wine Glasses', r'^Sustains/Slow/', None,
     dict(loop=True, attack=0.3, release=1.5, spread=9)),
    # ---- Keys, Organ & Harpsichord
    ('keys', 'Upright Piano', 0, 0, 'Chordophones/Zithers/Upright Piano, Yamaha', r'^Sustains/', None, dict(release=0.5)),
    ('keys', 'Harpsichord', 0, 6, 'Chordophones/Zithers/Harpsichord, French', r'^Sustains/', None, dict(release=0.3)),
    ('keys', 'Pipe Organ Soft', 0, 19, 'Aerophones/Edge-blown Aerophones/Pipe Organ', r'^Quiet/', None,
     dict(loop=True, release=0.8)),
    ('keys', 'Pipe Organ Full', 1, 19, 'Aerophones/Edge-blown Aerophones/Pipe Organ', r'^Loud/', None,
     dict(loop=True, release=0.8, shift=0)),  # these recordings name middle C as C4 (pitch check)
    ('keys', 'FM Piano', 0, 5, 'Electrophones/TX81Z/FM Piano', None, None, dict(release=0.6, shift=0)),
    # ---- Plucked & Winds
    ('plucked', 'Concert Harp', 0, 46, 'Chordophones/Composite Chordophones/Concert Harp', None, None,
     dict(release=1.2, shift=0)),
    ('plucked', 'Folk Harp', 1, 46, 'Chordophones/Composite Chordophones/Folk Harp', None, None, dict(release=1.2)),
    ('plucked', 'Kalimba', 0, 108, 'Idiophones/Plucked Idiophones/Kalimba, Kenya', None, None, dict(release=0.8)),
    ('plucked', 'Kalimba Bright', 1, 108, 'Idiophones/Plucked Idiophones/Kalimba, Tanzania', None, None, dict(release=0.8)),
    ('plucked', 'Harmonica', 0, 22, 'Aerophones/Free Aerophones/Harmonica-Hohner-Special20-C', r'^Sustains/Normal/', None,
     dict(loop=True, release=0.2)),
    ('plucked', 'Harmonica Soft', 1, 22, 'Aerophones/Free Aerophones/Harmonica-Hohner-Special20-C', r'^Sustains/Soft/', None,
     dict(loop=True, release=0.2)),
    ('plucked', 'Ocarina', 0, 79, 'Aerophones/Edge-blown Aerophones/Ocarina, Typical', r'^Sustains/Sus/', None,
     dict(loop=True, release=0.25)),
    ('plucked', 'Alto Recorder', 0, 74, 'Aerophones/Edge-blown Aerophones/Baroque Alto Recorder', r'^Sustain/', None,
     dict(loop=True, release=0.25)),
    ('plucked', 'Tenor Sax', 0, 66, 'Aerophones/Reed Aerophones/Tenor Saxophone', r'^Vibrato/', None,
     dict(loop=True, release=0.3)),
    ('plucked', 'Tenor Sax Straight', 1, 66, 'Aerophones/Reed Aerophones/Tenor Saxophone', r'^Non-Vibrato/', None,
     dict(loop=True, release=0.3)),
]

PACKS = {
    'mallets': ('VCSL Mallets and Bells', 'VCSL Mallets and Bells.sf2'),
    'keys': ('VCSL Keys and Organ', 'VCSL Keys and Organ.sf2'),
    'plucked': ('VCSL Harps and Winds', 'VCSL Harps and Winds.sf2'),
}

COPYRIGHT = 'Versilian Studios LLC, VCSL, CC0 1.0 (public domain)'


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    root, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    warnings = []
    for pack, (title, file_name) in PACKS.items():
        writer = sf2write.SoundFontWriter(title, COPYRIGHT, 'Built for the daw/main sound packs from the Versilian '
                                          'Community Sample Library (github.com/sgossner/VCSL).')
        builder = packtools.Builder(writer)
        for p, name, bank, program, folder, include, exclude, options in INSTRUMENTS:
            if p != pack:
                continue
            options = dict(options)
            found = packtools.entries(root, folder, include, exclude, options.pop('shift', NAME_OCTAVE_SHIFT))
            if not found:
                raise SystemExit(f'{name}: no samples in {folder}')
            layers = sorted({e[2] for e in found})
            notes = sorted({e[1] for e in found})
            inst = builder.instrument(name, found, **options)
            writer.add_preset(sf2write.Preset(name, bank, program, inst))
            print(f'{title}: {name} ({bank}:{program}) {len(found)} samples, notes {notes[0]}..{notes[-1]}, '
                  f'{len(layers)} layer(s)')
        writer.write(os.path.join(out, file_name))
        warnings += builder.pitch_warnings
        print(f'-> {file_name}: {os.path.getsize(os.path.join(out, file_name)) / 1e6:.0f} MB')
    for w in warnings:
        print('pitch check:', w)
    return 0


if __name__ == '__main__':
    sys.exit(main())
