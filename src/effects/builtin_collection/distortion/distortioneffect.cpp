/*
 * Audacity: A Digital Audio Editor
 */
#include "distortioneffect.h"

#include "framework/global/types/number.h"

bool operator==(const EffectDistortionSettings& a, const EffectDistortionSettings& b)
{
    return a.mTableChoiceIndx == b.mTableChoiceIndx
           && a.mDCBlock == b.mDCBlock
           && muse::is_equal(a.mThreshold_dB, b.mThreshold_dB)
           && muse::is_equal(a.mNoiseFloor, b.mNoiseFloor)
           && muse::is_equal(a.mParam1, b.mParam1)
           && muse::is_equal(a.mParam2, b.mParam2)
           && a.mRepeats == b.mRepeats;
}
