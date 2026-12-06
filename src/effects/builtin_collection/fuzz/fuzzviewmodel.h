/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/knobeffectviewmodel.h"

namespace au::effects {
class FuzzViewModel : public KnobEffectViewModel
{
    Q_OBJECT

public:
    FuzzViewModel(QObject* parent, int instanceId);

private:
    std::vector<Param> makeParams() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
};

class FuzzViewModelFactory : public EffectViewModelFactory<FuzzViewModel>
{
};
}
