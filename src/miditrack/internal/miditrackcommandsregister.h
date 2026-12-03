/*
* Audacity: A Digital Audio Editor
*
* daw/main
*/
#pragma once

#include "framework/rcommand/imodulecommandsregister.h"

namespace au::miditrack {
class MidiTrackCommandsRegister : public muse::rcommand::IModuleCommandsRegister
{
public:
    std::string moduleName() const override;

    const std::vector<muse::rcommand::Command>& commandList() const override;
    const std::vector<muse::rcommand::CommandInfo>& commandInfoList() const override;
};
}
