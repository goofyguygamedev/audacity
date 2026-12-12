"""
Audacity: A Digital Audio Editor

daw/main: recorded drum loops for the built-in pattern library, cut from the Groove MIDI Dataset
(Google LLC, CC BY 4.0, https://magenta.tensorflow.org/datasets/groove; see
LICENSE-groove-midi.txt). Human drummers on a Roland TD-11, played to a click: we cut the beats
into 2-bar loops at the bar lines (and keep fills of up to 2 bars), keep the human timing and
velocities, map the kit's notes to General MIDI, and drop slices that are nearly the same as one
already taken (compared on a 16th-note grid).

The dataset isn't in the repository: download groove-v1.0.0-midionly.zip from the page above and
unzip it into .ai/datasets/groove-download/extracted (or pass --groove <folder with info.csv>).
"""
import csv
import math
import os
import struct

from patternlib import write

PPQ_OUT = 480
# Roland TD-11 notes that aren't the General MIDI drum we want (see the dataset's README)
TD11_TO_GM = {22: 42, 26: 46, 40: 38, 52: 57, 55: 49, 58: 43}
GM_DRUMS = set(range(27, 88))

STYLE_GENRES = [
    # (style prefix, genre); the first match wins
    ("latin/brazilian-bossa", "Bossa Nova"), ("latin", "Latin"), ("afrocuban", "Latin"), ("funk/latin", "Latin"),
    ("afrobeat", "Afrobeats & Amapiano"), ("highlife", "Afrobeats & Amapiano"), ("rock", "Rock"), ("punk", "Rock"),
    ("funk", "Funk & Soul"), ("soul", "Funk & Soul"), ("neworleans", "Jazz"), ("jazz", "Jazz"),
    ("hiphop", "Hip-Hop & Trap"), ("pop", "Pop"), ("dance", "House & EDM"), ("reggae", "Reggae"), ("blues", "Blues"),
    ("country", "Country"), ("gospel", "Gospel"),
]
# Loops kept per recorded beat (rock has 193 takes, so fewer each)
PER_TAKE = {"Rock": 1}
PER_TAKE_DEFAULT = 2
MAX_FILLS_PER_STYLE = 6
NEAR = 0.8  # slices of one genre sharing this much of their 16th-grid notes count as the same


def _vlq(data, i):
    value = 0
    while True:
        byte = data[i]
        i += 1
        value = (value << 7) | (byte & 0x7F)
        if not byte & 0x80:
            return value, i


def read_smf_notes(path):
    """-> (ticks per quarter, [(start_tick, length_ticks, pitch, velocity)]) of a format 0/1 file"""
    data = open(path, "rb").read()
    assert data[:4] == b"MThd", path
    _, _, division = struct.unpack(">HHH", data[8:14])
    assert not division & 0x8000, "SMPTE time: " + path
    i = 8 + struct.unpack(">I", data[4:8])[0]
    notes, held = [], {}
    while i + 8 <= len(data):
        cid, length = data[i:i + 4], struct.unpack(">I", data[i + 4:i + 8])[0]
        body, i = data[i + 8:i + 8 + length], i + 8 + length
        if cid != b"MTrk":
            continue
        j, tick, status = 0, 0, 0
        while j < len(body):
            delta, j = _vlq(body, j)
            tick += delta
            if body[j] & 0x80:
                status = body[j]
                j += 1
            if status == 0xFF:
                j += 1
                ln, j = _vlq(body, j)
                j += ln
            elif status in (0xF0, 0xF7):
                ln, j = _vlq(body, j)
                j += ln
            else:
                kind = status & 0xF0
                size = 1 if kind in (0xC0, 0xD0) else 2
                a, b = body[j], body[j + 1] if size == 2 else 0
                j += size
                if kind == 0x90 and b > 0:
                    held.setdefault(a, []).append((tick, b))
                elif kind == 0x80 or (kind == 0x90 and b == 0):
                    if held.get(a):
                        start, vel = held[a].pop(0)
                        notes.append((start, max(1, tick - start), a, vel))
    for pitch, starts in held.items():
        for start, vel in starts:
            notes.append((start, division // 8, pitch, vel))
    notes.sort()
    return division, notes


def genre_for(style):
    for prefix, genre in STYLE_GENRES:
        if style == prefix or style.startswith(prefix + "/") or style.startswith(prefix + "-") or style == prefix:
            return genre
    return None


def style_name(style):
    """"latin/brazilian-samba" -> "samba", "funk/groove1" -> "funk", "rock" -> "rock" """
    top, _, sub = style.partition("/")
    if not sub or sub.startswith("groove"):
        return top
    return sub.split("-")[-1]


def _grid(notes):
    return frozenset((round(s * 4), p) for s, _, p, _ in notes)


def _slice(notes, ppq, start_beat, beats):
    """Notes from start_beat for `beats` beats, in beats from the slice start. A note a little
    early (up to a 64th) belongs to the slice it anticipates."""
    early = ppq / 16
    lo, hi = start_beat * ppq - early, (start_beat + beats) * ppq - early
    out = []
    for tick, length, pitch, vel in notes:
        if lo <= tick < hi:
            pitch = TD11_TO_GM.get(pitch, pitch)
            if pitch in GM_DRUMS:
                start = max(0.0, (tick - start_beat * ppq) / ppq)
                out.append((round(start * PPQ_OUT) / PPQ_OUT, max(0.05, min(length / ppq, 0.5)), pitch, vel))
    return out


def _usable(notes):
    pitches = {p for _, _, p, _ in notes}
    return len(notes) >= 8 and bool(pitches & {35, 36, 38, 37, 39, 40}) and len(pitches) >= 2


def generate(root):
    rows = list(csv.DictReader(open(os.path.join(root, "info.csv"), encoding="utf-8")))
    taken = {}      # genre -> [grid sets] of the slices kept
    counters = {}   # (genre, style name) -> number
    fills = {}      # style -> fills kept
    written = 0

    def keep(genre, name, notes, bpb, tags):
        nonlocal written
        grid = _grid(notes)
        for other in taken.get(genre, []):
            if len(grid & other) / len(grid | other) >= NEAR:
                return False
        key = (genre, name)
        counters[key] = counters.get(key, 0) + 1
        slug = "live-%s-%d" % (name, counters[key])
        if write(genre, "Drums", slug, notes, drums=True, beats_per_bar=bpb, tags=("human",) + tags,
                 source="recorded", auto=True):
            taken.setdefault(genre, []).append(grid)
            written += 1
            return True
        return False

    for row in rows:
        genre = genre_for(row["style"])
        bpb = {"4-4": 4, "3-4": 3}.get(row["time_signature"])
        if genre is None or bpb is None:
            continue
        ppq, notes = read_smf_notes(os.path.join(root, row["midi_filename"]))
        if not notes:
            continue
        name = style_name(row["style"])
        total_beats = max(t + l for t, l, _, _ in notes) / ppq
        if row["beat_type"] == "fill":
            if fills.get(row["style"], 0) >= MAX_FILLS_PER_STYLE:
                continue
            bars = math.ceil(total_beats / bpb - 0.1)
            if bars < 1 or bars > 2:
                continue
            sliced = _slice(notes, ppq, 0, bars * bpb)
            if len(sliced) >= 4 and keep(genre, name + "-fill", sliced, bpb, ("fill",)):
                fills[row["style"]] = fills.get(row["style"], 0) + 1
            continue
        windows = int(total_beats // (2 * bpb))
        if windows < 1:
            continue
        per_take = PER_TAKE.get(genre, PER_TAKE_DEFAULT)
        # Evenly spread over the take, skipping the first bars (count-in and settling in)
        candidates = list(range(1, windows)) or [0]
        step = max(1, len(candidates) // per_take)
        kept = 0
        for w in candidates[::step]:
            if kept >= per_take:
                break
            sliced = _slice(notes, ppq, w * 2 * bpb, 2 * bpb)
            if _usable(sliced) and keep(genre, name, sliced, bpb, ()):
                kept += 1
    print("groove: %d recorded drum loops written" % written)
