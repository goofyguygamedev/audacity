/*
* Audacity: A Digital Audio Editor
*
* daw/main: "Export effects" for the game music export (TASK-0023, ADR-0024 in .ai/DECISIONS.md).
* A track's realtime effects are baked into new SoundFont instruments: every note shape the song
* uses (pitch x loudness layer x length bucket) is rendered with the track's instrument, run through
* its effects, and stored as an unlooped sample whose tail rings out after note-off.
*   - A "variant" (one baked instrument) is one instrument + effect chain + one amount for each
*     curve-driven effect (effect curves, quantized per note). At most `maxVariants` are made.
*   - Length buckets become programs of the variant (the MIDI picks one before each note),
*     loudness layers become velocity ranges.
*   - Levels are calibrated by playing a known sample through the same synth, so baked notes
*     come out as loud as the original instrument plus its effects.
*/
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "soundfontsubset.h"

class RealtimeEffectState;

namespace notetracksynth {
class OfflineNoteRenderer;
}

namespace au::miditrack::gameexport {
enum class BakeDetail {
    Compact,
    Balanced,
    Precise,
};

struct BakeDetailSettings {
    std::vector<double> holdSeconds; //!< length buckets, ascending
    int velocityLayers = 4;
    double sampleRate = 44100.0;
};

BakeDetailSettings bakeDetailSettings(BakeDetail detail);

//! The bucket whose hold time is nearest `seconds` on a log scale
size_t lengthBucket(const std::vector<double>& holds, double seconds);
//! Which of `layers` equal velocity ranges `velocity` (1..127) is in
int velocityLayer(int velocity, int layers);
//! The velocity range of a layer, both ends included
std::pair<int, int> velocityLayerRange(int layer, int layers);
//! An effect-curve amount (0..1) as one of `levels` steps (2: 0 or 1; 3: 0, 0.5, 1)
int curveLevel(float amount, int levels);
float curveLevelAmount(int level, int levels);

// ---- Planning (pure) ---------------------------------------------------------------------------

struct BakeTrackInfo {
    std::string name;
    std::string groupKey;          //!< tracks with the same key (instrument + effects) share variants
    bool hasStaticEffects = false; //!< effects that aren't curve-driven
    size_t curveEffects = 0;       //!< curve-driven effects in its chain
};

struct BakeNote {
    size_t track = 0;
    std::vector<float> curveAmounts; //!< one per curve-driven effect of the track's chain, at the note's start
};

struct BakeVariantPlan {
    std::string groupKey;
    size_t firstTrack = 0;     //!< a track of the group (its chain is rendered)
    std::vector<int> levels;   //!< per curve-driven effect
    size_t noteCount = 0;
};

struct BakePlan {
    std::vector<BakeVariantPlan> variants;
    std::vector<int> noteVariant;   //!< per note: index into `variants`, or -1 = the dry instrument
    int curveLevels = 3;
    std::vector<std::string> warnings;
};

//! Which notes play which baked instrument, keeping at most `maxVariants`. Over the budget, effect
//! curves are first simplified to on/off, then the least used variants are dropped (their notes
//! play the nearest kept variant of the same instrument and effects, or the dry instrument).
BakePlan planBake(const std::vector<BakeTrackInfo>& tracks, const std::vector<BakeNote>& notes, int maxVariants);

// ---- Rendering -----------------------------------------------------------------------------------

//! Measures how the synth plays a baked sample (gain per velocity and layout, release slope)
class BakeCalibrator
{
public:
    explicit BakeCalibrator(double rate);
    ~BakeCalibrator();

    bool ok();
    //! Output level per unit of sample level for a note at `velocity`: a mono (centred) sample, or
    //! a channel of a hard-panned stereo pair (`side` 0 = left, 1 = right)
    double gain(bool stereo, int side, int velocity);
    //! How fast the long release that baked samples use fades, in dB per second (positive)
    double releaseDbPerSecond();

    double rate() const { return m_rate; }

private:
    bool prepare();
    std::vector<float> renderTone(int preset, int velocity, double holdSeconds, double totalSeconds, int side);

    double m_rate;
    bool m_prepared = false;
    bool m_ok = false;
    std::string m_path;
    std::unique_ptr<notetracksynth::OfflineNoteRenderer> m_renderer;
    std::map<std::tuple<bool, int, int>, double> m_gains;
    double m_release = -1.0;
};

struct BakeShape {
    int pitch = 60;
    int layer = 0;
    size_t bucket = 0;

    bool operator<(const BakeShape& o) const
    {
        return std::tie(bucket, layer, pitch) < std::tie(o.bucket, o.layer, o.pitch);
    }
};

struct BakeGroupInput {
    std::string soundFontPath;
    int bank = 0;
    int program = 0;
    std::string instrumentName;
    std::vector<std::shared_ptr<RealtimeEffectState> > states; //!< the chain (track, then master)
    std::vector<bool> curveDriven;                              //!< per state
    BakeDetailSettings detail;                                  //!< holdSeconds may be one value (drums)
    double tailSeconds = 4.0;
};

struct BakeVariantRequest {
    std::vector<float> amounts;            //!< per state of the chain
    std::vector<BakeShape> shapes;         //!< distinct
    std::map<int, int> layerVelocity;      //!< the velocity each layer is rendered at
    std::string presetName;
};

struct BakedVariant {
    std::shared_ptr<SoundFontFile> font;   //!< one preset per used bucket
    std::vector<size_t> presetBuckets;     //!< preset i plays bucket presetBuckets[i]
    std::map<BakeShape, double> shapeSeconds;
    size_t samples = 0;                    //!< sample channels written
    size_t bytes = 0;                      //!< PCM bytes
    double seconds = 0.0;                  //!< audio length of all its samples
    int effectStages = 0;                  //!< effects that ran (some may fail to load)
};

struct BakeGroupResult {
    bool ok = false;
    bool cancelled = false;
    std::string error;
    std::vector<BakedVariant> variants;    //!< same order as the requests
    double gainScale = 1.0;                //!< the samples were scaled by this (<= 1) to fit 16 bits
};

//! Renders every requested variant of one instrument + chain. `step` is called after each note
//! shape; it returns false to cancel.
BakeGroupResult renderBakeGroup(const BakeGroupInput& input, const std::vector<BakeVariantRequest>& requests, BakeCalibrator& calibrator,
                                const std::function<bool()>& step);
}
