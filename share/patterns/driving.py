"""
Audacity: A Digital Audio Editor

daw/main: big extra sets for Drum & Bass, Video Game & Chiptune and Classical (called by
generate.py): every kind of pattern, energetic and mellow, from progression banks and style
lists, plus hand-written drum grooves. Original material; patterns that come out too close to
another of the same genre and kind are skipped (write(auto=True)).
"""
from patternlib import (
    CHINA, CLAP, CLAVES, COWBELL, CRASH, FLOOR_TOM, FLOOR_TOM_LO, HAT, HIGH_TOM, KICK, LOW_TOM, MARACAS, MID_TOM,
    OPEN_HAT, PEDAL_HAT, RIDE, RIDE_BELL, RIM, SNARE, TAMBOURINE,
)
from mellow import (
    ARP_ORDERS, BASS_RHYTHMS, FLOWING_4, KEY_RHYTHMS, MELLOW_4, PAD_STYLES, WALTZ_3, WALTZ_ARPS, WALTZ_BASS,
    WALTZ_KEYS, drone_family, drum_set, genre_set, gm, kit,
)

A, C, D, E, F, G_ = 9, 0, 2, 4, 5, 7

BUSY_4 = [[0.5] * 8, [0.5, 0.5, 1, 0.5, 0.5, 1], [0.75, 0.25, 0.5, 0.5, 2], [1, 0.5, 0.5, 1, 1],
          [0.25, 0.25, 0.5, 1, 2], [0.5, 0.5, 0.5, 0.5, 1, 1], [1.5, 0.5, 0.5, 0.5, 1], [0.5, 1, 0.5, 2],
          [0.25, 0.25, 0.25, 0.25, 1, 2], [-0.5, 0.5, 0.5, 0.5, 2]]
DRIVE_PADS = [
    ("gated-pad", "close", "x-.x-.x-.x-.x-.x", 0.0, 0, 1, 70),
    ("pumping-pad", "open", ".x--.x--.x--.x--", 0.0, 0, 1, 66),
    ("held-pad", "spread", "x" + "-" * 63, 0.0, 0, 1, 64),
    ("bloom", "open", "x" + "-" * 63, 0.25, 3, 1, 58),
    ("stab-swell", "close", "x---------------", 0.0, 2, 1, 72),
]

# Square lead 80, saw lead 81, polysynth pad 90, synth bass 38/39, GM2 electronic kit 24
SQUARE, SAW, CHIFF, POLY, SYNTH_BASS, SYNTH_BASS2, SYNTH_STRINGS = 80, 81, 83, 90, 38, 39, 50
EPIANO, EPIANO2, VIBES, PIANO, CELESTA, GLOCK, MUSIC_BOX, HARP = 4, 5, 11, 0, 8, 9, 10, 46
STRINGS, SLOW_STRINGS, TREMOLO, PIZZ, CHOIR, HARPSICHORD, ORGAN_CHURCH = 48, 49, 44, 45, 52, 6, 19
VIOLIN, VIOLA, CELLO, CONTRABASS, TRUMPET, HORN, BRASS, OBOE, CLARINET, BASSOON, FLUTE, PICCOLO = (
    40, 41, 42, 43, 56, 60, 61, 68, 71, 70, 73, 72)
WARM_PAD, HALO_PAD, FINGER_BASS, REESE = 89, 94, 33, 87
ELECTRONIC_KIT, KIT_808, KIT, ORCH_KIT, POWER_KIT = 24, 25, 0, 48, 16


def generate():
    drum_and_bass()
    video_game()
    classical()
    more_of_everything()


# ================================================================ Drum & Bass
def drum_and_bass():
    G = "Drum & Bass"
    sounds = {"Pads": [gm(WARM_PAD), gm(HALO_PAD), gm(POLY)], "Chords": [gm(EPIANO), gm(POLY), gm(PIANO)],
              "Bass": [gm(REESE), gm(SYNTH_BASS), gm(SYNTH_BASS2)], "Arpeggios": [gm(SAW), gm(EPIANO2), gm(VIBES)],
              "Melodies": [gm(SAW), gm(EPIANO), gm(CHOIR)]}
    dnb_keys = [("stabs", "x.....x...x....."), ("two-step-stabs", "x.......x.x....."), ("rolling-stabs", "x.x..x.x..x..x.x"),
                ("offbeat-stabs", "..x...x...x...x."), ("reese-chords", "x-------x-------"),
                ("syncopated", "x..x..x...x..x..")]
    dnb_bass = [("rolling-bass", "R---.R--..R-.R--"), ("half-time-sub", "R-------..R-----"),
                ("jump-up-bass", "R.RR..R.R.RO.R.."), ("steppers-bass", "R---R---R-R-R---"),
                ("neuro-bass", "R.RbR.ORR.bR..O."), ("sub-pulse", "R-----------R-R-"),
                ("dotted-sub", "R-----R-----R---"), ("wobble-bass", "RRRRRRRROOOORRRR"),
                ("bouncing-bass", "R-.R-.O-.R-.R-O.")]
    dnb_arps = [("fast-rise", [0, 1, 2, 3, 4, 3, 2, 1], 0.25, 0.6), ("bell-arp", [0, 2, 4, 5, 4, 2], 0.25, 0.8),
                ("pluck-arp", [0, None, 2, 1, None, 3, 2, None], 0.25, 0.5),
                ("octave-pluck", [0, 3, 1, 4, 2, 5, 1, 4], 0.25, 0.5)] + ARP_ORDERS[:3]
    # Liquid (mellow) and dancefloor (driving) halves
    liquid = [
        ("skyline", "Am9 Fmaj9 Cmaj9 Em7"), ("liquid-gold", "Cmaj9 Am9 Fmaj9 G6"), ("vapor", "Fmaj9 Em9 Dm9 Cmaj9"),
        ("sunrise-roller", "Fmaj7 G Em7 Am7"), ("city-lights", "Dm9 G13 Em7 Am9"), ("riverside", "Am9 Dm9 G6 Cmaj9"),
        ("memory-lane", "Fmaj9 Fm9 Cmaj9 Am9"), ("soft-landing", "Em9 Cmaj9 G6 Dsus2"),
        ("open-water", "Am9:8 Fmaj9:8"), ("afterglow", "Dm9 Am9 Bbmaj7 Cmaj7"),
    ]
    genre_set(G, liquid, sounds, pads=3, keys=3, basses=2, arps=2, melodies=2, mel_templates=FLOWING_4 + MELLOW_4,
              key_rhythms=dnb_keys[4:] + KEY_RHYTHMS[:3], bass_rhythms=dnb_bass[1:2] + dnb_bass[5:7] + BASS_RHYTHMS[:2],
              arp_orders=ARP_ORDERS, bass_low=28, mel_center=74)
    dancefloor = [
        ("night-bus", "Am F C G"), ("cold-steel", "Am Am Bb G"), ("deep-roller", "Em C Am B7"),
        ("rave-signal", "Am Dm E Am"), ("warehouse", "Dm Dm Bb A"), ("amen-dust", "Am7 D7 Am7 E7"),
        ("dark-matter", "Am:8 Bb:8"), ("tunnel-vision", "Em Em C B"), ("pressure", "Dm Bb Gm A"),
        ("bassline-science", "Am G F E"), ("jump-off", "Cm Ab Bb G"), ("lightspeed", "Fm Db Eb C"),
    ]
    genre_set(G, dancefloor, sounds, pads=1, keys=3, basses=4, arps=3, melodies=2, mel_templates=BUSY_4 + FLOWING_4,
              pad_styles=DRIVE_PADS, key_rhythms=dnb_keys, bass_rhythms=dnb_bass, arp_orders=dnb_arps, bass_low=28,
              key_vel=88, bass_vel=104, arp_vel=82, mel_vel=92, mel_gate=0.8, mel_center=72,
              voicings=("close", "open", "shell"))
    drum_set(G, [
        ("roller", {KICK: "x....... ..x..x..", SNARE: ".... x..g .... x...", HAT: "x.o. x.o. x.o. x.o.",
                    RIDE: "..o. ..o. ..o. ..o."}, {}),
        ("breakbeat-chop", {KICK: "x.x. .... ..x. .... | ..xx .... ..x. ....", SNARE: ".... x..g .g.. x... | .... x..g .g.. x.g.",
                            HAT: "x.x. x.x. x.x. x.x."}, {}),
        ("steppers", {KICK: "x... .... x... ....", SNARE: ".... x... .... x...", HAT: "o.x. o.x. o.x. o.x."}, {}),
        ("jump-up-beat", {KICK: "x....... ..x..... | x.x..... ..x.....", CLAP: ".... x... .... x...",
                          SNARE: ".... x... .... x..x", HAT: "x.x. x.x. x.x. x.x."}, {}),
        ("neuro-beat", {KICK: "x....... ..x....x", SNARE: ".... x... .... x...", HAT: "x.xx x.x. x.xx x.x.",
                        CHINA: "..x. .... .... ...."}, {}),
        ("minimal-roller", {KICK: "x....... ..x.....", RIM: ".... x... .... x...", PEDAL_HAT: "..x. ..x. ..x. ..x."}, {}),
        ("liquid-ride", {KICK: "x....... ..x.....", SNARE: ".... x... .... x...", RIDE: "x.o. x.o. x.o. x.o.",
                         HAT: "..g. ..g. ..g. ..g."}, {}),
        ("ghost-roller", {KICK: "x....... ..x.....", SNARE: ".g.. x..g .g.g x..g", HAT: "x.o. x.o. x.o. x.o."}, {}),
        ("dancefloor", {KICK: "x....... ..x.....", SNARE: ".... x... .... x...", CLAP: ".... x... .... x...",
                        OPEN_HAT: "..o. ..o. ..o. ..o.", HAT: "x... x... x... x..."}, {}),
        ("jungle-ragga", {KICK: "x..x .... ..x. .x..", SNARE: ".... x..g .g.. x.gg", HAT: "x.ox x.ox x.ox x.ox"}, {}),
        ("think-break", {KICK: "x... .x.. ..x. ....", SNARE: ".... x... .x.. x...", HAT: "x.xx x.xx x.xx x.xx"}, {}),
        ("tech-roll", {KICK: "x....... ..x...x.", SNARE: ".... x... .... x...", HAT: "xxxx xxxx xxxx xxxx"}, {}),
        ("half-time-heavy", {KICK: "x....... ........ | ..x..... x.......", SNARE: "........ x....... ", HAT: "x.x. x.x. x.x. x.x."}, {}),
        ("rimshot-roller", {KICK: "x....... ..x.....", RIM: ".... x... .... x...", SNARE: ".... .... .... ...g",
                            MARACAS: "gogg gogg gogg gogg"}, {}),
        ("intro-hats", {HAT: "x.o. x.o. x.o. x.o.", OPEN_HAT: ".... ..o. .... ..o.", KICK: "x... .... .... ...."}, {}),
        ("snare-rush", {KICK: "x... x... x... x...", SNARE: "x.x. x.x. xxxx xxxx | xxxx xxxx XXXX XXXX"}, {}),
        ("sparse-steppers", {KICK: "x....... ........", SNARE: ".... .... x... ....", RIDE: "o... o... o... o..."}, {}),
        ("double-drop", {KICK: "x.x..... ..x..x..", SNARE: ".... x... .... x...", HAT: "x.xx x.xx x.xx x.xx",
                         CRASH: "x... .... .... ...."}, {}),
        ("shuffle-roller", {KICK: "x....... ..x.....", SNARE: ".... x..g .... x..g", HAT: "x.ox x.ox x.ox x.ox"},
         dict(swing_amt=0.3, swing_unit=0.25)),
    ], kit(KIT_808))
    drone_family(G, ['sub-rumble', 'dark-reese', 'liquid-haze'], [gm(REESE), gm(WARM_PAD)])


# ================================================================ Video Game & Chiptune
def video_game():
    G = "Video Game & Chiptune"
    chip = {"Pads": [gm(POLY), gm(WARM_PAD), gm(SYNTH_STRINGS)], "Chords": [gm(SQUARE), gm(POLY), gm(SAW)],
            "Bass": [gm(SYNTH_BASS), gm(SQUARE), gm(SYNTH_BASS2)], "Arpeggios": [gm(SQUARE), gm(SAW), gm(CHIFF)],
            "Melodies": [gm(SQUARE), gm(SAW), gm(CHIFF)]}
    chip_keys = [("chip-stabs", "x.x.x.x.x.x.x.x."), ("chip-offbeats", "..x...x...x...x."),
                 ("chip-syncopation", "x..x..x.x..x..x."), ("chip-gallop", "x.xxx.xxx.xxx.xx"),
                 ("chip-held", "x-------x-------"), ("chip-pulse", "x-x-x-x-....x-x-")]
    chip_bass = [("octave-bounce", "R.O.R.O.R.O.R.O."), ("triplet-drive", "RRO.RRO.RRO.RRO."),
                 ("walking-chip", "R.R.5.R.O.5.R.N."), ("gallop-bass", "R.RRR.RRR.RRR.RR"),
                 ("chip-root-fifth", "R...5...R...5..."), ("boss-pedal", "RRRRRRRRRRRRRRRR"),
                 ("leaping-bass", "R...O...5...O...")]
    chip_arps = [("chip-chord-arp", [0, 1, 2], 0.125, 0.9), ("chip-four-arp", [0, 1, 2, 3], 0.125, 0.9),
                 ("chip-up-down", [0, 1, 2, 3, 2, 1], 0.25, 0.7), ("chip-broken", [0, 2, 1, 3, 2, 4], 0.25, 0.7),
                 ("sparkle", [3, 5, 4, 6, 5, 7], 0.25, 0.5), ("chip-octaves", [0, 3, 0, 3, 1, 4, 1, 4], 0.25, 0.6)]
    bouncy = [[0.5, 0.5, 0.5, 0.5, 1, 1], [0.75, 0.25, 0.5, 0.5, 2], [0.5, 0.5, 1, 0.5, 0.5, 1],
              [1, 0.5, 0.5, 1, 1], [0.25, 0.25, 0.5, 1, 2], [1.5, 0.5, 1, 1], [0.5, 1, 0.5, 2], [2, 0.5, 0.5, 1]]
    action = [
        ("overworld", "C F G C"), ("green-hills", "C Am F G"), ("boss-battle", "Am F Dm E7"),
        ("castle-gate", "Dm Bb C Dm"), ("racing", "Am G F E"), ("victory-lap", "F G Em Am"),
        ("sky-fortress", "Em C D B7"), ("final-stage", "Am:2 Bb:2 Am:2 E:2"), ("power-up", "C G Am Em F C F G"),
        ("space-shooter", "Am Em F G"), ("ninja-run", "Dm C Bb A"), ("level-select", "C Dm Em F"),
        ("mecha-hangar", "Em Em C D"), ("airship", "F C Dm Bb"),
    ]
    genre_set(G, action, chip, pads=1, keys=3, basses=3, arps=3, melodies=3, mel_templates=bouncy + BUSY_4,
              pad_styles=DRIVE_PADS, key_rhythms=chip_keys, bass_rhythms=chip_bass, arp_orders=chip_arps,
              key_vel=84, bass_vel=96, arp_vel=80, mel_vel=96, mel_gate=0.8, mel_center=76, center=64,
              voicings=("close", "open"))
    calm = [
        ("save-room", "Cmaj7 Fmaj7 Cmaj7 Fmaj7"), ("inn-at-night", "Fmaj7 Em7 Dm7 Cmaj7"),
        ("dungeon-depths", "Am Dm E Am"), ("puzzle-room", "Cmaj7 Dm7 Em7 Fmaj7"), ("underwater", "Fmaj9:8 Em9:8"),
        ("village-morning", "C G/B Am F"), ("crystal-cave", "Am9 Fmaj7 Dm9 E7"), ("title-screen", "Fmaj7 G Em Am"),
        ("game-over", "Am F Dm E"), ("starry-map", "Cmaj9 Am9 Fmaj9 G6"),
    ]
    rpg = {"Pads": [gm(STRINGS), gm(WARM_PAD), gm(CHOIR)], "Chords": [gm(HARP), gm(PIANO), gm(PIZZ)],
           "Bass": [gm(CONTRABASS), gm(FINGER_BASS)], "Arpeggios": [gm(MUSIC_BOX), gm(CELESTA), gm(HARP)],
           "Melodies": [gm(FLUTE), gm(OBOE), gm(MUSIC_BOX), gm(CHIFF)]}
    genre_set(G, calm, rpg, pads=3, keys=2, basses=2, arps=3, melodies=2, mel_templates=MELLOW_4 + FLOWING_4,
              mel_center=76)
    genre_set(G, [("town-waltz", "C:3 G:3 C:3 F:3 C:3 G:3 C:6"), ("music-box-memory", "Am:3 F:3 C:3 E:3"),
                  ("fairy-fountain", "F:3 C:3 Dm:3 C:3")],
              rpg, beats=3, pads=1, keys=2, basses=1, arps=2, melodies=2, mel_templates=WALTZ_3,
              key_rhythms=WALTZ_KEYS, bass_rhythms=WALTZ_BASS, arp_orders=WALTZ_ARPS, mel_center=76)
    drum_set(G, [
        ("chip-march", {KICK: "x... .... x... ....", SNARE: ".... x... .... x.x.", HAT: "x.x. x.x. x.x. x.xx"}, {}),
        ("boss-d-beat", {KICK: "x..x ..x. x..x ..x.", SNARE: ".... x... .... x...", HAT: "xxxx xxxx xxxx xxxx"}, {}),
        ("platformer-bounce", {KICK: "x..x ..x. ..x. ....", SNARE: ".... x... .... x..x", HAT: "x.x. x.x. x.x. x.x."}, {}),
        ("racing-break", {KICK: "x.x. ..x. x... ..x.", SNARE: ".... x... .... x...", OPEN_HAT: "..x. ..x. ..x. ..x."}, {}),
        ("shmup-drive", {KICK: "x... x... x... x...", SNARE: ".... x... .... x...", HAT: "xxxx xxxx xxxx xxxx",
                         CRASH: "x... .... .... ...."}, {}),
        ("dungeon-toms", {LOW_TOM: "x... ..x. .... x...", FLOOR_TOM: ".... x... ..x. ....", HAT: "o... o... o... o..."}, {}),
        ("puzzle-ticks", {RIM: "o.o. o.o. o.o. o.o.", KICK: "x... .... x... ....", CLAVES: ".... ..o. .... ..o."}, {}),
        ("noise-snare-roll", {KICK: "x... .... x... ....", SNARE: "x.x. x.x. x.x. xxxx | xxxx xxxx XXXX X.X."}, {}),
        ("overworld-shuffle", {KICK: "x..x ..x. x..x ..x.", SNARE: ".... x... .... x...", HAT: "x.ox x.ox x.ox x.ox"}, {}),
        ("tension-pulse", {KICK: "x... x... x... x...", HAT: "..x. ..x. ..x. ..x."}, {}),
        ("victory-fanfare-beat", {KICK: "x..x x..x x... ....", SNARE: "x..x x..x x... ....", CRASH: "x... .... x... ...."}, {}),
        ("cave-drips", {CLAVES: "o... .... ..o. .... | .... o... .... ..o."}, {}),
        ("mecha-stomp", {KICK: "x... ..x. x... ..x.", CLAP: ".... x... .... x...", HAT: "x.x. x.x. x.x. x.x."}, {}),
        ("speed-run", {KICK: "x.x. x.x. x.x. x.x.", SNARE: ".... x... .... x...", HAT: "xxxx xxxx xxxx xxxx"}, {}),
        ("town-waltz-drums", {KICK: "x... .... ....", SNARE: ".... o... o..."}, dict(steps=12, beats=3)),
    ], kit(ELECTRONIC_KIT))
    drone_family(G, ['haunted-hall', 'deep-space-hum', 'ancient-ruins'], [gm(SYNTH_STRINGS), gm(WARM_PAD)])


# ================================================================ Classical
def classical():
    G = "Classical"
    orch = {"Pads": [gm(SLOW_STRINGS), gm(STRINGS), gm(CHOIR), gm(ORGAN_CHURCH)],
            "Chords": [gm(PIANO), gm(STRINGS), gm(HARPSICHORD), gm(TREMOLO), gm(PIZZ)],
            "Bass": [gm(CELLO), gm(CONTRABASS), gm(BASSOON)],
            "Arpeggios": [gm(PIANO), gm(HARP), gm(HARPSICHORD)],
            "Melodies": [gm(VIOLIN), gm(FLUTE), gm(OBOE), gm(CLARINET), gm(HORN), gm(CELLO)]}
    cl_keys = [("chorale", "x---x---x---x---"), ("string-tremolo", "xxxxxxxxxxxxxxxx"), ("march-chords", "x---o---x---o---"),
               ("sustained", "x-------x-------"), ("repeated-eighths", "x-x-x-x-x-x-x-x-"),
               ("dotted-rhythm", "x--xx--xx--xx--x"), ("pizzicato-steps", "x...x...x...x...")]
    cl_bass = [("bass-steps", "R---3---5---3---"), ("pedal-bass", "R---------------"), ("root-fifth", "R-------5-------"),
               ("continuo", "R-R-5-5-R-R-3-3-"), ("octave-bass", "R---O---R---O---"), ("descending-steps", "O---7---5---3---")]
    cl_arps = [("alberti", [0, 2, 1, 2], 0.5, 0.95), ("prelude-figure", [0, 1, 2, 3, 4, 2, 3, 4], 0.25, 0.95),
               ("broken-octaves", [0, 3, 1, 4, 2, 5, 3, 6], 0.25, 0.9), ("harp-roll", [0, 1, 2, 3, 4, 5, 6, 7], 0.25, 3.0),
               ("nocturne-left-hand", [0, 2, 4, 5, 4, 2], 0.5, 1.5), ("toccata", [0, 3, 1, 3, 2, 3, 1, 3], 0.25, 0.8)]
    cl_mel = [[1, 1, 1, 1], [2, 1, 1], [1.5, 0.5, 1, 1], [0.5, 0.5, 0.5, 0.5, 2], [3, 1], [1, 0.5, 0.5, 2],
              [2, 2], [1, 1, 2], [0.5, 0.5, 1, 1, 1], [4]]
    progs = [
        ("chorale-in-c", "C F G C"), ("ground-bass", "C G Am Em F C F G"), ("lament", "Am G F E"),
        ("sonatina", "C G7 C G7"), ("romance", "Am Dm E7 Am"), ("hymn", "F C Dm Bb"), ("pastoral", "F C Dm C"),
        ("tragic", "Dm A7 Dm Gm"), ("grand-march", "C C G G7"), ("barcarolle", "Am Dm Am E7"),
        ("prelude-in-c", "C Dm7/C G7/B C"), ("fugue-subject", "Am Dm G C"), ("serenade", "C Am Dm G7"),
        ("requiem", "Dm Gm A7 Dm"), ("spring-dance", "C F C G"), ("twilight-sonata", "Am Am/G F E"),
        ("cathedral", "C:8 F:8 G:8 C:8"), ("cadenza", "Fmaj7 Bm7b5 E7 Am"),
    ]
    genre_set(G, progs, orch, pads=2, keys=3, basses=2, arps=3, melodies=3, mel_templates=cl_mel,
              key_rhythms=cl_keys, bass_rhythms=cl_bass, arp_orders=cl_arps, center=60, mel_center=74,
              key_vel=70, bass_vel=78, arp_vel=70, mel_vel=82, voicings=("close", "open", "spread"), bass_low=36)
    minuets = [("minuet-in-g", "C:3 G:3 C:3 G:3 F:3 C:3 G:3 C:3"), ("salon-waltz", "Am:3 E:3 Am:3 Dm:3"),
               ("sarabande", "Dm:3 A:3 Dm:3 Gm:3"), ("ballroom", "F:3 C:3 F:3 Bb:3"), ("music-box-waltz", "C:6 G:6"),
               ("scherzo", "Am:3 Dm:3 E:3 Am:3")]
    genre_set(G, minuets, orch, beats=3, pads=1, keys=3, basses=2, arps=2, melodies=3, mel_templates=WALTZ_3 + [[1, 0.5, 0.5, 1]],
              key_rhythms=WALTZ_KEYS + [("sarabande-accent", "x---x-------")], bass_rhythms=WALTZ_BASS,
              arp_orders=WALTZ_ARPS, center=60, mel_center=74)
    drum_set(G, [
        ("timpani-pulse", {FLOOR_TOM_LO: "x... .... x... ....", FLOOR_TOM: ".... .... .... ..o."}, {}),
        ("military-snare", {SNARE: "x.oo x... x.oo x... | x.oo x.oo xxxx x..."}, {}),
        ("orchestral-march", {KICK: "x... .... x... ....", SNARE: ".... x.o. .... x.o.", CRASH: "x... .... .... ...."}, {}),
        ("ostinato-snare", {SNARE: "x..o oo.o x..o oo.o", FLOOR_TOM_LO: "x... .... .... ...."}, {}),
        ("cymbal-swell", {RIDE: "gggg oooo xxxx XXXX | X... .... .... ...."}, {}),
        ("tarantella", {FLOOR_TOM_LO: "x..x..x..x..", TAMBOURINE: "x.ox.ox.ox.o"}, dict(steps=12, bars=1)),
        ("waltz-timpani", {FLOOR_TOM_LO: "x... .... ....", TAMBOURINE: ".... o... o..."}, dict(steps=12, beats=3)),
    ], kit(ORCH_KIT))
    drone_family(G, ['organ-pedal', 'string-drone'], [gm(ORGAN_CHURCH), gm(SLOW_STRINGS)])


# ================================================================ more of every original genre
POP_KEYS = [("pop-eighths", "x.x.x.x.x.x.x.x."), ("pop-push", "x..x..x.x..x..x."), ("pop-quarters", "x---x---x---x---"),
            ("pop-anticipation", "x-------..x-x---")]
ROCK_KEYS = [("power-eighths", "x.x.x.x.x.x.x.x."), ("rock-push", "x--x--x-x--x--x-"), ("rock-stabs", "x...x...x..x.x..")]
FUNK_KEYS = [("funk-chops", ".x.x..x..x.x..x."), ("clavinet", "x.xx.x.xx.x..x.x"), ("funk-stabs", "x.....x...x.x...")]
SKANK = [("skank", "..x...x...x...x."), ("double-skank", "..xx..xx..xx..xx")]
LATIN_KEYS = [("montuno", "x.x..x.x.x..x.x."), ("son-comp", "..x..x..x..x..x."), ("cha-cha", "x..x..x.x.x.x...")]
HOUSE_KEYS = [("house-stabs", "..x...x...x...x."), ("garage-chords", "x..x..x...x..x.."), ("organ-house", "x.x..x.x..x..x..")]
TRAP_KEYS = [("trap-bells", "x.....x...x....."), ("dark-keys", "x-------..x-----")]
DRIVE_BASS = [("eighth-roots", "R.R.R.R.R.R.R.R."), ("octave-pop", "R.O.R.O.R.O.R.O."), ("pop-bass", "R..R..R.R..R..R."),
              ("funk-slap", "R.gR..O.gR.R..O."), ("synth-pulse", "RRRRRRRRRRRRRRRR"), ("rock-gallop", "R.RRR.RRR.RRR.RR"),
              ("reggae-one-drop", "....R-..R-5-...."), ("tumbao", "...R..5....R..5."), ("house-offbeat", "..R...R...R...R."),
              ("trap-808", "R-----..R-.R----")]


def _sounds(pads, keys, bass, arps, leads):
    return {"Pads": [gm(p) for p in pads], "Chords": [gm(p) for p in keys], "Bass": [gm(p) for p in bass],
            "Arpeggios": [gm(p) for p in arps], "Melodies": [gm(p) for p in leads]}


MORE = [
    ("Pop", [("summer-radio", "C G Am F"), ("heartline", "F G Em Am"), ("city-dreams", "Am F C G"),
             ("bright-side", "C Em F G"), ("crowd-singalong", "F C G Am"), ("neon-hearts", "Dm Bb F C")],
     _sounds([WARM_PAD, POLY], [PIANO, EPIANO2, POLY], [FINGER_BASS, SYNTH_BASS], [PIANO, VIBES], [SAW, FLUTE]),
     POP_KEYS, DRIVE_BASS[:3], BUSY_4 + FLOWING_4),
    ("Rock", [("open-road", "C G F C"), ("garage-anthem", "Am G F G"), ("stadium", "D A Bm G"),
              ("riff-city", "E G A E"), ("ballad-lighter", "C G/B Am F")],
     _sounds([STRINGS, WARM_PAD], [29, 30, 25], [34, 33], [27, 25], [29, 27]),
     ROCK_KEYS, DRIVE_BASS[:1] + DRIVE_BASS[5:6], BUSY_4),
    ("Funk & Soul", [("strut", "Em7 A7 Em7 A7"), ("velvet-groove", "Dm7 G7 Dm7 G7"), ("motor-city", "C F C G"),
                     ("sweet-soul", "Fmaj7 Em7 Dm7 Cmaj7"), ("horn-shout", "Am7 D9 Am7 D9")],
     _sounds([STRINGS], [EPIANO, 7, 16], [33, 36], [EPIANO, VIBES], [TRUMPET, 65]),
     FUNK_KEYS, DRIVE_BASS[3:4] + DRIVE_BASS[:1], BUSY_4 + FLOWING_4),
    ("Jazz", [("swing-standard", "Dm7 G7 Cmaj7 A7"), ("rhythm-bridge", "E7 A7 D7 G7"), ("minor-blues-walk", "Am7 Dm7 E7 Am7"),
              ("modal-sketch", "Dm7:8 Ebmaj7:8"), ("bebop-turn", "Cmaj7 A7 Dm7 G7")],
     _sounds([STRINGS], [PIANO, EPIANO, VIBES], [32], [VIBES, PIANO], [66, TRUMPET, 65]),
     [("swing-comp", "x-----x-..x-----"), ("charleston", "x-----x---------"), ("four-to-the-bar", "x---x---x---x---")],
     [("walking-steps", "R---3---5---N---"), ("two-feel", "R-------5-------")], FLOWING_4 + BUSY_4),
    ("Latin", [("salsa-night", "C G7 G7 C"), ("cumbia", "Am G F E"), ("cha-cha-cha", "Dm7 G7 Cmaj7 Cmaj7"),
               ("tango-shadow", "Am E7 Am Dm"), ("bachata", "Am Dm E Am")],
     _sounds([STRINGS], [PIANO, 24, 25], [32, 33], [24, PIANO], [TRUMPET, FLUTE, 21]),
     LATIN_KEYS, DRIVE_BASS[7:8] + DRIVE_BASS[:1], BUSY_4),
    ("Reggae", [("island-sun", "C F C G"), ("roots-rock", "Am Dm Am Em"), ("dub-sunset", "Dm Am Dm Am"),
                ("lovers-rock", "Fmaj7 Em7 Dm7 Cmaj7")],
     _sounds([WARM_PAD], [16, 0, 27], [33], [27, 16], [65, 22]), SKANK, DRIVE_BASS[6:7] + BASS_RHYTHMS[:1], FLOWING_4),
    ("House & EDM", [("sunrise-set", "Am F C G"), ("deep-groove", "Am7 Dm7 Am7 Dm7"), ("festival", "F G Em Am"),
                     ("piano-anthem", "C G Am F"), ("garage-sway", "Dm9 G13 Cmaj9 Am9")],
     _sounds([POLY, WARM_PAD], [PIANO, 17, POLY], [SYNTH_BASS, SYNTH_BASS2], [SAW, PIANO], [SAW, 85]),
     HOUSE_KEYS, DRIVE_BASS[8:9] + DRIVE_BASS[1:2], BUSY_4),
    ("Hip-Hop & Trap", [("night-shift", "Am F Dm E"), ("boom-bap-soul", "Dm9 G13 Cmaj9 Am9"),
                        ("dark-trap", "Am:8 Bb:8"), ("cloud-rap", "Fmaj7 Em7 Am7 Am7"), ("street-lights", "Cm Ab Bb G")],
     _sounds([WARM_PAD, CHOIR], [PIANO, EPIANO, 14], [38, 39], [14, MUSIC_BOX], [PIANO, 73]),
     TRAP_KEYS + KEY_RHYTHMS[:2], DRIVE_BASS[9:10] + BASS_RHYTHMS[:1], FLOWING_4 + MELLOW_4),
    ("R&B", [("slow-jam-night", "Fmaj9 Em9 Dm9 Cmaj9"), ("velvet-rope", "Am9 Dm9 G13 Cmaj9"),
             ("old-school", "Cmaj7 Am7 Dm7 G7")],
     _sounds([WARM_PAD], [EPIANO, EPIANO2], [33, 35], [EPIANO], [65, 52]), FUNK_KEYS[2:] + KEY_RHYTHMS[:3],
     BASS_RHYTHMS[:2] + DRIVE_BASS[2:3], FLOWING_4 + MELLOW_4),
    ("Techno", [("warehouse-loop", "Am:16"), ("acid-dawn", "Am:8 G:8"), ("minimal-pulse", "Dm:8 Am:8")],
     _sounds([POLY], [POLY, 81], [38, 39], [81, 87], [81, 87]), HOUSE_KEYS[:1] + [("techno-stab", "x.....x.....x...")],
     DRIVE_BASS[4:5] + DRIVE_BASS[8:9], BUSY_4),
    ("Synthwave & 80s", [("neon-highway", "Am F C G"), ("retro-sunset", "Fmaj7 G Em7 Am7"), ("arcade-love", "C G Am Em")],
     _sounds([POLY, WARM_PAD], [POLY, 5], [38], [81, 80], [81, 80]), POP_KEYS[:2],
     DRIVE_BASS[1:2] + DRIVE_BASS[4:5], BUSY_4 + FLOWING_4),
    ("Metal", [("iron-gate", "Em C D Em"), ("dark-cathedral", "Am F G E"), ("thunder", "Em G A C")],
     _sounds([CHOIR], [30, 29], [34], [30], [30]), ROCK_KEYS, DRIVE_BASS[5:6] + DRIVE_BASS[4:5], BUSY_4),
    ("Country", [("back-porch", "C F C G"), ("dusty-road", "G C D G"), ("honky-tonk", "C C F G7")],
     _sounds([STRINGS], [25, PIANO], [32, 33], [25, 105], [110, 22, 25]),
     [("boom-chick", "x.......o.......")] + POP_KEYS[:1], [("root-fifth-two", "R-------5-------")] + DRIVE_BASS[:1],
     FLOWING_4),
    ("Blues", [("delta-twelve", "C7 C7 C7 C7 F7 F7 C7 C7 G7 F7 C7 G7"), ("slow-minor", "Am7 Dm7 Am7 E7")],
     _sounds([16], [PIANO, 16], [32], [PIANO], [22, 27]), [("shuffle-comp", "x--x--x--x--x--x")],
     [("boogie-walk", "R---3---5---6---")], FLOWING_4),
    ("Afrobeats & Amapiano", [("lagos-sun", "Am Dm G C"), ("amapiano-keys", "Fmaj9 Em9 Dm9 Cmaj9"),
                              ("highlife-glow", "C F G C")],
     _sounds([WARM_PAD], [EPIANO, 12, 25], [38, 33], [12, 25], [73, 25]),
     [("afro-stabs", "x..x..x...x..x.."), ("log-keys", "x.....x...x.x...")], DRIVE_BASS[9:10] + DRIVE_BASS[2:3],
     FLOWING_4 + BUSY_4),
    ("Folk & Celtic", [("green-isle", "D G A D"), ("misty-glen", "Am G Am Em"), ("harbor-reel", "G D Em C")],
     _sounds([STRINGS], [25, 24, 46], [32], [46, 25], [73, 40, 109]),
     [("folk-strum", "x--x--x-x--x-x--")] + POP_KEYS[:1], [("folk-bass", "R-------5-------")], BUSY_4 + FLOWING_4),
    ("Gospel", [("praise-break", "C F/C C G7"), ("sunday-shout", "F Bb F C7")],
     _sounds([CHOIR], [16, PIANO], [33], [PIANO], [52, 16]), [("gospel-push", "x..x..x...x..x..")] + KEY_RHYTHMS[:2],
     BASS_RHYTHMS[:1] + DRIVE_BASS[2:3], FLOWING_4),
]


def more_of_everything():
    for genre, progs, sounds, keys, basses, templates in MORE:
        genre_set(genre, progs, sounds, pads=1, keys=min(3, len(keys)), basses=min(2, len(basses)), arps=2,
                  melodies=2, mel_templates=templates, pad_styles=DRIVE_PADS + PAD_STYLES, key_rhythms=keys,
                  bass_rhythms=basses, arp_orders=ARP_ORDERS[3:] + ARP_ORDERS[:3], key_vel=84, bass_vel=96,
                  arp_vel=78, mel_vel=90, mel_gate=0.85, voicings=("close", "open", "shell"))
