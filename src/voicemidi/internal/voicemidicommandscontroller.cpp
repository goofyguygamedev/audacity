/*
* Audacity: A Digital Audio Editor
*
* daw/main: voice to MIDI commands: the register, their enabled state (a project is open) and handlers
*/
#include "voicemidicommandscontroller.h"

#include "framework/ui/view/iconcodes.h"

#include "../voicemidicommands.h"

using namespace au::voicemidi;
using namespace muse;
using namespace muse::rcommand;
using namespace muse::ui;

static const std::string VOICEMIDI_MODULE("voicemidi");

std::string VoiceMidiCommandsRegister::moduleName() const
{
    return VOICEMIDI_MODULE;
}

const std::vector<Command>& VoiceMidiCommandsRegister::commandList() const
{
    static const std::vector<Command> commands = { VOICEMIDI_SETTINGS_COMMAND };
    return commands;
}

const std::vector<CommandInfo>& VoiceMidiCommandsRegister::commandInfoList() const
{
    static const std::vector<CommandInfo> infos = {
        CommandInfo{
            VOICEMIDI_SETTINGS_COMMAND,
            //: Command title: opens the window with the voice to MIDI settings (key correction, range, threshold…)
            TranslatableString("command", "Voice settings"),
            //: Command description: shown as a tooltip; can be a full sentence
            TranslatableString("command_description",
                               "Set how your voice plays MIDI: key correction, range, sensitivity, threshold and octave"),
            InputSchema(),
            Decoration(IconCode::Code::MICROPHONE),
            Availability::All
        },
    };
    return infos;
}

std::string VoiceMidiCommandsState::moduleName() const
{
    return VOICEMIDI_MODULE;
}

void VoiceMidiCommandsState::init()
{
    globalContext()->currentProjectChanged().onNotify(this, [this]() { update(); });
    update();
}

void VoiceMidiCommandsState::deinit()
{
    globalContext()->currentProjectChanged().disconnect(this);
}

void VoiceMidiCommandsState::update()
{
    const CommandState state = commandState(VOICEMIDI_SETTINGS_COMMAND);
    if (m_states[VOICEMIDI_SETTINGS_COMMAND] != state) {
        m_states[VOICEMIDI_SETTINGS_COMMAND] = state;
        m_stateChanged.send(VOICEMIDI_SETTINGS_COMMAND, state);
    }
}

CommandState VoiceMidiCommandsState::commandState(const Command&) const
{
    return CommandState(globalContext()->currentProject() != nullptr);
}

async::Channel<Command, CommandState> VoiceMidiCommandsState::commandStateChanged() const
{
    return m_stateChanged;
}

void VoiceMidiCommandsController::init()
{
    commandDispatcher()->onRequest(this, VOICEMIDI_SETTINGS_COMMAND, [this]() {
        const muse::Uri uri(VOICEMIDI_SETTINGS_URI);
        if (interactive()->isOpened(uri).val) {
            interactive()->raise(muse::UriQuery(uri));
        } else {
            interactive()->open(uri);
        }
        return make_ok();
    });
}

void VoiceMidiCommandsController::deinit()
{
    commandDispatcher()->unreg(this);
}
