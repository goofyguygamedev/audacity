/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

#include "../common/knobeffectviewmodel.h"

namespace au::effects {
class OrbitViewModel : public KnobEffectViewModel
{
    Q_OBJECT

    // For the preview animation when nothing is playing.
    Q_PROPERTY(int motion READ motion NOTIFY paramsChanged FINAL)
    Q_PROPERTY(double rate READ rate NOTIFY paramsChanged FINAL)
    Q_PROPERTY(double depth READ depth NOTIFY paramsChanged FINAL)
    Q_PROPERTY(double start READ start NOTIFY paramsChanged FINAL)

public:
    OrbitViewModel(QObject* parent, int instanceId);

    int motion() const;
    double rate() const;
    double depth() const;   // 0..1
    double start() const;   // 0..1 of a cycle

    //! Same path as the audio: {x, y, z} for a phase 0..1.
    Q_INVOKABLE QVariantList positionAt(double phase) const;

private:
    std::vector<Param> makeParams() override;
    Choice makeChoice() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
    bool readMonitor(float& level, float& value, unsigned& updates) const override;
};

class OrbitViewModelFactory : public EffectViewModelFactory<OrbitViewModel>
{
};
}
