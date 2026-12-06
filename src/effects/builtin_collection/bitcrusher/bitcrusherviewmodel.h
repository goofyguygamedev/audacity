/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/knobeffectviewmodel.h"

namespace au::effects {
class BitcrusherViewModel : public KnobEffectViewModel
{
    Q_OBJECT

public:
    BitcrusherViewModel(QObject* parent, int instanceId);

private:
    std::vector<Param> makeParams() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
};

class BitcrusherViewModelFactory : public EffectViewModelFactory<BitcrusherViewModel>
{
};
}
