"""daw/main: builds the optional drum-kit sound packs (ADR-0025) from published kits and sample libraries.

    python build_drumpacks.py <datasets folder> <output folder>

<datasets folder> holds, each in its own folder (see share/soundpacks/README.md for where they come from):
    avl-drumkits/           Black_Pearl_4_LV2.sf2, Red_Zeppelin_4_LV2.sf2, Blonde_Bop_LV2.sf2,
                            Blonde_Bop_HR_LV2.sf2, Buskmans_Holiday.sf2           (AVL Drumkits, CC BY-SA 3.0)
    freepats-muldjord/      MuldjordKit-SF2-20201018/MuldjordKit 20201018.sf2      (CC BY 4.0)
    freepats-synthperc/     SynthesizerPercussion-SF2-20220718/*.sf2              (CC0)
    freepats-worldperc/     WorldPercussion SF2-20200905/*.sf2                    (CC0)
    vsco2-download/         VSCO 2 CE clone, its Percussion folder                (CC0)

Writes three SF2 files (compress them with daw_sf3pack). Every kit becomes a General MIDI drum-kit preset
(bank 128) laid out on the GM percussion keys: the published files sit at bank 0 and several use keys of
their own, so their zones are moved (pitch kept); kits with fewer toms get the missing ones by tuning a
real tom up or down. Hi-hats always choke each other.
"""

import glob
import os
import re
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # works under python -I too

import numpy as np  # noqa: E402

import packtools  # noqa: E402
import sf2merge  # noqa: E402
import sf2write  # noqa: E402

HATS = {42: 1, 44: 1, 46: 1}

# AVL 4-piece kits (Black Pearl, Red Zeppelin): GM-like up to 47, then swishes and chokes on tom keys
AVL_4PC = {35: 36, 36: 36, 37: 37, 38: 38, 39: 39, 40: 40, 41: 41, 43: (41, 3), 45: 45, 47: (45, 3),
           48: (45, 5), 50: (45, 8), 42: 42, 44: 44, 46: 46, 49: 49, 51: 51, 52: 60, 53: 53, 54: 54, 55: 55,
           56: 56, 57: 57, 59: 59, 70: 61, 82: 61}
# Blonde Bop: like the above, plus a stick click (35 in the file) and a real china (60)
AVL_BOP = {**AVL_4PC, 31: 35, 35: 36, 52: 60}
# Buskman's Holiday percussion: cajon as kick/snare, shakers as hats, congas as toms and congas
AVL_BUSK = {31: 35, 35: 52, 36: 36, 37: 37, 38: 38, 39: 39, 40: 40, 41: 41, 43: 43, 45: 45, 47: 47,
            48: (45, 3), 50: (47, 3), 42: 42, 44: 44, 46: 46, 49: 49, 51: 49, 53: 50, 54: 46, 56: 51,
            62: 47, 63: 45, 64: 41, 75: 48, 77: 53, 82: 42, 84: 54}
# FreePats MuldjordKit (keys 48..66): 2 kicks, snare, hats, 2 rides, 2 crashes, china, 4 toms
MULDJORD = {35: 49, 36: 48, 38: 50, 40: 51, 42: 52, 44: 52, 46: 53, 51: 54, 53: 55, 59: 56, 49: 58, 57: 59,
            52: 60, 55: (58, 3), 50: 61, 48: 62, 47: (62, -2), 45: 63, 43: (64, 3), 41: 64}
# FreePats Synthesizer Percussion (keys 48..66)
SYNTHPERC = {35: 49, 36: 48, 38: 50, 40: 51, 42: 52, 44: 53, 46: 54, 49: 55, 57: 56, 51: 56, 41: 57,
             43: 58, 45: 59, 47: 60, 48: 61, 50: 62, 39: 63, 70: 64, 82: 65, 75: 66}
# FreePats World Percussion (keys 48..71): cajon, bongos, congas, shakers, tambourine, darbuka...
WORLDPERC = {35: 48, 36: 48, 38: 50, 40: 49, 37: 71, 39: 59, 42: 55, 44: 56, 46: 58, 49: 58, 51: 54,
             54: 57, 41: 66, 43: 64, 45: 62, 47: 63, 48: 69, 50: 70, 60: 52, 61: 53, 62: 65, 63: 63,
             64: 64, 69: 55, 70: 67, 75: 60, 82: 54, 85: 61, 86: 69, 87: 69}

# VSCO 2 CE Percussion (flat folder): GM key -> (file name prefix, tune in cents)
VSCO_ORCH = {
    35: ('BDrumNewhit', -200), 36: ('BDrumNewhit', 0), 37: ('Snare2-taps', 0), 38: ('Snare2-HitSN', 0),
    40: ('Snare2-HitNS', 0), 39: ('Snare2-HitSN', 300),
    41: ('Tumba-HitN', -300), 43: ('Tumba-HitN', 0), 45: ('Conga-HitN', -200), 47: ('Conga-HitN', 0),
    48: ('Quinto-HitN', -200), 50: ('Quinto-HitN', 0),
    42: ('Tamb1-Shake', 0), 44: ('Tamb1-Shake', -300), 46: ('Tamb1-Roll', 0),
    49: ('cymbal-crash1', 0), 57: ('cymbal-crashshort', 0), 55: ('cymbal-crashshort', 300),
    51: ('susCymb1-hitstick', 0), 59: ('susCymb1-hit_', 0), 53: ('susCymb1-hit-bell', 0), 52: ('gongHit', 0),
    54: ('Tamb1-Hit', 0), 56: ('Cowbell1_Hit', 0), 58: ('Ratchet1-Fast', 0),
    60: ('Quinto-HitN', 300), 61: ('Quinto-Tap1', 0), 62: ('Conga-Tap1', 0), 63: ('Conga-HitN', 200),
    64: ('Tumba-HitN', 0), 67: ('Anvil_Hit1', 0), 68: ('BrakeDrum1_Hammer', 0),
    73: ('Guiro-Hit', 0), 74: ('Guiro-Slow', 0), 75: ('Claves1_Hit', 0), 76: ('LogDrumHi', 0),
    77: ('LogDrumLo', 0), 80: ('Triangle3-HitM', 0), 81: ('Triangle3-Hit_', 0), 83: ('Sleighbells_Hit', 0),
    84: ('BellTree_Stroke1', 0),
}
VSCO_CHOKE = {**HATS, 80: 2, 81: 2, 73: 3, 74: 3}

PACKS = [
    ('AVL Drum Kits', 'AVL Drum Kits.sf2',
     'AVL Drumkits by Glen MacArthur (bandshed.net/avldrumkits), CC BY-SA 3.0',
     'Laid out on the General MIDI drum keys and re-banked for the daw/main sound packs; samples unchanged.',
     [('avl-drumkits/Red_Zeppelin_4_LV2.sf2', 'Red Zeppelin', 0, AVL_4PC),
      ('avl-drumkits/Black_Pearl_4_LV2.sf2', 'Black Pearl', 16, AVL_4PC),
      ('avl-drumkits/Blonde_Bop_LV2.sf2', 'Blonde Bop', 32, AVL_BOP),
      ('avl-drumkits/Blonde_Bop_HR_LV2.sf2', 'Blonde Bop HR', 33, AVL_BOP),
      ('avl-drumkits/Buskmans_Holiday.sf2', 'Buskmans Holiday', 50, AVL_BUSK)]),
    ('Muldjord Kit', 'Muldjord Kit.sf2',
     'MuldjordKit by Lars Muldjord (drumgizmo.org), FreePats SF2 version by roberto@zenvoid.org, CC BY 4.0',
     'Laid out on the General MIDI drum keys and re-banked for the daw/main sound packs; samples unchanged.',
     [('freepats-muldjord/MuldjordKit-SF2-20201018/MuldjordKit 20201018.sf2', 'Muldjord Rock Kit', 16, MULDJORD)]),
    ('Free Percussion Kits', 'Free Percussion Kits.sf2',
     'FreePats (freepats.zenvoid.org) and Versilian Studios (VSCO 2 CE), CC0 1.0',
     'FreePats Synthesizer and World Percussion laid out on the General MIDI drum keys, plus an orchestral '
     'kit built from VSCO 2 CE percussion, for the daw/main sound packs.',
     [('freepats-synthperc/SynthesizerPercussion-SF2-20220718/SynthesizerPercussion-20220718.sf2',
       'Analog Synth Kit', 24, SYNTHPERC),
      ('freepats-worldperc/WorldPercussion SF2-20200905/WorldPercussion 20200905.sf2', 'World Percussion', 49,
       WORLDPERC),
      ('vsco', 'Orchestral Percussion', 48, None)]),
]


def build_vsco_orchestral(root, path):
    """Writes the VSCO orchestral kit as an SF2 of its own (merged in afterwards like the others)."""
    folder = os.path.join(root, 'vsco2-download', 'Percussion')
    files = sorted(glob.glob(os.path.join(folder, '*.wav')))
    writer = sf2write.SoundFontWriter('VSCO Orchestral Percussion', 'Versilian Studios LLC, CC0 1.0')
    inst = sf2write.Instrument('Orchestral Perc')
    loaded = []
    for key, (prefix, cents) in sorted(VSCO_ORCH.items()):
        layers = {}
        for f in files:
            name = os.path.basename(f)
            if not name.startswith(prefix):
                continue
            layer, take = packtools.layer_of(name), packtools.take_of(name)
            if layer not in layers or take < layers[layer][0]:
                layers[layer] = (take, f)
        if not layers:
            raise SystemExit(f'VSCO percussion: no files for {prefix} (key {key})')
        for i, layer in enumerate(sorted(layers)):
            a, rate = packtools.read(layers[layer][1])
            a = packtools.fade_out(packtools.trim(a, rate)[:int(rate * 8)], rate, 0.05)
            loaded.append((key, i, len(layers), cents, a, rate))
    peak = max(float(np.max(np.abs(a))) for *_, a, _r in loaded)
    scale = 10 ** (-1.0 / 20.0) / peak
    for key, i, count, cents, a, rate in loaded:
        lo, hi = packtools.velocity_ranges(count)[i]
        chans = packtools.to_pcm16(a * scale)
        length = len(a) / rate
        common = dict(root=key, tune=cents, release=min(8.0, length + 0.2), exclusive=VSCO_CHOKE.get(key, 0))
        if len(chans) == 1:
            s = writer.add_sample(sf2write.Sample(f'orch{key}v{i}', rate, key), chans[0])
            inst.zones.append(sf2write.Zone(s, key, key, lo, hi, **common))
        else:
            l, r = writer.add_stereo(f'orch{key}v{i}', rate, key, chans[0], chans[1])
            for s, pan in ((l, -500), (r, 500)):
                inst.zones.append(sf2write.Zone(s, key, key, lo, hi, pan=pan, **common))
    writer.add_instrument(inst)
    writer.add_preset(sf2write.Preset('Orchestral Percussion', 0, 0, inst))
    writer.write(path)


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    root, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for title, file_name, copyright, comment, kits in PACKS:
            parts = []
            for src, name, program, keymap in kits:
                if src == 'vsco':
                    path = os.path.join(tmp, 'vsco-orchestral.sf2')
                    build_vsco_orchestral(root, path)
                    parts.append(dict(sf=sf2merge.read(path), preset=0, name=name, bank=128, program=program))
                else:
                    parts.append(dict(sf=sf2merge.read(os.path.join(root, src)), preset=0, name=name, bank=128,
                                      program=program, keymap=keymap, choke=HATS))
            target = os.path.join(out, file_name)
            presets, samples = sf2merge.merge(target, title, copyright, comment, parts)
            print(f'-> {file_name}: {presets} kits, {samples} samples, {os.path.getsize(target) / 1e6:.0f} MB')
    return 0


if __name__ == '__main__':
    sys.exit(main())
