/*
 * Audacity: A Digital Audio Editor
 */
#include "modulationeffects.h"

#include <iterator>

#include "au3-command-parameters/ShuttleAutomation.h"
#include "au3-strings/TranslatableString.h"

using namespace au::effects;

// ---- Stereo Tremolo (the Nyquist "Tremolo" already exists, destructive-only)

const ComponentInterfaceSymbol TremoloEffect::Symbol { TranslatableString("effects/tremolo", "Stereo Tremolo") };

ComponentInterfaceSymbol TremoloEffect::GetSymbol() const { return Symbol; }

::TranslatableString TremoloEffect::GetDescription() const
{
    return TranslatableString("effects/tremolo", "Makes the volume rise and fall in a steady pulse");
}

ManualPageID TremoloEffect::ManualPage() const { return L"Stereo_Tremolo"; }

const EffectParameterMethods& TremoloEffect::Parameters() const
{
    static CapturedParameters<TremoloEffect, Rate, Depth, Shape, Spread> parameters;
    return parameters;
}

namespace {
const struct
{
    const ::TranslatableString name;
    TremoloSettings settings;
} kTremoloPresets[] = {
    { TranslatableString("effects/tremolo", "Gentle pulse"), { 4.0, 35.0, 0, 0.0 } },
    { TranslatableString("effects/tremolo", "Surf guitar"), { 6.5, 70.0, 0, 0.0 } },
    { TranslatableString("effects/tremolo", "Helicopter chop"), { 9.0, 100.0, 2, 0.0 } },
    { TranslatableString("effects/tremolo", "Slow swell"), { 1.0, 60.0, 1, 0.0 } },
    { TranslatableString("effects/tremolo", "Stereo shimmer"), { 5.0, 50.0, 0, 180.0 } },
};
}

RegistryPaths TremoloEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kTremoloPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage TremoloEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kTremoloPresets))) {
        return {};
    }
    GetSettings(settings) = kTremoloPresets[id].settings;
    return { nullptr };
}

// ---- Auto Pan

const ComponentInterfaceSymbol AutoPanEffect::Symbol { TranslatableString("effects/autopan", "Auto Pan") };

ComponentInterfaceSymbol AutoPanEffect::GetSymbol() const { return Symbol; }

::TranslatableString AutoPanEffect::GetDescription() const
{
    return TranslatableString("effects/autopan", "Moves the sound back and forth between the left and right speakers");
}

ManualPageID AutoPanEffect::ManualPage() const { return L"Auto_Pan"; }

const EffectParameterMethods& AutoPanEffect::Parameters() const
{
    static CapturedParameters<AutoPanEffect, Rate, Depth, Shape> parameters;
    return parameters;
}

namespace {
const struct
{
    const ::TranslatableString name;
    AutoPanSettings settings;
} kAutoPanPresets[] = {
    { TranslatableString("effects/autopan", "Slow drift"), { 0.2, 60.0, 0 } },
    { TranslatableString("effects/autopan", "Side to side"), { 0.5, 100.0, 0 } },
    { TranslatableString("effects/autopan", "Ping-pong"), { 2.0, 100.0, 2 } },
    { TranslatableString("effects/autopan", "Fast swirl"), { 6.0, 70.0, 0 } },
    { TranslatableString("effects/autopan", "Even sweep"), { 0.5, 90.0, 1 } },
};
}

RegistryPaths AutoPanEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kAutoPanPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage AutoPanEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kAutoPanPresets))) {
        return {};
    }
    GetSettings(settings) = kAutoPanPresets[id].settings;
    return { nullptr };
}

// ---- Vibrato

const ComponentInterfaceSymbol VibratoEffect::Symbol { TranslatableString("effects/vibrato", "Vibrato") };

ComponentInterfaceSymbol VibratoEffect::GetSymbol() const { return Symbol; }

::TranslatableString VibratoEffect::GetDescription() const
{
    return TranslatableString("effects/vibrato", "Makes the pitch waver up and down");
}

ManualPageID VibratoEffect::ManualPage() const { return L"Vibrato"; }

const EffectParameterMethods& VibratoEffect::Parameters() const
{
    static CapturedParameters<VibratoEffect, Rate, Depth, Spread, Mix> parameters;
    return parameters;
}

namespace {
const struct
{
    const ::TranslatableString name;
    VibratoSettings settings;
} kVibratoPresets[] = {
    { TranslatableString("effects/vibrato", "Singer"), { 5.5, 25.0, 0.0, 100.0 } },
    { TranslatableString("effects/vibrato", "Subtle warble"), { 4.0, 10.0, 0.0, 100.0 } },
    { TranslatableString("effects/vibrato", "Wobbly tape"), { 1.2, 18.0, 0.0, 100.0 } },
    { TranslatableString("effects/vibrato", "Deep wobble"), { 6.5, 60.0, 0.0, 100.0 } },
    { TranslatableString("effects/vibrato", "Wide detune"), { 3.0, 15.0, 180.0, 100.0 } },
};
}

RegistryPaths VibratoEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kVibratoPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage VibratoEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kVibratoPresets))) {
        return {};
    }
    GetSettings(settings) = kVibratoPresets[id].settings;
    return { nullptr };
}

// ---- Flanger

const ComponentInterfaceSymbol FlangerEffect::Symbol { TranslatableString("effects/flanger", "Flanger") };

ComponentInterfaceSymbol FlangerEffect::GetSymbol() const { return Symbol; }

::TranslatableString FlangerEffect::GetDescription() const
{
    return TranslatableString("effects/flanger", "A sweeping, jet-plane whoosh made from a short moving delay");
}

ManualPageID FlangerEffect::ManualPage() const { return L"Flanger"; }

const EffectParameterMethods& FlangerEffect::Parameters() const
{
    static CapturedParameters<FlangerEffect, Delay, Depth, Rate, Feedback, Spread, Mix> parameters;
    return parameters;
}

namespace {
const struct
{
    const ::TranslatableString name;
    FlangerSettings settings;
} kFlangerPresets[] = {
    { TranslatableString("effects/flanger", "Classic sweep"), { 2.5, 70.0, 0.25, 50.0, 90.0, 50.0 } },
    { TranslatableString("effects/flanger", "Jet plane"), { 3.0, 90.0, 0.1, 85.0, 90.0, 50.0 } },
    { TranslatableString("effects/flanger", "Metallic"), { 1.0, 50.0, 0.4, -80.0, 0.0, 50.0 } },
    { TranslatableString("effects/flanger", "Gentle swirl"), { 4.0, 40.0, 0.3, 20.0, 120.0, 35.0 } },
    { TranslatableString("effects/flanger", "Through zero feel"), { 0.6, 100.0, 0.15, 60.0, 0.0, 50.0 } },
};
}

RegistryPaths FlangerEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kFlangerPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage FlangerEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kFlangerPresets))) {
        return {};
    }
    GetSettings(settings) = kFlangerPresets[id].settings;
    return { nullptr };
}

// ---- Chorus

const ComponentInterfaceSymbol ChorusEffect::Symbol { TranslatableString("effects/chorus", "Chorus") };

ComponentInterfaceSymbol ChorusEffect::GetSymbol() const { return Symbol; }

::TranslatableString ChorusEffect::GetDescription() const
{
    return TranslatableString("effects/chorus", "Thickens the sound with several slightly detuned, drifting copies");
}

ManualPageID ChorusEffect::ManualPage() const { return L"Chorus"; }

const EffectParameterMethods& ChorusEffect::Parameters() const
{
    static CapturedParameters<ChorusEffect, Voices, Delay, Depth, Rate, Spread, Mix> parameters;
    return parameters;
}

namespace {
const struct
{
    const ::TranslatableString name;
    ChorusSettings settings;
} kChorusPresets[] = {
    { TranslatableString("effects/chorus", "Lush"), { 3.0, 15.0, 45.0, 0.8, 90.0, 50.0 } },
    { TranslatableString("effects/chorus", "Subtle doubling"), { 1.0, 20.0, 20.0, 0.5, 90.0, 35.0 } },
    { TranslatableString("effects/chorus", "80s guitar"), { 2.0, 8.0, 55.0, 1.2, 120.0, 50.0 } },
    { TranslatableString("effects/chorus", "Wide ensemble"), { 4.0, 25.0, 60.0, 0.4, 180.0, 55.0 } },
    { TranslatableString("effects/chorus", "Warble"), { 2.0, 12.0, 90.0, 3.0, 60.0, 50.0 } },
};
}

RegistryPaths ChorusEffect::GetFactoryPresets() const
{
    RegistryPaths names;
    for (const auto& p : kChorusPresets) {
        names.push_back(p.name.Translation());
    }
    return names;
}

OptionalMessage ChorusEffect::LoadFactoryPreset(int id, EffectSettings& settings) const
{
    if (id < 0 || id >= int(std::size(kChorusPresets))) {
        return {};
    }
    GetSettings(settings) = kChorusPresets[id].settings;
    return { nullptr };
}
