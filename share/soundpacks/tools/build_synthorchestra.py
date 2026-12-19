"""daw/main: builds "Synth Orchestra": original, deliberately odd instruments made entirely by synthesis (no
recorded samples, so no third-party licence; CC0 like the generator output). ADR-0026.

    python build_synthorchestra.py <output folder> [preset name ...]

These are not copies of real instruments: every General MIDI slot gets its own character (a talking organ, a
rubber-band bass, a bubble clarinet, a laser harpsichord...). They sit on the GM programs (bank 0) of their family,
so the instrument picker files them under Piano, Organ, Guitar, Bass, Strings, Ensemble, Brass, Reed, Pipe and Synth
lead, and patterns asking for a family get something of that family. Compress with daw_sf3pack
(.ai/scripts/sf3pack.ps1) at --quality 0.8: lower qualities add audible hiss to these clean tones.

Two engines, both with seamless loops by construction: every oscillator, vibrato, tremolo, filter wobble, gate
and arpeggio runs a whole number of cycles per loop (the sample's pitch correction makes up the rounding), and
loop-long buffers (noise, bubbles) repeat whole. Anything that isn't periodic (bends, boings, chiffs, organ
percussion) is over before the loop starts.
- sustained: band-limited wavetables at 6 brightness steps (or FM), vowel morphing, detuned voices, arpeggios,
  rhythmic gates, ring modulation, wave folding, drive, bit crushing, bubbles, kazoo buzz, breath noise.
- decaying: additive partials (harmonic, inharmonic or bell ratios) with two-stage decays; after the rendered head
  the partials freeze into a loop and the SoundFont's volume envelope carries the decay on (hold, then decay).

Output is the same on every run (seeded).
"""

import math
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # works under python -I too

import numpy as np  # noqa: E402

import packtools  # noqa: E402
import sf2write  # noqa: E402

SR = 44100
LN1000 = math.log(1000.0)
TABLE = 8192
TAIL = 2048  # frames kept after a loop end (an SF3 copy may decode a few frames short)
SUSTAIN_RMS_DB = -20.0
DECAY_RMS_DB = -17.0

# vowel formants (Hz, dB, width in octaves)
AH = [(730, 13, 0.18), (1090, 10, 0.18), (2440, 6, 0.2)]
OO = [(300, 13, 0.18), (870, 7, 0.2), (2240, 4, 0.2)]
EE = [(270, 10, 0.18), (2290, 11, 0.16), (3010, 8, 0.18)]
OH = [(570, 13, 0.18), (840, 10, 0.18), (2410, 5, 0.2)]
EH = [(530, 12, 0.18), (1840, 10, 0.18), (2480, 6, 0.2)]


def hz_of(key):
    return 440.0 * 2 ** ((key - 69) / 12.0)


def cents_ratio(c):
    return 2.0 ** (c / 1200.0)


def loop_frames(f, spec=None):
    """Loop length: longer for low notes (finer frequency steps, so detuned voices stay close), else the shortest
    of 0.5 s and 1 s in which every vibrato, tremolo, wobble, gate and arpeggio rate fits whole cycles closely
    (short loops keep the SoundFont small, so it can be compressed at a high quality: no codec hiss)."""
    if f < 80:
        return 2 * SR
    rates = []
    for k in ('vib', 'trem', 'bright_lfo'):
        if spec and spec.get(k):
            rates.append(spec[k][0])
    for k in ('gate', 'arp'):
        if spec and spec.get(k):
            rates.append(spec[k][0] / len(spec[k][1]))
    for seconds in ((1.0,) if f < 150 else (0.5, 1.0)):
        if all(round(r * seconds) >= 1 and abs(round(r * seconds) - r * seconds) <= 0.12 * r * seconds for r in rates):
            return int(SR * seconds)
    return 2 * SR if f < 150 else SR


def bins(f, L):
    return max(1, int(round(f * L / SR)))


def gauss_db(f, formants):
    out = np.zeros_like(np.asarray(f, dtype=np.float64))
    for fc, g, bw in formants:
        out = out + g * np.exp(-0.5 * (np.log2(np.maximum(f, 1.0) / fc) / bw) ** 2)
    return out


def shaped_noise(rng, n, lo, hi, formants=None):
    """Noise of n frames (periodic over n) with a soft band lo..hi Hz (and optional formants); RMS 1."""
    freqs = np.fft.rfftfreq(n, 1.0 / SR)
    mag = 1.0 / np.sqrt(1 + (lo / np.maximum(freqs, 1.0)) ** 4) / np.sqrt(1 + (freqs / hi) ** 4)
    if formants:
        mag = mag * 10 ** (gauss_db(freqs, formants) / 20.0)
    spec = (rng.standard_normal(len(freqs)) + 1j * rng.standard_normal(len(freqs))) * mag
    spec[0] = 0
    x = np.fft.irfft(spec, n)
    return x / (np.sqrt(np.mean(x * x)) + 1e-12)


def breakpoints(points, t):
    return np.interp(t, [p[0] for p in points], [p[1] for p in points])


def loop_lfo(n, L, rate, phase=0.0):
    """A sine LFO with a whole number of cycles per loop."""
    rb = max(1, int(round(rate * L / SR)))
    return np.sin(2 * np.pi * ((rb * n) % L) / L + phase)


def smooth_loop(g, ms=4.0):
    """Circular moving average (soft gate edges that still wrap around the loop)."""
    L = len(g)
    w = max(1, int(SR * ms / 1000))
    k = np.zeros(L)
    k[:w] = 1.0 / w
    return np.fft.irfft(np.fft.rfft(g) * np.fft.rfft(k), L)


def step_pattern(L, rate, pattern):
    """A loop-long step sequence of levels: a whole number of pattern repeats per loop."""
    S = len(pattern) * max(1, int(round(rate * L / SR / len(pattern))))
    idx = (np.arange(L) * S // L) % len(pattern)
    return idx, S


def attack_bend(t, spec):
    """Extra cycles per Hz from an attack pitch envelope ('pitch' breakpoints in cents ending at 0, 'boing'
    (cents, wobble Hz, decay s)). Constant once the bend is over, so the loop stays periodic."""
    dev = np.zeros_like(t)
    if spec.get('pitch'):
        dev += cents_ratio(breakpoints(spec['pitch'], t)) - 1
    if spec.get('boing'):
        c, hz, tau = spec['boing']
        dev += cents_ratio(c * np.exp(-t / tau) * np.cos(2 * np.pi * hz * t)) - 1
    if not np.any(dev):
        return None
    return np.cumsum(dev) / SR


def bend_end(spec):
    ends = [0.0]
    if spec.get('pitch'):
        ends.append(spec['pitch'][-1][0])
    if spec.get('boing'):
        ends.append(spec['boing'][2] * 9)
    return max(ends)


def vib_cycles(n, L, fvr, vib, env, rng):
    """Extra cycles of a vibrato with a whole number of cycles per loop (depth in cents, ramped in by env)."""
    rate_bins = max(1, bins(vib[0], L))
    r = rate_bins * SR / L
    d = cents_ratio(vib[1]) - 1
    psi = rng.uniform(0, 2 * np.pi)
    return fvr * d * env * (np.cos(psi) - np.cos(2 * np.pi * rate_bins * n / L + psi)) / (2 * np.pi * r)


def sparkle_loop(rng, L, f, spec):
    """Bubbles / glints: short pings scattered over one loop (wrapping round), so the loop repeats whole.
    spec: (per second, harmonic low, harmonic high, decay s, rise: pitch rise over a ping, 0 = steady)."""
    rate, hlo, hhi, decay, rise = spec
    buf = np.zeros(L)
    count = max(1, int(round(rate * L / SR)))
    m = int(SR * decay * 1.6)
    tt = np.arange(m) / SR
    for _ in range(count):
        h = rng.integers(hlo, hhi + 1)
        fr = min(h * f, 12000.0)
        freq = fr * (1 + rise * tt / decay)
        ping = np.sin(2 * np.pi * np.cumsum(freq) / SR) * np.exp(-LN1000 * tt / decay) * np.clip(tt / 0.002, 0, 1)
        start = rng.integers(0, L)
        buf[(start + np.arange(m)) % L] += ping * rng.uniform(0.4, 1.0)
    return buf / (np.sqrt(np.mean(buf * buf)) + 1e-12)


def crush(y, L, bits, hold):
    """Sample-and-hold (hold divides the loop, so the loop stays whole) and bit reduction."""
    if hold and hold > 1:
        while L % hold:
            hold -= 1
        idx = (np.arange(len(y)) // hold) * hold
        y = y[idx]
    if bits:
        peak = float(np.max(np.abs(y))) + 1e-12
        q = 2 ** (bits - 1)
        y = np.round(y / peak * q) / q * peak
    return y


# ------------------------------------------------------------------------------------------- sustained engine

def harmonic_amps(spec, f0, fc, H, formants):
    h = np.arange(1, H + 1, dtype=np.float64)
    f = h * f0
    src = spec.get('src', 'saw')
    slope = spec.get('slope', 1.0)
    a = h ** -slope
    if src == 'custom':
        a = np.array([spec['partials'].get(int(hh), 0.0) for hh in h])
    elif src == 'odd':
        a = np.where(h % 2 == 1, a, a * spec.get('even', 0.1))
    elif src == 'pulse':
        a = np.abs(np.sin(np.pi * h * spec.get('width', 0.3))) * a + 1e-4
    for hh, m in spec.get('hmul', {}).items():
        if hh <= H:
            a[hh - 1] *= m
    db = gauss_db(f, formants)
    if spec.get('res'):
        db = db + spec['res'] * np.exp(-0.5 * (np.log2(f / fc) / 0.25) ** 2)
    a = a * 10 ** (db / 20.0)
    a /= np.sqrt(1 + (f / fc) ** (2 * spec.get('order', 2)))
    if spec.get('hp'):
        a /= np.sqrt(1 + (spec['hp'] / f) ** 4)
    return a * (f < 16000)


def make_table(amps, phases):
    spec = np.zeros(TABLE // 2 + 1, dtype=complex)
    n = min(len(amps), TABLE // 2 - 1)
    spec[1:n + 1] = amps[:n] * np.exp(1j * (phases[:n] - np.pi / 2)) * (TABLE / 2)
    t = np.fft.irfft(spec, TABLE)
    return np.append(t, t[0])


def lookup(table, ph):
    pos = ph * TABLE
    i = pos.astype(np.int64)
    frac = pos - i
    i %= TABLE
    return table[i] + frac * (table[i + 1] - table[i])


def morph_formants(spec, m, M):
    """Formants for brightness step m: fixed, or morphing between two vowels."""
    if spec.get('morph'):
        a, b = spec['morph']
        w = m / (M - 1)
        return [(fa ** (1 - w) * fb ** w, ga * (1 - w) + gb * w, ba * (1 - w) + bb * w)
                for (fa, ga, ba), (fb, gb, bb) in zip(a, b)]
    return spec.get('formants', ())


def render_sustained(spec, key, layers, seed):
    """Returns ([float arrays per layer], loop_start, loop_end, cents)."""
    rng = np.random.default_rng(seed)
    f_target = hz_of(key)
    L = int(SR * spec['loop']) if spec.get('loop') else loop_frames(f_target, spec)
    # Voices an octave or two below, and ring modulation at x.5, need the note's cycles per loop to divide evenly
    lowest = min([c for c, _ in spec.get('voices', [(0, 1)])] + [0])
    kdiv = 2 ** int(round(-lowest / 1200)) if lowest <= -1200 else 1
    if spec.get('ring') and abs(spec['ring'][0] * 2 - round(spec['ring'][0] * 2)) < 1e-9 and spec['ring'][0] % 1:
        kdiv = max(kdiv, 2)
    k0 = max(kdiv, int(round(f_target * L / SR / kdiv)) * kdiv)
    f0 = k0 * SR / L
    cents = 1200 * math.log2(f_target / f0)
    assert abs(cents) < 99, (key, cents)

    amp_pts = spec.get('amp', [(0, 0), (0.02, 1.0)])
    bright_pts = spec.get('bright', [(0, 1.0)])
    vib, trem, chiff, perc = spec.get('vib'), spec.get('trem'), spec.get('chiff'), spec.get('perc')
    ends = [amp_pts[-1][0], bright_pts[-1][0], bend_end(spec)]
    if vib:
        ends.append(vib[2] + vib[3])
    if chiff:
        ends.append(chiff[3] * 7)
    if perc:
        ends.append(perc[2])
    A = int(SR * (max(ends) + 0.03))
    N = A + L + TAIL
    n = np.arange(N, dtype=np.int64)
    t = n / SR

    voices = list(spec.get('voices', [(0.0, 1.0)]))
    if spec.get('spread'):
        count, width = spec['spread']
        voices = [(-width + 2 * width * i / (count - 1), 1.0) for i in range(count)]
    gates = [None] * len(voices)
    if spec.get('arp'):
        rate, intervals, drone = spec['arp']
        idx, _ = step_pattern(L, rate, intervals)
        voices = [(c, 1.0) for c in intervals]
        gates = [smooth_loop((idx == i).astype(float))[n % L] for i in range(len(intervals))]
        if drone:
            voices.append((0.0, drone))
            gates.append(None)

    M = 6
    fc_lo, fc_hi = spec.get('fc', (3000, 8000))
    track = (f_target / 261.6) ** spec.get('fc_track', 0.0)
    H = max(1, int(min(15000.0, SR * 0.45) / (f0 * 1.06)))
    phases = rng.uniform(0, 2 * np.pi, H)
    tables = []
    if spec.get('osc') != 'fm':
        for m in range(M):
            fc = max(fc_lo * (fc_hi / fc_lo) ** (m / (M - 1)) * track, f0 * spec.get('min_fc', 1.5))
            tables.append(make_table(harmonic_amps(spec, f0, fc, H, morph_formants(spec, m, M)), phases))

    vib_env = np.clip((t - vib[2]) / max(vib[3], 1e-3), 0, 1) if vib else None
    bend = attack_bend(t, spec)
    lfo_b = 0.0
    if spec.get('bright_lfo'):
        rate, depth = spec['bright_lfo']
        lfo_b = depth * loop_lfo(n, L, rate)
    tone_by_layer = []
    for v in layers:
        soft = spec.get('soft_bright', 0.65)
        b = np.clip(breakpoints(bright_pts, t) * (soft + (1 - soft) * v) + lfo_b, 0, 1)
        bi = b * (M - 1)
        m0 = np.minimum(bi.astype(np.int64), M - 2)
        fr = bi - m0
        x = np.zeros(N)
        vrng = np.random.default_rng(seed * 7 + 1)  # the same voices on every layer
        for vi, (det_c, vamp) in enumerate(voices):
            fv = f0 * cents_ratio(det_c)
            kv = bins(fv, L)
            if det_c and abs(det_c) % 1200 < 1e-6:
                kv = max(1, int(round(k0 * cents_ratio(det_c))))  # octaves stay exact octaves
            elif det_c and abs(det_c) < 100 and kv == k0 and abs(1200 * math.log2((k0 + 1) / k0)) <= 2.5 * abs(det_c):
                kv += 1 if det_c > 0 else -1  # a voice too close to round apart; unless that detunes it too far
            fvr = kv * SR / L
            extra = np.zeros(N)
            if vib:
                extra += vib_cycles(n, L, fvr, (vib[0] * (1 + 0.1 * vrng.standard_normal()) if len(voices) > 2 else vib[0],
                                                vib[1]), vib_env, vrng)
            if bend is not None:
                extra += fvr * bend * (1 + 0.15 * vi / max(1, len(voices)))
            ph = ((kv * n) % L) / L + vrng.uniform(0, 1) + extra
            if spec.get('osc') == 'fm':
                ratio, ilo, ihi = spec['fm']
                km = max(1, int(round(ratio * kv)))
                phm = ((km * n) % L) / L + ratio * extra
                y = np.sin(2 * np.pi * ph + (ilo + (ihi - ilo) * b) * np.sin(2 * np.pi * phm))
            else:
                ph %= 1.0
                y = np.zeros(N)
                for m in range(M):
                    w = np.where(m0 == m, 1 - fr, 0.0) + np.where(m0 == m - 1, fr, 0.0)
                    if np.any(w):
                        y += w * lookup(tables[m], ph)
            if trem:
                y *= 1 - trem[1] * (0.5 - 0.5 * loop_lfo(n, L, trem[0] * (1 + 0.06 * vrng.standard_normal()),
                                                         vrng.uniform(0, 6.28)))
            if gates[vi] is not None:
                y *= gates[vi]
            x += y * vamp
        x /= math.sqrt(sum(a * a for _, a in voices))
        if spec.get('ring'):
            ratio, mix = spec['ring']
            kr = max(1, int(round(ratio * k0)))
            x = x * ((1 - mix) + mix * 1.4 * np.sin(2 * np.pi * ((kr * n) % L) / L))
        r = math.sqrt(np.mean(x[A:A + L] ** 2)) + 1e-12
        if spec.get('fold'):
            x = np.sin(spec['fold'] * (0.5 + 0.5 * v) * x / (2 * r))  # wave folding: odd, glassy overtones
        if spec.get('drive'):
            x = np.tanh(spec['drive'] * (0.4 + 0.6 * v) * x / (3 * r))
        if spec.get('gate'):
            rate, pattern = spec['gate']
            idx, _ = step_pattern(L, rate, pattern)
            x = x * smooth_loop(np.array(pattern, dtype=float)[idx], 5.0)[n % L]
        tone_by_layer.append(x)

    loop_rms = math.sqrt(np.mean(tone_by_layer[-1][A:A + L] ** 2)) + 1e-12
    nz = None
    if spec.get('noise'):  # (level dB vs the tone, lo Hz, hi Hz[, formants])
        lvl, lo, hi = spec['noise'][:3]
        form = spec['noise'][3] if len(spec['noise']) > 3 else None
        nz = shaped_noise(np.random.default_rng(seed + 5), L, lo, hi, form)[n % L] * loop_rms * 10 ** (lvl / 20.0)
    buzz = None
    if spec.get('buzz'):  # kazoo: noise that follows the waveform
        buzz = shaped_noise(np.random.default_rng(seed + 6), L, 400, 7000)[n % L] * spec['buzz']
    sparkle = None
    if spec.get('sparkle'):
        lvl = spec['sparkle'][0]
        sparkle = sparkle_loop(np.random.default_rng(seed + 8), L, f_target, spec['sparkle'][1:])[n % L] * loop_rms \
            * 10 ** (lvl / 20.0)
    amp = breakpoints(amp_pts, t)
    out = []
    for v, x in zip(layers, tone_by_layer):
        y = x
        if buzz is not None:
            y = y + buzz * np.abs(x)
        if nz is not None:
            y = y + nz * (0.7 + 0.3 * v)
        if sparkle is not None:
            y = y + sparkle * (0.6 + 0.4 * v)
        y = y * amp
        if chiff:
            lvl, lo, hi, tau = chiff
            c = shaped_noise(np.random.default_rng(seed + 9), N, lo, hi)
            ce = np.exp(-t / tau) * np.clip((A / SR - 0.005 - t) / 0.01, 0, 1)
            y = y + c * ce * loop_rms * lvl * (0.5 + 0.5 * v)
        if perc:
            h, lvl, t60 = perc
            pe = np.exp(-LN1000 * t / t60) * np.clip((A / SR - 0.005 - t) / 0.01, 0, 1)
            y = y + np.sin(2 * np.pi * ((k0 * h * n) % L) / L) * pe * loop_rms * lvl * 1.4 * (0.6 + 0.4 * v)
        if spec.get('crush'):
            y = crush(y, L, *spec['crush'])
        out.append(y.astype(np.float64))
    return out, A, A + L, cents


# ------------------------------------------------------------------------------------------- decaying engine

def piano_partials(spec, key, f0, v):
    """[(freq Hz, amp, t60 fast, t60 slow, fast weight)]"""
    B = 10 ** (-3.9 + 1.7 * (max(0, key - 21) / 87.0) ** 1.5)
    t60 = spec.get('t60', 30.0) * 2 ** (-(key - 21) / 20.0)
    out = []
    H = min(40, int(10000 / f0))
    for h in range(1, max(2, H) + 1):
        fh = h * f0 * math.sqrt(1 + B * h * h)
        if fh > 14000:
            break
        base = h ** -0.9 * (0.3 + abs(math.sin(math.pi * h / 7.3)))
        fc = max(3 * f0, (450 + 6500 * v ** 1.6) * spec.get('bright', 1.0))
        a = base / math.sqrt(1 + (fh / fc) ** 4)
        slow = t60 / (1 + 0.22 * (h - 1) + fh / 2500)
        out.append((fh, a, slow / 4.5, slow, 0.68))
    return out


def ratio_partials(spec, key, f0, v):
    """Bells, music boxes, kalimbas, toy pianos: (ratio, level, decay multiple, fast weight); higher ratios
    come up with velocity."""
    t60 = spec['t60'] * 2 ** (-(key - 60) / spec.get('t60_oct', 24.0))
    out = []
    for i, (r, a, tm, w) in enumerate(spec['ratios']):
        if r * f0 > 14000:
            continue
        level = a if r <= 1.01 else a * v ** spec.get('vel_tilt', 1.0)
        out.append((r * f0, level, t60 * tm / 5, t60 * tm, w))
    return out


def pluck_partials(spec, key, f0, v):
    """A plucked string: pluck-position comb, body/pickup formants, brightness by velocity."""
    t60 = spec['t60'] * 2 ** (-(key - spec.get('t60_key', 40)) / spec.get('t60_oct', 24.0))
    fc0, fc1 = spec['pfc']
    fc = fc0 + (fc1 - fc0) * v ** 1.3
    out = []
    for h in range(1, 61):
        fh = h * f0
        if fh > 13000:
            break
        a = (abs(math.sin(math.pi * h * spec.get('pluck', 0.2))) + 0.04) / h ** spec.get('pslope', 1.3)
        a *= 10 ** (float(gauss_db(np.array([fh]), spec.get('body', ()))[0]) / 20)
        a /= math.sqrt(1 + (fh / fc) ** 4)
        slow = t60 / (1 + spec.get('hdecay', 0.12) * (h - 1) + fh / spec.get('fdecay', 3000))
        out.append((fh, a, slow / 5, slow, spec.get('w', 0.4)))
    return out


PARTIALS = dict(piano=piano_partials, ratios=ratio_partials, pluck=pluck_partials)


def biquad(x, kind, f, q=0.707):
    """RBJ low/high-pass (causal: a loop's periodic part stays periodic once the filter has settled)."""
    w0 = 2 * math.pi * min(f, SR * 0.45) / SR
    cw, sw = math.cos(w0), math.sin(w0)
    alpha = sw / (2 * q)
    if kind == 'lp':
        b0, b1, b2 = (1 - cw) / 2, 1 - cw, (1 - cw) / 2
    else:
        b0, b1, b2 = (1 + cw) / 2, -(1 + cw), (1 + cw) / 2
    a0, a1, a2 = 1 + alpha, -2 * cw, 1 - alpha
    b0, b1, b2, a1, a2 = b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0
    out = [0.0] * len(x)
    x1 = x2 = y1 = y2 = 0.0
    for i, xi in enumerate(x.tolist()):
        y = b0 * xi + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, xi, y1, y
        out[i] = y
    return np.array(out)


def amp_and_cab(x, drive, v, cab):
    """Amp: drive into tanh, then a speaker cabinet (high-pass 90 Hz, two low-passes)."""
    peak = float(np.max(np.abs(x))) + 1e-12
    y = np.tanh(drive * (0.5 + 0.5 * v) * x / peak)
    y = biquad(y, 'hp', 90)
    y = biquad(y, 'lp', cab, 0.9)
    return biquad(y, 'lp', cab * 1.4, 0.6)


def two_stage(t, fast, slow, w):
    return w * np.exp(-LN1000 * t / max(fast, 1e-3)) + (1 - w) * np.exp(-LN1000 * t / max(slow, 1e-3))


def render_decaying(spec, key, layers, seed):
    """Returns ([float arrays per layer], loop_start or None, loop_end or None, cents, slow t60 of the fundamental)."""
    rng = np.random.default_rng(seed)
    f_target = hz_of(key)
    L = int(SR * spec['loop']) if spec.get('loop') else 2 * SR if f_target < 80 else SR
    k0 = bins(f_target, L)
    f0 = k0 * SR / L
    strings = spec.get('strings', [0])
    cents = 1200 * math.log2(f_target / (f0 + (sum(strings) / len(strings)) * SR / L))
    partials_by_layer = []
    for v in layers:
        ps = PARTIALS[spec['model']](spec, key, f0, v)
        t60f = ps[0][3]
        for r, a, tm, w in spec.get('extra', ()):  # glassy or bell overtones on top of any model
            if r * f0 < 14000:
                ps.append((r * f0, a * (0.4 + 0.6 * v), t60f * tm / 5, t60f * tm, w))
        partials_by_layer.append(ps)
    t60_fund = partials_by_layer[-1][0][3]
    longest = max(p[3] for p in partials_by_layer[-1])
    cap = spec.get('render', 2.0) * (1.0 if key < 60 else max(0.5, 1 - (key - 60) / 80))
    cap = max(cap, bend_end(spec) + 0.2)
    looped = longest > cap * 1.05
    Tr = int(SR * (cap if looped else longest * 1.02))
    N = Tr + (L + TAIL if looped else 0)
    n = np.arange(N, dtype=np.int64)
    t = n / SR
    tf = np.minimum(t, Tr / SR)
    bend = attack_bend(t, spec)
    vib = spec.get('vib')
    vib_env = np.clip((t - vib[2]) / max(vib[3], 1e-3), 0, 1) if vib else None
    onsets = spec.get('onsets', [0.0])
    outs = [np.zeros(N) for _ in layers]
    for si, offset in enumerate(strings):
        start = int(SR * onsets[si % len(onsets)])
        vrng = np.random.default_rng(seed * 3 + si)
        for pj in range(len(partials_by_layer[-1])):
            fh = partials_by_layer[-1][pj][0]
            kh = max(1, int(round(fh * L / SR)) + offset * max(1, int(round(fh / f0))))
            fhr = kh * SR / L
            ph = ((kh * n) % L) / L + rng.uniform(0, 1)
            if bend is not None:
                ph = ph + fhr * bend
            if vib:
                ph = ph + vib_cycles(n, L, fhr, vib, vib_env, np.random.default_rng(seed + si))
            s = np.sin(2 * np.pi * ph)
            _, _, fast, slow, w = partials_by_layer[-1][pj]
            se = s * two_stage(np.maximum(tf - start / SR, 0), fast, slow, w) * (t >= start / SR)
            for li in range(len(layers)):
                if pj < len(partials_by_layer[li]):
                    outs[li] += partials_by_layer[li][pj][1] * se
        del vrng
    for li, v in enumerate(layers):
        outs[li] /= math.sqrt(len(strings))
        outs[li][:int(SR * 0.002)] *= np.linspace(0, 1, int(SR * 0.002))
        hn = spec.get('hammer')
        if hn:
            lvl, lo, hi, tau = hn
            burst = shaped_noise(np.random.default_rng(seed + 3), min(N, int(SR * tau * 8)), lo, hi * (0.4 + 0.6 * v))
            burst *= np.exp(-LN1000 * np.arange(len(burst)) / SR / tau)
            ref = math.sqrt(np.mean(outs[li][:int(SR * 0.3)] ** 2)) + 1e-9
            outs[li][:len(burst)] += burst * ref * lvl * v
        if spec.get('trem'):
            rate, depth = spec['trem']
            outs[li] *= 1 - depth * (0.5 - 0.5 * loop_lfo(n, L, rate))
        if spec.get('fold'):
            r = math.sqrt(np.mean(outs[li][:int(SR * 0.3)] ** 2)) + 1e-9
            outs[li] = np.sin(spec['fold'] * (0.5 + 0.5 * v) * outs[li] / (2 * r))
    if spec.get('drive'):
        outs = [amp_and_cab(x, spec['drive'], v, spec.get('cab', 4000)) for x, v in zip(outs, layers)]
    if spec.get('crush'):
        outs = [crush(x, L, *spec['crush']) for x in outs]
    if not looped:
        outs = [x * np.clip((N - n) / (SR * 0.02), 0, 1) for x in outs]
    return outs, (Tr if looped else None), (Tr + L if looped else None), cents, t60_fund


# ------------------------------------------------------------------------------------------- instruments
# (name, program, spec, zone options, level dB). Sustained specs: 'range' (low root, high root), 'step' semitones
# between sampled notes, everything else as described in render_sustained. Decaying specs: engine='decay'.

def D(model, **kw):
    kw.setdefault('step', 4)
    kw.setdefault('layers', (0.5, 1.0))
    return dict(engine='decay', model=model, **kw)


def S(**kw):
    kw.setdefault('step', 6)
    kw.setdefault('range', (36, 96))
    return dict(engine='sustain', **kw)


BELL = [(1, 1.0, 1.0, 0.2), (2.0, 0.35, 0.6, 0.4), (3.0, 0.25, 0.4, 0.5), (4.16, 0.2, 0.3, 0.6), (5.43, 0.12, 0.2, 0.6)]
MUSIC_BOX = [(1, 1.0, 1.0, 0.25), (3.0, 0.35, 0.5, 0.4), (5.98, 0.18, 0.3, 0.5), (9.1, 0.1, 0.15, 0.6)]
KALIMBA = [(1, 1.0, 1.0, 0.3), (2.0, 0.15, 0.4, 0.5), (5.4, 0.35, 0.22, 0.6), (8.93, 0.18, 0.12, 0.7)]
GLASS = [(1, 1.0, 1.0, 0.1), (2.0, 0.3, 0.8, 0.3), (3.01, 0.15, 0.6, 0.4), (4.25, 0.1, 0.25, 0.5), (6.63, 0.06, 0.15, 0.6)]

INSTRUMENTS = [
    # ---- piano family: struck and plucked keys, none of them a plain piano
    ('Glass Grand', 0, D('piano', range=(21, 108), step=5, t60=34.0, render=1.8,
                         extra=[(3.51, 0.22, 1.4, 0.2), (7.13, 0.12, 0.9, 0.3)], hammer=(0.2, 2000, 9000, 0.008)),
     dict(release=0.4), 0),
    ('Rubber Piano', 1, D('piano', range=(21, 108), step=5, render=1.6, boing=(-170, 9.0, 0.07),
                          hammer=(0.35, 200, 3000, 0.02)), dict(release=0.3), 0),
    ('Music Box Grand', 2, D('ratios', range=(48, 108), ratios=MUSIC_BOX, t60=5.0, render=1.5, loop=1.0,
                             hammer=(0.15, 3000, 9000, 0.003)), dict(release=1.5), 0),
    ('Wobbly Tape Piano', 3, D('piano', range=(21, 108), step=5, render=1.6, loop=2.0, vib=(0.5, 16, 0.0, 0.01),
                               crush=(10, 2), hammer=(0.3, 200, 3000, 0.02)), dict(release=0.3), 0),
    ('Space Tines', 4, D('ratios', range=(28, 103), ratios=[(1, 1.0, 1.0, 0.3), (2.0, 0.3, 0.5, 0.5),
                                                          (2.76, 0.25, 0.4, 0.5), (7.1, 0.2, 0.08, 0.8)],
                         t60=7.0, render=1.5, loop=1.0, trem=(5.0, 0.55)), dict(release=0.4), 0),
    ('Crystal Ball Keys', 5, D('ratios', range=(28, 103), ratios=GLASS, t60=6.0, render=1.5, loop=1.0,
                               strings=[0, 1], extra=[(5.17, 0.05, 0.2, 0.5)]), dict(release=0.6), 0),
    ('Laser Harpsichord', 6, D('pluck', range=(29, 96), pluck=0.08, pslope=0.9, pfc=(3000, 9000), t60=2.5,
                               t60_key=40, w=0.6, render=1.2, loop=1.0, pitch=[(0, 1200), (0.035, 0)],
                               crush=(9, 1)), dict(release=0.15), 0),
    ('Thumb Cloud', 7, D('ratios', range=(43, 96), ratios=KALIMBA, t60=4.0, render=1.5, loop=1.0,
                         vib=(6.0, 9, 0.1, 0.2), hammer=(0.25, 800, 4000, 0.004)), dict(release=0.8), 0),
    # ---- organs
    ('Bubble Organ', 16, S(src='custom', partials={1: 1.0, 2: 0.8, 3: 0.5, 4: 0.5, 6: 0.2, 8: 0.25},
                           fc=(7000, 9000), chiff=(0.6, 2000, 9000, 0.004), sparkle=(-12, 7, 3, 9, 0.06, 1.2),
                           soft_bright=1.0), dict(release=0.08), -2),
    ('Talking Organ', 17, S(src='saw', slope=1.1, morph=(OO, AH), fc=(4000, 6000),
                            bright=[(0, 0.5)], bright_lfo=(1.0, 0.5), soft_bright=1.0), dict(release=0.1), -2),
    ('Fuzz Pipes', 18, S(range=(24, 96), src='saw', slope=1.3, hmul={2: 1.4}, fc=(3000, 5000),
                         voices=[(0, 1.0), (5, 0.6)], amp=[(0, 0), (0.06, 1.0)], fold=2.6,
                         chiff=(0.6, 800, 5000, 0.03)), dict(release=0.5), -3),
    ('Glass Cathedral', 19, S(range=(24, 96), osc='fm', fm=(2.0, 0.3, 1.6), bright=[(0, 1.0), (0.4, 0.4)],
                              amp=[(0, 0), (0.15, 1.0)], spread=(3, 6), vib=(4.0, 4, 0.3, 0.5),
                              sparkle=(-16, 3, 6, 14, 0.4, 0.0)), dict(release=1.2, dual=(4, 350)), -3),
    ('Kazoo Organ', 20, S(src='saw', slope=0.9, formants=[(1100, 8, 0.3), (2600, 5, 0.3)],
                          fc=(2000, 4000), buzz=0.25, amp=[(0, 0), (0.03, 1.0)]), dict(release=0.1), -2),
    ('Squeezebox Robot', 21, S(range=(41, 89), src='saw', slope=0.9, formants=[(1000, 6, 0.5)], fc=(2000, 4500),
                               voices=[(-12, 1.0), (12, 1.0)], gate=(8.0, [1, 0.35, 0.8, 0.35]), crush=(8, 4)),
     dict(release=0.1), -2),
    ('Wah Harmonica', 22, S(range=(60, 96), step=4, src='odd', even=0.45, slope=0.9, morph=(OO, AH),
                            fc=(1800, 5000), bright=[(0, 0.5)], bright_lfo=(3.0, 0.45),
                            pitch=[(0, -60), (0.06, 0)], vib=(5.5, 18, 0.2, 0.3), noise=(-24, 1000, 6000)),
     dict(release=0.1), -1),
    ('Warped Record Organ', 23, S(loop=2.0, src='custom', partials={1: 1.0, 2: 0.6, 3: 0.4, 4: 0.3, 8: 0.15},
                                  fc=(5000, 7000), vib=(0.5, 28, 0.0, 0.01), crush=(9, 2),
                                  noise=(-30, 1500, 6000), soft_bright=1.0), dict(release=0.1), -2),
    # ---- guitars
    ('Bendy Nylon', 24, D('pluck', range=(40, 88), pluck=0.2, pslope=1.5, pfc=(900, 3500), t60=6.0, w=0.45,
                          render=1.5, loop=1.0, body=[(110, 5, 0.4), (220, 6, 0.35)], pitch=[(0, -130), (0.2, 0)],
                          hammer=(0.15, 800, 4000, 0.004)), dict(release=0.3), 0),
    ('Buzz Sitar Steel', 25, D('pluck', range=(40, 88), pluck=0.1, pslope=1.0, pfc=(2000, 7000), t60=8.0, w=0.35,
                               render=1.5, loop=1.0, fold=2.2, vib=(5.0, 6, 0.3, 0.3)), dict(release=0.3), -1),
    ('Cosmic Jazz Box', 26, D('pluck', range=(40, 88), pluck=0.25, pslope=1.45, pfc=(550, 1800), t60=7.0, w=0.35,
                              render=1.5, loop=1.0, extra=[(2.76, 0.15, 0.5, 0.4)], trem=(4.0, 0.35)),
     dict(release=0.3), 0),
    ('Chorus Glass Guitar', 27, D('pluck', range=(40, 88), pluck=0.15, pslope=1.15, pfc=(1500, 5000), t60=9.0,
                                  w=0.35, render=1.5, loop=1.0, strings=[-2, 0, 2], extra=[(4.0, 0.2, 0.5, 0.4)]),
     dict(release=0.3), 0),
    ('Banjo Bot', 28, D('pluck', range=(40, 88), pluck=0.09, pslope=1.0, pfc=(2500, 8000), t60=0.9, t60_oct=40.0,
                        hdecay=0.2, w=0.5, loop=1.0, crush=(8, 2), hammer=(0.4, 2000, 8000, 0.005)),
     dict(release=0.12), -1),
    ('Quack Fuzz', 29, D('pluck', range=(40, 88), pluck=0.15, pslope=1.1, pfc=(1500, 5000), t60=14.0, t60_oct=36.0,
                         w=0.25, render=1.5, loop=1.0, drive=6.0, cab=3000, pitch=[(0, 350), (0.06, 0)]),
     dict(release=0.2), -2),
    ('Chainsaw Guitar', 30, D('pluck', range=(40, 88), pluck=0.13, pslope=1.0, pfc=(2000, 6000), t60=18.0,
                              t60_oct=36.0, w=0.2, render=1.5, loop=1.0, extra=[(0.5, 0.7, 1.0, 0.2)], drive=24.0,
                              cab=3400), dict(release=0.2), -3),
    ('Harmonic Glitter', 31, D('ratios', range=(40, 88), ratios=[(1, 0.25, 1.0, 0.3), (2, 1.0, 1.0, 0.3),
                                                               (4, 0.5, 0.7, 0.4), (6, 0.25, 0.4, 0.5), (8, 0.12, 0.3, 0.5)],
                               t60=5.0, render=1.5, loop=1.0, trem=(9.0, 0.25)), dict(release=0.6), 0),
    # ---- basses
    ('Boing Bass', 32, D('pluck', range=(28, 67), pluck=0.25, pslope=1.3, pfc=(450, 2000), t60=6.0, t60_key=28,
                         w=0.3, render=1.5, loop=1.0, boing=(450, 11.0, 0.08)), dict(release=0.15), 0),
    ('Rubber Band Bass', 33, D('pluck', range=(28, 67), pluck=0.3, pslope=1.5, pfc=(350, 1500), t60=3.0,
                               t60_key=28, w=0.5, render=1.5, loop=1.0, pitch=[(0, 700), (0.05, 0)],
                               boing=(80, 14.0, 0.1), fold=1.4), dict(release=0.15), 0),
    ('Gulp Bass', 34, S(range=(28, 72), step=4, osc='fm', fm=(1.0, 0.2, 4.0), bright=[(0, 1.0), (0.15, 0.12)],
                        amp=[(0, 0), (0.004, 1.0), (0.3, 0.75)], soft_bright=0.5), dict(release=0.1), 0),
    ('Whale Fretless', 35, S(range=(28, 72), step=4, src='saw', slope=1.3, morph=(OO, OH), fc=(600, 2000), loop=2.0,
                             bright=[(0, 0.4)], bright_lfo=(0.5, 0.35), pitch=[(0, -300), (0.25, 0)],
                             vib=(4.0, 14, 0.3, 0.4), amp=[(0, 0), (0.05, 1.0)]), dict(release=0.3), 0),
    ('Laser Slap', 36, D('pluck', range=(28, 67), pluck=0.1, pslope=1.0, pfc=(1200, 6000), t60=4.0, t60_key=28,
                         w=0.6, render=1.5, loop=1.0, pitch=[(0, 2400), (0.03, 0)], hammer=(0.6, 1500, 9000, 0.01)),
     dict(release=0.12), 0),
    ('Wobble Bass', 37, S(range=(28, 72), step=4, src='saw', slope=1.0, fc=(120, 3000), fc_track=0.5, res=10,
                          voices=[(-5, 1.0), (5, 0.8)], bright=[(0, 0.45)], bright_lfo=(4.0, 0.45)),
     dict(release=0.1), -1),
    ('Acid Squelch', 38, S(range=(28, 72), step=4, src='saw', slope=1.0, fc=(90, 4000), fc_track=0.6, res=14,
                           order=3, amp=[(0, 0), (0.003, 1.0), (0.3, 0.85)], bright=[(0, 1.0), (0.25, 0.15)],
                           fold=1.6, soft_bright=0.6), dict(release=0.1), -1),
    ('Crunchy Sub', 39, S(range=(28, 72), step=4, src='odd', even=0.05, fc=(200, 2500), fc_track=0.5,
                          amp=[(0, 0), (0.003, 1.0), (0.2, 0.9)], drive=2.5, crush=(5, 6)), dict(release=0.1), -2),
    # ---- strings
    ('Singing Saw', 40, S(range=(55, 96), step=4, src='saw', slope=3.0, fc=(3000, 5000), amp=[(0, 0), (0.12, 1.0)],
                          pitch=[(0, -250), (0.3, 0)], vib=(6.0, 45, 0.15, 0.25), noise=(-34, 2000, 6000)),
     dict(release=0.3), 0),
    ('Glass Viola', 41, S(range=(48, 91), step=4, src='saw', slope=1.1, formants=[(300, 6, 0.35), (2700, 6, 0.45)],
                          fc=(1700, 5500), amp=[(0, 0), (0.1, 1.0)], bright=[(0, 0.3), (0.15, 0.8)],
                          vib=(5.3, 16, 0.3, 0.35), sparkle=(-14, 5, 6, 14, 0.3, 0.0), ring=(2.0, 0.25)),
     dict(release=0.25), 0),
    ('Tin Can Cello', 42, S(range=(36, 81), step=4, src='saw', slope=1.0, hp=500, formants=[(1500, 14, 0.25)],
                            fc=(2500, 4000), amp=[(0, 0), (0.09, 1.0)], vib=(5.0, 15, 0.3, 0.4), crush=(8, 3),
                            noise=(-26, 1000, 4000)), dict(release=0.28), 0),
    ('Grumble Bow', 43, S(range=(28, 67), step=4, src='saw', slope=1.1, fc=(700, 3000), fold=2.2,
                          trem=(9.0, 0.3), amp=[(0, 0), (0.1, 1.0)], vib=(4.7, 12, 0.35, 0.4)),
     dict(release=0.3), 0),
    ('Hummingbird Tremolo', 44, S(range=(36, 96), src='saw', slope=1.1, fc=(2500, 7000), spread=(4, 10),
                                  trem=(18.0, 0.85), sparkle=(-14, 6, 8, 16, 0.08, 0.5)), dict(release=0.3), -2),
    ('Raindrop Pizzicato', 45, D('pluck', range=(28, 96), pluck=0.2, pslope=1.2, pfc=(1000, 5000), t60=1.5,
                                 t60_key=28, t60_oct=34.0, w=0.5, render=2.0, pitch=[(0, -500), (0.03, 0)],
                                 extra=[(4.1, 0.35, 0.5, 0.5)]), dict(release=0.5), 0),
    ('Star Harp', 46, D('pluck', range=(24, 103), pluck=0.27, pslope=1.6, pfc=(700, 6000), t60=10.0, t60_key=24,
                        t60_oct=18.0, w=0.3, render=1.5, strings=[-1, 0, 1], extra=[(3.98, 0.25, 0.7, 0.3)],
                        trem=(0.5, 0.25)), dict(release=1.2), 0),
    # ---- ensembles
    ('Swarm Strings', 48, S(range=(28, 103), src='saw', slope=1.05, fc=(1800, 6000), fc_track=0.25, spread=(9, 28),
                            amp=[(0, 0), (0.2, 1.0)], vib=(5.2, 12, 0.2, 0.3)), dict(release=0.5, dual=(5, 400)), -3),
    ('Glacier', 49, S(range=(28, 103), src='saw', slope=1.2, fc=(1200, 4500), fc_track=0.25, spread=(5, 14),
                      loop=2.0, amp=[(0, 0), (0.9, 1.0)], bright=[(0, 0.4)], bright_lfo=(0.5, 0.3),
                      sparkle=(-16, 3, 8, 16, 0.6, 0.0)), dict(release=1.5, dual=(6, 420)), -3),
    ('Tape Strings', 50, S(range=(28, 103), src='saw', slope=1.0, fc=(900, 3500), fc_track=0.4, spread=(5, 12),
                           loop=2.0, vib=(0.5, 22, 0.0, 0.01), crush=(10, 2), amp=[(0, 0), (0.3, 1.0)]),
     dict(release=0.8, dual=(5, 450)), -3),
    ('Arp Strings', 51, S(range=(28, 91), src='saw', slope=1.1, fc=(1500, 5000), fc_track=0.3,
                          arp=(8.0, [0, 1200, 702, 1200], 0.5), amp=[(0, 0), (0.05, 1.0)]),
     dict(release=0.4, dual=(4, 380)), -2),
    ('Morph Choir', 52, S(range=(36, 91), src='saw', slope=1.3, morph=(AH, OO), fc=(3000, 5000), spread=(5, 14),
                          loop=2.0, bright=[(0, 0.5)], bright_lfo=(0.5, 0.5), amp=[(0, 0), (0.25, 1.0)],
                          vib=(5.2, 12, 0.3, 0.3), noise=(-28, 300, 5000, AH)), dict(release=0.6, dual=(5, 400)), -3),
    ('Robot Choir', 53, S(range=(36, 91), src='odd', even=0.3, slope=1.0, morph=(EE, AH), fc=(3000, 6000),
                          bright=[(0, 0.0), (0.25, 1.0)], amp=[(0, 0), (0.05, 1.0)], crush=(7, 3)),
     dict(release=0.3), -2),
    ('Ghost Voices', 54, S(range=(36, 91), src='saw', slope=2.0, formants=OO, fc=(2000, 3000), spread=(3, 18), loop=1.0,
                           pitch=[(0, -400), (0.4, 0)], amp=[(0, 0), (0.4, 1.0)], noise=(-4, 200, 4000, OO),
                           vib=(4.0, 20, 0.4, 0.4)), dict(release=1.0, dual=(6, 420)), -2),
    ('Power Chord Stabs', 55, S(range=(36, 84), src='saw', slope=1.0, fc=(1500, 5000), res=4,
                                voices=[(0, 1.0), (702, 0.8), (1200, 0.7)], gate=(6.0, [1, 1, 0.15, 1, 0.15, 0.15])),
     dict(release=0.1), -3),
    # ---- brass
    ('Kazoo Trumpet', 56, S(range=(52, 86), step=4, src='saw', slope=0.8, formants=[(1300, 8, 0.4), (2900, 6, 0.3)],
                            fc=(1200, 5000), buzz=0.5, pitch=[(0, -40), (0.05, 0)], amp=[(0, 0), (0.03, 1.0)],
                            vib=(6.0, 20, 0.2, 0.3)), dict(release=0.12), -1),
    ('Elephant Trombone', 57, S(range=(40, 77), step=4, src='saw', slope=0.8, formants=[(500, 6, 0.6)],
                                fc=(500, 2800), fc_track=0.5, bright=[(0, 0.2), (0.15, 1.0), (0.4, 0.8)],
                                pitch=[(0, -500), (0.18, 0)], fold=1.6, trem=(28.0, 0.25), amp=[(0, 0), (0.05, 1.0)]),
     dict(release=0.2), 0),
    ('Burp Tuba', 58, S(range=(28, 62), step=4, src='saw', slope=0.9, formants=[(230, 6, 0.6)], fc=(200, 1300),
                        fc_track=0.5, boing=(-220, 7.0, 0.08), bright=[(0, 0.4)], bright_lfo=(1.0, 0.3),
                        amp=[(0, 0), (0.05, 1.0)]), dict(release=0.2), 0),
    ('Wah-Wah Mute', 59, S(range=(52, 86), step=4, src='saw', slope=0.8, hp=700, morph=(OO, AH), fc=(2000, 6000),
                           bright=[(0, 0.5)], bright_lfo=(2.5, 0.5), amp=[(0, 0), (0.03, 1.0)]),
     dict(release=0.15), -1),
    ('Alien Horn', 60, S(range=(41, 77), step=4, src='saw', slope=1.1, formants=[(400, 6, 0.5)], fc=(350, 1600),
                         fc_track=0.5, ring=(1.5, 0.6), vib=(3.0, 25, 0.3, 0.5), amp=[(0, 0), (0.08, 1.0)]),
     dict(release=0.3), 0),
    ('Fanfare Bot', 61, S(range=(36, 86), src='saw', slope=0.8, formants=[(900, 5, 0.7)], fc=(500, 3800),
                          fc_track=0.5, spread=(4, 14), gate=(10.0, [1, 0.25, 1, 0.25, 1, 1, 0.25, 0.25]),
                          crush=(10, 2)), dict(release=0.15, dual=(5, 350)), -2),
    ('Laser Brass', 62, S(range=(28, 96), src='saw', slope=1.0, fc=(250, 5000), fc_track=0.6, res=4,
                          voices=[(-7, 1.0), (6, 1.0)], pitch=[(0, 1200), (0.06, 0)],
                          bright=[(0, 0.0), (0.07, 1.0), (0.45, 0.62)], soft_bright=0.6),
     dict(release=0.3, dual=(4, 300)), -3),
    ('Bubble Brass', 63, S(range=(28, 96), src='pulse', width=0.3, slope=1.1, fc=(250, 3000), fc_track=0.6, res=3,
                           voices=[(-5, 1.0), (5, 1.0)], bright=[(0, 0.6)], bright_lfo=(2.0, 0.25),
                           sparkle=(-12, 8, 2, 6, 0.07, 1.5)), dict(release=0.4, dual=(5, 300)), -3),
    # ---- reeds
    ('Duck Sax', 64, S(range=(52, 88), step=4, src='saw', slope=0.9, morph=(EE, AH), fc=(1200, 5000),
                       bright=[(0, 0.0), (0.12, 1.0), (0.35, 0.6)], pitch=[(0, -150), (0.08, 0)],
                       amp=[(0, 0), (0.03, 1.0)], noise=(-26, 1500, 7000)), dict(release=0.12), 0),
    ('Breath Ghost Sax', 65, S(range=(46, 84), step=4, src='saw', slope=1.2, formants=[(1500, 8, 0.45)],
                               fc=(700, 2500), noise=(-6, 800, 6000, [(1500, 8, 0.45)]), vib=(4.5, 20, 0.35, 0.4),
                               pitch=[(0, -100), (0.1, 0)], amp=[(0, 0), (0.1, 1.0)]), dict(release=0.3), 0),
    ('Growl Tenor', 66, S(range=(40, 78), step=4, src='saw', slope=0.9, formants=[(1100, 8, 0.45)],
                          fc=(800, 4000), fc_track=0.3, trem=(32.0, 0.35), fold=1.8, vib=(4.8, 18, 0.35, 0.4),
                          amp=[(0, 0), (0.04, 1.0)]), dict(release=0.13), -1),
    ('Bit Bari', 67, S(range=(36, 72), step=4, src='odd', even=0.3, slope=1.0, formants=[(500, 6, 0.5)],
                       fc=(600, 2500), crush=(6, 5), amp=[(0, 0), (0.03, 1.0)]), dict(release=0.1), -2),
    ('Snake Charmer', 68, S(range=(58, 91), step=4, src='saw', slope=0.85, hp=450,
                            formants=[(1150, 12, 0.3), (2900, 8, 0.3)], fc=(2500, 6000),
                            vib=(7.0, 40, 0.1, 0.2), amp=[(0, 0), (0.03, 1.0)]), dict(release=0.12), -1),
    ('Bagpipe Drones', 69, S(range=(55, 91), step=4, src='saw', slope=0.9, formants=[(1300, 8, 0.4)],
                             fc=(2500, 5000), voices=[(0, 1.0), (-1200, 0.5), (-2400, 0.45)], buzz=0.5,
                             amp=[(0, 0), (0.06, 1.0)]), dict(release=0.2), -2),
    ('Frog Bassoon', 70, S(range=(34, 75), step=4, src='saw', slope=0.95, hp=120,
                           formants=[(470, 12, 0.35), (1150, 6, 0.35)], fc=(1000, 3500), fold=1.5,
                           gate=(6.0, [1, 0.3]), amp=[(0, 0), (0.04, 1.0)]), dict(release=0.14), 0),
    ('Bubble Clarinet', 71, S(range=(50, 91), step=4, src='odd', even=0.06, slope=1.0, fc=(1200, 4000),
                              fc_track=0.4, order=3, sparkle=(-16, 9, 2, 5, 0.05, 1.8), amp=[(0, 0), (0.04, 1.0)]),
     dict(release=0.12), 0),
    # ---- pipes
    ('Bird Warble', 72, S(range=(74, 108), step=4, src='saw', slope=2.6, fc=(3000, 8000), vib=(12.0, 70, 0.05, 0.1),
                          noise=(-22, 3000, 10000), amp=[(0, 0), (0.03, 1.0)]), dict(release=0.1), -3),
    ('Wind Flute', 73, S(range=(60, 96), step=4, src='saw', slope=2.4, hmul={2: 1.8}, fc=(1800, 5000), loop=2.0,
                         noise=(-8, 600, 8000), bright=[(0, 0.6)], bright_lfo=(0.5, 0.35), vib=(5.0, 14, 0.25, 0.35),
                         amp=[(0, 0), (0.15, 1.0)]), dict(release=0.3), -1),
    ('Slide Whistle', 74, S(range=(60, 96), step=4, src='saw', slope=3.2, fc=(2000, 4000),
                            pitch=[(0, -1200), (0.45, 0)], noise=(-24, 1500, 8000), amp=[(0, 0), (0.05, 1.0)]),
     dict(release=0.1), -2),
    ('Bottle Hoot', 75, S(range=(55, 91), step=4, src='saw', slope=3.0, formants=OO, fc=(1200, 3000),
                          noise=(-10, 300, 3000, OO), boing=(-80, 5.0, 0.15), chiff=(2.0, 300, 3000, 0.04),
                          amp=[(0, 0), (0.08, 1.0)]), dict(release=0.2), -1),
    ('Breath Bamboo', 77, S(range=(55, 91), step=4, src='saw', slope=2.6, fc=(1500, 4000),
                            chiff=(4.0, 1000, 8000, 0.06), pitch=[(0, -150), (0.3, 0)], vib=(5.0, 30, 0.5, 0.5),
                            noise=(-14, 800, 6000), amp=[(0, 0), (0.12, 1.0)]), dict(release=0.25), -1),
    ('Space Ocarina', 79, S(range=(60, 91), step=4, src='saw', slope=3.5, hmul={2: 0.5}, fc=(1500, 3000),
                            sparkle=(-14, 4, 2, 8, 0.5, 0.0), vib=(5.0, 8, 0.4, 0.4), amp=[(0, 0), (0.04, 1.0)]),
     dict(release=0.6), -2),
    # ---- synth leads
    ('Chip Arp', 80, S(src='odd', even=0.02, slope=1.0, fc=(3000, 9000),
                       arp=(16.0, [0, 1200, 1902, 2400], 0.0), crush=(6, 2)), dict(release=0.08), -4),
    ('Supersaw Sparkle', 81, S(src='saw', slope=1.0, fc=(3000, 9000), spread=(7, 22), sparkle=(-14, 10, 4, 12, 0.05, 0.0)),
     dict(release=0.15, dual=(6, 400)), -5),
    ('Theremin', 82, S(range=(48, 96), src='saw', slope=3.2, fc=(2000, 4000), vib=(6.5, 35, 0.2, 0.3),
                       pitch=[(0, -80), (0.15, 0)], amp=[(0, 0), (0.06, 1.0)]), dict(release=0.3), -2),
    ('Bit Crunch Lead', 83, S(src='saw', slope=1.0, fc=(2000, 6000), res=6, crush=(4, 3), vib=(5.5, 8, 0.3, 0.3)),
     dict(release=0.08), -5),
    ('Fold Lead', 84, S(src='saw', slope=1.5, fc=(1500, 4000), fold=3.0, bright=[(0, 0.6)], bright_lfo=(1.0, 0.3)),
     dict(release=0.1), -4),
    ('Talkbox Lead', 85, S(range=(48, 91), src='saw', slope=1.0, morph=(AH, EE), fc=(3000, 6000),
                           bright=[(0, 0.5)], bright_lfo=(2.0, 0.5), voices=[(-4, 1.0), (4, 1.0)]),
     dict(release=0.15), -3),
    ('Ring Bell Lead', 86, S(src='saw', slope=2.0, fc=(3000, 7000), ring=(2.0, 0.8), vib=(5.5, 6, 0.3, 0.3)),
     dict(release=0.3), -3),
    ('Trance Gate Lead', 87, S(src='saw', slope=1.0, fc=(2500, 8000), spread=(3, 12),
                               gate=(8.0, [1, 0, 1, 1, 0, 1, 0, 1])), dict(release=0.08, dual=(5, 350)), -4),
]


def roots_of(spec):
    lo, hi = spec['range']
    roots = list(range(lo, hi + 1, spec['step']))
    if roots[-1] != hi:
        roots.append(hi)
    return roots


def yin_hz(x, fmin=25.0, fmax=4500.0, threshold=0.12):
    """Fundamental (Hz) by YIN (cumulative mean normalized difference, parabolic refinement); None if unclear."""
    W = min(len(x) // 2, int(SR * 0.12))
    x = x[:2 * W].astype(np.float64)
    if W < 512 or np.max(np.abs(x)) < 1e-6:
        return None
    size = 1 << (2 * W).bit_length()
    fx = np.fft.rfft(x, size)
    ac = np.fft.irfft(fx * np.conj(np.fft.rfft(x[:W], size)), size)[:W]
    cs = np.concatenate([[0.0], np.cumsum(x * x)])
    taus = np.arange(W)
    d = cs[W] + (cs[taus + W] - cs[taus]) - 2 * ac
    cmnd = np.ones(W)
    run = np.cumsum(d[1:])
    cmnd[1:] = d[1:] * np.arange(1, W) / np.maximum(run, 1e-12)
    lo, hi = max(2, int(SR / fmax)), min(W - 2, int(SR / fmin))
    below = np.nonzero(cmnd[lo:hi] < threshold)[0]
    if len(below):
        tau = lo + below[0]
        while tau + 1 < hi and cmnd[tau + 1] < cmnd[tau]:
            tau += 1
    else:
        tau = lo + int(np.argmin(cmnd[lo:hi]))
        if cmnd[tau] > 0.4:
            return None
    a, b, c = cmnd[tau - 1], cmnd[tau], cmnd[tau + 1]
    den = a - 2 * b + c
    shift = 0.5 * (a - c) / den if abs(den) > 1e-12 else 0.0
    return SR / (tau + shift)


def pitch_off(key, x, start, cents):
    """Semitones from the key's pitch class (odd sounds may repeat an octave or two below the key), or None.
    The median over several windows, so vibrato and wobble average out."""
    offs = []
    for i in range(7):
        hz = yin_hz(x[start + i * int(SR * 0.05):])
        if hz:
            off = packtools.midi_of_hz(hz) + cents / 100.0 - key
            offs.append(off - 12 * round(off / 12))
    if len(offs) < 4:
        return None
    return float(np.median(offs))


def build_set(writer, name, spec, seed):
    """Renders a sample set; returns ([(root, layer, count, Sample, looped, hold, decay)], roots)."""
    layers = spec.get('layers', (0.5, 1.0))
    roots = roots_of(spec)
    rendered = []
    warnings = []
    for key in roots:
        s = seed * 1000 + key
        if spec['engine'] == 'sustain':
            outs, ls, le, cents = render_sustained(spec, key, layers, s)
            ref = math.sqrt(np.mean(outs[-1][ls:le] ** 2))
            target = SUSTAIN_RMS_DB
            hold = decay = None
            check_at = ls
        else:
            outs, ls, le, cents, t60 = render_decaying(spec, key, layers, s)
            ref = math.sqrt(np.mean(outs[-1][:int(SR * 0.4)] ** 2))
            target = DECAY_RMS_DB
            hold = ls / SR if ls else None
            decay = 1.6 * t60 if ls else None
            check_at = max(int(SR * min(0.15, 0.1 * t60)), int(SR * (bend_end(spec) + 0.02)))
        if spec.get('model') == 'piano' and not spec.get('extra'):
            off = pitch_off(key, outs[-1], check_at, cents)  # stretched partials: tune to the heard pitch
            if off is not None and abs(off) < 0.5:
                cents = max(-99.0, min(99.0, cents - off * 100))
        g = 10 ** (target / 20.0) / (ref + 1e-12)
        g = min(g, 10 ** (-1.0 / 20.0) / (max(float(np.max(np.abs(x))) for x in outs) + 1e-12))  # peaks under -1 dB
        off = pitch_off(key, outs[-1], check_at, cents)
        if off is None:
            warnings.append(f'{name} key {key}: no clear pitch')
        elif abs(off) > 0.15:
            warnings.append(f'{name} key {key}: sounds {off:+.2f} semitones off')
        rendered.append((key, [x * g * (0.8 + 0.2 * v) for x, v in zip(outs, layers)], ls, le, cents, hold, decay))
    out = []
    seconds = 0.0
    for key, xs, ls, le, cents, hold, decay in rendered:
        for li, x in enumerate(xs):
            pcm = packtools.to_pcm16(x.astype(np.float32)[:, None])[0]
            loop = (ls, le) if ls else None
            sample = writer.add_sample(sf2write.Sample(f'{name[:11]}{key}v{li}', SR, key, int(round(cents)), loop), pcm)
            seconds += len(x) / SR
            out.append((key, li, len(xs), sample, bool(loop), hold, decay))
    for w in warnings:
        print('  WARNING', w)
    print(f'  {name}: {len(roots)} notes x {len(layers)} layers, {seconds:.0f} s of audio')
    return out, roots


def add_preset(writer, pname, bank, program, set_samples, roots, opts, level_db):
    ranges = packtools.key_ranges(roots, 0, 127)
    inst = sf2write.Instrument(pname)
    copies = [(0, 0)]
    if opts.get('dual'):
        c, p = opts['dual']
        copies = [(-c, -p), (c, p)]
    # level_db <= 0 (a SoundFont can only attenuate); two copies sum about 3 dB louder
    atten = int(round(-min(0.0, level_db) * 10)) + (30 if opts.get('dual') else 0)
    for key, li, count, sample, looped, hold, decay in set_samples:
        lo, hi = ranges[key]
        vlo, vhi = packtools.velocity_ranges(count)[li]
        for tune, pan in copies:
            z = sf2write.Zone(sample, lo, hi, vlo, vhi, tune=tune, pan=pan, attenuation=atten, loop=looped,
                              release=opts.get('release', 0.3), attack=opts.get('attack', 0.0),
                              filter_fc=opts.get('filter'))
            if hold:
                # The rendered decay is baked in; then the loop rings on while the envelope carries on the decay
                z.hold = hold
                z.decay = decay
                z.sustain_db = 100
                if key >= 89:
                    z.release = min(4.0, decay / 3)
            inst.zones.append(z)
    writer.add_instrument(inst)
    writer.add_preset(sf2write.Preset(pname, bank, program, inst))


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    out = sys.argv[1]
    only = set(sys.argv[2:])
    os.makedirs(out, exist_ok=True)
    writer = sf2write.SoundFontWriter('Synth Orchestra', 'daw/main, CC0 1.0 (public domain)',
                                      'Original, odd instruments synthesized by '
                                      'share/soundpacks/tools/build_synthorchestra.py.')
    programs = [p[1] for p in INSTRUMENTS]
    assert len(programs) == len(set(programs)), 'two instruments on one program'
    count = 0
    for i, (name, program, spec, opts, level) in enumerate(INSTRUMENTS):
        if only and name not in only:
            continue
        assert len(name) <= 20, name
        samples, roots = build_set(writer, name, spec, i + 1)
        add_preset(writer, name, 0, program, samples, roots, opts, level)
        count += 1
    path = os.path.join(out, 'Synth Orchestra.sf2')
    writer.write(path)
    print(f'-> {path}: {os.path.getsize(path) / 1e6:.0f} MB, {count} presets')
    return 0


if __name__ == '__main__':
    sys.exit(main())
