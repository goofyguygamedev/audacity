"""
Audacity: A Digital Audio Editor

daw/main: the mellow and sustained part of the built-in pattern library (called by generate.py):
eight new genres (Chill & Downtempo, Neo-Soul, Bossa Nova, Dream Pop, New Age & Meditation,
Cinematic Underscore, Lullaby & Music Box, Singer-Songwriter) and mellow additions to six
existing ones. Held and blooming pads, drones, soft keys, held and slow bass lines, ringing
arpeggios, long-note melodies and soft drums.

Everything here is original and generated from a progression bank and style lists; patterns that
come out too close to another of the same genre and kind are skipped (write(auto=True)).
Melodic patterns are in C major / A minor like the rest of the library.
"""
import random
import zlib

from patternlib import (
    BHOLD, CHINA, CLAP, CLAVES, CONGA_HI, CONGA_LO, CONGA_MUTE, COWBELL, CRASH, FLOOR_TOM, FLOOR_TOM_LO, HAT,
    HIGH_TOM, HOLD, KICK, LOW_TOM, MARACAS, MID_TOM, OPEN_HAT, PEDAL_HAT, QUALITIES, RIDE, RIDE_BELL, RIM, SNARE,
    TAMBOURINE, _hits, _prog_hint, arp, bassline, drums, parse_chord, parse_prog, swing, voicing, write,
)

SCALE = {0, 2, 4, 5, 7, 9, 11}  # C major / A minor

# ---------------------------------------------------------------- General MIDI sounds for previews
PIANO, EPIANO, EPIANO2, CELESTA, GLOCK, MUSIC_BOX, VIBES, MARIMBA = 0, 4, 5, 8, 9, 10, 11, 12
ORGAN, NYLON, STEEL, CLEAN_GTR = 19, 24, 25, 27
AC_BASS, FINGER_BASS, FRETLESS, SYNTH_BASS2 = 32, 33, 35, 39
VIOLIN, CELLO, HARP, STRINGS, SLOW_STRINGS, CHOIR, OOHS = 40, 42, 46, 48, 49, 52, 53
HORN, ALTO_SAX, TENOR_SAX, OBOE, CLARINET, FLUTE, RECORDER, PAN_FLUTE, OCARINA = 60, 65, 66, 68, 71, 73, 74, 75, 79
HARMONICA = 22
NEW_AGE_PAD, WARM_PAD, CHOIR_PAD, BOWED_PAD, HALO_PAD, SWEEP_PAD = 88, 89, 91, 92, 94, 95
KIT, ROOM_KIT, KIT_808, JAZZ_KIT, BRUSH_KIT, ORCH_KIT = 0, 8, 25, 32, 40, 48


def gm(program):
    return (0, program)


def kit(program):
    return (128, program)


# ---------------------------------------------------------------- voicings and chord textures
def voice(symbol, prev, center, style):
    """close: smooth close voicing; open: drop-2; spread: low root + close upper voicing;
    shell: root, third and seventh (or fifth); high: close voicing an octave up, top doubled"""
    root, quality, bass = parse_chord(symbol)
    if style == "high":
        v = voicing(symbol, prev, center + 12, low=60, high=96)
        return v + [v[-1] + 12] if v[-1] + 12 <= 100 else v
    v = voicing(symbol, prev, center)
    if style == "close":
        return v
    if style == "open":
        v = sorted(v)
        if len(v) >= 3:
            v[-2] -= 12
        return sorted(v)
    low = 36 + (bass - 36) % 12
    if style == "spread":
        upper = voicing(symbol, prev, center + 4)
        return [low] + [p for p in upper if p > low + 4]
    if style == "shell":
        ivs = QUALITIES[quality]
        third = next((iv for iv in ivs if iv in (2, 3, 4, 5)), 7)
        top = max((iv for iv in ivs if iv <= 11), default=7)
        r = 48 + (root - 48) % 12
        return sorted({r, r + third, r + top})
    raise ValueError(style)


def texture(prog, style="close", rhythm=HOLD, beats=4, vel=64, center=62, stagger=0.0, ramp=0, gate=0.98,
            steps_per_beat=4, swing_amt=0.0, swing_unit=0.5):
    """Chords like comp(), with voicing styles. stagger: each voice enters this many beats after
    the one below it (on a chord's first hit), all ending together; ramp: velocity added per voice."""
    notes, t, prev = [], 0.0, None
    step = 1 / steps_per_beat
    for symbol, b in parse_prog(prog, beats):
        v = voice(symbol, prev, center, style)
        prev = [p for p in v if p >= 48] or v
        for hit, (i, ln, ch) in enumerate(_hits(rhythm, int(round(b * steps_per_beat)))):
            accent = {"X": 12, "x": 0, "o": -12}[ch]
            for k, p in enumerate(v):
                delay = k * stagger if hit == 0 else 0.0
                length = ln * step * gate - delay
                if length > 0.1:
                    notes.append((t + i * step + delay, length, p, vel + accent + k * ramp))
        t += b
    return swing(notes, swing_amt, swing_unit) if swing_amt else notes


def stretch(prog, factor):
    """Every chord lasts `factor` times longer: "Am F" -> "Am:8 F:8" """
    return " ".join("%s:%s" % (s, b * factor) for s, b in parse_prog(prog))


# ---------------------------------------------------------------- melodies
def _chord_pcs(symbol):
    root, quality, _ = parse_chord(symbol)
    return {(root + iv) % 12 for iv in QUALITIES[quality]}


def melody(prog, seed, templates, beats=4, center=72, span=9, vel=76, gate=0.95, repeat=0.6):
    """A melody over a progression: chord tones on each chord's first note and on strong beats,
    mostly steps in between, rhythms from `templates` (lists of beat lengths filling `beats`; a
    negative length is a rest). The second half of the bars tends to repeat the first half's rhythms."""
    rng = random.Random(zlib.crc32(seed.encode("utf-8")))
    _prog_hint[0] = prog.split()[0].split(":")[0]
    chords = parse_prog(prog, beats)
    total = sum(b for _, b in chords)
    bars = int(round(total / beats))
    rhythms = [rng.choice(templates) for _ in range(bars)]
    half = bars // 2
    for i in range(half, bars):
        if rng.random() < repeat:
            rhythms[i] = rhythms[i - half]

    def chord_at(t):
        acc = 0.0
        for symbol, b in chords:
            if t < acc + b - 1e-9:
                return symbol, abs(t - acc) < 1e-9
            acc += b
        return chords[-1][0], False

    lo, hi = center - span, center + span
    notes, prev, repeats = [], None, 0
    t = 0.0
    for bar, rhythm in enumerate(rhythms):
        for length in rhythm:
            if length < 0:
                t += -length
                continue
            symbol, chord_start = chord_at(t)
            tones = _chord_pcs(symbol)
            allowed = SCALE | tones
            strong = chord_start or abs((t % beats) % 2) < 1e-9
            last = abs(t + length - total) < 1e-9
            if last:
                root = parse_chord(chords[-1][0])[0]
                pool = [p for p in range(lo, hi + 1) if p % 12 in (root, (root + 3) % 12, (root + 4) % 12)
                        and p % 12 in tones]
            elif prev is None or strong:
                pool = [p for p in range(lo, hi + 1) if p % 12 in tones]
            else:
                pool = [p for p in range(lo, hi + 1) if p % 12 in allowed and 0 < abs(p - prev) <= 2]
                if rng.random() < 0.25:
                    pool = [p for p in range(lo, hi + 1) if p % 12 in tones and 2 < abs(p - prev) <= 5] or pool
            if not pool:
                pool = [p for p in range(lo, hi + 1) if p % 12 in tones] or [p for p in range(lo, hi + 1)
                                                                            if p % 12 in allowed]
            if prev is not None:
                near = sorted(pool, key=lambda p: (abs(p - prev), p))
                pool = near[:2] if strong or last else near
                if prev > center + 4:
                    pool = [p for p in pool if p <= prev] or pool
                elif prev < center - 4:
                    pool = [p for p in pool if p >= prev] or pool
                if repeats >= 1:
                    pool = [p for p in pool if p != prev] or pool
            else:
                pool = sorted(pool, key=lambda p: abs(p - center))[:4]
            pitch = rng.choice(pool)
            repeats = repeats + 1 if pitch == prev else 0
            accent = 6 if abs(t % beats) < 1e-9 else 0
            notes.append((t, length * gate, pitch, vel + accent + rng.randint(-5, 5)))
            prev = pitch
            t += length
    return notes


MELLOW_4 = [[4], [2, 2], [3, 1], [1, 1, 2], [2, 1, 1], [1.5, 0.5, 2], [-1, 1, 2], [2, -1, 1], [1, 3], [-2, 2],
            [3, -1], [1.5, 1.5, 1]]
FLOWING_4 = [[1, 1, 1, 1], [1.5, 0.5, 1, 1], [0.5, 0.5, 1, 2], [1, 0.5, 0.5, 2], [2, 0.5, 0.5, 1], [1, 1, 2],
             [-0.5, 0.5, 1, 2], [1.5, 0.5, 2]]
WALTZ_3 = [[3], [2, 1], [1, 2], [1, 1, 1], [1.5, 0.5, 1], [-1, 1, 1], [2, -1]]


# ---------------------------------------------------------------- drones
def drone(tonic, minor, bars=8, style="fifth", vel=60):
    """tonic: pitch class (0 = C, 9 = A). Low drones held for `bars` 4/4 bars."""
    _prog_hint[0] = None
    total = bars * 4.0
    root = 36 + tonic % 12 if tonic % 12 <= 7 else 24 + tonic % 12  # C2..G2 or G#1..B1
    third = 3 if minor else 4
    out = []
    if style == "fifth":
        out = [(0, total, root, vel), (0, total, root + 7, vel - 6), (0, total, root + 12, vel - 10)]
    elif style == "open":  # root, fifth, ninth
        out = [(0, total, root, vel), (0, total, root + 7, vel - 4), (0, total, root + 14, vel - 10)]
    elif style == "pulse":  # re-struck every two bars
        for b in range(0, bars, 2):
            out += [(b * 4.0, 7.9, root, vel), (b * 4.0, 7.9, root + 7, vel - 8)]
    elif style == "moving":  # held fifth, a slow line above it
        out = [(0, total, root, vel), (0, total, root + 7, vel - 6)]
        line = [12, 14, 12 + third, 14] if bars >= 4 else [12, 14]
        for i in range(bars // 2):
            out.append((i * 8.0, 7.9, root + 12 + line[i % len(line)] - 12, vel - 8))
    elif style == "swell":  # voices enter one bar apart and hold to the end
        for k, iv in enumerate((0, 7, 12, 12 + third, 19)):
            out.append((k * 4.0 if k * 4 < total else 0, total - (k * 4.0 if k * 4 < total else 0), root + iv,
                        vel - 3 * k))
    elif style == "octaves":
        out = [(0, total, root - 12 if root >= 36 else root, vel), (0, total, root + 12, vel - 6),
               (total / 2, total / 2, root + 19, vel - 12)]
    elif style == "fourth":  # sus4 colour: root, fourth, octave
        out = [(0, total, root, vel), (0, total, root + 5, vel - 6), (0, total, root + 12, vel - 8)]
    elif style == "cluster":  # root, second, fifth
        out = [(0, total, root, vel), (0, total, root + 14, vel - 10), (0, total, root + 19, vel - 12)]
    elif style == "triad":  # a held low triad
        out = [(0, total, root, vel), (0, total, root + 12 + third, vel - 8), (0, total, root + 19, vel - 8)]
    elif style == "breathing":  # re-struck every bar, the top note alternating fifth and octave
        for b in range(bars):
            out += [(b * 4.0, 3.9, root, vel - (b % 2) * 6), (b * 4.0, 3.9, root + (7 if b % 2 == 0 else 12), vel - 10)]
    elif style == "rise":  # voices added every two bars: root, octave, fifth above, then the third
        for k, iv in enumerate((0, 12, 19, 24 + third)):
            start = min(k * 8.0, total - 4.0) if k else 0.0
            out.append((start, total - start, root + iv, vel - 4 * k))
    elif style == "fall":  # starts full, voices drop out from the top
        for k, iv in enumerate((0, 7, 12, 12 + third, 19)):
            out.append((0, max(4.0, total - 2.0 * (4 - k) * (bars / 8)), root + iv, vel - 3 * k))
    else:
        raise ValueError(style)
    return out


DRONE_STYLES = ("fifth", "open", "pulse", "moving", "swell", "octaves", "fourth", "cluster", "triad", "breathing",
                "rise", "fall")


_THIRDLESS = {"fifth", "open", "pulse", "octaves", "fourth", "cluster", "breathing"}
# Every distinct drone shape once: (style, bars, minor); transposed copies would be the same pattern
DRONE_SHAPES = [(style, bars, minor) for bars in (8, 16, 4) for minor in (True, False) for style in DRONE_STYLES
                if minor or style not in _THIRDLESS]
_next_shape = [0]


def drone_family(G, names, sounds):
    """One drone per name, each a shape no other genre has used yet (styles, lengths, minor/major)"""
    items = []
    for name in names:
        style, bars, minor = DRONE_SHAPES[_next_shape[0] % len(DRONE_SHAPES)]
        _next_shape[0] += 1
        items.append((name, A if minor else C, minor, bars, style))
    drone_set(G, items, sounds)


# ---------------------------------------------------------------- the styles
PAD_STYLES = [
    # name, voicing, rhythm, stagger, ramp, stretch, velocity
    ("held-pad", "spread", HOLD, 0.0, 0, 1, 64),
    ("bloom", "open", HOLD, 0.25, 3, 1, 56),
    ("breathing-pad", "close", "x-------o-------", 0.0, 0, 1, 62),
    ("shimmer", "high", HOLD, 0.0, -2, 1, 56),
    ("wide-swell", "spread", HOLD, 0.5, 4, 2, 52),
    ("slow-bloom", "open", HOLD, 1.0, 2, 2, 54),
]
KEY_RHYTHMS = [
    ("half-notes", "x-------x-------"),
    ("soft-pulse", "x-o-x-o-x-o-x-o-"),
    ("one-and-three", "x-------o-------"),
    ("dotted", "x-----x-----x---"),
    ("lazy-comp", "x---..x-----..o-"),
    ("held-and-tap", "x-----------..o-"),
    ("ballad-quarters", "x---o---x---o---"),
    ("late-push", "x-------..x-----"),
]
BASS_RHYTHMS = [
    ("held-roots", BHOLD),
    ("root-fifth", "R-------5-------"),
    ("breathing-roots", "R-----------...."),
    ("dotted-roots", "R-----O-----R---"),
    ("pedal-bass", "R---............"),
    ("ballad-bass", "R-------5---3---"),
    ("slow-walk", "R-------5---N---"),
]
ARP_ORDERS = [
    ("rising-ring", [0, 1, 2, 3, 4, 3, 2, 1], 0.5, 2.5),
    ("open-ring", [0, 2, 4, 2], 0.5, 3.0),
    ("spacious", [0, None, 2, None, 4, None, 2, None], 0.5, 4.0),
    ("cascade", [5, 4, 3, 2, 1, 0, 1, 2], 0.5, 2.0),
    ("music-box", [3, 5, 4, 6, 5, 4], 0.5, 1.5),
    ("rolled", [0, 1, 2, 3, 4, 5, None, None], 0.25, 6.0),
    ("lilting", [0, 2, 1, 3, 2, 4, 3, 2], 0.5, 1.8),
    ("slow-quarters", [0, 1, 2, 4], 1.0, 2.5),
]
WALTZ_KEYS = [("waltz-oom-pah", "x---o---o---"), ("waltz-held", "x-----------"), ("waltz-two-three", "x-------o---")]
WALTZ_BASS = [("waltz-roots", "R-----------"), ("waltz-root-fifth", "R-------5---"), ("waltz-pedal", "R---........")]
WALTZ_ARPS = [("music-box", [0, 1, 2, 3, 2, 1], 0.5, 1.5), ("lullaby-ring", [0, 2, 4, 2, 3, 1], 0.5, 2.5),
              ("cradle", [0, 2, 1, 2, 3, 2], 0.5, 2.0), ("starlight", [4, 3, 5, 4, 3, 2], 0.5, 1.2)]


def _pick(items, i, n):
    """n items of a list, starting at i (wrapping): spreads the styles over the progressions"""
    return [items[(i + k) % len(items)] for k in range(min(n, len(items)))]


def genre_set(G, progs, sounds, pads=3, keys=3, basses=2, arps=2, melodies=2, mel_templates=MELLOW_4, beats=4,
              center=62, mel_center=72, swing_amt=0.0, swing_unit=0.5, voicings=("open", "close", "shell", "spread"),
              key_rhythms=KEY_RHYTHMS, bass_rhythms=BASS_RHYTHMS, arp_orders=ARP_ORDERS, bass_low=33,
              pad_styles=PAD_STYLES, key_vel=66, bass_vel=84, arp_vel=66, mel_vel=76, mel_gate=0.95):
    """Patterns over named progressions (mellow by default; driving.py passes busier styles).
    sounds: dict kind -> list of (bank, program)."""
    bpb = beats
    sw = dict(swing_amt=swing_amt, swing_unit=swing_unit)
    for i, (name, prog) in enumerate(progs):
        snd = lambda kind, k=0: sounds[kind][(i + k) % len(sounds[kind])]  # noqa: E731
        for k, (style, vstyle, rhythm, stagger, ramp, factor, vel) in enumerate(_pick(pad_styles, i, pads)):
            p = stretch(prog, factor) if factor != 1 else prog
            write(G, "Pads", "%s-%s" % (name, style),
                  texture(p, vstyle, rhythm, beats, vel, center + 2, stagger, ramp, **sw), beats_per_bar=bpb,
                  sound=snd("Pads", k), auto=True)
        for k, (style, rhythm) in enumerate(_pick(key_rhythms, i, keys)):
            vstyle = voicings[(i + k) % len(voicings)]
            write(G, "Chords", "%s-%s" % (name, style),
                  texture(prog, vstyle, rhythm, beats, key_vel, center, **sw), beats_per_bar=bpb,
                  sound=snd("Chords", k), auto=True)
        for k, (style, rhythm) in enumerate(_pick(bass_rhythms, i, basses)):
            write(G, "Bass", "%s-%s" % (name, style), bassline(prog, rhythm, beats=beats, vel=bass_vel, low=bass_low, **sw),
                  beats_per_bar=bpb, sound=snd("Bass", k), auto=True)
        for k, (style, order, step, gate) in enumerate(_pick(arp_orders, i, arps)):
            write(G, "Arpeggios", "%s-%s" % (name, style),
                  arp(prog, order, step=step, beats=beats, vel=arp_vel, center=center + 4, gate=gate, **sw),
                  beats_per_bar=bpb, sound=snd("Arpeggios", k), auto=True)
        for k in range(melodies):
            seed = "%s/%s/%d" % (G, name, k)
            write(G, "Melodies", "%s-%s" % (name, ("melody", "song", "air", "theme")[k % 4]),
                  melody(prog, seed, mel_templates, beats=beats, center=mel_center + (k % 2) * 3, vel=mel_vel,
                         gate=mel_gate),
                  beats_per_bar=bpb, sound=snd("Melodies", k), auto=True)


def drum_set(G, grids, sound, beats=4, steps=16):
    for slug, parts, opts in grids:
        kw = dict(steps=steps, beats=beats)
        kw.update(opts)
        write(G, "Drums", slug, drums(parts, **kw), drums=True, beats_per_bar=kw["beats"], sound=sound, auto=True,
              register=True, report=True)


def drone_set(G, items, sounds):
    for i, (slug, tonic, minor, bars, style) in enumerate(items):
        write(G, "Drones", slug, drone(tonic, minor, bars, style), sound=sounds[i % len(sounds)], auto=True,
              report=True)


A, C, D, E, F, G_ = 9, 0, 2, 4, 5, 7


# ================================================================ the genres
def generate():
    # ------------------------------------------------------------ Chill & Downtempo
    G = "Chill & Downtempo"
    genre_set(G, [
        ("rainy-window", "Am9 Fmaj7 Cmaj7 G6"),
        ("late-train", "Dm9 G7sus4 Cmaj9 Am9"),
        ("slow-tide", "Fmaj9 Em7 Dm9 Cmaj7"),
        ("night-drive", "Am7 Dm7 Em7 Am7"),
        ("paper-lanterns", "Cmaj7 Bm7b5 E7 Am9"),
        ("warm-static", "Fmaj7 G6 Em7 Am7"),
        ("rooftop", "Dm7 Am7 Bbmaj7 Fmaj7"),
        ("soft-focus", "Am9:8 Fmaj9:8"),
    ], {"Pads": [gm(WARM_PAD), gm(HALO_PAD), gm(NEW_AGE_PAD)], "Chords": [gm(EPIANO), gm(EPIANO2), gm(VIBES)],
        "Bass": [gm(SYNTH_BASS2), gm(FINGER_BASS)], "Arpeggios": [gm(VIBES), gm(EPIANO2), gm(CELESTA)],
        "Melodies": [gm(FLUTE), gm(PAN_FLUTE), gm(EPIANO)]}, swing_amt=0.4, keys=3)
    drum_set(G, [
        ("trip-hop-crawl", {KICK: "x....... ..x..... | x....x.. ........", SNARE: ".... x... .... x...",
                            HAT: "o.g. o.g. o.go o.g."}, dict(swing_amt=0.5, swing_unit=0.25)),
        ("downtempo-soft", {KICK: "x......x ..x.....", RIM: ".... o... .... o...", HAT: "g.o. g.o. g.o. g.o."}, {}),
        ("dusty-half-time", {KICK: "x....... .....x..", SNARE: ".... .... x... ....", HAT: "o.o. o.o. o.o. o.o."},
         dict(swing_amt=0.4, swing_unit=0.25)),
        ("lazy-shaker", {KICK: "x....... x.......", RIM: ".... o... .... o...", MARACAS: "gogg gogg gogg gogg"}, {}),
        ("chill-ride", {KICK: "x.....x. ........", SNARE: ".... g... .... o...", RIDE: "o... o..g o... o..g"}, {}),
        ("sunset-break", {KICK: "x..x.... ..x..... | x....... .x......", SNARE: ".... o..g .g.. o...",
                          PEDAL_HAT: "..o. ..o. ..o. ..o."}, dict(swing_amt=0.5, swing_unit=0.25)),
        ("soft-four", {KICK: "o... o... o... o...", RIM: ".... g... .... g...", OPEN_HAT: "..g. ..g. ..g. ..g."}, {}),
        ("brushed-boom-bap", {KICK: "x....... ..x.....", SNARE: ".... o... .... o..g", HAT: "g.g. g.g. g.g. g.gg"},
         dict(swing_amt=0.6, swing_unit=0.25)),
    ], kit(KIT_808))
    drone_family(G, ['analog-haze', 'long-exhale', 'slow-pulse', 'tape-hum'], [gm(WARM_PAD), gm(SWEEP_PAD)])

    # ------------------------------------------------------------ Neo-Soul
    G = "Neo-Soul"
    genre_set(G, [
        ("velvet", "Dm9 G13 Cmaj9 Am11"),
        ("sunday-coffee", "Fmaj9 Em7 Am9 Dm9:2 G13:2"),
        ("honey", "Cmaj9 Am9 Dm9 G13"),
        ("slow-burn", "Em7 A7 Dm9 G13"),
        ("candle", "Fmaj9 Fm9 Cmaj9 A7b9"),
        ("after-hours", "Am11 Dm9 G13 Cmaj9"),
        ("soft-glow", "Dm9 Em7 Fmaj9 G13"),
    ], {"Pads": [gm(WARM_PAD), gm(OOHS)], "Chords": [gm(EPIANO), gm(EPIANO2), gm(ORGAN)],
        "Bass": [gm(FINGER_BASS), gm(FRETLESS)], "Arpeggios": [gm(EPIANO), gm(VIBES)],
        "Melodies": [gm(ALTO_SAX), gm(EPIANO), gm(FLUTE)]},
        swing_amt=0.5, swing_unit=0.25, keys=4, voicings=("shell", "open", "close"),
        key_rhythms=KEY_RHYTHMS + [("ghost-comp", "x--.-x--..x-.---"), ("behind-the-beat", ".x------..x-----")],
        bass_rhythms=BASS_RHYTHMS + [("neo-soul-bass", "R--.--R.--5-..O."), ("pocket-bass", "R-----.R--3-.-5-")],
        mel_templates=FLOWING_4 + MELLOW_4)
    drum_set(G, [
        ("laid-back", {KICK: "x.....x. ..x..x..", SNARE: ".... x..g .g.. x...", HAT: "o.go o.go o.go o.go"},
         dict(swing_amt=0.6, swing_unit=0.25)),
        ("dilla-sway", {KICK: "x......x ..x..... | x.....x. ...x....", SNARE: ".... x... .... x..g",
                        HAT: "o.o. o.o. o.o. o.o."}, dict(swing_amt=0.7, swing_unit=0.25)),
        ("soft-pocket", {KICK: "x....... ..x.....", RIM: ".... o... .... o...", HAT: "gog. gog. gog. gogg"},
         dict(swing_amt=0.5, swing_unit=0.25)),
        ("rimshot-soul", {KICK: "x.....x. ........", RIM: ".... x... .... x...", PEDAL_HAT: "..o. ..o. ..o. ..o.",
                          TAMBOURINE: ".... o... .... o..."}, dict(swing_amt=0.5, swing_unit=0.25)),
        ("slow-jam", {KICK: "x....... ..x..x..", SNARE: ".... .... x... ....", HAT: "o.o. o.o. o.o. o.o."},
         dict(swing_amt=0.4, swing_unit=0.25)),
        ("ghost-notes", {KICK: "x.....x. ..x.....", SNARE: ".g.. x.g. .g.g x...", HAT: "o.o. o.o. o.o. o.o."},
         dict(swing_amt=0.6, swing_unit=0.25)),
    ], kit(KIT))

    # ------------------------------------------------------------ Bossa Nova
    G = "Bossa Nova"
    bossa_keys = [("bossa-comp", "x..x..x...x..x.."), ("bossa-answer", "..x..x..x.....x."),
                  ("samba-lite", "x.x..x.x..x..x.."), ("bossa-held", "x-----x---------")]
    genre_set(G, [
        ("seaside", "Cmaj7 Dm7 G7 Cmaj7"),
        ("evening-walk", "Am7 D7 Dm7 G7"),
        ("palm-shade", "Dm9 G13 Cmaj9 A7b9"),
        ("sand-and-salt", "Fmaj7 Fm6 Cmaj7 A7"),
        ("veranda", "Cmaj9 C6 Dm9 G13"),
        ("blue-hour", "Em7 A7 Dm7 G7"),
        ("quiet-harbor", "Am9 Dm9 G7 Cmaj7"),
    ], {"Pads": [gm(STRINGS), gm(WARM_PAD)], "Chords": [gm(NYLON), gm(PIANO), gm(EPIANO)],
        "Bass": [gm(AC_BASS)], "Arpeggios": [gm(NYLON), gm(VIBES)],
        "Melodies": [gm(FLUTE), gm(TENOR_SAX), gm(NYLON)]},
        keys=3, pads=2, voicings=("shell", "open", "close"), key_rhythms=bossa_keys + KEY_RHYTHMS[:2],
        bass_rhythms=[("bossa-bass", "R-----5-R-----5-"), ("two-feel", "R-------5-------"),
                      ("bossa-pickup", "R-----5-R---5-N-")] + BASS_RHYTHMS[:1],
        mel_templates=FLOWING_4 + MELLOW_4)
    drum_set(G, [
        ("bossa-clave", {KICK: "x..x x..x x..x x..x", RIM: "x..x ..x. ..x. .x..", HAT: "o.o. o.o. o.o. o.o."}, {}),
        ("bossa-brushes", {KICK: "x..x x..x x..x x..x", SNARE: "gggg gggg gggg gggg", RIM: "x..x ..x. ..x. .x.."}, {}),
        ("bossa-shaker", {KICK: "x... x... x... x...", MARACAS: "ogog ogog ogog ogog", RIM: "..x. .x.. x... x..."}, {}),
        ("bossa-ride", {KICK: "x..x x..x x..x x..x", RIDE: "o.o. o.o. o.o. o.o.", RIM: "x..x ..x. ..x. .x.."}, {}),
        ("samba-soft", {KICK: "x..x x..x x..x x..x", RIM: ".x.. x..x .x.. x..x", MARACAS: "gggg gggg gggg gggg"}, {}),
        ("quiet-bossa", {KICK: "o... o... o... o...", RIM: "o..o ..o. ..o. .o..", HAT: "g.g. g.g. g.g. g.g."}, {}),
    ], kit(BRUSH_KIT))

    # ------------------------------------------------------------ Dream Pop
    G = "Dream Pop"
    genre_set(G, [
        ("cloud-room", "Cadd9 Am7 Fmaj7 G6"),
        ("slow-motion", "Fmaj7 C/E Dm7 Csus2"),
        ("pale-blue", "Am F C G"),
        ("faded-film", "Em C G Dsus2"),
        ("satellite", "Csus2 G/B Am7 Fmaj7"),
        ("hazy-june", "Fmaj9 Am7 Gsus4 Cadd9"),
        ("glass-lake", "Dm7 Fmaj7 Am7 Gsus2"),
    ], {"Pads": [gm(HALO_PAD), gm(CHOIR_PAD), gm(WARM_PAD)], "Chords": [gm(CLEAN_GTR), gm(EPIANO2), gm(PIANO)],
        "Bass": [gm(FINGER_BASS)], "Arpeggios": [gm(CLEAN_GTR), gm(CELESTA)],
        "Melodies": [gm(OOHS), gm(VIOLIN), gm(FLUTE)]}, pads=4, center=64, mel_center=74)
    drum_set(G, [
        ("floor-tom-pulse", {KICK: "x....... x.......", FLOOR_TOM: "o.o. o.o. o.o. o.o.", SNARE: ".... .... x... ...."}, {}),
        ("half-time-haze", {KICK: "x....... ..x.....", SNARE: ".... .... x... ....", RIDE: "o... o... o... o..."}, {}),
        ("tambourine-sway", {KICK: "x....... x.......", SNARE: ".... x... .... x...", TAMBOURINE: "..o. ..o. ..o. ..o."}, {}),
        ("slow-motorik", {KICK: "x... x... x... x...", SNARE: ".... o... .... o...", HAT: "o.g. o.g. o.g. o.g."}, {}),
        ("ride-wash", {KICK: "x....... ........", RIDE: "o.g. o.g. o.g. o.g.", RIDE_BELL: "x... .... .... ...."}, {}),
        ("shoegaze-crawl", {KICK: "x.....x. ..x.....", SNARE: ".... x... .... x...", OPEN_HAT: "o... o... o... o..."}, {}),
    ], kit(ROOM_KIT))
    drone_family(G, ['reverb-cloud', 'tremolo-sky'], [gm(HALO_PAD), gm(WARM_PAD)])

    # ------------------------------------------------------------ New Age & Meditation
    G = "New Age & Meditation"
    genre_set(G, [
        ("still-water", "Am:8 Fmaj7:8"),
        ("sunrise", "Cmaj7:8 Fmaj7:8"),
        ("open-sky", "Asus2:8 Fmaj9:8"),
        ("forest-floor", "Em7:8 Am9:8"),
        ("lotus", "Fmaj9:8 Cmaj9:8"),
        ("deep-breath", "Dm11:8 Am9:8"),
        ("drifting", "Cadd9:8 G6:8 Am9:8 Fmaj9:8"),
    ], {"Pads": [gm(NEW_AGE_PAD), gm(HALO_PAD), gm(BOWED_PAD), gm(CHOIR_PAD)],
        "Chords": [gm(PIANO), gm(HARP), gm(VIBES)], "Bass": [gm(FRETLESS), gm(AC_BASS)],
        "Arpeggios": [gm(HARP), gm(CELESTA), gm(VIBES)], "Melodies": [gm(PAN_FLUTE), gm(FLUTE), gm(OCARINA)]},
        pads=5, keys=2, basses=1, arps=3, mel_templates=MELLOW_4[:6], center=60)
    drum_set(G, [
        ("heart-drum", {LOW_TOM: "x....... ..o.....", FLOOR_TOM_LO: "........ x......."}, {}),
        ("breath-shaker", {MARACAS: "g.og g.og g.og g.og"}, dict(bars=2)),
        ("singing-bowl-pulse", {RIDE_BELL: "o....... ........ | ........ ........", RIDE: "........ o....... | o....... ........"}, {}),
        ("frame-drum", {LOW_TOM: "x..o ..o. x... ..o.", CONGA_LO: "...g .... ...g ...."}, {}),
        ("soft-claves", {CLAVES: "o....... ..o..... | ....o... ........"}, {}),
        ("rain-stick", {MARACAS: "gggg gggg gggg gggg", TAMBOURINE: "........ ........ | ........ ......g."}, {}),
    ], kit(ORCH_KIT))
    drone_family(G, ["om", "earth-tone", "tide", "dawn", "mountain", "cathedral", "temple-bell", "moss", "ember-glow",
                     "breathing-room", "sunrise-chant", "dusk", "long-night", "horizon", "deep-well", "stillness",
                     "monastery", "cave-echo", "warm-earth", "cloud-bed", "silent-lake", "hearth", "pilgrim",
                     "first-star"],
                 [gm(NEW_AGE_PAD), gm(BOWED_PAD), gm(CHOIR_PAD), gm(SLOW_STRINGS)])

    # ------------------------------------------------------------ Cinematic Underscore
    G = "Cinematic Underscore"
    genre_set(G, [
        ("first-light", "Am F C G"),
        ("long-road", "Dm Bb F C"),
        ("old-letters", "Am Em F C"),
        ("tension-rising", "Am F Dm E"),
        ("homecoming", "Fmaj7 Am Em G"),
        ("winter-field", "Em C G Dsus4"),
        ("the-reveal", "Am:8 F:8 C:8 G:8"),
    ], {"Pads": [gm(SLOW_STRINGS), gm(CHOIR), gm(BOWED_PAD)], "Chords": [gm(PIANO), gm(STRINGS), gm(HARP)],
        "Bass": [gm(CELLO), gm(STRINGS)], "Arpeggios": [gm(CELESTA), gm(HARP), gm(PIANO)],
        "Melodies": [gm(HORN), gm(CELLO), gm(OBOE), gm(VIOLIN)]},
        pads=4, keys=2, center=58, mel_center=67, voicings=("spread", "open", "close"),
        key_rhythms=[("ostinato", "x-x-x-x-x-x-x-x-"), ("heartbeat-chords", "x--x------------")] + KEY_RHYTHMS[:3],
        bass_low=28)
    drum_set(G, [
        ("heartbeat", {KICK: "x..o .... .... .... | x..o .... .... ....", FLOOR_TOM_LO: ".... .... .... .... | .... .... ..g. ...."}, {}),
        ("tom-pulse", {FLOOR_TOM_LO: "o.o. o.o. o.o. o.o. | o.o. o.o. x.x. x.x."}, {}),
        ("ticking-clock", {CLAVES: "o.g. o.g. o.g. o.g."}, {}),
        ("distant-thunder", {FLOOR_TOM_LO: "x... .... .... .... | .... .... ..o. o...", CRASH: "g... .... .... ...."}, {}),
        ("timpani-swell", {FLOOR_TOM: "gggg gggg oooo oooo | xxxx xxxx XXXX X..."}, {}),
        ("march-of-shadows", {SNARE: "o.go o.go o.go o.go", KICK: "x... .... x... ....", FLOOR_TOM_LO: "..o. .... ..o. ...."}, {}),
        ("suspense-pulse", {KICK: "o... o... o... o...", PEDAL_HAT: "..g. ..g. ..g. ..g."}, {}),
    ], kit(ORCH_KIT))
    drone_family(G, ['low-strings', 'dread', 'vast', 'dawn-horizon', 'echoes'], [gm(SLOW_STRINGS), gm(BOWED_PAD), gm(CHOIR)])

    # ------------------------------------------------------------ Lullaby & Music Box (3/4)
    G = "Lullaby & Music Box"
    genre_set(G, [
        ("goodnight", "C:3 F:3 C:3 G:3"),
        ("little-star", "C:3 Am:3 F:3 G:3"),
        ("rocking-chair", "F:3 C:3 G:3 C:3"),
        ("moonbeam", "Am:3 Dm:3 G:3 C:3"),
        ("sleepy-town", "C:3 G:3 Am:3 Em:3 F:3 C:3 F:3 G:3"),
        ("soft-blanket", "C:6 F:6"),
        ("dream-boat", "Am:3 F:3 C:3 E:3"),
    ], {"Pads": [gm(STRINGS), gm(WARM_PAD)], "Chords": [gm(MUSIC_BOX), gm(CELESTA), gm(HARP), gm(PIANO)],
        "Bass": [gm(AC_BASS), gm(CELLO)], "Arpeggios": [gm(MUSIC_BOX), gm(CELESTA), gm(GLOCK), gm(HARP)],
        "Melodies": [gm(MUSIC_BOX), gm(CELESTA), gm(FLUTE), gm(RECORDER)]},
        beats=3, keys=2, pads=2, arps=3, mel_templates=WALTZ_3, mel_center=76, key_rhythms=WALTZ_KEYS,
        bass_rhythms=WALTZ_BASS, arp_orders=WALTZ_ARPS)
    drum_set(G, [
        ("cradle-rock", {KICK: "o... .... ....", CLAVES: ".... g... g..."}, {}),
        ("sleepy-brushes", {SNARE: "g.g. g.g. g.g.", KICK: "o... .... ...."}, {}),
        ("tick-tock", {CLAVES: "o... g... g..."}, dict(bars=2)),
        ("soft-heartbeat", {KICK: "o..g .... ....", MARACAS: ".... g... g..."}, {}),
        ("waltz-brush", {KICK: "o... .... ....", SNARE: ".... g... g...", RIDE: "g... g... g..."}, {}),
    ], kit(BRUSH_KIT), beats=3, steps=12)

    # ------------------------------------------------------------ Singer-Songwriter
    G = "Singer-Songwriter"
    genre_set(G, [
        ("porch-light", "C G Am F"),
        ("highway-home", "G D/F# Em C"),
        ("kitchen-table", "Am F C G"),
        ("first-snow", "F C G Am"),
        ("old-photograph", "C Em F G"),
        ("open-window", "D A Bm G"),
        ("letters", "Am C G F"),
    ], {"Pads": [gm(STRINGS), gm(WARM_PAD)], "Chords": [gm(STEEL), gm(PIANO), gm(NYLON)],
        "Bass": [gm(AC_BASS), gm(FINGER_BASS)], "Arpeggios": [gm(STEEL), gm(NYLON), gm(PIANO)],
        "Melodies": [gm(VIOLIN), gm(HARMONICA), gm(CLEAN_GTR)]},
        pads=2, keys=4, voicings=("close", "open"),
        key_rhythms=[("folk-strum", "x--x--x-x--x-x--"), ("soft-strum", "x---o-o-x---o-o-"),
                     ("piano-ballad", "x-------o---o---")] + KEY_RHYTHMS[:4])
    drum_set(G, [
        ("brush-ballad", {KICK: "o....... ..o.....", SNARE: "gggo gggg gggo gggg"}, {}),
        ("cajon-groove", {KICK: "x....... ..x.....", RIM: ".... o... .... o...", MARACAS: "g.g. g.g. g.g. g.g."}, {}),
        ("cross-stick", {KICK: "x... .... x... ....", RIM: ".... x... .... x...", HAT: "o.o. o.o. o.o. o.o."}, {}),
        ("train-soft", {SNARE: "gggo gggo gggo gggo", KICK: "o... o... o... o..."}, {}),
        ("tom-groove", {KICK: "x....... x.......", FLOOR_TOM: "..o. ..o. ..o. ..o.", TAMBOURINE: ".... o... .... o..."}, {}),
        ("stomp-clap", {KICK: "x... .... x... ....", CLAP: ".... o... .... o..."}, {}),
    ], kit(BRUSH_KIT))

    # ------------------------------------------------------------ mellow additions to existing genres
    more = [
        ("Ambient & Cinematic", [("glacier", "Am9:8 Fmaj9:8"), ("aurora", "Cmaj7 Em7 Fmaj7 Am7"),
                                 ("deep-space", "Dm9:8 Bbmaj7:8")],
         {"Pads": [gm(HALO_PAD), gm(BOWED_PAD)], "Chords": [gm(PIANO)], "Bass": [gm(SLOW_STRINGS)],
          "Arpeggios": [gm(CELESTA)], "Melodies": [gm(SLOW_STRINGS)]}),
        ("Lo-fi", [("study-break", "Dm9 G13 Cmaj9 Am9"), ("cassette", "Fmaj7 Em7 Am9 Gsus4"),
                   ("window-seat", "Am9 Dm9 Fmaj7 E7")],
         {"Pads": [gm(WARM_PAD)], "Chords": [gm(EPIANO)], "Bass": [gm(FINGER_BASS)], "Arpeggios": [gm(VIBES)],
          "Melodies": [gm(EPIANO2)]}),
        ("Jazz", [("ballad-in-c", "Cmaj9 Am9 Dm9 G13"), ("smoky-room", "Bm7b5 E7b9 Am9 Am9"),
                  ("moonlit", "Fmaj9 Fm9 Em7 A7b9")],
         {"Pads": [gm(STRINGS)], "Chords": [gm(PIANO), gm(EPIANO)], "Bass": [gm(AC_BASS)],
          "Arpeggios": [gm(VIBES)], "Melodies": [gm(TENOR_SAX)]}),
        ("R&B", [("slow-dance", "Fmaj9 Em7 Dm9 Cmaj9"), ("late-call", "Am9 Dm9 G13 Cmaj9"),
                 ("silk", "Dm9 Em7 Fmaj9 Em7")],
         {"Pads": [gm(WARM_PAD)], "Chords": [gm(EPIANO2)], "Bass": [gm(FRETLESS)], "Arpeggios": [gm(EPIANO)],
          "Melodies": [gm(OOHS)]}),
        ("Gospel", [("quiet-prayer", "C F/C C G/B"), ("amazing-morning", "F C/E Dm7 G7sus4"),
                    ("grace", "Am7 Dm7 G7 Cmaj7")],
         {"Pads": [gm(CHOIR)], "Chords": [gm(ORGAN), gm(PIANO)], "Bass": [gm(FINGER_BASS)],
          "Arpeggios": [gm(PIANO)], "Melodies": [gm(OOHS)]}),
        ("Classical", [("nocturne", "Am E Am Dm:2 E:2"), ("pastorale", "C F C G"), ("elegy", "Dm Am E Am")],
         {"Pads": [gm(SLOW_STRINGS)], "Chords": [gm(PIANO), gm(STRINGS)], "Bass": [gm(CELLO)],
          "Arpeggios": [gm(HARP), gm(PIANO)], "Melodies": [gm(VIOLIN), gm(OBOE)]}),
    ]
    for genre, progs, sounds in more:
        genre_set(genre, progs, sounds, pads=3, keys=2, basses=1, arps=2, melodies=1)
    drone_family("Ambient & Cinematic", ['frozen-lake', 'ember', 'open-plain'], [gm(BOWED_PAD), gm(HALO_PAD)])
