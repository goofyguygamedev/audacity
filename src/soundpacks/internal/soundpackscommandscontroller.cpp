/*
* Audacity: A Digital Audio Editor
*
* daw/main: the "Get sounds" command (opens the Sound packs window), its state and its handler
*/
#include "soundpackscommandscontroller.h"

#include "framework/ui/view/iconcodes.h"

#include "../soundpackscommands.h"

using namespace au::soundpacks;
using namespace muse;
using namespace muse::rcommand;
using namespace muse::ui;

static const std::string SOUNDPACKS_COMMANDS_MODULE("soundpacks");

std::string SoundPacksCommandsRegister::moduleName() const
{
    return SOUNDPACKS_COMMANDS_MODULE;
}

const std::vector<Command>& SoundPacksCommandsRegister::commandList() const
{
    static const std::vector<Command> commands = { SOUND_PACKS_OPEN_COMMAND };
    return commands;
}

const std::vector<CommandInfo>& SoundPacksCommandsRegister::commandInfoList() const
{
    static const std::vector<CommandInfo> infos = {
        CommandInfo{
            SOUND_PACKS_OPEN_COMMAND,
            //: Command title: opens the window to download optional instrument sounds (SoundFonts) for MIDI tracks; keep it short
            TranslatableString("command", "Get sounds"),
            //: Command description: shown as a tooltip; can be a full sentence
            TranslatableString("command_description", "Download optional instrument sounds (SoundFonts) for MIDI tracks"),
            InputSchema(),
            Decoration(IconCode::Code::MUSIC_NOTES),
            Availability::UI
        },
    };
    return infos;
}

std::string SoundPacksCommandsState::moduleName() const
{
    return SOUNDPACKS_COMMANDS_MODULE;
}

CommandState SoundPacksCommandsState::commandState(const Command&) const
{
    return CommandState(true, false);
}

async::Channel<Command, CommandState> SoundPacksCommandsState::commandStateChanged() const
{
    return {};
}

void SoundPacksCommandsController::init()
{
    commandDispatcher()->onRequest(this, SOUND_PACKS_OPEN_COMMAND, [this]() {
        interactive()->open(SOUND_PACKS_URI);
        return make_ok();
    });
}

void SoundPacksCommandsController::deinit()
{
    commandDispatcher()->unreg(this);
}
