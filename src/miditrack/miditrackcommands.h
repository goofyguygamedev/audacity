/*
* Audacity: A Digital Audio Editor
*
* daw/main: MIDI track commands.
*/
#pragma once

#include <string>

#include "framework/rcommand/commandtypes.h"
#include "framework/global/types/translatablestring.h"

#include "miditracktypes.h"
#include "miditracktransposecommands.h"

namespace au::miditrack {
inline static const muse::rcommand::Command MIDITRACK_NEW_MIDI_TRACK_COMMAND("command://miditrack/new-midi-track");
//! Track menu: lock a track against following the project key (checkable; param: trackId).
//! (A MIDI track's tempo is linked/unlinked with the chain button in its header instead.)
inline static const muse::rcommand::Command MIDITRACK_TOGGLE_KEY_LOCK_COMMAND("command://miditrack/toggle-key-lock");
inline static const std::string MIDITRACK_TRACK_ID_PARAM("trackId");
//! Audio track and clip menus: open "Make MIDI instrument from audio" (params: trackId; from a clip
//! also start and end, the clip's range in seconds)
inline static const muse::rcommand::Command MIDITRACK_SAMPLE_TO_INSTRUMENT_COMMAND("command://miditrack/sample-to-instrument");
inline static const std::string MIDITRACK_START_PARAM("start");
inline static const std::string MIDITRACK_END_PARAM("end");
//! The dialog it opens (registered by projectscene)
//! daw/main: the "Sampled instruments" dialog (rename, move, edit, delete); optional param "path" selects one
inline static const char* MIDITRACK_SAMPLED_INSTRUMENTS_URI = "audacity://projectscene/sampledinstruments";
inline static const char* MIDITRACK_SAMPLE_TO_INSTRUMENT_URI = "audacity://projectscene/sampletoinstrument";
//! daw/main: quantize a MIDI track's notes (params: trackId, grid = note value denominator 4..32;
//! optional triplet, lengths = also snap note ends)
inline static const muse::rcommand::Command MIDITRACK_QUANTIZE_COMMAND("command://miditrack/quantize");
inline static const std::string MIDITRACK_QUANTIZE_GRID_PARAM("grid");
inline static const std::string MIDITRACK_QUANTIZE_TRIPLET_PARAM("triplet");
inline static const std::string MIDITRACK_QUANTIZE_LENGTHS_PARAM("lengths");
//! Menu title of a quantize grid
inline muse::TranslatableString quantizeGridTitle(const QuantizeGrid& g)
{
    if (g.triplet) {
        switch (g.denominator) {
        //: Quantize menu: grid of eighth-note triplets
        case 8: return muse::TranslatableString("miditrack", "1/8 triplets");
        //: Quantize menu: grid of sixteenth-note triplets
        case 16: return muse::TranslatableString("miditrack", "1/16 triplets");
        default: break;
        }
    }
    switch (g.denominator) {
    //: Quantize menu: grid of quarter notes
    case 4: return muse::TranslatableString("miditrack", "1/4 (quarter notes)");
    //: Quantize menu: grid of eighth notes
    case 8: return muse::TranslatableString("miditrack", "1/8 (eighth notes)");
    //: Quantize menu: grid of sixteenth notes
    case 16: return muse::TranslatableString("miditrack", "1/16 (sixteenth notes)");
    //: Quantize menu: grid of thirty-second notes
    case 32: return muse::TranslatableString("miditrack", "1/32");
    default: break;
    }
    return muse::TranslatableString::untranslatable("1/%1").arg(g.denominator);
}

//! Start or stop a MIDI-only take (Record, when only MIDI tracks are armed)
inline static const muse::rcommand::Command MIDITRACK_RECORD_TAKE_COMMAND("command://miditrack/record-take");
}
