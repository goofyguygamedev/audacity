/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "miditrackcommandsregister.h"

#include "framework/ui/view/iconcodes.h"
#include "framework/global/types/translatablestring.h"

#include "../miditrackcommands.h"

using namespace au::miditrack;
using namespace muse;
using namespace muse::rcommand;
using namespace muse::ui;

namespace {
const std::vector<CommandInfo> s_commandInfos = {
    CommandInfo{
        MIDITRACK_NEW_MIDI_TRACK_COMMAND,
        //: Command title: shown as a menu item or a button label; keep it short
        TranslatableString("command", "New MIDI track"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Add a track that holds MIDI notes"),
        InputSchema(),
        Decoration(IconCode::Code::MUSIC_NOTES),
        Availability::All
    },
    CommandInfo{
        MIDITRACK_TOGGLE_KEY_LOCK_COMMAND,
        //: Command title: track menu item; the track keeps its notes when the project key changes
        TranslatableString("command", "Lock key"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Don't transpose this track when the project key changes"),
        InputSchema({
                { MIDITRACK_TRACK_ID_PARAM, Arg(DataType::Int, u"Track identifier") },
            }),
        Decoration(IconCode::Code::LOCK_CLOSED, rcommand::Checkable::Yes),
        Availability::Internal
    },
    CommandInfo{
        MIDITRACK_SAMPLE_TO_INSTRUMENT_COMMAND,
        //: Command title: audio track menu item; opens a dialog that turns part of the track into an instrument for MIDI tracks
        TranslatableString("command", "Make MIDI instrument from audio…"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Sample part of this track and play it from a MIDI keyboard or MIDI track"),
        InputSchema({
                { MIDITRACK_TRACK_ID_PARAM, Arg(DataType::Int, u"Track identifier") },
                { MIDITRACK_START_PARAM, Arg(DataType::Double, std::string("Start of the range to sample (a clip)"), Presence::Optional) },
                { MIDITRACK_END_PARAM, Arg(DataType::Double, std::string("End of the range to sample (a clip)"), Presence::Optional) },
            }),
        Decoration(IconCode::Code::MUSIC_NOTES),
        Availability::Internal
    },
    CommandInfo{
        MIDITRACK_QUANTIZE_COMMAND,
        //: Command title: MIDI track menu item; moves the track's notes onto the beat grid
        TranslatableString("command", "Quantize"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Move this track's notes onto the nearest grid line"),
        InputSchema({
                { MIDITRACK_TRACK_ID_PARAM, Arg(DataType::Int, u"Track identifier") },
                { MIDITRACK_QUANTIZE_GRID_PARAM, Arg(DataType::Int, u"Grid note value: 4 = quarter notes, 16 = sixteenth notes") },
                { MIDITRACK_QUANTIZE_TRIPLET_PARAM, Arg(DataType::Bool, std::string("Triplet grid"), Presence::Optional) },
                { MIDITRACK_QUANTIZE_LENGTHS_PARAM, Arg(DataType::Bool, std::string("Also snap note ends"), Presence::Optional) },
            }),
        Decoration(IconCode::Code::MUSIC_NOTES),
        Availability::Internal
    },
    CommandInfo{
        MIDITRACK_TRANSPOSE_COMMAND,
        //: Command title: MIDI track menu item; moves the track's notes up or down
        TranslatableString("command", "Transpose"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Move this track's notes up or down; 12 semitones is an octave"),
        InputSchema({
                { MIDITRACK_TRACK_ID_PARAM, Arg(DataType::Int, u"Track identifier") },
                { MIDITRACK_SEMITONES_PARAM, Arg(DataType::Int, u"Semitones to move: 12 = an octave up, -12 = an octave down") },
            }),
        Decoration(IconCode::Code::MUSIC_NOTES),
        Availability::Internal
    },
    CommandInfo{
        MIDITRACK_PROJECT_OCTAVE_UP_COMMAND,
        //: Command title: Tracks menu › Transpose project; keep it short
        TranslatableString("command", "Octave up"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Move every MIDI track that follows the project key up an octave (not drums)"),
        InputSchema(),
        Decoration(IconCode::Code::ARROW_UP),
        Availability::All
    },
    CommandInfo{
        MIDITRACK_PROJECT_OCTAVE_DOWN_COMMAND,
        //: Command title: Tracks menu › Transpose project; keep it short
        TranslatableString("command", "Octave down"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Move every MIDI track that follows the project key down an octave (not drums)"),
        InputSchema(),
        Decoration(IconCode::Code::ARROW_DOWN),
        Availability::All
    },
    CommandInfo{
        MIDITRACK_PROJECT_SEMITONE_UP_COMMAND,
        //: Command title: Tracks menu › Transpose project; keep it short
        TranslatableString("command", "Semitone up (key up)"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Raise the project key a semitone; every track that follows the key moves along"),
        InputSchema(),
        Decoration(IconCode::Code::SMALL_ARROW_UP),
        Availability::All
    },
    CommandInfo{
        MIDITRACK_PROJECT_SEMITONE_DOWN_COMMAND,
        //: Command title: Tracks menu › Transpose project; keep it short
        TranslatableString("command", "Semitone down (key down)"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Lower the project key a semitone; every track that follows the key moves along"),
        InputSchema(),
        Decoration(IconCode::Code::SMALL_ARROW_DOWN),
        Availability::All
    },
    CommandInfo{
        MIDITRACK_RECORD_TAKE_COMMAND,
        //: Command title: shown as a menu item or a button label; keep it short
        TranslatableString("command", "Record MIDI"),
        //: Command description: shown as a tooltip; can be a full sentence
        TranslatableString("command_description", "Start or stop recording into the armed MIDI tracks"),
        InputSchema(),
        Decoration(IconCode::Code::RECORD_FILL),
        Availability::Internal
    },
};
}

std::string MidiTrackCommandsRegister::moduleName() const
{
    return "miditrack";
}

const std::vector<Command>& MidiTrackCommandsRegister::commandList() const
{
    static std::vector<Command> commands;
    if (commands.empty()) {
        for (const auto& info : s_commandInfos) {
            commands.push_back(info.command);
        }
    }
    return commands;
}

const std::vector<CommandInfo>& MidiTrackCommandsRegister::commandInfoList() const
{
    return s_commandInfos;
}
