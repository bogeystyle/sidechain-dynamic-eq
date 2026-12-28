#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Plugin state helpers (CTRL-02). Message thread only: nothing here may run on the audio thread.
namespace sdeq::state {

inline constexpr int kStateVersion = 1;

// Maps state saved by an older stateVersion to the current layout. Identity for 0 and 1; this is
// where future parameter renames would be mapped. Unknown higher versions are left as is.
void migrateState (juce::ValueTree& state, int fromVersion);

// Makes every registered parameter present with a finite value: a missing PARAM child, or one whose
// "value" is not a finite number, gets the parameter's default plain value (replaceState alone would
// keep the instance's current value). Children with unregistered ids are removed.
void sanitizeAndResetAbsent (juce::ValueTree& state, juce::AudioProcessorValueTreeState& apvts);

// FNV-1a 32 over "id=%.6g;" for every parameter in registration order (plain values).
juce::uint32 stateFingerprint (juce::AudioProcessorValueTreeState& apvts);

void writeState (juce::AudioProcessorValueTreeState& apvts, juce::MemoryBlock& dest);

// Returns false, changing nothing, for a null/empty/foreign/truncated blob.
bool readState (juce::AudioProcessorValueTreeState& apvts, const void* data, int size);

} // namespace sdeq::state
