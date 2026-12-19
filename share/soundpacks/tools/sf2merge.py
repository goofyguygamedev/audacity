"""daw/main: reads SoundFont 2 files and merges chosen presets into a new SF2 (sound packs, ADR-0025).

Used for drum kits that are published as plain SF2 files whose presets sit at bank 0 (so the instrument
picker would file them under Piano) or whose keys don't follow the General MIDI percussion map:
each preset can get a new name, bank and program, and an instrument's keys can be remapped (a zone moved
to another key keeps its pitch: its root key moves with it).

    python sf2merge.py dump <file.sf2>     prints the presets and, per key, the samples it plays

As a module: `read(path)` -> SoundFont, `merge(out_path, name, copyright, comment, parts)`.
Only 16-bit SF2 input (an sm24 chunk is dropped); SF3 files are not read.
"""

import struct
import sys

G_INSTRUMENT, G_KEY_RANGE, G_VEL_RANGE, G_SAMPLE_ID, G_ROOT_KEY, G_EXCLUSIVE = 41, 43, 44, 53, 58, 57
G_COARSE = 51
PAD = 46


class Zone:
    def __init__(self, gens, mods):
        self.gens = list(gens)  # [(oper, amount as unsigned 16-bit)]
        self.mods = list(mods)  # raw 10-byte records

    def get(self, oper, default=None):
        for o, a in self.gens:
            if o == oper:
                return a
        return default

    def without(self, *opers):
        return [(o, a) for o, a in self.gens if o not in opers]


class Preset:
    def __init__(self, name, program, bank, zones):
        self.name, self.program, self.bank, self.zones = name, program, bank, zones


class Instrument:
    def __init__(self, name, zones):
        self.name, self.zones = name, zones


class Sample:
    def __init__(self, name, start, end, loop_start, loop_end, rate, pitch, correction, link, kind):
        self.name, self.rate, self.pitch, self.correction, self.link, self.kind = name, rate, pitch, correction, link, kind
        self.start, self.end, self.loop_start, self.loop_end = start, end, loop_start, loop_end


class SoundFont:
    def __init__(self, presets, instruments, samples, data):
        self.presets, self.instruments, self.samples, self.data = presets, instruments, samples, data

    def sample_frames(self, s):
        return self.data[s.start * 2:s.end * 2]


def _chunks(buf, offset, end):
    while offset + 8 <= end:
        cid, size = buf[offset:offset + 4], struct.unpack('<I', buf[offset + 4:offset + 8])[0]
        yield cid, offset + 8, size
        offset += 8 + size + (size & 1)


def _name(raw):
    return raw.split(b'\0')[0].decode('latin1')


def read(path):
    buf = open(path, 'rb').read()
    if buf[:4] != b'RIFF' or buf[8:12] != b'sfbk':
        raise ValueError(f'{path}: not a SoundFont')
    parts = {}
    for cid, off, size in _chunks(buf, 12, len(buf)):
        if cid == b'LIST':
            kind = buf[off:off + 4]
            for sub, soff, ssize in _chunks(buf, off + 4, off + size):
                parts[(kind, sub)] = buf[soff:soff + ssize]
    data = parts.get((b'sdta', b'smpl'), b'')
    pd = {k[1]: v for k, v in parts.items() if k[0] == b'pdta'}

    def records(cid, size, fmt):
        raw = pd[cid]
        return [struct.unpack(fmt, raw[i:i + size]) for i in range(0, len(raw) - size + 1, size)]

    def zones(bags, gens, mods, first, last):
        out = []
        for b in range(first, last):
            g0, m0 = bags[b]
            g1, m1 = bags[b + 1]
            out.append(Zone([(o, a) for o, a in gens[g0:g1]], [struct.pack('<HHhHH', *m) for m in mods[m0:m1]]))
        return out

    phdr = records(b'phdr', 38, '<20sHHHIII')
    pbag, pgen, pmod = records(b'pbag', 4, '<HH'), records(b'pgen', 4, '<HH'), records(b'pmod', 10, '<HHhHH')
    inst = records(b'inst', 22, '<20sH')
    ibag, igen, imod = records(b'ibag', 4, '<HH'), records(b'igen', 4, '<HH'), records(b'imod', 10, '<HHhHH')
    shdr = records(b'shdr', 46, '<20sIIIIIBbHH')
    presets = [Preset(_name(p[0]), p[1], p[2], zones(pbag, pgen, pmod, p[3], phdr[i + 1][3]))
               for i, p in enumerate(phdr[:-1])]
    instruments = [Instrument(_name(x[0]), zones(ibag, igen, imod, x[1], inst[i + 1][1])) for i, x in enumerate(inst[:-1])]
    samples = [Sample(_name(s[0]), *s[1:]) for s in shdr[:-1]]
    return SoundFont(presets, instruments, samples, data)


def _signed(v):
    return v - 0x10000 if v >= 0x8000 else v


def _key_range(zone, default=(0, 127)):
    kr = zone.get(G_KEY_RANGE)
    return (kr & 0xFF, kr >> 8) if kr is not None else default


def remap_instrument(sf, inst, keymap, choke=None, allowed=(0, 127)):
    """A copy of `inst` whose zones are moved by keymap {new key: old key or (old key, semitones)}: a moved
    zone keeps its pitch, plus the semitones (e.g. one tom tuned up to stand in for a missing one). Keys not
    in keymap are dropped. choke {new key: exclusive class} sets hi-hat style choke groups. Only old keys in
    `allowed` (the preset zone's key range) are taken."""
    keymap = {k: (v, 0) if isinstance(v, int) else tuple(v) for k, v in keymap.items()}
    choke = choke or {}
    zones = inst.zones
    glob = zones[0] if zones and zones[0].get(G_SAMPLE_ID) is None else None
    out = [Zone(glob.without(G_KEY_RANGE), glob.mods)] if glob else []
    groot = glob.get(G_ROOT_KEY) if glob else None
    gkeys = _key_range(glob) if glob else (0, 127)
    for z in zones:
        sid = z.get(G_SAMPLE_ID)
        if sid is None:
            continue
        lo, hi = _key_range(z, gkeys)
        root = z.get(G_ROOT_KEY, groot)
        if root is None or root > 127:
            root = sf.samples[sid].pitch
        for new, (old, semis) in sorted(keymap.items()):
            if lo <= old <= hi and allowed[0] <= old <= allowed[1]:
                # the root moves with the key, so the zone keeps its pitch; extra semitones go through
                # coarse tune (works also for drum zones with scaleTuning 0, where the root is ignored)
                new_root = max(0, min(127, new - (old - root)))
                drop = (G_KEY_RANGE, G_ROOT_KEY, G_SAMPLE_ID, G_COARSE) + ((G_EXCLUSIVE,) if new in choke else ())
                coarse = _signed(z.get(G_COARSE, glob.get(G_COARSE, 0) if glob else 0))
                coarse += semis - ((new - (old - root)) - new_root)
                gens = [(G_KEY_RANGE, new | (new << 8))] + [g for g in z.without(*drop)]
                if new in choke:
                    gens.append((G_EXCLUSIVE, choke[new]))
                if coarse:
                    gens.append((G_COARSE, coarse & 0xFFFF))
                gens.append((G_ROOT_KEY, new_root))
                gens.append((G_SAMPLE_ID, sid))
                # the velocity range must directly follow the key range
                vel = [g for g in gens if g[0] == G_VEL_RANGE]
                gens = [gens[0]] + vel + [g for g in gens[1:] if g[0] != G_VEL_RANGE]
                out.append(Zone(gens, z.mods))
    return Instrument(inst.name, out)


def merge(out_path, name, copyright, comment, parts):
    """parts: dicts with `sf` (SoundFont), `preset` (index or name), `name`, `bank`, `program`,
    optional `keymap` ({new key: old key or (old key, semitones)}, applied to every instrument of that
    preset) and `choke` ({new key: exclusive class})."""
    samples, sample_data, insts, presets = [], bytearray(), [], []
    frames = 0
    sample_index = {}  # (id(sf), old sample index) -> new index

    def add_sample(sf, sid):
        nonlocal frames
        key = (id(sf), sid)
        if key in sample_index:
            return sample_index[key]
        s = sf.samples[sid]
        pcm = sf.sample_frames(s)
        new = Sample(s.name, frames, frames + len(pcm) // 2, s.loop_start - s.start + frames,
                     s.loop_end - s.start + frames, s.rate, s.pitch, s.correction, s.link, s.kind)
        sample_data.extend(pcm)
        sample_data.extend(b'\0' * (PAD * 2))
        frames += len(pcm) // 2 + PAD
        sample_index[key] = len(samples)
        samples.append((new, sf, s.link))
        # linked stereo partner
        if s.kind in (2, 4) and s.link < len(sf.samples):
            add_sample(sf, s.link)
        return sample_index[key]

    for part in parts:
        sf = part['sf']
        sel = part['preset']
        src = sf.presets[sel] if isinstance(sel, int) else next(p for p in sf.presets if p.name == sel)
        pzones = []
        pglob = src.zones[0] if src.zones and src.zones[0].get(G_INSTRUMENT) is None else None
        for z in src.zones:
            iid = z.get(G_INSTRUMENT)
            gens = z.without(G_INSTRUMENT) if iid is not None else list(z.gens)
            if part.get('keymap'):
                gens = [g for g in gens if g[0] != G_KEY_RANGE]
            if iid is None:
                pzones.append(Zone(gens, z.mods))
                continue
            inst = sf.instruments[iid]
            if part.get('keymap'):
                allowed = _key_range(z, _key_range(pglob) if pglob else (0, 127))
                inst = remap_instrument(sf, inst, part['keymap'], part.get('choke'), allowed)
            izones = []
            for iz in inst.zones:
                sid = iz.get(G_SAMPLE_ID)
                if sid is None:
                    izones.append(Zone(iz.gens, iz.mods))
                else:
                    izones.append(Zone(iz.without(G_SAMPLE_ID) + [(G_SAMPLE_ID, add_sample(sf, sid))], iz.mods))
            insts.append(Instrument(inst.name, izones))
            pzones.append(Zone(gens + [(G_INSTRUMENT, len(insts) - 1)], z.mods))
        presets.append(Preset(part.get('name', src.name), part['program'], part['bank'], pzones))

    # stereo links point at the new indices
    shdr_rows = []
    for new, sf, old_link in samples:
        link = sample_index.get((id(sf), old_link), 0) if new.kind in (2, 4) else 0
        kind = new.kind if (new.kind not in (2, 4) or (id(sf), old_link) in sample_index) else 1
        shdr_rows.append(struct.pack('<20sIIIIIBbHH', new.name.encode('latin1', 'replace')[:20], new.start, new.end,
                                     new.loop_start, new.loop_end, new.rate, new.pitch, new.correction, link, kind))
    shdr_rows.append(struct.pack('<20sIIIIIBbHH', b'EOS', 0, 0, 0, 0, 0, 0, 0, 0, 0))

    def zone_tables(objs, name_fmt):
        hdr, bags, gens, mods = [], [], [], []
        for o in objs:
            hdr.append(len(bags))
            for z in o.zones:
                bags.append(struct.pack('<HH', len(gens), len(mods)))
                gens.extend(struct.pack('<HH', op, amt & 0xFFFF) for op, amt in z.gens)
                mods.extend(z.mods)
        bags.append(struct.pack('<HH', len(gens), len(mods)))
        gens.append(struct.pack('<HH', 0, 0))
        mods.append(b'\0' * 10)
        return hdr, b''.join(bags), b''.join(gens), b''.join(mods), len(bags) - 1

    presets.sort(key=lambda p: (p.bank, p.program))
    p_hdr, pbag, pgen, pmod, p_end = zone_tables(presets, None)
    phdr = b''.join(struct.pack('<20sHHHIII', p.name.encode('latin1', 'replace')[:20], p.program, p.bank, i, 0, 0, 0)
                    for p, i in zip(presets, p_hdr)) + struct.pack('<20sHHHIII', b'EOP', 0, 0, p_end, 0, 0, 0)
    i_hdr, ibag, igen, imod, i_end = zone_tables(insts, None)
    inst = b''.join(struct.pack('<20sH', x.name.encode('latin1', 'replace')[:20], i) for x, i in zip(insts, i_hdr)) \
        + struct.pack('<20sH', b'EOI', i_end)

    def chunk(cid, payload):
        return cid + struct.pack('<I', len(payload)) + payload + (b'\0' if len(payload) & 1 else b'')

    def zstr(text):
        b = text.encode('latin1', 'replace')[:255] + b'\0'
        return b + (b'\0' if len(b) & 1 else b'')

    info = chunk(b'ifil', struct.pack('<HH', 2, 1)) + chunk(b'isng', zstr('EMU8000')) + chunk(b'INAM', zstr(name))
    if copyright:
        info += chunk(b'ICOP', zstr(copyright))
    if comment:
        info += chunk(b'ICMT', zstr(comment))
    pdta = b''.join(chunk(c, d) for c, d in ((b'phdr', phdr), (b'pbag', pbag), (b'pmod', pmod), (b'pgen', pgen),
                                            (b'inst', inst), (b'ibag', ibag), (b'imod', imod), (b'igen', igen),
                                            (b'shdr', b''.join(shdr_rows))))
    body = b'sfbk' + chunk(b'LIST', b'INFO' + info) + chunk(b'LIST', b'sdta' + chunk(b'smpl', bytes(sample_data))) \
        + chunk(b'LIST', b'pdta' + pdta)
    with open(out_path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', len(body)) + body)
    return len(presets), len(samples)


def dump(path):
    sf = read(path)
    for p in sf.presets:
        print(f'preset {p.bank}:{p.program} "{p.name}"')
        for z in p.zones:
            iid = z.get(G_INSTRUMENT)
            if iid is None:
                continue
            inst = sf.instruments[iid]
            keys = {}
            for iz in inst.zones:
                sid = iz.get(G_SAMPLE_ID)
                if sid is None:
                    continue
                lo, hi = _key_range(iz)
                for k in range(lo, hi + 1):
                    keys.setdefault(k, set()).add(sf.samples[sid].name)
            print(f'  instrument "{inst.name}": {len(inst.zones)} zones')
            for k in sorted(keys):
                names = sorted(keys[k])
                print(f'    {k:3d}: {len(names)} sample(s) {", ".join(names[:3])}{" ..." if len(names) > 3 else ""}')


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == 'dump':
        dump(sys.argv[2])
    else:
        print(__doc__)
        sys.exit(2)
