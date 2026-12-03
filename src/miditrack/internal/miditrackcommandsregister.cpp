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
