/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "songtomidicommandscontroller.h"

#include "framework/ui/view/iconcodes.h"

#include "../songtomidicommands.h"

using namespace au::songtomidi;
using namespace muse;
using namespace muse::rcommand;
using namespace muse::ui;

static const std::string SONGTOMIDI_MODULE("songtomidi");

std::string SongToMidiCommandsRegister::moduleName() const
{
    return SONGTOMIDI_MODULE;
}

const std::vector<Command>& SongToMidiCommandsRegister::commandList() const
{
    static const std::vector<Command> commands = { SONGTOMIDI_CONVERT_COMMAND };
    return commands;
}

const std::vector<CommandInfo>& SongToMidiCommandsRegister::commandInfoList() const
{
    static const std::vector<CommandInfo> infos = {
        CommandInfo{
            SONGTOMIDI_CONVERT_COMMAND,
            //: Command title: audio track and clip menu item; opens a dialog that writes down the notes heard in the audio
            TranslatableString("command", "Convert to MIDI…"),
            //: Command description: shown as a tooltip; can be a full sentence
            TranslatableString("command_description", "Make a MIDI track from the melody, bass, chords or drums in this audio"),
            InputSchema({
                { SONGTOMIDI_TRACK_ID_PARAM, Arg(DataType::Int, u"Track identifier") },
                { SONGTOMIDI_START_PARAM, Arg(DataType::Double, std::string("Start of the range to convert (a clip)"), Presence::Optional) },
                { SONGTOMIDI_END_PARAM, Arg(DataType::Double, std::string("End of the range to convert (a clip)"), Presence::Optional) },
            }),
            Decoration(IconCode::Code::MUSIC_NOTES),
            Availability::Internal
        },
    };
    return infos;
}

std::string SongToMidiCommandsState::moduleName() const
{
    return SONGTOMIDI_MODULE;
}

void SongToMidiCommandsState::init()
{
    globalContext()->currentProjectChanged().onNotify(this, [this]() {
        m_stateChanged.send(SONGTOMIDI_CONVERT_COMMAND, commandState(SONGTOMIDI_CONVERT_COMMAND));
    });
}

void SongToMidiCommandsState::deinit()
{
    globalContext()->currentProjectChanged().disconnect(this);
}

CommandState SongToMidiCommandsState::commandState(const Command&) const
{
    return CommandState(globalContext()->currentProject() != nullptr);
}

async::Channel<Command, CommandState> SongToMidiCommandsState::commandStateChanged() const
{
    return m_stateChanged;
}

void SongToMidiCommandsController::init()
{
    commandDispatcher()->onRequest(this, SONGTOMIDI_CONVERT_COMMAND, [this](const Params& params) { return openDialog(params); });
}

void SongToMidiCommandsController::deinit()
{
    commandDispatcher()->unreg(this);
}

Ret SongToMidiCommandsController::openDialog(const Params& params)
{
    if (!params.contains(SONGTOMIDI_TRACK_ID_PARAM)) {
        return make_ret(Ret::Code::BadArgs);
    }
    const Uri uri(SONGTOMIDI_CONVERT_URI);
    if (interactive()->isOpened(uri).val) {
        return make_ok();
    }
    UriQuery query(uri);
    query.addParam("trackId", Val(static_cast<int>(params.at(SONGTOMIDI_TRACK_ID_PARAM).toInt())));
    if (params.contains(SONGTOMIDI_START_PARAM) && params.contains(SONGTOMIDI_END_PARAM)) {
        query.addParam("clipStart", Val(params.at(SONGTOMIDI_START_PARAM).toDouble()));
        query.addParam("clipEnd", Val(params.at(SONGTOMIDI_END_PARAM).toDouble()));
    }
    interactive()->open(query);
    return make_ok();
}
