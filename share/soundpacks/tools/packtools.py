"""daw/main: helpers for building the optional sound packs from sample libraries (ADR-0022).

Reads WAV files, maps them onto keys and velocities, finds sustain loops and bakes a crossfade into
them, and adds the result to a SoundFontWriter (sf2write.py). Needs numpy.
"""

import glob
import math
import os
import re
import wave

import numpy as np

import sf2write

NOTE_RE = re.compile(r'(?<![A-Za-z#])([A-G])(#|b)?(-?\d)(?![0-9])')
SEMITONE = {'c': 0, 'd': 2, 'e': 4, 'f': 5, 'g': 7, 'a': 9, 'b': 11}


def note_number(text):
    """MIDI note of the last note name in a file name ("Vibes_soft_A2_v1" -> 45); C4 = 60. None if none."""
    found = None
    for m in NOTE_RE.finditer(text):
        letter, accidental, octave = m.group(1).lower(), m.group(2), int(m.group(3))
        n = SEMITONE[letter] + (1 if accidental == '#' else -1 if accidental == 'b' else 0) + (octave + 1) * 12
        if 0 <= n <= 127:
            found = n
    return found


def read(path):
    """(float32 array [frames, channels] in -1..1, rate)"""
    with wave.open(path, 'rb') as w:
        ch, width, rate, frames = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(frames)
    if width == 2:
        a = np.frombuffer(raw, dtype='<i2').astype(np.float32) / 32768.0
    elif width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        v = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        v = np.where(v >= 1 << 23, v - (1 << 24), v)
        a = v.astype(np.float32) / float(1 << 23)
    elif width == 4:
        a = np.frombuffer(raw, dtype='<i4').astype(np.float32) / float(1 << 31)
    else:
        raise ValueError(f'{path}: {width * 8}-bit audio is not supported')
    return a.reshape(-1, ch), rate


def detect_pitch(mono, rate):
    """Rough fundamental (Hz) from the steady middle of a note, by autocorrelation; None if unclear."""
    n = len(mono)
    seg = mono[n // 5: n // 5 + min(n // 2, int(rate * 0.25))]
    if len(seg) < 2048 or np.max(np.abs(seg)) < 1e-3:
        return None
    seg = seg - seg.mean()
    size = 1 << int(math.ceil(math.log2(len(seg) * 2)))
    spec = np.fft.rfft(seg, size)
    ac = np.fft.irfft(spec * np.conj(spec))[:len(seg)]
    ac /= ac[0] + 1e-12
    lo, hi = int(rate / 2000), int(rate / 25)
    if hi >= len(ac):
        return None
    lag = lo + int(np.argmax(ac[lo:hi]))
    if ac[lag] < 0.5:
        return None
    # prefer the shortest lag that is nearly as strong (avoids octave-low picks)
    for div in (4, 3, 2):
        cand = int(round(lag / div))
        if cand > lo and ac[cand] > 0.9 * ac[lag]:
            lag = cand
            break
    return rate / lag


def midi_of_hz(hz):
    return 69 + 12 * math.log2(hz / 440.0)


def trim(a, rate, threshold_db=-60.0):
    """Drops near-silence at the start (keeping 3 ms) and the end."""
    level = np.max(np.abs(a), axis=1)
    thr = 10 ** (threshold_db / 20.0) * max(1e-9, level.max())
    idx = np.nonzero(level > thr)[0]
    if len(idx) == 0:
        return a
    start = max(0, idx[0] - int(rate * 0.003))
    end = min(len(a), idx[-1] + 1)
    return a[start:end]


def fade_out(a, rate, seconds=0.05):
    n = min(len(a), int(rate * seconds))
    if n > 1:
        a = a.copy()
        a[-n:] *= np.linspace(1.0, 0.0, n, dtype=np.float32)[:, None]
    return a


def find_loop(a, rate, start_frac=0.35, end_frac=0.85, min_len_s=0.4, xfade_s=0.08):
    """A sustain loop in the steady part of a note, with a crossfade baked in before its end.
    Returns (audio, loop_start, loop_end) or None if the note is too short or not steady."""
    n = len(a)
    if n < rate * (min_len_s + 2 * xfade_s + 0.3):
        return None
    mono = a.mean(axis=1)
    end = int(n * end_frac)
    xf = int(rate * xfade_s)
    win = min(1024, xf)
    lo, hi = int(n * start_frac), end - int(rate * min_len_s)
    if hi <= lo + win or lo < xf:
        return None
    # loop start: where the audio best matches the audio just before the loop end
    ref = mono[end - win:end]
    ref = (ref - ref.mean()) / (ref.std() + 1e-9)
    best, best_score = None, -2.0
    step = max(1, (hi - lo) // 4000)
    for s in range(lo, hi, step):
        cand = mono[s - win:s]
        c = cand - cand.mean()
        score = float(np.dot(ref, c) / (len(c) * (c.std() + 1e-9)))
        if score > best_score:
            best, best_score = s, score
    if best is None:
        return None
    # refine around the best coarse position
    for s in range(max(lo, best - step), min(hi, best + step + 1)):
        cand = mono[s - win:s]
        c = cand - cand.mean()
        score = float(np.dot(ref, c) / (len(c) * (c.std() + 1e-9)))
        if score > best_score:
            best, best_score = s, score
    ls = best
    # bake an equal-power crossfade: the last xf frames before `end` blend into the frames before `ls`
    # Keep some real audio after the loop end, so a compressed (SF3) copy that decodes a few frames
    # shorter still has its loop inside the sample
    out = a[:min(n, end + 2048)].copy()
    t = np.linspace(0.0, 1.0, xf, dtype=np.float32)[:, None]
    fade_in, fade_out_ = np.sqrt(t), np.sqrt(1.0 - t)
    out[end - xf:end] = a[end - xf:end] * fade_out_ + a[ls - xf:ls] * fade_in
    return out, ls, end


def to_pcm16(a):
    """[frames, channels] float -> list of 16-bit mono byte strings (one per channel)."""
    clipped = np.clip(a, -1.0, 32767.0 / 32768.0)
    pcm = np.round(clipped * 32768.0).astype('<i2')
    return [pcm[:, c].tobytes() for c in range(pcm.shape[1])]


def key_ranges(roots, low=None, high=None, spread=12):
    """Splits the keyboard between sorted root notes: each sample covers the keys nearer to it.
    The lowest and highest reach `spread` keys beyond their root (or low/high)."""
    roots = sorted(set(roots))
    ranges = {}
    for i, r in enumerate(roots):
        lo = (roots[i - 1] + r) // 2 + 1 if i > 0 else max(0, r - spread if low is None else low)
        hi = (r + roots[i + 1]) // 2 if i + 1 < len(roots) else min(127, r + spread if high is None else high)
        ranges[r] = (lo, hi)
    return ranges


def velocity_ranges(layers):
    """Splits 1..127 evenly between `layers` velocity layers (soft first)."""
    out = []
    for i in range(layers):
        lo = 1 + (127 * i) // layers
        hi = (127 * (i + 1)) // layers
        out.append((0 if i == 0 else lo, 127 if i == layers - 1 else hi))
    return out


DYNAMICS = {'ppp': 0, 'pp': 1, 'p': 2, 'mp': 3, 'mf': 4, 'f': 5, 'ff': 6, 'fff': 7,
            'soft': 1, 'quiet': 1, 'med': 4, 'medium': 4, 'normal': 4, 'loud': 6}


def layer_of(name):
    """Velocity layer from a file name: vl2 / v3 / pp / mf / soft / loud ...; 0 if none."""
    base = name.rsplit('.', 1)[0]
    m = re.search(r'_vl?(\d)(?:_|$)', base, re.I)
    if m:
        return int(m.group(1))
    for token in re.split(r'[_\- ]', base.lower()):
        if token in DYNAMICS:
            return DYNAMICS[token]
        m = re.fullmatch(r'(ppp|pp|p|mp|mf|f|ff|fff)(\d)', token)  # KSHarp "f1", "mf1"
        if m:
            return DYNAMICS[m.group(1)]
    return 0


def take_of(name):
    """Round-robin number (rr2, r01, _01, var3); smaller = kept"""
    base = name.rsplit('.', 1)[0].lower()
    for pattern in (r'_rr?(\d+)', r'var(\d+)', r'_(\d{2})(?:_|$)'):
        m = re.search(pattern, base)
        if m:
            return int(m.group(1))
    return 0


def entries(root, folder, include=None, exclude=None, shift=0):
    """(path, note, layer) for the first take of each note and layer in a folder (recursively)."""
    best = {}
    for path in sorted(glob.glob(os.path.join(root, folder, '**', '*.wav'), recursive=True)):
        rel = os.path.relpath(path, os.path.join(root, folder)).replace('\\', '/')
        name = os.path.basename(path)
        if include and not re.search(include, rel, re.I):
            continue
        if exclude and re.search(exclude, rel, re.I):
            continue
        note = note_number(name)
        if note is None:
            continue
        note += shift  # libraries that name middle C as C3 need +12
        key = (note, layer_of(name))
        take = take_of(name)
        if key not in best or take < best[key][0]:
            best[key] = (take, path.replace('\\', '/'))
    return [(path, note, layer) for (note, layer), (take, path) in sorted(best.items())]


class Builder:
    """Adds an instrument from (path, root, layer) entries to a SoundFontWriter."""

    def __init__(self, writer, gain_db=0.0):
        self.writer = writer
        self.gain = 10 ** (gain_db / 20.0)
        self.pitch_warnings = []

    def instrument(self, name, entries, loop=False, release=0.4, attack=0.0, keep_stereo=True, low=None, high=None,
                   spread=12, check_pitch=True, normalize_to=-1.0, max_seconds=None, attenuation=0):
        """entries: list of (path, root_midi, layer_index). Layers are numbered soft (0) to loud.
        All samples of the instrument share one gain, so layers keep their own loudness."""
        inst = sf2write.Instrument(name)
        layers = sorted({e[2] for e in entries})
        vel = dict(zip(layers, velocity_ranges(len(layers))))
        # Every layer spans the same keys (each layer's samples cover all of them between its roots),
        # so a note missing a layer is played by that layer's neighbouring samples: no silent spots
        all_roots = [e[1] for e in entries]
        low = max(0, min(all_roots) - spread) if low is None else low
        high = min(127, max(all_roots) + spread) if high is None else high
        ranges_by_layer = {}
        for layer in layers:
            ranges_by_layer[layer] = key_ranges([e[1] for e in entries if e[2] == layer], low, high, spread)
        loaded = []
        peak = 0.0
        for path, root, layer in entries:
            a, rate = read(path)
            if not keep_stereo and a.shape[1] > 1:
                a = a.mean(axis=1, keepdims=True)
            a = trim(a, rate)
            if max_seconds and len(a) > rate * max_seconds:
                a = fade_out(a[:int(rate * max_seconds)], rate, 0.3)
            if check_pitch:
                hz = detect_pitch(a.mean(axis=1), rate)
                if hz:
                    off = midi_of_hz(hz) - root
                    if abs(off - round(off / 12) * 12) < 0.6 and abs(round(off / 12)) >= 1:
                        self.pitch_warnings.append(f'{name}: {path.split("/")[-1]} sounds {round(off / 12):+d} octave(s) from {root}')
            peak = max(peak, float(np.max(np.abs(a))))
            loaded.append((a, rate, root, layer, path))
        scale = self.gain * (10 ** (normalize_to / 20.0) / peak if peak > 0 else 1.0)
        for a, rate, root, layer, path in loaded:
            a = a * scale
            loop_points = None
            if loop:
                found = find_loop(a, rate)
                if found:
                    a, ls, le = found
                    loop_points = (ls, le)
            if not loop_points:
                a = fade_out(a, rate, 0.02)
            chans = to_pcm16(a)
            base = re.sub(r'[^A-Za-z0-9]', '', path.split('/')[-1].rsplit('.', 1)[0])[-16:]
            lo, hi = ranges_by_layer[layer][root]
            vlo, vhi = vel[layer]
            if len(chans) == 1:
                s = self.writer.add_sample(sf2write.Sample(base, rate, root, 0, loop_points), chans[0])
                inst.zones.append(sf2write.Zone(s, lo, hi, vlo, vhi, attack=attack, release=release,
                                                loop=bool(loop_points), attenuation=attenuation))
            else:
                l, r = self.writer.add_stereo(base, rate, root, chans[0], chans[1], 0, loop_points)
                for s, pan in ((l, -500), (r, 500)):
                    inst.zones.append(sf2write.Zone(s, lo, hi, vlo, vhi, pan=pan, attack=attack, release=release,
                                                    loop=bool(loop_points), attenuation=attenuation))
        self.writer.add_instrument(inst)
        return inst
