/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/knobeffectviewmodel.h"

namespace au::effects {
class EnvelopeFilterViewModel : public KnobEffectViewModel
{
    Q_OBJECT

    // For the response graph.
    Q_PROPERTY(int mode READ mode NOTIFY paramsChanged FINAL)
    Q_PROPERTY(double restFreq READ restFreq NOTIFY paramsChanged FINAL)
    Q_PROPERTY(double peakFreq READ peakFreq NOTIFY paramsChanged FINAL)
    Q_PROPERTY(double resonance READ resonance NOTIFY paramsChanged FINAL)

public:
    EnvelopeFilterViewModel(QObject* parent, int instanceId);

    int mode() const;
    double restFreq() const;   // cutoff with no input
    double peakFreq() const;   // cutoff at full envelope
    double resonance() const;

private:
    std::vector<Param> makeParams() override;
    Choice makeChoice() override;
    Toggle makeToggle() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
    bool readMonitor(float& level, float& value, unsigned& updates) const override;
};

class EnvelopeFilterViewModelFactory : public EffectViewModelFactory<EnvelopeFilterViewModel>
{
};
}
