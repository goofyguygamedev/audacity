/*
* Audacity: A Digital Audio Editor
*
* daw/main: exports a project's MIDI tracks as a small "game music package" that game engines can
* play with a SoundFont synth (see ADR-0010 in .ai/DECISIONS.md):
*   <name>.mid   Standard MIDI File, format 1: a conductor track (tempo, time and key signature,
*                loop markers) plus one track per MIDI track, each on its own channel with its
*                bank/program, volume (CC7), pan (CC10) and loop-box fades (CC11).
*   <name>.sf2   SoundFont 2 with only the instruments the song uses (optional; or a compressed .sf3)
*   <name>.json  Manifest: channels, instruments, tempo, loop points, source SoundFonts, warnings
*   <name>.soundfont-license.txt  The source SoundFonts' licence texts (when the .sf2 is written)
*/
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "effectbake.h"
#include "soundfontsubset.h"

class AudacityProject;

namespace au::miditrack::gameexport {
enum class SoundFontMode {
    Trimmed,           //!< write <name>.sf2 with only the presets the song uses (every SoundFont player reads it)
    TrimmedCompressed, //!< the same as <name>.sf3 (Ogg Vorbis samples): ~10x smaller, fewer players read it
    None,              //!< only the .mid and manifest: play it with any General MIDI SoundFont
};

struct GameMusicOptions {
    SoundFontMode soundFont = SoundFontMode::Trimmed;
    int ticksPerQuarter = 480;

    // daw/main: "Export effects" (TASK-0023): bake track effects into extra instruments of the SoundFont
    bool bakeEffects = false;
    int maxBakedInstruments = 4;     //!< variants (instrument + effects + curve amounts), 1..32
    BakeDetail bakeDetail = BakeDetail::Balanced;
    double tailSeconds = 4.0;        //!< longest effect tail kept after a note's end
    bool includeMasterEffects = false;
    //! Called with 0..1 while baking; return false to cancel
    std::function<bool(double)> progress;
};

struct GameMusicResult {
    bool ok = false;
    bool cancelled = false;
    std::string error;
    std::vector<std::string> files;     //!< UTF-8 paths written
    std::vector<std::string> warnings;  //!< also listed in the manifest
};

struct GameMusicEnvironment {
    //! The SoundFont file a track's stored SoundFont (MidiTrackSound::soundFont) plays with
    std::function<std::string(const std::string& stored)> resolveSoundFont;
    VorbisDecoder vorbisDecoder;
    VorbisEncoder vorbisEncoder; //!< for SoundFontMode::TrimmedCompressed
    std::string generator = "Audacity";
};

//! Writes the package for the MIDI tracks that an export of [t0, t1) includes (selection and
//! mute/solo as for audio export). `midPath` is the .mid file; the others go next to it.
GameMusicResult exportGameMusic(const AudacityProject& project, const std::string& midPath, double t0, double t1, bool selectedOnly,
                                const GameMusicOptions& options, const GameMusicEnvironment& env);
}
