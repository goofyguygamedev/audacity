/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#include "miditrackcommandsstate.h"

#include "framework/global/log.h"

using namespace au::miditrack;
using namespace muse;
using namespace muse::rcommand;

std::string MidiTrackCommandsState::moduleName() const
{
    return "miditrack";
}

void MidiTrackCommandsState::init()
{
    m_moduleRegister = commandsRegister()->moduleRegister(moduleName());
    IF_ASSERT_FAILED(m_moduleRegister) {
        return;
    }

    globalContext()->currentProjectChanged().onNotify(this, [this]() {
        updateCommandStates();
    });

    updateCommandStates();
}

void MidiTrackCommandsState::deinit()
{
    globalContext()->currentProjectChanged().disconnect(this);
}

void MidiTrackCommandsState::updateCommandStates()
{
    if (!m_moduleRegister) {
        return;
    }
    for (const Command& command : m_moduleRegister->commandList()) {
        const CommandState newState = commandState(command);
        if (m_commandStates[command] != newState) {
            m_commandStates[command] = newState;
            m_commandStateChanged.send(command, newState);
        }
    }
}

CommandState MidiTrackCommandsState::commandState(const Command&) const
{
    // Every miditrack command works on the open project. Checked marks (key lock) are set by the
    // menus that show them.
    return CommandState(globalContext()->currentProject() != nullptr);
}

async::Channel<Command, CommandState> MidiTrackCommandsState::commandStateChanged() const
{
    return m_commandStateChanged;
}
