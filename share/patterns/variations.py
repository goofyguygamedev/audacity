"""
Audacity: A Digital Audio Editor

daw/main: section variants of the library's hand-written patterns (called by generate.py once
everything else is written). patternlib keeps how each hand-written pattern was built; from that,
drums get soft, intro, chorus, fill, half-time and ride versions, chords get held (Pads) and
pulsing versions, bass lines held roots and half notes, melodies a slow version, arpeggios a
slow ringing one. Variants that repeat or nearly repeat a pattern of the same genre and kind are
skipped (write(auto=True)).
"""
from patternlib import (
    BHOLD, CHINA, CLAP, CRASH, FLOOR_TOM, HAT, HIGH_TOM, HOLD, KICK, LOW_TOM, MARACAS, MID_TOM, OPEN_HAT,
    PEDAL_HAT, RIDE, RIDE_BELL, RIM, SNARE, _clean, _registry, arp, bassline, comp, drums, mel, write,
)

SOFTER = str.maketrans({"X": "o", "x": "o", "o": "g"})
LOUDER = str.maketrans({"o": "x", "g": "o", "x": "X"})
TIMEKEEPERS = (HAT, RIDE, PEDAL_HAT, MARACAS, RIM, OPEN_HAT)


def _grid_bars(parts, steps):
    return max(len(_clean(g)) for g in parts.values()) // steps


def _with(call, **changes):
    args = dict(call)
    args.update(changes)
    return args


def drum_variants(entry):
    args = entry["call"][1]
    parts, steps = args["parts"], args["steps"]
    G, slug, bpb = entry["genre"], entry["slug"], entry["beats_per_bar"]
    out = []
    # soft: everything a step quieter, no crashes
    soft = {n: _clean(g).translate(SOFTER) for n, g in parts.items() if n not in (CRASH, CHINA)}
    if soft:
        out.append(("soft", soft, {}, ("relaxed", "-intense")))
    # intro: the kick and one timekeeper, softer
    keeper = next((n for n in TIMEKEEPERS if n in parts), None)
    if KICK in parts and keeper is not None and len(parts) > 2:
        out.append(("intro", {KICK: _clean(parts[KICK]).translate(SOFTER), keeper: _clean(parts[keeper]).translate(SOFTER)},
                    {}, ("relaxed", "sparse")))
    # chorus: louder, a crash on the one
    if CRASH not in parts:
        loud = {n: _clean(g).translate(LOUDER) for n, g in parts.items()}
        bar = steps * _grid_bars(parts, steps)
        loud[CRASH] = "X" + "." * (bar - 1)
        out.append(("chorus", loud, {}, ("intense",)))
    # half-time: one snare (or clap) on the middle of each bar
    back = SNARE if SNARE in parts else CLAP if CLAP in parts else None
    if back is not None and steps == 16 and bpb == 4:
        half = dict(parts)
        half[back] = "........x......." * _grid_bars({back: parts[back]}, steps)
        out.append(("half-time", half, {}, ()))
    # ride: the hi-hat moves to the ride
    if HAT in parts and RIDE not in parts:
        ride = {(RIDE if n == HAT else RIDE_BELL if n == OPEN_HAT else n): g for n, g in parts.items()}
        out.append(("ride", ride, {}, ()))
    written = 0
    for name, grids, extra, tags in out:
        kw = {k: v for k, v in args.items() if k != "parts"}
        kw.update(extra)
        if write(G, "Drums", "%s-%s" % (slug, name), drums(grids, **kw), drums=True, beats_per_bar=bpb,
                 tags=tags, sound=entry["sound"], auto=True):
            written += 1
    # fill: the pattern, then its last half bar replaced by a tom run
    kw = {k: v for k, v in args.items() if k != "parts"}
    bars = max(2, _grid_bars(parts, steps))
    kw["bars"] = bars
    notes = drums(parts, **kw)
    beats = kw.get("beats", 4)
    fill_start = bars * beats - beats / 2
    notes = [n for n in notes if n[0] < fill_start - 1e-9]
    toms = (HIGH_TOM, MID_TOM, LOW_TOM, FLOOR_TOM)
    count = steps // 2
    for i in range(count):
        t = fill_start + i * (beats / 2) / count
        notes.append((t, 0.15, toms[min(3, i * 4 // count)], 84 + 4 * i))
    if write(G, "Drums", "%s-fill" % slug, notes, drums=True, beats_per_bar=bpb, tags=("fill",), sound=entry["sound"],
             auto=True):
        written += 1
    return written


def chord_variants(entry):
    args = entry["call"][1]
    G, slug, bpb = entry["genre"], entry["slug"], entry["beats_per_bar"]
    written = 0
    pads = "Pads" if entry["kind"] == "Chords" else entry["kind"]
    if args["rhythm"] != HOLD:
        held = _with(args, rhythm=HOLD, vel=max(56, args["vel"] - 16), swing_amt=0.0)
        written += bool(write(G, pads, slug + "-held", comp(**held), beats_per_bar=bpb, auto=True))
        high = _with(args, rhythm=HOLD, vel=max(52, args["vel"] - 20), center=args["center"] + 9, swing_amt=0.0)
        written += bool(write(G, pads, slug + "-high-pad", comp(**high), beats_per_bar=bpb, auto=True))
    else:
        pulse = _with(args, rhythm="x-o-x-o-x-o-x-o-", vel=max(56, args["vel"] - 8))
        written += bool(write(G, entry["kind"], slug + "-pulse", comp(**pulse), beats_per_bar=bpb, auto=True))
        lifted = _with(args, rhythm="x-------x-------", center=args["center"] + 5)
        written += bool(write(G, entry["kind"], slug + "-halves", comp(**lifted), beats_per_bar=bpb, auto=True))
    return written


def bass_variants(entry):
    args = entry["call"][1]
    G, slug, bpb = entry["genre"], entry["slug"], entry["beats_per_bar"]
    written = 0
    for name, pattern in (("held", BHOLD), ("halves", "R-------5-------")):
        if args["pattern"] != pattern:
            v = _with(args, pattern=pattern, vel=max(70, args["vel"] - 12), swing_amt=0.0)
            written += bool(write(G, entry["kind"], "%s-%s" % (slug, name), bassline(**v), beats_per_bar=bpb, auto=True,
                                  sound=entry["sound"]))
    return written


def melody_variants(entry):
    args = entry["call"][1]
    G, slug, bpb = entry["genre"], entry["slug"], entry["beats_per_bar"]
    notes = mel(**args)
    beat = max(1, bpb // 2) if bpb % 2 == 0 else bpb
    kept = [n for n in notes if abs(n[0] / beat - round(n[0] / beat)) < 1e-6]
    if len(kept) < 3:
        return 0
    end = max(n[0] + n[1] for n in notes)
    end = (int(end / bpb - 1e-6) + 1) * bpb
    slow = []
    for i, (start, _, pitch, vel) in enumerate(kept):
        nxt = kept[i + 1][0] if i + 1 < len(kept) else end
        slow.append((start, min(4.0, nxt - start) * 0.97, pitch, max(50, vel - 12)))
    return int(bool(write(G, entry["kind"], slug + "-slow", slow, beats_per_bar=bpb, tags=("relaxed",), auto=True,
                          sound=entry["sound"])))


def arp_variants(entry):
    args = entry["call"][1]
    G, slug, bpb = entry["genre"], entry["slug"], entry["beats_per_bar"]
    written = 0
    ring = _with(args, step=max(0.5, args["step"] * 2), gate=3.0, vel=max(56, args["vel"] - 10), swing_amt=0.0)
    written += bool(write(G, entry["kind"], slug + "-ringing", arp(**ring), beats_per_bar=bpb, auto=True,
                          sound=entry["sound"]))
    order = [i for i in args["order"] if i is not None]
    if len(order) >= 3:
        rev = _with(args, order=list(reversed(args["order"])))
        written += bool(write(G, entry["kind"], slug + "-falling", arp(**rev), beats_per_bar=bpb, auto=True,
                              sound=entry["sound"]))
    return written


BUILDERS = {"drums": drum_variants, "comp": chord_variants, "bassline": bass_variants, "mel": melody_variants,
            "arp": arp_variants}


def generate():
    written = 0
    for entry in list(_registry):
        name = entry["call"][0]
        if name == "drums" and not entry["drums"]:
            continue
        written += BUILDERS[name](entry)
    print("variations: %d written" % written)
