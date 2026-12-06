/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/knobeffectviewmodel.h"

namespace au::effects {
class DistortionViewModel : public KnobEffectViewModel
{
    Q_OBJECT

public:
    DistortionViewModel(QObject* parent, int instanceId);

private:
    std::vector<Param> makeParams() override;
    Choice makeChoice() override;
    Toggle makeToggle() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
};

class DistortionViewModelFactory : public EffectViewModelFactory<DistortionViewModel>
{
};
}
