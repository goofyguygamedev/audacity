#!/usr/bin/env python3
"""
Audacity: A Digital Audio Editor

daw/main: the helpers of the built-in MIDI pattern library generator (generate.py): the note
builders (drums, comp, bassline, mel, arp…), tags and the file and index writers.

Layout: <Genre>/<Kind>/NN-name.mid. The genre is the first sub-folder and becomes a submenu
of a MIDI track's pattern picker; the kind (Drums, Bass, Chords, Melodies, Arpeggios) is the
second. Drum patterns switch the track to a drum kit when inserted.

Melodic patterns are in C major / A minor: the app transposes them to the project key when
they are inserted. Drum patterns use General MIDI drum note numbers. Every file is 120 BPM;
the app keeps the beats and plays them at the project tempo.
"""
import json
import math
import os
import re
import shutil
import struct
import sys
from fractions import Fraction

TPQ = 480
HERE = os.path.dirname(os.path.abspath(__file__))
KINDS = ("Drums", "Bass", "Chords", "Pads", "Drones", "Melodies", "Arpeggios")
SIMILAR = 0.85  # two patterns of one genre and kind may share at most this much of their notes

# ---------------------------------------------------------------- General MIDI drum notes
KICK, RIM, SNARE, CLAP, FLOOR_TOM_LO, HAT, FLOOR_TOM, PEDAL_HAT = 36, 37, 38, 39, 41, 42, 43, 44
LOW_TOM, OPEN_HAT, MID_TOM, CRASH, HIGH_TOM, RIDE, CHINA, RIDE_BELL = 45, 46, 47, 49, 50, 51, 52, 53
TAMBOURINE, COWBELL = 54, 56
BONGO_HI, BONGO_LO, CONGA_MUTE, CONGA_HI, CONGA_LO = 60, 61, 62, 63, 64
TIMBALE_HI, TIMBALE_LO, MARACAS, GUIRO_SHORT, GUIRO_LONG, CLAVES = 65, 66, 70, 73, 74, 75

# ---------------------------------------------------------------- file writing
_counters = {}
_written = []
_fingerprints = {}
_groups = {}        # (genre, kind) -> [(slug, set of (tick, relative pitch))]
_registry = []      # hand-written patterns and how they were built (variations.py derives from them)
_last_call = [None]  # the builder call (name, arguments) behind the notes the next write() gets
skipped = {"duplicate": 0, "similar": 0}


def _vlq(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(out))


# ---------------------------------------------------------------- tags (library.json)
# The same rules are in src/miditrack/patterntags.h (inferPatternTags), which tags user files.
KIND_ROLES = {"Drums": "drums", "Bass": "bass", "Chords": "keys", "Pads": "pad", "Drones": "pad", "Melodies": "lead",
              "Arpeggios": "arp"}
ELECTRONIC_GENRES = {"Drum & Bass", "House & EDM", "Techno", "Synthwave & 80s", "Video Game & Chiptune", "Hip-Hop & Trap",
                     "Chill & Downtempo"}
ACOUSTIC_GENRES = {"Classical", "Folk & Celtic", "Jazz", "Blues", "Country", "Gospel", "Latin", "Bossa Nova",
                   "Singer-Songwriter", "Lullaby & Music Box"}
_prog_hint = [None]  # the first chord of the last progression a helper parsed (minor = dark)


def infer_tags(notes, beats_per_bar=4, is_drums=False):
    """-> (bars, [tags]) from the notes alone: (start_beats, length_beats, pitch, velocity)"""
    end = max(float(s) + float(l) for s, l, _, _ in notes)
    bars = max(1, math.ceil(end / beats_per_bar - 1e-6))
    span = bars * beats_per_bar
    onsets = {}
    for s, _, p, _ in notes:
        onsets.setdefault(round(float(s) * TPQ), []).append(p)
    density = len(onsets) / span
    velocity = sum(v for _, _, _, v in notes) / len(notes)
    tags = []
    if density <= 1.0:
        tags.append("sparse")
    elif density >= 3.0:
        tags.append("busy")
    intensity = velocity + 4.0 * min(density, 4.0)
    if intensity < 88:
        tags.append("relaxed")
    elif intensity >= 108:
        tags.append("intense")
    if is_drums:
        tags.append("rhythmic")
        return bars, tags
    mean_length = sum(float(l) for _, l, _, _ in notes) / len(notes)
    if mean_length >= 1.0:
        tags.append("sustained")
    elif mean_length < 0.5:
        tags.append("rhythmic")
    chords = sum(1 for ps in onsets.values() if len(ps) >= 2)
    tags.append("ensemble" if chords * 2 >= len(onsets) else "single")
    # Minor or major: the lowest note of the first bar is taken as the tonic, then its minor third
    # against its major third (weighted by length) decides
    weights = [0.0] * 12
    for _, l, p, _ in notes:
        weights[p % 12] += float(l)
    tonic = min((p for s, _, p, _ in notes if float(s) < beats_per_bar), default=None)
    if tonic is None:
        return bars, tags
    minor, major = weights[(tonic + 3) % 12], weights[(tonic + 4) % 12]
    if minor != major:
        tags.append("dark" if minor > major else "cheerful")
    return bars, tags


_index = []


def _untangle(notes):
    """A note that is still sounding when the same pitch starts again ends there (MIDI can't
    hold one pitch twice); a second note at the very same start is dropped"""
    keep = {}
    by_pitch = {}
    for i, n in sorted(enumerate(notes), key=lambda e: (e[1][2], float(e[1][0]), -e[1][3])):
        by_pitch.setdefault(n[2], []).append((i, n))
    for ns in by_pitch.values():
        for k, (i, (start, length, p, vel)) in enumerate(ns):
            if k and abs(float(ns[k - 1][1][0]) - float(start)) < 1e-9:
                continue
            if k + 1 < len(ns) and float(start) + float(length) > float(ns[k + 1][1][0]) + 1e-9:
                length = float(ns[k + 1][1][0]) - float(start)
            keep[i] = (start, length, p, vel)
    return [keep[i] for i in sorted(keep)]  # in the given order, so files stay the same


def similarity(a, b):
    return len(a & b) / len(a | b)


def write(genre, kind, slug, notes, drums=False, beats_per_bar=4, role=None, tags=(), sound=None, source="generated",
          auto=False, register=False, report=False):
    """notes: (start_beats, length_beats, pitch, velocity). role/tags add to or replace what
    infer_tags finds (a tag "-x" removes x); sound = (bank, program) for previews.
    Hand-written patterns must not repeat another's notes (an error otherwise); `auto` ones
    (mellow.py, variations, imports) are skipped when they repeat or share SIMILAR of the notes of
    a pattern of the same genre and kind.
    register: give variations.py an auto pattern's builder call too; report: print when skipped.
    @return the file name, or None if skipped"""
    call, _last_call[0] = _last_call[0], None
    assert kind in KINDS, kind
    assert notes, slug
    notes = _untangle(notes)
    channel = 9 if drums else 0
    events = []
    for start, length, pitch, vel in notes:
        start = float(start)
        length = max(0.05, float(length))
        assert start >= 0 and 0 <= pitch <= 127, (slug, start, pitch)
        vel = max(1, min(127, int(vel)))
        events.append((round(start * TPQ), 1, bytes([0x90 | channel, pitch, vel])))
        events.append((round((start + length) * TPQ), 0, bytes([0x80 | channel, pitch, 0])))
    events.sort(key=lambda e: (e[0], e[1]))

    # Every pattern must be distinct: no two may have the same notes (onsets and pitches), not
    # even transposed or with other velocities and lengths.
    low = min(n[2] for n in notes)
    fingerprint = (drums, tuple(sorted((round(float(n[0]) * TPQ), n[2] - (0 if drums else low)) for n in notes)))
    if fingerprint in _fingerprints:
        if auto:
            if report:
                print("skipped %s/%s/%s: same notes as %s" % (genre, kind, slug, _fingerprints[fingerprint]))
            skipped["duplicate"] += 1
            _prog_hint[0] = None
            return None
        raise AssertionError("%s/%s/%s duplicates %s" % (genre, kind, slug, _fingerprints[fingerprint]))
    noteset = set(fingerprint[1])
    group = _groups.setdefault((genre, kind), [])
    for other, otherset in group:
        score = similarity(noteset, otherset)
        if score >= SIMILAR and auto:
            # (hand-written ones were chosen by ear: `--similar` lists them)
            if report:
                print("skipped %s/%s/%s: %.0f%% like %s" % (genre, kind, slug, 100 * score, other))
            skipped["similar"] += 1
            _prog_hint[0] = None
            return None
    group.append((slug, noteset))
    _fingerprints[fingerprint] = "%s/%s/%s" % (genre, kind, slug)

    data = b"\x00\xFF\x51\x03" + (500000).to_bytes(3, "big")             # 120 BPM
    data += b"\x00\xFF\x58\x04" + bytes([beats_per_bar, 2, 0x18, 0x08])  # n/4
    now = 0
    for tick, _, msg in events:
        data += _vlq(tick - now) + msg
        now = tick
    data += b"\x00\xFF\x2F\x00"

    folder = os.path.join(HERE, genre, kind)
    os.makedirs(folder, exist_ok=True)
    number = _counters.get(folder, 0) + 1
    _counters[folder] = number
    path = os.path.join(folder, "%02d-%s.mid" % (number, slug))
    with open(path, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, TPQ))
        f.write(b"MTrk" + struct.pack(">I", len(data)) + data)
    _written.append((genre, kind, slug, fingerprint))

    # Tags come from the notes as written (ticks, clamped velocities), so the app finds the same
    written = []
    for start, length, pitch, vel in notes:
        on, off = round(float(start) * TPQ), round((float(start) + max(0.05, float(length))) * TPQ)
        written.append((on / TPQ, (off - on) / TPQ, pitch, max(1, min(127, int(vel)))))
    bars, found = infer_tags(written, beats_per_bar, drums)
    hint, _prog_hint[0] = _prog_hint[0], None
    if hint and not drums:
        # Generated from a progression: its first chord decides (Am F C G is dark, C G Am F cheerful)
        found = [t for t in found if t not in ("dark", "cheerful")]
        _, quality, _ = parse_chord(hint)
        found.append("dark" if quality.startswith(("m", "dim")) and not quality.startswith("maj") else "cheerful")
    if genre in ELECTRONIC_GENRES:
        found.append("electronic")
    elif genre in ACOUSTIC_GENRES:
        found.append("acoustic")
    for tag in tags:
        if tag.startswith("-"):
            found = [t for t in found if t != tag[1:]]
        elif tag not in found:
            found.append(tag)
    entry = {"file": "%s/%s/%s" % (genre, kind, os.path.basename(path)), "role": role or KIND_ROLES.get(kind, "keys"),
             "bars": bars, "beatsPerBar": beats_per_bar, "tags": found, "source": source}
    if sound:
        entry["sound"] = list(sound)
    _index.append(entry)
    if (register or not auto) and call:
        _registry.append({"genre": genre, "kind": kind, "slug": slug, "call": call, "beats_per_bar": beats_per_bar,
                          "drums": drums, "sound": sound, "role": role})
    return os.path.basename(path)


def _clean(s):
    return s.replace(" ", "").replace("|", "")


def swing(notes, amount=1.0, unit=0.5):
    """Delay notes on every second `unit` by amount * unit / 3 (1.0 = full triplet feel)"""
    shift = amount * unit / 3
    out = []
    for start, length, pitch, vel in notes:
        pos = start / unit
        if abs(pos - round(pos)) < 1e-6 and round(pos) % 2 == 1:
            out.append((start + shift, max(0.05, length - shift), pitch, vel))
        else:
            out.append((start, length, pitch, vel))
    return out


# ---------------------------------------------------------------- drums
DRUM_VEL = {"X": 124, "x": 108, "o": 84, "g": 48}


def drums(parts, steps=16, beats=4, bars=None, swing_amt=0.0, swing_unit=0.5, length=None):
    """parts: {drum note: grid}. A grid has `steps` characters per bar (spaces and | ignored):
    X accent, x hit, o softer, g ghost, . rest. Grids shorter than the pattern repeat."""
    _last_call[0] = ("drums", dict(parts=dict(parts), steps=steps, beats=beats, bars=bars, swing_amt=swing_amt,
                                   swing_unit=swing_unit, length=length))
    _prog_hint[0] = None
    grids = {note: _clean(g) for note, g in parts.items()}
    if length is None:
        length = min(0.2, 0.8 * beats / steps)
    longest = max(len(g) for g in grids.values())
    if bars is None:
        bars = longest // steps
    total = bars * steps
    notes = []
    for note, grid in grids.items():
        assert len(grid) % steps == 0 and total % len(grid) == 0, (note, grid)
        for i in range(total):
            ch = grid[i % len(grid)]
            if ch == ".":
                continue
            notes.append((i * beats / steps, length, note, DRUM_VEL[ch]))
    if swing_amt:
        notes = swing(notes, swing_amt, swing_unit)
    return notes


# ---------------------------------------------------------------- chords
PITCH_CLASS = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
QUALITIES = {
    "": [0, 4, 7], "m": [0, 3, 7], "5": [0, 7, 12], "aug": [0, 4, 8], "dim": [0, 3, 6],
    "sus2": [0, 2, 7], "sus4": [0, 5, 7], "add9": [0, 4, 7, 14], "6": [0, 4, 7, 9], "m6": [0, 3, 7, 9],
    "7": [0, 4, 7, 10], "maj7": [0, 4, 7, 11], "m7": [0, 3, 7, 10], "m7b5": [0, 3, 6, 10], "dim7": [0, 3, 6, 9],
    "7sus4": [0, 5, 7, 10], "9": [0, 4, 7, 10, 14], "maj9": [0, 4, 7, 11, 14], "m9": [0, 3, 7, 10, 14],
    "m11": [0, 3, 7, 10, 14, 17], "13": [0, 4, 10, 14, 21],
    "madd9": [0, 3, 7, 14], "69": [0, 4, 7, 9, 14], "7b9": [0, 4, 7, 10, 13], "7#9": [0, 4, 7, 10, 15],
}


def _pc(name):
    pc = PITCH_CLASS[name[0]]
    if name[1:] == "#":
        pc += 1
    elif name[1:] == "b":
        pc -= 1
    return pc % 12


def parse_chord(symbol):
    m = re.fullmatch(r"([A-G][#b]?)([^/]*)(?:/([A-G][#b]?))?", symbol)
    assert m and m.group(2) in QUALITIES, symbol
    root = _pc(m.group(1))
    bass = _pc(m.group(3)) if m.group(3) else root
    return root, m.group(2), bass


def parse_prog(prog, beats=4):
    """"Am F C:2 G:2" -> [("Am", 4), ("F", 4), ("C", 2), ("G", 2)]"""
    out = []
    _prog_hint[0] = prog.split()[0].split(":")[0]
    for token in prog.split():
        if ":" in token:
            symbol, b = token.split(":")
            out.append((symbol, float(Fraction(b))))
        else:
            out.append((token, beats))
    return out


def voicing(symbol, prev=None, center=62, low=48, high=81):
    """A close voicing of the chord, near the previous one (smooth voice leading)"""
    root, quality, _ = parse_chord(symbol)
    pcs = [(root + iv) % 12 for iv in QUALITIES[quality]]
    candidates = []
    for inv in range(len(pcs)):
        order = pcs[inv:] + pcs[:inv]
        for base in range(low, low + 24):
            if base % 12 != order[0]:
                continue
            v = [base]
            for pc in order[1:]:
                p = v[-1] + 1
                while p % 12 != pc:
                    p += 1
                v.append(p)
            if v[-1] <= high:
                candidates.append(v)

    def score(v):
        mean = sum(v) / len(v)
        if prev:
            pm = sum(prev) / len(prev)
            return abs(mean - pm) + 0.35 * abs(mean - center) + 0.1 * (v[-1] - v[0])
        return abs(mean - center) + 0.1 * (v[-1] - v[0])

    return min(candidates, key=score)


HOLD = "x" + "-" * 63


def _hits(rhythm, n):
    """Yield (step, length_steps, char) for a rhythm cycled over n steps"""
    seq = (rhythm * (n // len(rhythm) + 1))[:n]
    i = 0
    while i < n:
        ch = seq[i]
        if ch in ".-":
            i += 1
            continue
        j = i + 1
        while j < n and seq[j] == "-":
            j += 1
        yield i, j - i, ch
        i = j


def comp(prog, rhythm=HOLD, beats=4, vel=80, center=62, steps_per_beat=4, swing_amt=0.0, swing_unit=0.5):
    """Block chords. rhythm: per chord, on a 16th grid: X accent, x hit, o soft, - hold, . rest.
    A list of rhythms alternates between chords."""
    _last_call[0] = ("comp", dict(prog=prog, rhythm=rhythm, beats=beats, vel=vel, center=center,
                                  steps_per_beat=steps_per_beat, swing_amt=swing_amt, swing_unit=swing_unit))
    rhythms = [_clean(r) for r in (rhythm if isinstance(rhythm, list) else [rhythm])]
    notes, t, prev = [], 0.0, None
    step = 1 / steps_per_beat
    for ci, (symbol, b) in enumerate(parse_prog(prog, beats)):
        v = voicing(symbol, prev, center)
        prev = v
        for i, ln, ch in _hits(rhythms[ci % len(rhythms)], int(round(b * steps_per_beat))):
            accent = {"X": 14, "x": 0, "o": -18}[ch]
            for p in v:
                notes.append((t + i * step, ln * step * 0.95, p, vel + accent))
        t += b
    return swing(notes, swing_amt, swing_unit) if swing_amt else notes


# ---------------------------------------------------------------- bass
BHOLD = "R" + "-" * 63


def _in_range(pc, low):
    return low + (pc - low) % 12


def bassline(prog, pattern, beats=4, vel=100, low=33, steps_per_beat=4, swing_amt=0.0, swing_unit=0.5):
    """pattern (16th grid, cycled per chord): R root (or slash bass), O octave, 3 5 7 6 2 4 chord
    degrees, L fifth below, b half step below, N/H half step below/above the next chord's root,
    g/G ghost root/octave, - hold, . rest. A list of patterns alternates between chords."""
    _last_call[0] = ("bassline", dict(prog=prog, pattern=pattern, beats=beats, vel=vel, low=low,
                                      steps_per_beat=steps_per_beat, swing_amt=swing_amt, swing_unit=swing_unit))
    patterns = [_clean(p) for p in (pattern if isinstance(pattern, list) else [pattern])]
    chords = parse_prog(prog, beats)
    notes, t = [], 0.0
    step = 1 / steps_per_beat
    for ci, (symbol, b) in enumerate(chords):
        root, quality, bass = parse_chord(symbol)
        r = _in_range(root, low)
        rb = _in_range(bass, low)
        nroot, _, nbass = parse_chord(chords[(ci + 1) % len(chords)][0])
        nxt = _in_range(nbass, low)
        minor = quality.startswith("m") and not quality.startswith("maj")
        dim = "dim" in quality or "b5" in quality
        third = 3 if (minor or dim or quality == "5") else 5 if "sus4" in quality else 2 if "sus2" in quality else 4
        fifth = 6 if dim else 8 if quality == "aug" else 7
        seventh = 11 if "maj" in quality else 9 if quality == "dim7" else 10
        tone = {"R": rb, "O": rb + 12, "3": r + third, "5": r + fifth, "7": r + seventh, "6": r + 9,
                "2": r + 2, "4": r + 5, "L": r + fifth - 12, "b": rb - 1, "N": nxt - 1, "H": nxt + 1,
                "g": rb, "G": rb + 12}
        for i, ln, ch in _hits(patterns[ci % len(patterns)], int(round(b * steps_per_beat))):
            ghost = ch in "gG"
            notes.append((t + i * step, (0.3 if ghost else ln * 0.92) * step, tone[ch], vel - (40 if ghost else 0)))
        t += b
    return swing(notes, swing_amt, swing_unit) if swing_amt else notes


def walking(prog, vel=92, low=33):
    """Quarter-note walking bass with chromatic approach notes into the next chord"""
    return bassline(prog, ["R---3---5---N---", "R---5---6---H---", "R---3---5---N---", "R---7---5---N---"],
                    vel=vel, low=low)


# ---------------------------------------------------------------- melodies and arpeggios
def note(name):
    m = re.fullmatch(r"([A-G][#b]?)(-?\d)", name)
    assert m, name
    return 12 * (int(m.group(2)) + 1) + _pc(m.group(1)) + (12 if m.group(1) == "B#" else 0)


def mel(text, vel=92, gate=0.92, swing_amt=0.0, swing_unit=0.5, bar=4):
    """"E5:1 D5:.5 r:.5 | ..." (lengths in beats, fractions allowed). Every bar between | marks
    must be `bar` beats long, and the whole melody a whole number of bars."""
    _last_call[0] = ("mel", dict(text=text, vel=vel, gate=gate, swing_amt=swing_amt, swing_unit=swing_unit, bar=bar))
    _prog_hint[0] = None
    t, bar_start, out = Fraction(0), Fraction(0), []
    for token in text.split():
        if token == "|":
            assert t - bar_start == bar, ("bar of %s beats" % float(t - bar_start), text[:60])
            bar_start = t
            continue
        pitch, length = token.split(":")
        length = Fraction(length)
        if pitch != "r":
            out.append((float(t), float(length) * gate, note(pitch), vel))
        t += length
    assert (t - bar_start == bar) if bar_start else (t % bar == 0), ("length %s beats" % float(t), text[:60])
    return swing(out, swing_amt, swing_unit) if swing_amt else out


def eighths(text, length="1/3"):
    """Gives every note in `text` without a length the same length (jig triplets by default)"""
    return " ".join(t if t == "|" or ":" in t else t + ":" + length for t in text.split())


def arp(prog, order, step=0.25, beats=4, vel=82, center=62, gate=0.9, swing_amt=0.0, swing_unit=0.5):
    """order: indices into the chord tones over three octaves (None = rest)"""
    _last_call[0] = ("arp", dict(prog=prog, order=list(order), step=step, beats=beats, vel=vel, center=center,
                                 gate=gate, swing_amt=swing_amt, swing_unit=swing_unit))
    notes, t, prev = [], 0.0, None
    for symbol, b in parse_prog(prog, beats):
        v = voicing(symbol, prev, center)
        prev = v
        tones = v + [p + 12 for p in v] + [p + 24 for p in v]
        n = int(round(b / step))
        for k in range(n):
            idx = order[k % len(order)]
            if idx is None:
                continue
            accent = 10 if abs((k * step) % 1) < 1e-6 else 0
            notes.append((t + k * step, step * gate, tones[idx], vel + accent))
        t += b
    return swing(notes, swing_amt, swing_unit) if swing_amt else notes



def start():
    """Start from a clean tree: every generated folder is written again"""
    for entry in os.listdir(HERE):
        if os.path.isdir(os.path.join(HERE, entry)) and not entry.startswith((".", "__")):
            shutil.rmtree(os.path.join(HERE, entry))


def finish():
    """Writes library.json and prints a summary"""
    per_genre = {}
    for genre, kind, _, _ in _written:
        per_genre[genre] = per_genre.get(genre, 0) + 1
    for genre in sorted(per_genre):
        print("%-28s %4d" % (genre, per_genre[genre]))
    print("%d patterns written to %s" % (len(_written), HERE))
    print("skipped: %d repeating another pattern, %d too close to one (%.0f%% of the notes)"
          % (skipped["duplicate"], skipped["similar"], 100 * SIMILAR))
    per_kind = {}
    for _, kind, _, _ in _written:
        per_kind[kind] = per_kind.get(kind, 0) + 1
    print("kinds: " + ", ".join("%s %d" % (k, per_kind.get(k, 0)) for k in KINDS))

    with open(os.path.join(HERE, "library.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"version": 1, "patterns": sorted(_index, key=lambda e: e["file"])}, f, ensure_ascii=False, indent=0)
        f.write("\n")
    tag_counts = {}
    for e in _index:
        for t in e["tags"]:
            tag_counts[t] = tag_counts.get(t, 0) + 1
    print("tags: " + ", ".join("%s %d" % (t, n) for t, n in sorted(tag_counts.items())))

    if "--similar" in sys.argv:
        # Pairs of the same kind that share most of their notes (a hint for near-duplicates)
        sets = [(g, k, n, set(fp[1])) for g, k, n, fp in _written]
        for i, (g1, k1, n1, a) in enumerate(sets):
            for g2, k2, n2, b in sets[i + 1:]:
                if k1 == k2:
                    score = len(a & b) / len(a | b)
                    if score >= 0.6:
                        print("%.2f  %s/%s  ~  %s/%s  (%s)" % (score, g1, n1, g2, n2, k1))

