#include "plugin/ParameterLayout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>

namespace sdeq::params {
namespace {

using Bool = juce::AudioParameterBool;
using Choice = juce::AudioParameterChoice;
using Float = juce::AudioParameterFloat;
using Range = juce::NormalisableRange<float>;

constexpr int kVersionHint = 1;

juce::ParameterID makeId (std::string_view id)
{
    return juce::ParameterID { toJuceString (id), kVersionHint };
}

// 0.1 dB steps, no skew. JUCE's own interval snap computes start + 0.1f * round (...) in float, so
// values such as 0 dB come out as 3.6e-07 and an idle band no longer nulls. The custom snap function
// below rounds to the nearest tenth in double and clamps (never -0.0f). The conversions stay linear.
// The interval member is kept (0.1f) because AudioParameterFloat derives its decimals from it.
Range tenthDbRange (float start, float end)
{
    Range range (start, end, Range::ValueRemapFunction {}, Range::ValueRemapFunction {},
                 [] (float lo, float hi, float v)
                 {
                     const auto tenth = static_cast<float> (std::round (static_cast<double> (v) * 10.0) / 10.0);
                     const auto clamped = std::clamp (tenth, lo, hi);
                     return clamped == 0.0f ? 0.0f : clamped;
                 });
    range.interval = 0.1f;
    return range;
}

// Continuous, skewed so that `centre` sits at the middle of the control (JUCE 9 has no withCentre).
Range centredRange (float start, float end, float centre)
{
    Range range (start, end, 0.0f);
    range.setSkewForCentre (centre);
    return range;
}

std::unique_ptr<juce::AudioProcessorParameterGroup> makeBandGroup (int bandIndex)
{
    const auto number = juce::String (bandIndex + 1);
    const auto bandName = "Band " + number;
    const auto id = [bandIndex] (std::string_view suffix)
    {
        return juce::ParameterID { bandParamId (bandIndex, suffix), kVersionHint };
    };
    const auto name = [&bandName] (const char* what) { return bandName + " " + what; };

    auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("band" + number, bandName, " | ");

    group->addChild (std::make_unique<Bool> (id (kOn), name ("On"), false));
    group->addChild (std::make_unique<Choice> (id (kType), name ("Type"),
                                               juce::StringArray { "Bell", "Low Shelf", "High Shelf" }, 0));
    group->addChild (std::make_unique<Float> (id (kFreq), name ("Freq"), centredRange (20.0f, 20000.0f, 1000.0f),
                                              kDefaultBandFreqHz[static_cast<std::size_t> (bandIndex)]));
    group->addChild (std::make_unique<Float> (id (kQ), name ("Q"), centredRange (0.1f, 18.0f, 1.0f), 1.0f));
    group->addChild (std::make_unique<Float> (id (kGain), name ("Gain"), tenthDbRange (-24.0f, 24.0f), 0.0f));
    group->addChild (std::make_unique<Float> (id (kThresh), name ("Threshold"), tenthDbRange (-80.0f, 0.0f), -30.0f));
    group->addChild (std::make_unique<Float> (id (kRatio), name ("Ratio"), centredRange (1.0f, 100.0f, 4.0f), 4.0f));
    group->addChild (std::make_unique<Float> (id (kMaxCut), name ("Max Cut"), tenthDbRange (0.0f, 24.0f), 6.0f));
    group->addChild (std::make_unique<Float> (id (kAttack), name ("Attack"), centredRange (0.0f, 500.0f, 20.0f), 10.0f));
    group->addChild (std::make_unique<Float> (id (kRelease), name ("Release"), centredRange (5.0f, 5000.0f, 150.0f), 150.0f));
    group->addChild (std::make_unique<Choice> (id (kKey), name ("Key"), juce::StringArray { "Internal", "External" }, 0));
    group->addChild (std::make_unique<Bool> (id (kDetFollow), name ("Detector Follows Band"), true));
    group->addChild (std::make_unique<Float> (id (kDetFreq), name ("Detector Freq"), centredRange (20.0f, 20000.0f, 1000.0f), 1000.0f));

    return group;
}

} // namespace

juce::String bandParamId (int bandIndex0to3, std::string_view suffix)
{
    return "b" + juce::String (bandIndex0to3 + 1) + "_" + toJuceString (suffix);
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<Bool> (makeId (kBypass), "Bypass", false));
    layout.add (std::make_unique<Float> (makeId (kOutputGain), "Output Gain", tenthDbRange (-24.0f, 24.0f), 0.0f));

    // Frozen from the first build: ID, version hint, name and choices (AU parameter ID 1236319578).
    layout.add (std::make_unique<Choice> (makeId (kMonitor), "Monitor",
                                          juce::StringArray { "Main", "Sidechain", "Main + Sidechain" }, 0));

    for (int band = 0; band < kNumBands; ++band)
        layout.add (makeBandGroup (band));

    return layout;
}

} // namespace sdeq::params
