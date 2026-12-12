/*
* Audacity: A Digital Audio Editor
*
* daw/main: random song commands: the register, their enabled state (a project is open) and handlers
*/
#include "songgencommandscontroller.h"

#include "framework/ui/view/iconcodes.h"

#include "../songgencommands.h"

using namespace au::songgen;
using namespace muse;
using namespace muse::rcommand;
using namespace muse::ui;

static const std::string SONGGEN_MODULE("songgen");

std::string SongGenCommandsRegister::moduleName() const
{
    return SONGGEN_MODULE;
}

const std::vector<Command>& SongGenCommandsRegister::commandList() const
{
    static const std::vector<Command> commands = { SONGGEN_OPEN_COMMAND, SONGGEN_TRUE_RANDOM_COMMAND };
    return commands;
}

const std::vector<CommandInfo>& SongGenCommandsRegister::commandInfoList() const
{
    static const std::vector<CommandInfo> infos = {
        CommandInfo{
            SONGGEN_OPEN_COMMAND,
            //: Command title: opens a panel that makes a song from preset patterns, with options; keep it short
            TranslatableString("command", "Random song"),
            //: Command description: shown as a tooltip; can be a full sentence
            TranslatableString("command_description", "Make a random song from preset patterns: pick a genre, mood, length and band, or leave it all to chance"),
            InputSchema(),
            Decoration(IconCode::Code::STAR),
            Availability::UI
        },
        CommandInfo{
            SONGGEN_TRUE_RANDOM_COMMAND,
            //: Command title: makes a song with every choice (genre, tracks, instruments…) left to chance
            TranslatableString("command", "True random song"),
            //: Command description: shown as a tooltip; can be a full sentence
            TranslatableString("command_description", "Make a song at once with everything picked at random: genre, length, number of tracks and instruments"),
            InputSchema(),
            Decoration(IconCode::Code::STAR),
            Availability::All
        },
    };
    return infos;
}

std::string SongGenCommandsState::moduleName() const
{
    return SONGGEN_MODULE;
}

void SongGenCommandsState::init()
{
    globalContext()->currentProjectChanged().onNotify(this, [this]() { update(); });
    update();
}

void SongGenCommandsState::deinit()
{
    globalContext()->currentProjectChanged().disconnect(this);
}

void SongGenCommandsState::update()
{
    for (const Command& command : { SONGGEN_OPEN_COMMAND, SONGGEN_TRUE_RANDOM_COMMAND }) {
        const CommandState state = commandState(command);
        if (m_states[command] != state) {
            m_states[command] = state;
            m_stateChanged.send(command, state);
        }
    }
}

CommandState SongGenCommandsState::commandState(const Command&) const
{
    return CommandState(globalContext()->currentProject() != nullptr);
}

async::Channel<Command, CommandState> SongGenCommandsState::commandStateChanged() const
{
    return m_stateChanged;
}

void SongGenCommandsController::init()
{
    commandDispatcher()->onRequest(this, SONGGEN_OPEN_COMMAND, [this]() {
        const muse::Uri uri(SONGGEN_URI);
        if (!interactive()->isOpened(uri).val) {
            interactive()->open(uri);
        }
        return make_ok();
    });
    commandDispatcher()->onRequest(this, SONGGEN_TRUE_RANDOM_COMMAND, [this]() {
        return songGenerator() ? songGenerator()->createTrueRandom() : make_ret(Ret::Code::InternalError);
    });
}

void SongGenCommandsController::deinit()
{
    commandDispatcher()->unreg(this);
}
