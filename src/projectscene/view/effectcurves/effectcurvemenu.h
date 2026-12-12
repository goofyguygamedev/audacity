/*
* Audacity: A Digital Audio Editor
*
* daw/main: the "Add effect curve" menus (ADR-0015): every realtime effect, grouped like the
* track Effects button's menu. Item ids are "effectcurve:<effect id>".
*/
#pragma once

#include <functional>
#include <optional>
#include <string>

#include <QObject>
#include <QString>

#include "framework/global/modularity/ioc.h"
#include "rcommand/icommandsregister.h"
#include "uicomponents/qml/Muse/UiComponents/abstractmenumodel.h"

#include "effects/effects_base/effectstypes.h"
#include "effects/effects_base/ieffectsmenuprovider.h"

namespace au::projectscene {
//! Builds the effect items for a menu model that owns them
class EffectCurveMenuBuilder : public effects::IEffectMenuItemFactory
{
    muse::GlobalInject<muse::rcommand::ICommandsRegister> commandsRegister;

public:
    using MakeSeparator = std::function<muse::uicomponents::MenuItem*()>;
    using MakeMenu = std::function<muse::uicomponents::MenuItem*(const muse::String&, const muse::uicomponents::MenuItemList&)>;

    EffectCurveMenuBuilder(QObject* itemParent, MakeSeparator makeSeparator, MakeMenu makeMenu);

    muse::uicomponents::MenuItem* makeMenuSeparator() override;
    muse::uicomponents::MenuItem* makeMenuEffectItem(const effects::EffectId& effectId) override;
    muse::uicomponents::MenuItem* makeMenuEffect(const muse::String& title, const muse::uicomponents::MenuItemList& items) override;

    //! The effect id of an item made here, if it is one
    static std::optional<std::string> effectIdFromItemId(const QString& itemId);

private:
    QObject* m_itemParent = nullptr;
    MakeSeparator m_makeSeparator;
    MakeMenu m_makeMenu;
};

//! For QML (the MIDI box menu): `items` are the effect submenus
class EffectCurveMenuModel : public muse::uicomponents::AbstractMenuModel
{
    Q_OBJECT

    muse::ContextInject<effects::IEffectsMenuProvider> effectsMenuProvider{ this };

public:
    explicit EffectCurveMenuModel(QObject* parent = nullptr);

    Q_INVOKABLE void load() override;
    //! The effect id of an item of this menu, or "" when it isn't one
    Q_INVOKABLE QString effectIdOf(const QString& itemId) const;
};
}
