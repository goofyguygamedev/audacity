"""daw/main: builds the "Synth Drum Kits" sound pack: original drum kits made entirely by synthesis
(no recorded samples, so no third-party licence; the pack is CC0 like the generator output).

    python build_synthkits.py <output folder> [kit name ...]

Writes `Synth Drum Kits.sf2` with one General MIDI drum-kit preset (bank 128) per kit. Every kit fills
keys 27..87 of the GM/GS percussion map; kicks, snares, claps, hi-hats, toms, crashes and rides have
three velocity layers (crashes and rides two; soft hits are darker, not just quieter). Hi-hats choke each other, and so do the
open/mute pairs (triangle, cuica, whistle, guiro, surdo). Compress with daw_sf3pack (.ai/scripts/sf3pack.ps1).

Each kit is a set of overrides of BASE (voice parameters) plus a small effect chain (tone, drive,
sample-rate and bit reduction, reverb, gated reverb, echo). Output is the same on every run (seeded).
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
LN1000 = math.log(1000.0)  # -60 dB


# ------------------------------------------------------------------------------------------- primitives

class Ctx:
    """Per-sample state: the kit's parameters and a seeded noise source."""

    def __init__(self, kit, seed):
        self.P = kit
        self.chip = kit['fx'].get('chip', False)
        self.rng = np.random.default_rng(seed)


def N(sec):
    return max(16, int(SR * sec))


def T(n):
    return np.arange(n) / SR


def env(n, t60, start=0.0):
    """Exponential decay reaching -60 dB after t60 seconds (from `start`)."""
    t = T(n) - start
    e = np.exp(-LN1000 * np.maximum(t, 0.0) / max(1e-4, t60))
    return np.where(t < 0, 0.0, e)


def ramp_in(x, sec=0.0008):
    n = min(len(x), max(1, int(SR * sec)))
    x = x.copy()
    x[:n] *= np.linspace(0.0, 1.0, n)
    return x


def phase(freq):
    return 2 * np.pi * np.cumsum(freq) / SR


_LFSR = {}


def lfsr(short):
    """NES-style 15-bit noise register: long (32767 steps) or short "metallic" (93 steps) mode."""
    if short not in _LFSR:
        reg, out = 1, []
        tap = 6 if short else 1
        for _ in range(93 if short else 32767):
            bit = (reg ^ (reg >> tap)) & 1
            reg = (reg >> 1) | (bit << 14)
            out.append(1.0 if reg & 1 else -1.0)
        _LFSR[short] = np.array(out)
    return _LFSR[short]


def noise(c, n, clock=None, short=False):
    if c.chip:
        tab = lfsr(short)
        clock = clock or 22000.0
        idx = (np.arange(n) * clock / SR).astype(np.int64) % len(tab)
        return tab[idx] * 0.7
    return c.rng.standard_normal(n) * 0.5


def osc(c, ph):
    """Tonal body: a sine, or in chip mode a 4-bit stepped triangle."""
    if c.chip:
        tri = 2.0 / np.pi * np.arcsin(np.sin(ph))
        return np.round(tri * 7.5) / 7.5
    return np.sin(ph)


def square(ph):
    return np.sign(np.sin(ph))


METAL_RATIOS = (1.0, 1.304, 1.466, 1.787, 1.932, 2.536)


def metal(c, n, base, ratios=METAL_RATIOS):
    """Inharmonic stack of square waves: the classic analog way to make cymbals and bells."""
    t = T(n)
    x = np.zeros(n)
    for r in ratios:
        x += np.sign(np.sin(2 * np.pi * base * r * t + c.rng.uniform(0, 6.28)))
    return x / len(ratios)


def biquad(x, kind, f, q=0.707):
    """RBJ biquad (lowpass, highpass, bandpass with 0 dB peak); causal, so attacks stay sharp."""
    f = min(max(f, 10.0), SR * 0.45)
    w0 = 2 * math.pi * f / SR
    cw, sw = math.cos(w0), math.sin(w0)
    alpha = sw / (2 * q)
    if kind == 'lp':
        b0, b1, b2 = (1 - cw) / 2, 1 - cw, (1 - cw) / 2
    elif kind == 'hp':
        b0, b1, b2 = (1 + cw) / 2, -(1 + cw), (1 + cw) / 2
    else:
        b0, b1, b2 = alpha, 0.0, -alpha
    a0, a1, a2 = 1 + alpha, -2 * cw, 1 - alpha
    b0, b1, b2, a1, a2 = b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0
    out = [0.0] * len(x)
    x1 = x2 = y1 = y2 = 0.0
    for i, xi in enumerate(x.tolist()):
        y = b0 * xi + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, xi, y1, y
        out[i] = y
    return np.array(out)


def lp(x, f, q=0.707):
    return biquad(x, 'lp', f, q)


def hp(x, f, q=0.707):
    return biquad(x, 'hp', f, q)


def bp(x, f, q=1.0):
    return biquad(x, 'bp', f, q)


def fftconv(x, ir):
    """Linear convolution by FFT (the plain direct convolution is far too slow for reverb tails)."""
    n = len(x) + len(ir) - 1
    size = 1 << (n - 1).bit_length()
    return np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(ir, size), size)[:n]


def drive(x, amount):
    if amount <= 1.0:
        return x
    return np.tanh(x * amount) / math.tanh(amount)


def fm_bell(c, n, f, ratio, index, t60, idecay=None):
    t = T(n)
    mod = index * env(n, idecay or t60 * 0.5) * np.sin(2 * np.pi * f * ratio * t)
    return osc(c, 2 * np.pi * f * t + mod) * env(n, t60)


def click_train(c, n, times, amps, f, width=0.002):
    x = np.zeros(n)
    burst = noise(c, int(SR * width * 4))
    burst *= env(len(burst), width)
    for t0, a in zip(times, amps):
        i = int(t0 * SR)
        if i >= n:
            break
        m = min(len(burst), n - i)
        x[i:i + m] += burst[:m] * a
    return bp(x, f, 1.5)


# ------------------------------------------------------------------------------------------- voices
# Each takes (ctx, params, v) where v in (0, 1] is the hit strength of the velocity layer.

def kick(c, k, v):
    n = N(k['decay'] * 1.1 + 0.05)
    t = T(n)
    f0 = k['f1'] + (k['f0'] - k['f1']) * (0.75 + 0.25 * v)
    f = k['f1'] + (f0 - k['f1']) * np.exp(-t / k['pdecay'])
    ph = phase(f)
    if k.get('fm'):
        ph = ph + k['fm'] * v * env(n, 0.06) * np.sin(phase(f * k.get('fmr', 1.5)))
    if c.chip:
        body = square(ph) * 0.6 * env(n, k['decay'])
    else:
        body = osc(c, ph) * env(n, k['decay'])
    if k.get('sub'):
        body += k['sub'] * np.sin(phase(np.full(n, k['f1']))) * env(n, k['decay']) * (1 - env(n, 0.03))
    clk = hp(noise(c, n, 30000) * env(n, 0.006), 2500) * k['click'] * v * v * 1.5
    x = body + clk
    x = drive(x, 1 + (k['drive'] - 1) * (0.6 + 0.4 * v))
    return ramp_in(x)


def snare(c, s, v):
    dur = max(s['tdecay'], s['ndecay']) * 1.05 + 0.03
    n = N(dur)
    t = T(n)
    f = s['f'] * (1 + 0.35 * np.exp(-t / 0.012))
    tone = (osc(c, phase(f)) + 0.45 * osc(c, phase(f * 1.62))) * env(n, s['tdecay'])
    nz = noise(c, n, s.get('clock', 18000))
    nz = hp(nz, s['nhp'] * (0.75 + 0.25 * v))
    nz = lp(nz, s['nlp'] * (0.45 + 0.55 * v))
    nz *= env(n, s['ndecay'] * (0.8 + 0.2 * v))
    snap = hp(noise(c, n, 30000) * env(n, 0.012), 3500) * s['snap'] * v
    x = tone * s['tone'] + nz * 2.2 * (1 - s['tone'] * 0.6) + snap
    if s.get('metal'):
        x += s['metal'] * hp(metal(c, n, s.get('metal_base', 560)), 1500) * env(n, s['ndecay'] * 1.4)
    x = drive(x, s['drive'])
    return ramp_in(x)


def clap(c, k, v):
    n = N(k['decay'] + k['gap'] * k['bursts'] + 0.05)
    t = T(n)
    e = np.zeros(n)
    for b in range(k['bursts'] - 1):
        e += env(n, 0.012, b * k['gap'] * (0.9 + 0.2 * c.rng.random()))
    e += env(n, k['decay'] * (0.75 + 0.25 * v), (k['bursts'] - 1) * k['gap'])
    nz = bp(noise(c, n, 16000), k['bp'] * (0.85 + 0.15 * v), k['q']) * e
    nz += hp(noise(c, n), 3000) * e * 0.15 * v
    return ramp_in(drive(nz * 2.5, k.get('drive', 1.0)))


def rim(c, k, v):
    n = N(0.12)
    t = T(n)
    x = osc(c, 2 * np.pi * k['f'] * t) * env(n, k['decay'])
    x += 0.6 * osc(c, 2 * np.pi * k['f'] * 0.37 * t) * env(n, k['decay'] * 0.8)
    x += bp(noise(c, n), k['f'] * 1.2, 2.0) * env(n, 0.02) * 1.5
    return ramp_in(x * (0.8 + 0.2 * v))


def hat(c, h, v, decay):
    n = N(decay * 1.05 + 0.02)
    m = metal(c, n, h['base']) * (1 - h['noise']) + noise(c, n, 40000, short=c.chip and h.get('short', True)) * h['noise'] * 1.6
    x = hp(hp(m, h['hp'] * (0.85 + 0.15 * v)), h['hp'])
    x = lp(x, h['lp'] * (0.6 + 0.4 * v))
    x *= env(n, decay * (0.85 + 0.15 * v))
    return ramp_in(x * 1.8, 0.0003)


def pedal_hat(c, h, v):
    x = hat(c, h, v, h['pedal'])
    x[:int(SR * 0.004)] *= 0.4  # the foot closes it: softer start
    return x


def cymbal(c, y, v, decay, base_mul=1.0, hpf=None, bpf=None, china=False):
    n = N(decay + 0.05)
    m = metal(c, n, y['base'] * base_mul) * 0.7 + noise(c, n) * 0.9
    x = hp(m, (hpf or y['hp']) * (0.8 + 0.2 * v))
    if bpf:
        x = bp(x, bpf, 0.9) * 2.0 + x * 0.3
    x = lp(x, 15000 * (0.55 + 0.45 * v))
    e = env(n, decay) * (1 - 0.6 * env(n, 0.05)) + 0.6 * env(n, 0.05)
    x *= e
    if china:
        x = drive(x * 2.0, 3.0) * 0.5
    return ramp_in(x * 1.4, 0.0005)


def ride(c, y, v, base_mul=1.0):
    n = N(y['ride'] + 0.05)
    m = metal(c, n, y['base'] * 1.6 * base_mul)
    x = bp(m, y['ride_bp'], 1.4) * 1.5 + hp(noise(c, n), 6000) * 0.25
    ping = hp(noise(c, n, 30000) * env(n, 0.01), 5000) * 0.8 * v
    x = x * env(n, y['ride'] * (0.8 + 0.2 * v)) + ping
    return ramp_in(lp(x, 14000 * (0.6 + 0.4 * v)), 0.0003)


def ride_bell(c, y, v):
    n = N(1.6)
    m = metal(c, n, y['base'] * 2.2, (1.0, 1.48, 2.03)) + 0.5 * osc(c, 2 * np.pi * y['base'] * 7.3 * T(n))
    x = bp(m, 3200, 1.2) * env(n, 1.5)
    return ramp_in(x * 1.6)


def tom(c, k, v, f):
    n = N(k['decay'] + 0.05)
    t = T(n)
    fr = f * (1 + (k['sweep'] - 1) * (0.7 + 0.3 * v) * np.exp(-t / k['pdecay']))
    ph = phase(fr)
    if k.get('fm'):
        ph = ph + k['fm'] * v * env(n, 0.08) * np.sin(phase(fr * 1.41))
    x = osc(c, ph) * env(n, k['decay'])
    x += bp(noise(c, n), f * 3, 1.5) * env(n, 0.03) * k['noise'] * 2 * v
    return ramp_in(drive(x, k.get('drive', 1.0)))


def hand_drum(c, f, decay, slap, drop=0.15, rough=0.0):
    n = N(decay + 0.04)
    t = T(n)
    fr = f * (1 + drop * np.exp(-t / 0.02))
    x = osc(c, phase(fr)) * env(n, decay)
    x += bp(noise(c, n), f * 4, 1.2) * env(n, 0.015) * slap * 3
    if rough:
        x *= 1 + rough * noise(c, n)
    return ramp_in(x)


def shaker(c, n_sec, grains, hpf, attack=0.006, decay=0.06):
    n = N(n_sec)
    x = np.zeros(n)
    for i, (t0, a) in enumerate(grains):
        e = env(n, decay, t0) * np.clip((T(n) - t0) / attack, 0, 1)
        x += e * a
    return hp(hp(noise(c, n, 44000), hpf), hpf) * x * 2.0


def jingles(c, n, count, lo, hi, t60):
    x = np.zeros(n)
    t = T(n)
    for _ in range(count):
        f = c.rng.uniform(lo, hi)
        x += np.sin(2 * np.pi * f * t + c.rng.uniform(0, 6.28)) * env(n, t60 * c.rng.uniform(0.6, 1.2))
    return x / count


def tambourine(c, k, v):
    n = N(0.45)
    x = hp(noise(c, n), 7000) * env(n, 0.18) * 0.8 + jingles(c, n, 7, 5200, 9800, 0.35) * 1.4
    x += 0.5 * (hp(noise(c, n), 7000) * env(n, 0.12, 0.06) + jingles(c, n, 5, 5200, 9800, 0.25) * env(n, 0.4, 0.06))
    return ramp_in(x)


def cowbell(c, k, v):
    n = N(k['cowbell'] + 0.05)
    t = T(n)
    f = k.get('cowbell_f', 540)
    x = 0.5 * square(2 * np.pi * f * t) + 0.5 * square(2 * np.pi * f * 1.48 * t)
    x = bp(x, f * 1.6, 1.4) * 2
    e = 0.65 * env(n, k['cowbell']) + 0.35 * env(n, 0.05)
    return ramp_in(x * e)


def whistle(c, dur, f=2300):
    n = N(dur)
    t = T(n)
    fr = f * (1 + 0.03 * np.sin(2 * np.pi * 32 * t))
    x = osc(c, phase(fr)) * (1 + 0.3 * lp(noise(c, n), 800))
    e = np.clip(t / 0.01, 0, 1) * np.clip((dur - t) / 0.03, 0, 1)
    return x * e * 0.8


def guiro(c, dur, period):
    n = N(dur + 0.03)
    times, amps, t0 = [], [], 0.0
    while t0 < dur:
        times.append(t0)
        amps.append(1.0 - 0.5 * t0 / dur)
        t0 += period * (1 + 0.15 * c.rng.standard_normal())
    return click_train(c, n, times, amps, 3200, 0.0025) * 2.5


def cuica(c, f0, f1, dur):
    n = N(dur)
    t = T(n)
    fr = f0 + (f1 - f0) * np.clip(t / (dur * 0.6), 0, 1)
    x = osc(c, phase(fr)) * (1 + 0.25 * np.sin(phase(fr * 0.5)))
    e = np.clip(t / 0.015, 0, 1) * env(n, dur * 1.2)
    e *= np.clip((dur - t) / 0.03, 0, 1)
    return x * e


def triangle(c, dur):
    n = N(dur + 0.03)
    t = T(n)
    x = np.zeros(n)
    for r, a in ((1.0, 1.0), (2.73, 0.6), (5.1, 0.4), (7.6, 0.25)):
        x += a * osc(c, 2 * np.pi * 4100 * r / 2.73 * t + r) * env(n, dur * (1.2 - r * 0.1))
    return ramp_in(x * 0.5, 0.0003)


def vibraslap(c):
    n = N(1.0)
    times, amps, t0 = [], [], 0.0
    while t0 < 0.9:
        times.append(t0)
        amps.append(math.exp(-4 * t0))
        t0 += 0.028
    return click_train(c, n, times, amps, 2600, 0.004) * 4


def bell_tree(c):
    n = N(1.6)
    x = np.zeros(n)
    for i in range(14):
        t0 = i * 0.06
        f = 7000 * (0.88 ** i)
        x += np.sin(2 * np.pi * f * T(n)) * env(n, 0.7, t0) * (T(n) >= t0)
    return x * 0.35


def tone_burst(c, f, dur, sq=False):
    n = N(dur)
    ph = 2 * np.pi * f * T(n)
    x = square(ph) * 0.5 if sq else osc(c, ph)
    return ramp_in(x * env(n, dur), 0.0003)


def scratch(c, up):
    n = N(0.18)
    t = T(n)
    f = (600 + 2000 * t / 0.18) if up else (2600 - 2000 * t / 0.18)
    x = bp(noise(c, n), 1200, 0.8) * (1 + np.sin(phase(f * 0.05)))
    return x * np.sin(np.pi * np.clip(t / 0.18, 0, 1)) * 1.5


# ------------------------------------------------------------------------------------------- kits

BASE = dict(
    kick=dict(f0=180, f1=50, pdecay=0.035, decay=0.45, click=0.5, drive=1.5),
    snare=dict(f=190, tone=0.5, tdecay=0.12, ndecay=0.18, nhp=1500, nlp=9000, snap=0.5, drive=1.2),
    clap=dict(bp=1200, q=1.3, decay=0.22, bursts=4, gap=0.011),
    rim=dict(f=1700, decay=0.045),
    hat=dict(base=330, hp=7000, lp=16000, closed=0.06, pedal=0.1, open=0.55, noise=0.3),
    cym=dict(base=270, crash=1.9, ride=2.6, hp=4000, ride_bp=6500),
    tom=dict(f=(78, 92, 108, 128, 150, 176), sweep=1.6, pdecay=0.06, decay=0.45, noise=0.15),
    perc=dict(tune=1.0, decay=1.0, cowbell=0.35),
    fx=dict(),
)

# (name, program, description, overrides)
KITS = [
    ('Analog Boom', 25, 'Long, deep boom kick, snappy snare and buzzy hats in the style of classic analog drum machines.',
     dict(kick=dict(f0=140, f1=46, pdecay=0.05, decay=1.6, click=0.25, drive=1.3),
          snare=dict(f=235, tone=0.6, tdecay=0.1, ndecay=0.16, nhp=2200, snap=0.6),
          hat=dict(base=400, hp=8000, closed=0.045, open=0.42, noise=0.15),
          tom=dict(sweep=1.25, pdecay=0.08, decay=0.55, noise=0.05),
          perc=dict(cowbell=0.4))),
    ('Analog Punch', 26, 'Short punchy kick, noisy snare and crisp hats: the other classic analog drum machine sound.',
     dict(kick=dict(f0=260, f1=52, pdecay=0.02, decay=0.42, click=0.85, drive=2.5),
          snare=dict(f=200, tone=0.35, ndecay=0.24, nhp=1200, snap=0.8, drive=1.5),
          hat=dict(base=360, hp=9000, noise=0.6, closed=0.05, open=0.5),
          cym=dict(crash=2.3, ride=3.0),
          tom=dict(sweep=1.5, decay=0.4, noise=0.25))),
    ('Electro Kit', 24, 'Zappy toms, tonal snare and tight metallic hats for electro and early hip-hop.',
     dict(kick=dict(f0=200, f1=55, pdecay=0.03, decay=0.6, drive=1.8),
          snare=dict(f=260, tone=0.75, tdecay=0.08, ndecay=0.12, nhp=2500),
          tom=dict(sweep=3.0, pdecay=0.04, decay=0.35, noise=0.0, f=(90, 110, 130, 160, 190, 230)),
          hat=dict(base=420, closed=0.035, open=0.3, noise=0.1))),
    ('Trap Kit', 27, 'Long tuned 808-style bass kick, tight clap-snare and very short, crisp hats for rolls.',
     dict(kick=dict(f0=120, f1=42, pdecay=0.08, decay=2.6, click=0.4, drive=2.2, sub=0.3),
          snare=dict(f=220, tone=0.3, tdecay=0.06, ndecay=0.14, nhp=1800, snap=1.0),
          clap=dict(bp=1400, decay=0.18, gap=0.009),
          hat=dict(base=450, hp=9500, closed=0.028, pedal=0.05, open=0.32, noise=0.4))),
    ('Techno Kit', 28, 'Hard driven kick, rimshot and steely hats with a short room around them.',
     dict(kick=dict(f0=300, f1=50, pdecay=0.025, decay=0.5, click=0.7, drive=4.0),
          snare=dict(f=210, tone=0.3, ndecay=0.15, nhp=2500, drive=2.0),
          rim=dict(f=1900),
          hat=dict(base=480, hp=8500, closed=0.05, open=0.6, noise=0.25),
          cym=dict(ride=3.4, ride_bp=7500),
          fx=dict(verb=(0.45, 0.10)))),
    ('House Kit', 29, 'Round kick, roomy clap and an open hat made for four-on-the-floor grooves.',
     dict(kick=dict(f0=220, f1=55, pdecay=0.03, decay=0.38, click=0.4, drive=2.0),
          clap=dict(bp=1100, decay=0.3, bursts=4, gap=0.012),
          hat=dict(base=380, closed=0.05, open=0.32, noise=0.4),
          fx=dict(verb=(0.7, 0.12)))),
    ('Drum and Bass Kit', 30, 'Tight, clicky kick and a high, cracking snare for fast breakbeats.',
     dict(kick=dict(f0=240, f1=60, pdecay=0.02, decay=0.3, click=1.0, drive=2.0),
          snare=dict(f=300, tone=0.45, tdecay=0.07, ndecay=0.13, nhp=2000, snap=1.2, drive=1.8),
          hat=dict(base=430, hp=9000, closed=0.04, open=0.35, noise=0.5),
          tom=dict(f=(95, 115, 135, 160, 190, 220), decay=0.3),
          fx=dict(verb=(0.35, 0.08)))),
    ('Lo-fi Dusty', 31, 'Soft, worn kit through a dull, crunchy sampler: for lo-fi and chill beats.',
     dict(kick=dict(f0=150, f1=50, pdecay=0.03, decay=0.35, click=0.2, drive=1.3),
          snare=dict(f=180, tone=0.4, ndecay=0.2, nlp=5000, snap=0.2),
          hat=dict(base=300, hp=6000, lp=9000, closed=0.05, open=0.4, noise=0.6),
          cym=dict(crash=1.5, ride=2.0),
          fx=dict(tone=5200, drive=1.6, srate=22050, bits=10, verb=(0.5, 0.10)))),
    ('Chiptune Kit', 32, '8-bit drums from square and noise channels, like an old game console.',
     dict(kick=dict(f0=320, f1=55, pdecay=0.03, decay=0.25, click=0.0, drive=1.0),
          snare=dict(f=220, tone=0.4, tdecay=0.06, ndecay=0.16, nhp=800, nlp=12000, snap=0.0, drive=1.0, clock=9000),
          hat=dict(hp=5000, closed=0.05, open=0.3, noise=1.0, short=True),
          cym=dict(crash=1.2, ride=1.4),
          tom=dict(sweep=2.0, decay=0.3, noise=0.0),
          fx=dict(chip=True, srate=22050, bits=6))),
    ('Gated 80s', 33, 'Huge snare and toms cut off by a gated reverb, the big 80s pop and rock sound.',
     dict(kick=dict(f0=200, f1=55, pdecay=0.03, decay=0.35, click=0.7, drive=1.8),
          snare=dict(f=200, tone=0.5, ndecay=0.25, nhp=1200, snap=0.9),
          tom=dict(sweep=1.7, pdecay=0.07, decay=0.55, noise=0.3),
          fx=dict(gate=(0.32, 0.75), gate_keys=(37, 38, 39, 40, 41, 43, 45, 47, 48, 50)))),
    ('Industrial', 34, 'Distorted, clanging metal hits and a crushed kick in a dark space.',
     dict(kick=dict(f0=180, f1=45, pdecay=0.04, decay=0.6, click=1.0, drive=6.0),
          snare=dict(f=170, tone=0.3, ndecay=0.3, nhp=900, snap=1.0, drive=4.0, metal=0.8, metal_base=520),
          hat=dict(base=620, hp=6000, closed=0.07, open=0.7, noise=0.2),
          cym=dict(base=410, crash=2.4),
          tom=dict(drive=3.0, noise=0.5),
          fx=dict(drive=2.0, verb=(1.1, 0.16)))),
    ('Minimal Clicks', 35, 'Tiny clicks, blips and short pops for minimal techno and glitchy grooves.',
     dict(kick=dict(f0=400, f1=70, pdecay=0.012, decay=0.15, click=0.6, drive=1.5),
          snare=dict(f=420, tone=0.7, tdecay=0.04, ndecay=0.05, nhp=4000, snap=0.6),
          clap=dict(decay=0.07, bursts=3, gap=0.006, bp=2000),
          hat=dict(base=520, hp=10000, closed=0.03, pedal=0.045, open=0.14, noise=0.2),
          cym=dict(crash=0.7, ride=0.9),
          tom=dict(sweep=1.3, decay=0.12, f=(160, 190, 220, 260, 300, 350)),
          perc=dict(decay=0.5, cowbell=0.12),
          fx=dict(levels={42: 6, 44: 9, 46: 4}))),
    ('Dub Kit', 36, 'Deep round kick and rimshots with a long tape echo on the snare, rim and percussion.',
     dict(kick=dict(f0=130, f1=48, pdecay=0.04, decay=0.7, click=0.2, drive=1.2),
          snare=dict(f=230, tone=0.6, ndecay=0.15, nhp=1800),
          rim=dict(f=1500, decay=0.06),
          fx=dict(tone=8000, echo=(0.375, 0.45, 0.4), echo_keys=(37, 38, 39, 40, 54, 56, 75, 76, 77)))),
    ('Glitch Kit', 37, 'Bit-crushed, ring-modulated hits that sound broken on purpose.',
     dict(kick=dict(f0=280, f1=50, pdecay=0.02, decay=0.3, drive=3.0, fm=6.0, fmr=2.3),
          snare=dict(f=330, tone=0.6, ndecay=0.1, metal=0.5, metal_base=900),
          hat=dict(base=700, closed=0.03, open=0.25, noise=0.5),
          tom=dict(fm=4.0, decay=0.25, sweep=2.2),
          fx=dict(srate=16000, bits=7, drive=1.5))),
    ('Soft Ambient', 38, 'Gentle, felt-soft drums with a wide airy reverb: for ambient, film and quiet songs.',
     dict(kick=dict(f0=110, f1=48, pdecay=0.05, decay=0.5, click=0.0, drive=1.0),
          snare=dict(f=180, tone=0.25, ndecay=0.35, nhp=600, nlp=4000, snap=0.0, drive=1.0),
          clap=dict(bp=900, decay=0.3),
          hat=dict(base=300, hp=6000, lp=9000, closed=0.08, open=0.8, noise=0.7),
          cym=dict(crash=2.8, ride=3.2, ride_bp=5000),
          tom=dict(sweep=1.15, decay=0.6, noise=0.0),
          fx=dict(tone=9000, verb=(1.8, 0.28)))),
    ('Distorted Boom', 39, 'Overdriven bass kick and fuzzy snare for hyperpop, phonk and loud trap.',
     dict(kick=dict(f0=130, f1=44, pdecay=0.06, decay=2.0, click=0.6, drive=8.0, sub=0.2),
          snare=dict(f=240, tone=0.4, ndecay=0.18, snap=1.0, drive=5.0),
          clap=dict(drive=3.0, decay=0.2),
          hat=dict(base=460, closed=0.03, open=0.3, noise=0.5),
          cowbell=None,
          fx=dict(bits=12, drive=1.4))),
    ('Retro Rhythm Box', 42, 'Gentle tones and soft noise like an old home-organ rhythm box: for bossa, lounge and lo-fi.',
     dict(kick=dict(f0=95, f1=62, pdecay=0.02, decay=0.25, click=0.0, drive=1.0),
          snare=dict(f=320, tone=0.3, tdecay=0.05, ndecay=0.12, nhp=2500, nlp=7000, snap=0.0, drive=1.0),
          clap=dict(decay=0.12, bp=1500),
          hat=dict(hp=7500, lp=11000, closed=0.04, open=0.25, noise=1.0),
          cym=dict(crash=1.2, ride=1.2),
          tom=dict(sweep=1.05, decay=0.3, noise=0.0),
          perc=dict(decay=0.7),
          fx=dict(tone=7000))),
    ('FM Kit', 43, 'Glassy, metallic drums made by frequency modulation, like 80s digital synths.',
     dict(kick=dict(f0=210, f1=52, pdecay=0.03, decay=0.45, drive=1.4, fm=3.0, fmr=1.41),
          snare=dict(f=250, tone=0.7, tdecay=0.1, ndecay=0.12),
          tom=dict(fm=3.5, sweep=1.4, decay=0.4, noise=0.0),
          hat=dict(base=510, closed=0.04, open=0.4, noise=0.1),
          perc=dict(cowbell=0.5))),
    ('Big Room Kit', 44, 'Massive kick and clap with a long hall tail, for festival EDM drops.',
     dict(kick=dict(f0=250, f1=50, pdecay=0.03, decay=0.65, click=0.9, drive=3.0, sub=0.25),
          clap=dict(bp=1150, decay=0.35, bursts=5, gap=0.01),
          snare=dict(f=210, ndecay=0.3, snap=1.0),
          hat=dict(base=400, closed=0.05, open=0.5),
          fx=dict(verb=(1.4, 0.16)))),
]


def merge(base, over):
    out = {}
    for k, v in base.items():
        out[k] = dict(v)
        if isinstance(over.get(k), dict):
            out[k].update(over[k])
    return out


LAYERED = {35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 50}
LAYERED2 = {49, 51, 57}  # long cymbals: two layers keep the pack small
CHOKE = {42: 1, 44: 1, 46: 1, 80: 2, 81: 2, 78: 3, 79: 3, 71: 4, 72: 4, 73: 5, 74: 5, 86: 6, 87: 6}
# level (dB) and pan (-500..500) per key
LEVEL = {35: -1, 36: 0, 37: -7, 38: -2, 39: -3, 40: -2, 42: -10, 44: -12, 46: -9, 49: -7, 51: -11, 52: -8, 53: -10,
         55: -9, 57: -7, 59: -11, 54: -9, 56: -9}
PAN = {42: 150, 44: 150, 46: 150, 41: -250, 43: -180, 45: -100, 47: -20, 48: 60, 50: 140, 49: -200, 57: 220,
       51: 250, 53: 250, 59: 250, 52: -300, 55: -150, 54: 200, 56: 120, 60: 180, 61: 120, 62: -150, 63: -150,
       64: -200, 65: 250, 66: 200, 67: 300, 68: 300, 69: -250, 70: 250, 75: 200, 76: -200, 77: -200, 80: 300,
       81: 300, 82: 200, 83: -250, 84: 250, 85: 150}


def voice(c, key, v):
    P = c.P
    k, s, h, y, tm, pc = P['kick'], P['snare'], P['hat'], P['cym'], P['tom'], P['perc']
    tune, dec = pc['tune'], pc['decay']
    toms = {41: 0, 43: 1, 45: 2, 47: 3, 48: 4, 50: 5}
    if key == 36:
        return kick(c, k, v)
    if key == 35:
        return kick(c, dict(k, f1=k['f1'] * 0.9, decay=k['decay'] * 1.1, click=k['click'] * 0.6), v)
    if key == 38:
        return snare(c, s, v)
    if key == 40:
        return snare(c, dict(s, f=s['f'] * 1.15, ndecay=s['ndecay'] * 0.8, snap=s['snap'] + 0.4, nhp=s['nhp'] * 1.3), v)
    if key == 37:
        return rim(c, P['rim'], v)
    if key == 39:
        return clap(c, P['clap'], v)
    if key == 42:
        return hat(c, h, v, h['closed'])
    if key == 44:
        return pedal_hat(c, h, v)
    if key == 46:
        return hat(c, h, v, h['open'])
    if key in toms:
        return tom(c, tm, v, tm['f'][toms[key]])
    if key == 49:
        return cymbal(c, y, v, y['crash'])
    if key == 57:
        return cymbal(c, y, v, y['crash'] * 1.2, base_mul=1.12, hpf=y['hp'] * 0.8)
    if key == 52:
        return cymbal(c, y, v, y['crash'] * 0.9, base_mul=0.85, bpf=2600, china=True)
    if key == 55:
        return cymbal(c, y, v, y['crash'] * 0.4, base_mul=1.3, hpf=y['hp'] * 1.3)
    if key == 51:
        return ride(c, y, v)
    if key == 59:
        return ride(c, y, v, base_mul=0.92)
    if key == 53:
        return ride_bell(c, y, v)
    if key == 54:
        return tambourine(c, pc, v)
    if key == 56:
        return cowbell(c, pc, v)
    if key == 58:
        return vibraslap(c)
    if key in (60, 61):
        return hand_drum(c, (460 if key == 60 else 330) * tune, 0.13 * dec, 0.5)
    if key == 62:
        return hand_drum(c, 360 * tune, 0.05 * dec, 1.0)
    if key == 63:
        return hand_drum(c, 340 * tune, 0.25 * dec, 0.4, 0.08)
    if key == 64:
        return hand_drum(c, 245 * tune, 0.3 * dec, 0.4, 0.08)
    if key in (65, 66):
        f = (620 if key == 65 else 430) * tune
        n = N(0.45 * dec)
        x = hand_drum(c, f, 0.35 * dec, 0.6)[:n]
        x = np.pad(x, (0, n - len(x)))
        return x + 0.4 * bp(metal(c, n, f * 1.5), 3000, 1.0) * env(n, 0.2 * dec)
    if key in (67, 68):
        return fm_bell(c, N(0.6 * dec), (950 if key == 67 else 700) * tune, 1.41, 3.0, 0.5 * dec, 0.08)
    if key == 69:
        return shaker(c, 0.2, [(0.0, 1.0), (0.03, 0.5)], 5000, 0.01, 0.07 * dec)
    if key == 70:
        return shaker(c, 0.12, [(0.0, 1.0)], 6000, 0.003, 0.05 * dec)
    if key in (71, 72):
        return whistle(c, 0.12 if key == 71 else 0.45, 2300 * tune)
    if key in (73, 74):
        return guiro(c, 0.12 if key == 73 else 0.38, 0.011 if key == 73 else 0.016)
    if key == 75:
        return tone_burst(c, 2500 * tune, 0.08 * dec)
    if key in (76, 77):
        f = (1250 if key == 76 else 850) * tune
        n = N(0.1)
        return ramp_in(bp(noise(c, n), f, 8.0) * env(n, 0.07 * dec) * 4 + osc(c, 2 * np.pi * f * T(n)) * env(n, 0.05 * dec))
    if key in (78, 79):
        return cuica(c, 520, 900, 0.14) if key == 78 else cuica(c, 750, 340, 0.32)
    if key in (80, 81):
        return triangle(c, 0.15 if key == 80 else 2.4 * dec)
    if key == 27:
        n = N(0.06)
        return osc(c, phase(3000 - 2000 * T(n) / 0.06)) * env(n, 0.06)
    if key == 28:
        n = N(0.06)
        return bp(noise(c, n), 2000, 1.5) * (env(n, 0.02) + env(n, 0.02, 0.012)) * 3
    if key in (29, 30):
        return scratch(c, key == 29)
    if key == 31:
        n = N(0.05)
        return ramp_in(osc(c, 2 * np.pi * 2600 * T(n)) * env(n, 0.03) + bp(noise(c, n), 3500, 2) * env(n, 0.01) * 2)
    if key == 32:
        return tone_burst(c, 1000, 0.02, sq=True)
    if key == 33:
        return tone_burst(c, 3000, 0.03)
    if key == 34:
        return fm_bell(c, N(0.6), 2200, 3.5, 2.0, 0.5)
    if key == 82:
        return shaker(c, 0.2, [(0.0, 0.6), (0.05, 1.0)], 5000, 0.02, 0.06 * dec)
    if key == 83:
        n = N(0.7)
        return ramp_in(jingles(c, n, 8, 3500, 8000, 0.5) * 1.5 + hp(noise(c, n), 6000) * env(n, 0.1) * 0.4)
    if key == 84:
        return bell_tree(c)
    if key == 85:
        n = N(0.08)
        return bp(noise(c, n), 2600, 3) * (env(n, 0.015) + 0.7 * env(n, 0.015, 0.025)) * 4
    if key in (86, 87):
        return hand_drum(c, 72 * tune, 0.15 if key == 86 else 0.8, 0.3, 0.1)
    raise KeyError(key)


def kit_fx(c, key, x):
    fx = c.P['fx']
    if fx.get('echo') and key in fx.get('echo_keys', ()):
        dt, fb, mix = fx['echo']
        d = int(dt * SR)
        taps = 6
        out = np.zeros(len(x) + d * taps)
        out[:len(x)] = x
        for i in range(1, taps + 1):
            seg = lp(x, 3500 / i) * (fb ** i) * mix
            out[d * i:d * i + len(x)] += seg
        x = out
    if fx.get('gate') and key in fx.get('gate_keys', ()):
        length, mix = fx['gate']
        n = N(length)
        ir = noise(c, n) * np.clip((length - T(n)) / 0.02, 0, 1) * 0.05
        wet = fftconv(hp(x, 300), ir)
        x = np.pad(x, (0, len(wet) - len(x))) + wet * mix * 1.2  # about as loud as the kick at full mix
    if fx.get('verb'):
        t60, mix = fx['verb']
        n = N(t60)
        ir = lp(noise(c, n), 7000) * env(n, t60) * 0.03
        ir[:int(SR * 0.012)] = 0.0  # pre-delay
        wet = fftconv(x, ir)
        x = np.pad(x, (0, len(wet) - len(x))) + wet * mix * 4
    if fx.get('tone'):
        x = lp(x, fx['tone'])
    if fx.get('drive'):
        x = drive(x, fx['drive'])
    if fx.get('srate'):
        step = SR / fx['srate']
        idx = (np.floor(np.arange(len(x)) / step) * step).astype(np.int64)
        x = x[np.minimum(idx, len(x) - 1)]
    return x


def finish(x, bits=None, max_seconds=5.0):
    """Trims the tail at -54 dB of the peak (at most 5 s) and fades the last 10 ms."""
    peak = float(np.max(np.abs(x))) or 1.0
    idx = np.nonzero(np.abs(x) > peak * 2e-3)[0]
    end = min(len(x), (idx[-1] if len(idx) else len(x)) + int(SR * 0.01), int(SR * max_seconds))
    x = x[:max(end, 64)].copy()
    m = min(len(x), int(SR * 0.01))
    x[-m:] *= np.linspace(1.0, 0.0, m)
    if len(x) > SR:
        x[-int(SR * 0.3):] *= np.linspace(1.0, 0.0, int(SR * 0.3)) ** 2  # a capped tail fades out smoothly
    if bits:
        q = 2 ** (bits - 1)
        x = np.round(x / peak * q) / q * peak
    return x


def build_kit(writer, index, name, program, over, layers=3):
    P = merge(BASE, over)
    rendered = []
    for key in range(27, 88):
        vs = [0.5, 0.78, 1.0][-layers:] if key in LAYERED else [0.65, 1.0] if key in LAYERED2 else [1.0]
        for li, v in enumerate(vs):
            c = Ctx(P, seed=index * 1000 + key * 10 + li)
            x = voice(c, key, v)
            level = LEVEL.get(key, -6) + P['fx'].get('levels', {}).get(key, 0)  # per-kit trims (dB)
            x = kit_fx(c, key, x) * (10 ** (level / 20.0)) * (0.82 + 0.18 * v)
            rendered.append((key, li, len(vs), finish(x, P['fx'].get('bits'))))
    peak = max(float(np.max(np.abs(x))) for *_, x in rendered)
    scale = 10 ** (-1.5 / 20.0) / peak
    inst = sf2write.Instrument(name)
    seconds = 0.0
    for key, li, count, x in rendered:
        lo, hi = packtools.velocity_ranges(count)[li]
        pcm = packtools.to_pcm16((x * scale).astype(np.float32)[:, None])[0]
        sample = writer.add_sample(sf2write.Sample(f'{name[:12]}{key}v{li}', SR, key), pcm)
        length = len(x) / SR
        seconds += length
        # long release: note-offs don't cut the hit short (GM drum kits ring out); chokes still cut
        inst.zones.append(sf2write.Zone(sample, key, key, lo, hi, root=key, pan=PAN.get(key, 0),
                                        release=min(8.0, length + 0.2), exclusive=CHOKE.get(key, 0)))
    writer.add_instrument(inst)
    writer.add_preset(sf2write.Preset(name, 128, program, inst))
    print(f'{name} (128:{program}): {len(rendered)} samples, {seconds:.0f} s of audio')


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    out = sys.argv[1]
    only = set(sys.argv[2:])
    os.makedirs(out, exist_ok=True)
    writer = sf2write.SoundFontWriter('Synth Drum Kits', 'daw/main, CC0 1.0 (public domain)',
                                      'Original drum kits synthesized by share/soundpacks/tools/build_synthkits.py.')
    programs = set()
    for i, (name, program, _desc, over) in enumerate(KITS):
        assert program not in programs, name
        programs.add(program)
        if only and name not in only:
            continue
        build_kit(writer, i, name, program, over)
    path = os.path.join(out, 'Synth Drum Kits.sf2')
    writer.write(path)
    print(f'-> {path}: {os.path.getsize(path) / 1e6:.0f} MB')
    return 0


if __name__ == '__main__':
    sys.exit(main())
