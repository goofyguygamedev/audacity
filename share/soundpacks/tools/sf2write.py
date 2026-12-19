"""daw/main: a small SoundFont 2.01 writer for the optional sound packs (ADR-0022).

Samples are 16-bit mono (stereo = a linked left/right pair). Sample data is streamed through a
temporary file, so libraries larger than memory can be written. Compress the result to SF3 with
the developer tool daw_sf3pack (src/miditrack/tools/sf3pack).
"""

import math
import os
import struct
import tempfile
import wave

# Generator operators (SoundFont 2.04, section 8.1.2)
G_FILTER_FC = 8
G_FILTER_Q = 9
G_PAN = 17
G_ATTACK_VOL = 34
G_HOLD_VOL = 35
G_DECAY_VOL = 36
G_SUSTAIN_VOL = 37
G_RELEASE_VOL = 38
G_INSTRUMENT = 41
G_KEY_RANGE = 43
G_VEL_RANGE = 44
G_ATTENUATION = 48
G_COARSE_TUNE = 51
G_FINE_TUNE = 52
G_SAMPLE_ID = 53
G_SAMPLE_MODES = 54
G_EXCLUSIVE_CLASS = 57
G_ROOT_KEY = 58

MONO, RIGHT, LEFT = 1, 2, 4
PAD = 46  # zero samples after each sample, as the spec asks


def timecents(seconds):
    return int(round(1200 * math.log2(max(seconds, 0.001))))


def read_wav(path):
    """(channels as a list of 16-bit little-endian bytes, sample rate). PCM 16/24/32-bit only."""
    with wave.open(path, 'rb') as w:
        channels, width, rate, frames = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        data = w.readframes(frames)
    if width == 2:
        pcm16 = data
    elif width == 3:
        pcm16 = bytearray(len(data) // 3 * 2)
        pcm16[0::2] = data[1::3]
        pcm16[1::2] = data[2::3]
    elif width == 4:
        pcm16 = bytearray(len(data) // 2)
        pcm16[0::2] = data[2::4]
        pcm16[1::2] = data[3::4]
    else:
        raise ValueError(f'{path}: {width * 8}-bit samples are not supported')
    pcm16 = bytes(pcm16)
    if channels == 1:
        return [pcm16], rate
    return [_channel(pcm16, c, channels) for c in range(channels)], rate


def _channel(pcm16, c, channels):
    out = bytearray(len(pcm16) // channels)
    frame = 2 * channels
    out[0::2] = pcm16[c * 2::frame]
    out[1::2] = pcm16[c * 2 + 1::frame]
    return bytes(out)


def peak(pcm16):
    """Largest absolute sample value (0..32768)."""
    import array
    a = array.array('h')
    a.frombytes(pcm16)
    return max((abs(x) for x in a), default=0)


def trim_silence(pcm16, threshold=40, keep_tail_frames=0):
    """Drops leading samples below the threshold (keeps 2 ms of lead-in at 48 kHz) and trailing ones."""
    import array
    a = array.array('h')
    a.frombytes(pcm16)
    start = 0
    while start < len(a) and abs(a[start]) < threshold:
        start += 1
    start = max(0, start - 96)
    end = len(a)
    while end > start and abs(a[end - 1]) < threshold:
        end -= 1
    end = min(len(a), end + keep_tail_frames)
    return a[start:end].tobytes(), start


class Sample:
    def __init__(self, name, rate, root, cents=0, loop=None):
        self.name = name[:20]
        self.rate = rate
        self.root = root
        self.cents = cents
        self.loop = loop  # (start, end) in frames from the sample start, or None
        self.start = self.end = 0
        self.type = MONO
        self.link = 0
        self.index = -1


class Zone:
    def __init__(self, sample, lokey, hikey, lovel=0, hivel=127, root=None, tune=0, attenuation=0, pan=0,
                 loop=False, attack=0.0, decay=None, sustain_db=None, release=0.3, exclusive=0, hold=0.0,
                 filter_fc=None, filter_q_db=0.0):
        self.sample = sample
        self.lokey, self.hikey, self.lovel, self.hivel = lokey, hikey, lovel, hivel
        self.root = root  # overridingRootKey, None = the sample's own
        self.tune = tune  # cents
        self.attenuation = attenuation  # centibels
        self.pan = pan  # -500..500
        self.loop = loop
        self.attack, self.decay, self.sustain_db, self.release = attack, decay, sustain_db, release
        self.exclusive = exclusive
        self.hold = hold  # seconds at full level after the attack, before the decay starts
        self.filter_fc, self.filter_q_db = filter_fc, filter_q_db  # low-pass cutoff (Hz) and resonance (dB)


class Instrument:
    def __init__(self, name):
        self.name = name[:20]
        self.zones = []


class Preset:
    def __init__(self, name, bank, program, instrument):
        self.name = name[:20]
        self.bank, self.program, self.instrument = bank, program, instrument


class SoundFontWriter:
    def __init__(self, name, copyright='', comment=''):
        self.name, self.copyright, self.comment = name, copyright, comment
        self.samples = []
        self.instruments = []
        self.presets = []
        self._data = tempfile.TemporaryFile()
        self._frames = 0

    def add_sample(self, sample, pcm16):
        """Appends 16-bit mono PCM; returns the sample (start/end set)."""
        sample.start = self._frames
        self._data.write(pcm16)
        self._frames += len(pcm16) // 2
        sample.end = self._frames
        self._data.write(b'\0' * (PAD * 2))
        self._frames += PAD
        sample.index = len(self.samples)
        self.samples.append(sample)
        return sample

    def add_stereo(self, name, rate, root, left, right, cents=0, loop=None):
        """A linked left/right pair; returns (left sample, right sample)."""
        n = min(len(left), len(right))
        l = self.add_sample(Sample(name[:18] + 'L', rate, root, cents, loop), left[:n])
        r = self.add_sample(Sample(name[:18] + 'R', rate, root, cents, loop), right[:n])
        l.type, r.type = LEFT, RIGHT
        l.link, r.link = r.index, l.index
        return l, r

    def add_instrument(self, instrument):
        self.instruments.append(instrument)
        return instrument

    def add_preset(self, preset):
        self.presets.append(preset)
        return preset

    # ---- writing

    @staticmethod
    def _chunk(cid, payload):
        pad = b'\0' if len(payload) % 2 else b''
        return cid + struct.pack('<I', len(payload)) + payload + pad

    @staticmethod
    def _zstr(text):
        b = text.encode('ascii', 'replace')[:255] + b'\0'
        return b + (b'\0' if len(b) % 2 else b'')

    def _zone_gens(self, z):
        s = z.sample
        gens = [(G_KEY_RANGE, z.lokey | (z.hikey << 8)), (G_VEL_RANGE, z.lovel | (z.hivel << 8))]
        if z.attenuation:
            gens.append((G_ATTENUATION, max(0, min(1440, int(z.attenuation)))))
        if z.pan:
            gens.append((G_PAN, int(z.pan) & 0xFFFF))
        coarse, fine = divmod(int(round(z.tune)), 100)
        if fine > 50:
            coarse, fine = coarse + 1, fine - 100
        if coarse:
            gens.append((G_COARSE_TUNE, coarse & 0xFFFF))
        if fine:
            gens.append((G_FINE_TUNE, fine & 0xFFFF))
        if z.attack > 0.002:
            gens.append((G_ATTACK_VOL, timecents(z.attack) & 0xFFFF))
        if z.hold > 0.002:
            gens.append((G_HOLD_VOL, timecents(z.hold) & 0xFFFF))
        if z.decay is not None:
            gens.append((G_DECAY_VOL, timecents(z.decay) & 0xFFFF))
        if z.sustain_db is not None:
            gens.append((G_SUSTAIN_VOL, max(0, min(1440, int(round(z.sustain_db * 10))))))
        gens.append((G_RELEASE_VOL, timecents(z.release) & 0xFFFF))
        if z.filter_fc:
            gens.append((G_FILTER_FC, int(round(1200 * math.log2(z.filter_fc / 8.176)))))
        if z.filter_q_db:
            gens.append((G_FILTER_Q, int(round(z.filter_q_db * 10))))
        if z.exclusive:
            gens.append((G_EXCLUSIVE_CLASS, z.exclusive))
        if z.root is not None:
            gens.append((G_ROOT_KEY, z.root))
        if z.loop and s.loop:
            gens.append((G_SAMPLE_MODES, 1))
        gens.append((G_SAMPLE_ID, s.index))
        return gens

    def write(self, path):
        info = self._chunk(b'ifil', struct.pack('<HH', 2, 1))
        info += self._chunk(b'isng', self._zstr('EMU8000'))
        info += self._chunk(b'INAM', self._zstr(self.name))
        if self.copyright:
            info += self._chunk(b'ICOP', self._zstr(self.copyright))
        if self.comment:
            info += self._chunk(b'ICMT', self._zstr(self.comment))
        info += self._chunk(b'ISFT', self._zstr('daw/main sf2write.py'))
        info_list = b'LIST' + struct.pack('<I', len(info) + 4) + b'INFO' + info

        presets = sorted(self.presets, key=lambda p: (p.bank, p.program))
        inst_index = {id(i): n for n, i in enumerate(self.instruments)}

        phdr = b''
        pbag = b''
        pgen = b''
        for n, p in enumerate(presets):
            phdr += struct.pack('<20sHHHIII', p.name.encode('ascii', 'replace'), p.program, p.bank, n, 0, 0, 0)
            pbag += struct.pack('<HH', n, 0)
            pgen += struct.pack('<HH', G_INSTRUMENT, inst_index[id(p.instrument)])
        phdr += struct.pack('<20sHHHIII', b'EOP', 0, 0, len(presets), 0, 0, 0)
        pbag += struct.pack('<HH', len(presets), 0)
        pgen += struct.pack('<HH', 0, 0)
        pmod = b'\0' * 10

        inst = b''
        ibag = b''
        igen = b''
        bags = gens = 0
        for i in self.instruments:
            inst += struct.pack('<20sH', i.name.encode('ascii', 'replace'), bags)
            for z in i.zones:
                ibag += struct.pack('<HH', gens, 0)
                bags += 1
                for oper, amount in self._zone_gens(z):
                    igen += struct.pack('<HH', oper, amount)
                    gens += 1
        inst += struct.pack('<20sH', b'EOI', bags)
        ibag += struct.pack('<HH', gens, 0)
        igen += struct.pack('<HH', 0, 0)
        imod = b'\0' * 10
        if bags > 65535 or gens > 65535:
            raise ValueError(f'{self.name}: too many zones ({bags}) or generators ({gens}) for one SoundFont')

        shdr = b''
        for s in self.samples:
            if s.loop:
                ls, le = s.start + s.loop[0], s.start + s.loop[1]
            else:
                ls = le = s.start  # "no loop", the way most SoundFonts mark it (FluidSynth accepts it quietly)
            shdr += struct.pack('<20sIIIIIBbHH', s.name.encode('ascii', 'replace'), s.start, s.end, ls, le, s.rate,
                                max(0, min(127, s.root)), max(-99, min(99, s.cents)), s.link, s.type)
        shdr += struct.pack('<20sIIIIIBbHH', b'EOS', 0, 0, 0, 0, 0, 0, 0, 0, 0)

        pdta = b''.join(self._chunk(cid, data) for cid, data in (
            (b'phdr', phdr), (b'pbag', pbag), (b'pmod', pmod), (b'pgen', pgen),
            (b'inst', inst), (b'ibag', ibag), (b'imod', imod), (b'igen', igen), (b'shdr', shdr)))
        pdta_list = b'LIST' + struct.pack('<I', len(pdta) + 4) + b'pdta' + pdta

        smpl_size = self._frames * 2
        sdta_size = 4 + 8 + smpl_size + (smpl_size % 2)
        riff_size = 4 + len(info_list) + 8 + sdta_size + len(pdta_list)
        tmp = path + '.part'
        with open(tmp, 'wb') as f:
            f.write(b'RIFF' + struct.pack('<I', riff_size) + b'sfbk')
            f.write(info_list)
            f.write(b'LIST' + struct.pack('<I', sdta_size) + b'sdta')
            f.write(b'smpl' + struct.pack('<I', smpl_size))
            self._data.seek(0)
            while True:
                block = self._data.read(1 << 22)
                if not block:
                    break
                f.write(block)
            f.write(pdta_list)
        os.replace(tmp, path)
        self._data.close()
