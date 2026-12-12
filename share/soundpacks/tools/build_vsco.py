"""daw/main: builds two optional sound packs from VS Chamber Orchestra 2: Community Edition (VSCO 2 CE, CC0).

    python build_vsco.py <VSCO-2-CE folder> <output folder>

Writes SF2 files; compress them with daw_sf3pack (.ai/scripts/sf3pack.ps1).
"""

import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # works under python -I too

import packtools  # noqa: E402
import sf2write  # noqa: E402

# VSCO names middle C as C3 (pitch check: every section sounds an octave above its file names),
# except the solo violin
SHIFT = 12

STRINGS = 'strings'
WINDS = 'winds'

# (pack, preset, bank, program, folder, options); options: shift, loop, attack, release, band=(lo, hi)
INSTRUMENTS = [
    (STRINGS, 'Violins', 0, 40, 'Strings/Violin Section/susVib', dict(loop=True, attack=0.08, release=0.5)),
    (STRINGS, 'Solo Violin', 1, 40, 'Strings/Solo Violin/Arco Vib', dict(loop=True, attack=0.06, release=0.4, shift=0)),
    (STRINGS, 'Violas', 0, 41, 'Strings/Viola Section/susvib', dict(loop=True, attack=0.08, release=0.5)),
    (STRINGS, 'Cellos', 0, 42, 'Strings/Cello Section/susvib', dict(loop=True, attack=0.08, release=0.5)),
    (STRINGS, 'Contrabass', 0, 43, 'Strings/Solo Contrabass/SusVib', dict(loop=True, attack=0.06, release=0.4)),
    (STRINGS, 'Tremolo Strings', 0, 44, 'Strings/Violin Section/Trem', dict(loop=True, attack=0.05, release=0.4)),
    (STRINGS, 'Pizzicato Strings', 0, 45, 'Strings/Violin Section/Pizz', dict(release=0.3)),
    (STRINGS, 'Cello Pizzicato', 1, 45, 'Strings/Cello Section/pizzT', dict(release=0.3)),
    (STRINGS, 'Spiccato Strings', 1, 48, 'Strings/Violin Section/Spic', dict(release=0.2)),
    # A full section: basses, cellos, violas and violins each in their own range
    (STRINGS, 'String Section', 0, 48, [
        ('Strings/Solo Contrabass/SusVib', (0, 42)),
        ('Strings/Cello Section/susvib', (43, 54)),
        ('Strings/Viola Section/susvib', (55, 64)),
        ('Strings/Violin Section/susVib', (65, 127)),
    ], dict(loop=True, attack=0.12, release=0.7)),
    (STRINGS, 'Slow Strings', 0, 49, [
        ('Strings/Cello Section/susvib', (0, 54)),
        ('Strings/Viola Section/susvib', (55, 64)),
        ('Strings/Violin Section/susVib', (65, 127)),
    ], dict(loop=True, attack=0.45, release=1.2)),

    (WINDS, 'Flute', 0, 73, 'Woodwinds/Flute/susvib', dict(loop=True, attack=0.04, release=0.3)),
    (WINDS, 'Flute Straight', 1, 73, 'Woodwinds/Flute/susNV', dict(loop=True, attack=0.04, release=0.3)),
    (WINDS, 'Piccolo', 0, 72, 'Woodwinds/Piccolo/Sus', dict(loop=True, attack=0.03, release=0.25)),
    (WINDS, 'Oboe', 0, 68, 'Woodwinds/Oboe/Vib', dict(loop=True, attack=0.03, release=0.25)),
    (WINDS, 'Clarinet', 0, 71, 'Woodwinds/Clarinet/susLong', dict(loop=True, attack=0.03, release=0.25)),
    (WINDS, 'Bassoon', 0, 70, 'Woodwinds/Bassoon/vib', dict(loop=True, attack=0.03, release=0.25)),
    (WINDS, 'French Horn', 0, 60, 'Brass/F Horn/sus', dict(loop=True, attack=0.05, release=0.4)),
    (WINDS, 'Trumpet', 0, 56, 'Brass/Trumpet/susvib', dict(loop=True, attack=0.03, release=0.3)),
    (WINDS, 'Muted Trumpet', 0, 59, 'Brass/Trumpet/straightM-sus', dict(loop=True, attack=0.03, release=0.3)),
    (WINDS, 'Trombone', 0, 57, 'Brass/Tenor Trombone/sus', dict(loop=True, attack=0.04, release=0.35)),
    (WINDS, 'Tuba', 0, 58, 'Brass/Tuba/sus', dict(loop=True, attack=0.05, release=0.35)),
    # Soft brass for pads: horns and trombones in their own ranges
    (WINDS, 'Brass Section', 0, 61, [
        ('Brass/Tuba/sus', (0, 40)),
        ('Brass/Tenor Trombone/sus', (41, 55)),
        ('Brass/F Horn/sus', (56, 67)),
        ('Brass/Trumpet/susvib', (68, 127)),
    ], dict(loop=True, attack=0.1, release=0.6)),
]

PACKS = {
    STRINGS: ('VSCO Strings', 'VSCO Strings.sf2'),
    WINDS: ('VSCO Winds and Brass', 'VSCO Winds and Brass.sf2'),
}

COPYRIGHT = 'Versilian Studios LLC, VS Chamber Orchestra 2: Community Edition, CC0 1.0 (public domain)'


def collect(root, source, shift):
    if isinstance(source, str):
        return packtools.entries(root, source, shift=shift)
    found = []
    for folder, (lo, hi) in source:
        part = [e for e in packtools.entries(root, folder, shift=shift) if lo <= e[1] <= hi]
        if not part:
            raise SystemExit(f'{folder}: nothing between {lo} and {hi}')
        found += part
    return found


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    root, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    warnings = []
    for pack, (title, file_name) in PACKS.items():
        writer = sf2write.SoundFontWriter(title, COPYRIGHT, 'Built for the daw/main sound packs from VSCO 2 CE '
                                          '(github.com/sgossner/VSCO-2-CE).')
        builder = packtools.Builder(writer)
        for p, name, bank, program, source, options in INSTRUMENTS:
            if p != pack:
                continue
            options = dict(options)
            found = collect(root, source, options.pop('shift', SHIFT))
            if not found:
                raise SystemExit(f'{name}: no samples')
            inst = builder.instrument(name, found, **options)
            writer.add_preset(sf2write.Preset(name, bank, program, inst))
            notes = sorted({e[1] for e in found})
            print(f'{title}: {name} ({bank}:{program}) {len(found)} samples, notes {notes[0]}..{notes[-1]}, '
                  f'{len({e[2] for e in found})} layer(s)')
        writer.write(os.path.join(out, file_name))
        warnings += builder.pitch_warnings
        print(f'-> {file_name}: {os.path.getsize(os.path.join(out, file_name)) / 1e6:.0f} MB')
    for w in warnings:
        print('pitch check:', w)
    return 0


if __name__ == '__main__':
    sys.exit(main())
