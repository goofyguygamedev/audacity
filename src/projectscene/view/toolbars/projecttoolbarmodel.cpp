/*
* Audacity: A Digital Audio Editor
*/
#include "projecttoolbarmodel.h"

#include "uicomponents/qml/Muse/UiComponents/toolbaritem.h"

#include "effects/effects_base/effectscommands.h"
#include "project/projectcommands.h"
#include "projectscene/projectscenecommands.h"
#include "soundpacks/soundpackscommands.h"
#include "songgen/songgencommands.h" // daw/main

using namespace au::projectscene;
using namespace muse::uicomponents;
using namespace muse::rcommand;

void ProjectToolBarModel::load()
{
    if (m_loaded) {
        return;
    }

    AbstractToolBarModel::load();

    std::vector<Command> commands = {
        PROJECTSCENE_AUDIO_SETUP_COMMAND,
    };

    if (au3CloudService()->enabled()) {
        commands.push_back(project::PROJECT_SHARE_AUDIO_COMMAND);
    }

    const bool canGetEffects = commandsRegister()->commandInfo(effects::EFFECTS_GET_EFFECTS_COMMAND).isValid();
    if (canGetEffects) {
        commands.push_back(effects::EFFECTS_GET_EFFECTS_COMMAND);
    }

    // daw/main: optional instrument sounds for MIDI tracks (ADR-0022)
    if (commandsRegister()->commandInfo(soundpacks::SOUND_PACKS_OPEN_COMMAND).isValid()) {
        commands.push_back(soundpacks::SOUND_PACKS_OPEN_COMMAND);
    }
    // daw/main: random songs (ADR-0023)
    if (commandsRegister()->commandInfo(songgen::SONGGEN_OPEN_COMMAND).isValid()) {
        commands.push_back(songgen::SONGGEN_OPEN_COMMAND);
    }

    ToolBarItemList items;
    for (const Command& command : commands) {
        ToolBarItem* item = makeItem(command);
        if (!item) {
            continue;
        }
        item->setShowTitle(true);

        items << item;
    }

    setItems(items);

    context()->currentProjectChanged().onNotify(this, [this]() {
        load();
    });

    projectSceneActionsController()->audioSetupContextMenuRequested().onNotify(this, [this]() {
        emit openAudioSetupContextMenu();
    });

    m_loaded = true;
}

bool ProjectToolBarModel::isCompactMode() const
{
    return m_isCompactMode;
}

void ProjectToolBarModel::setIsCompactMode(bool isCompactMode)
{
    if (m_isCompactMode == isCompactMode) {
        return;
    }

    for (int i = 0; i < rowCount(); ++i) {
        ToolBarItem& item = this->item(i);
        item.setShowTitle(!isCompactMode);
    }

    m_isCompactMode = isCompactMode;
    emit isCompactModeChanged();
}

void ProjectToolBarModel::onCommandStateChanged(const Command& command, const CommandState& state)
{
    if (uicontextResolver()->currentUiContext() == context::UiCtxDialogOpened) {
        return;
    }

    AbstractToolBarModel::onCommandStateChanged(command, state);
}
