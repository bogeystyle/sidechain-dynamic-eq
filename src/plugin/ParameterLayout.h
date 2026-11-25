#pragma once

#include <array>
#include <string_view>

#include <juce_audio_processors/juce_audio_processors.h>

namespace sdeq::params {

inline constexpr int kNumBands = 4;

// Global parameter IDs. These are frozen once plan 03's golden-layout test lands: hosts and
// saved sessions key on them (and on the versionHint, always 1).
inline constexpr std::string_view kBypass { "bypass" };
inline constexpr std::string_view kOutputGain { "output_gain" };
inline constexpr std::string_view kMonitor { "monitor" };

// Per-band ID suffixes. The full ID is "b<1..4>_<suffix>", see bandParamId().
inline constexpr std::string_view kOn { "on" };
inline constexpr std::string_view kType { "type" };
inline constexpr std::string_view kFreq { "freq" };
inline constexpr std::string_view kQ { "q" };
inline constexpr std::string_view kGain { "gain" };
inline constexpr std::string_view kThresh { "thresh" };
inline constexpr std::string_view kRatio { "ratio" };
inline constexpr std::string_view kMaxCut { "maxcut" };
inline constexpr std::string_view kAttack { "attack" };
inline constexpr std::string_view kRelease { "release" };
inline constexpr std::string_view kKey { "key" };
inline constexpr std::string_view kDetFollow { "detfollow" };
inline constexpr std::string_view kDetFreq { "detfreq" };

// Band N's default frequency (index 0..3).
inline constexpr std::array<float, 4> kDefaultBandFreqHz { 100.0f, 400.0f, 2500.0f, 8000.0f };

// string_view (a literal here) -> juce::String. Message thread and constructors only: it allocates.
inline juce::String toJuceString (std::string_view sv)
{
    return juce::String::fromUTF8 (sv.data(), static_cast<int> (sv.size()));
}

// "b" + (bandIndex0to3 + 1) + "_" + suffix. Message thread and constructors only: it allocates.
juce::String bandParamId (int bandIndex0to3, std::string_view suffix);

// bypass, output_gain, monitor, then groups band1..band4 of 13 parameters each (55 in total).
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace sdeq::params
