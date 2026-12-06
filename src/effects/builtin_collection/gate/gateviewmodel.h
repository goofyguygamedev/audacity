/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/knobeffectviewmodel.h"

namespace au::effects {
class GateViewModel : public KnobEffectViewModel
{
    Q_OBJECT

    Q_PROPERTY(double threshold READ threshold NOTIFY paramsChanged FINAL)
    Q_PROPERTY(double closeThreshold READ closeThreshold NOTIFY paramsChanged FINAL)

public:
    GateViewModel(QObject* parent, int instanceId);

    double threshold() const;        // dB
    double closeThreshold() const;   // dB (threshold minus hysteresis)

private:
    std::vector<Param> makeParams() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
    bool readMonitor(float& level, float& value, unsigned& updates) const override;
};

class GateViewModelFactory : public EffectViewModelFactory<GateViewModel>
{
};
}
