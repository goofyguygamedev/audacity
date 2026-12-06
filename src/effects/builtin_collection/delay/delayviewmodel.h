/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/knobeffectviewmodel.h"

namespace au::effects {
class DelayViewModel : public KnobEffectViewModel
{
    Q_OBJECT

public:
    DelayViewModel(QObject* parent, int instanceId);

private:
    std::vector<Param> makeParams() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
};

class DelayViewModelFactory : public EffectViewModelFactory<DelayViewModel>
{
};
}
