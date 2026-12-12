/*
* Audacity: A Digital Audio Editor
*
* daw/main: the "Add effect curve" menus (ADR-0015)
*/
#include "effectcurvemenu.h"

#include "effects/effects_base/effectscommands.h"

using namespace au::projectscene;
using namespace muse::uicomponents;

static const QString ITEM_PREFIX = QStringLiteral("effectcurve:");

EffectCurveMenuBuilder::EffectCurveMenuBuilder(QObject* itemParent, MakeSeparator makeSeparator, MakeMenu makeMenu)
    : m_itemParent(itemParent), m_makeSeparator(std::move(makeSeparator)), m_makeMenu(std::move(makeMenu))
{
}

MenuItem* EffectCurveMenuBuilder::makeMenuSeparator()
{
    return m_makeSeparator();
}

MenuItem* EffectCurveMenuBuilder::makeMenuEffectItem(const effects::EffectId& effectId)
{
    auto* item = new MenuItem(m_itemParent);
    item->setId(ITEM_PREFIX + effectId.toQString());
    if (commandsRegister()) {
        const auto& info = commandsRegister()->commandInfo(effects::makeEffectOpenCommand(effectId));
        item->setTitle(info.title);
        item->setDescription(info.description);
    }
    item->setEnabled(true);
    return item;
}

MenuItem* EffectCurveMenuBuilder::makeMenuEffect(const muse::String& title, const MenuItemList& items)
{
    return m_makeMenu(title, items);
}

std::optional<std::string> EffectCurveMenuBuilder::effectIdFromItemId(const QString& itemId)
{
    if (!itemId.startsWith(ITEM_PREFIX)) {
        return std::nullopt;
    }
    return itemId.mid(ITEM_PREFIX.size()).toStdString();
}

EffectCurveMenuModel::EffectCurveMenuModel(QObject* parent)
    : AbstractMenuModel(parent)
{
}

void EffectCurveMenuModel::load()
{
    AbstractMenuModel::load();
    if (!effectsMenuProvider()) {
        return;
    }
    EffectCurveMenuBuilder builder(this,
                                   [this] { return makeSeparator(); },
                                   [this](const muse::String& title, const MenuItemList& items) {
        return makeMenu(muse::TranslatableString::untranslatable(title), items);
    });
    setItems(effectsMenuProvider()->realtimeEffectMenu(builder));
}

QString EffectCurveMenuModel::effectIdOf(const QString& itemId) const
{
    const auto id = EffectCurveMenuBuilder::effectIdFromItemId(itemId);
    return id ? QString::fromStdString(*id) : QString();
}
