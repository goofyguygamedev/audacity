/*
 * Audacity: A Digital Audio Editor
 */
#pragma once

// daw/main: knob panels for the modulation effects.

#include "../common/knobeffectviewmodel.h"

namespace au::effects {
class TremoloViewModel : public KnobEffectViewModel
{
    Q_OBJECT

public:
    TremoloViewModel(QObject* parent, int instanceId);

private:
    std::vector<Param> makeParams() override;
    Choice makeChoice() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
};

class TremoloViewModelFactory : public EffectViewModelFactory<TremoloViewModel>
{
};

class AutoPanViewModel : public KnobEffectViewModel
{
    Q_OBJECT

public:
    AutoPanViewModel(QObject* parent, int instanceId);

private:
    std::vector<Param> makeParams() override;
    Choice makeChoice() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
};

class AutoPanViewModelFactory : public EffectViewModelFactory<AutoPanViewModel>
{
};

class VibratoViewModel : public KnobEffectViewModel
{
    Q_OBJECT

public:
    VibratoViewModel(QObject* parent, int instanceId);

private:
    std::vector<Param> makeParams() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
};

class VibratoViewModelFactory : public EffectViewModelFactory<VibratoViewModel>
{
};

class FlangerViewModel : public KnobEffectViewModel
{
    Q_OBJECT

public:
    FlangerViewModel(QObject* parent, int instanceId);

private:
    std::vector<Param> makeParams() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
};

class FlangerViewModelFactory : public EffectViewModelFactory<FlangerViewModel>
{
};

class ChorusViewModel : public KnobEffectViewModel
{
    Q_OBJECT

public:
    ChorusViewModel(QObject* parent, int instanceId);

private:
    std::vector<Param> makeParams() override;
    void applyModifier(const std::function<void(EffectSettings&)>& modifier) override;
};

class ChorusViewModelFactory : public EffectViewModelFactory<ChorusViewModel>
{
};

}
