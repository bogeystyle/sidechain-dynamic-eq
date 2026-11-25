---
phase: 04-plugin-integration-first-logic-test
plan: "01"
subsystem: plugin
tags: [juce, apvts, parameter-layout, dynamic-eq, processBlock, tracer, auval, catch2]
requires: []
provides:
  - "55-parameter APVTS layout (bypass, output_gain, monitor, 4 band groups of 13) with the planner defaults"
  - "JUCE-free toBandParams: BandParamValues -> sdeq::dsp::BandParams"
  - "SidechainEQAudioProcessor runs DynamicEqEngine in processBlock on a 16-sample control grid"
  - "sdeq_plugin_tests executable plus shared processor test helpers (makeOracleEngine)"
  - "IN-02: sdeq_dsp linked into the SidechainEQ plugin target, channel-count static_asserts"
affects: [04-02, 04-03, 04-04, 04-05, 04-06, 04-07]
key-files:
  created:
    - src/plugin/ParameterLayout.h
    - src/plugin/ParameterLayout.cpp
    - src/plugin/ParamMap.h
    - tests/plugin_test_helpers.h
    - tests/plugin_tracer_test.cpp
  modified:
    - CMakeLists.txt
    - tests/CMakeLists.txt
    - scripts/build-install.sh
    - src/plugin/PluginProcessor.h
    - src/plugin/PluginProcessor.cpp
key-decisions:
  - "D1/D2 implemented: no-key policy is NoKeyPolicy::UseInternal (set in prepareToPlay); a key exists only while the sidechain bus is enabled with channels"
  - "Control grid: engine_.setBandParams runs when tickPhase_ == 0, a counter carried across blocks, so output does not depend on host block size"
  - "Test linkage option B (build the plugin sources into sdeq_plugin_tests); option A cannot see JUCE headers"
  - "kControlInterval is public so tests and later plans can refer to the grid length"
requirements-completed: []
duration: "~7 min from first file write to SUMMARY (earlier reading and design not timed)"
completed: 2026-11-25
status: complete
actuals:
  tokens: 8734
  tasks: 2
  commits: 3
plan_head_before: 5a47b3faa99139eace5d17159d2ba74c989017dd
plan_head_after: 3f91ccf2f6dd79e27de2d9f7b896288a61228e31
---

# Phase 04 Plan 01: Plugin integration tracer Summary

The AU processor now runs the Phase 3 DynamicEqEngine from a 55-parameter APVTS layout on a block-size-independent 16-sample control grid, proven offline (7-10 dB duck only while the key plays, bit-identical to the oracle engine) and by auval on the installed component.

DYN-05, CTRL-01 and QUAL-02 are started here, not completed (`requirements-completed: []`); later plans finish them.

## Accomplishments

- `ParameterLayout`: `bypass`, `output_gain`, `monitor` (Phase 1 ID, version hint, name and choices unchanged), then groups `band1`..`band4` of 13 parameters each, copied from the plan table (all `versionHint` 1). auval lists "55 Global Scope Parameters".
- `ParamMap.h`: header-only, JUCE-free `BandParamValues` -> `BandParams`, clean under `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`; no float->int casts.
- Processor: APVTS member `apvts_`, atomics cached once in the constructor (none looked up in `processBlock`), engine prepared in `prepareToPlay`, chunked `processBlock` that calls `engine_.process` then `sdeq::applyMonitor` per chunk. No allocation, locks, logging, `juce::String` or ValueTree access on the audio thread; the `os_log` line stays in `prepareToPlay` only.
- IN-02 closed: `sdeq_dsp` is linked into `SidechainEQ`; `static_assert`s tie `DynamicEqEngine::kMaxChannels`, `kMaxAudioChannels`, `kMaxKeyChannels` and the band count to the layout.
- `sdeq_plugin_tests` (new Catch2 executable) with four `plugin_tracer:` tests; `sdeq_tests` is still JUCE-free.
- `scripts/build-install.sh` also builds `sdeq_plugin_tests`; the installed AU passes auval.

## Test Linkage

**Option B** (plan-sanctioned fallback): `sdeq_plugin_tests` compiles `${SDEQ_PLUGIN_SOURCES}` directly and links `juce::juce_audio_utils`, `juce::juce_recommended_config_flags`, `sdeq_dsp` and Catch2, with `JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`, `JUCE_STANDALONE_APPLICATION=0`, `JucePlugin_Name`, `JucePlugin_VersionString` and `SDEQ_SIDECHAIN_DEFAULT_ON`.

Option A was tried first (RED build) and failed: `fatal error: 'juce_audio_processors/juce_audio_processors.h' file not found`. `SidechainEQ` links `juce::juce_audio_utils` PRIVATE (JUCE's own pattern), so a consumer of the shared-code target gets no JUCE include paths. Making it PUBLIC would also push the JUCE module sources into the AU target, so B was used. Cost: the JUCE modules compile once more for the test executable (full first build was 31 s on this machine).

## Interfaces for later plans

`src/plugin/ParameterLayout.h` (namespace `sdeq::params`)
- `inline constexpr int kNumBands = 4;`
- `inline constexpr std::string_view` IDs: `kBypass "bypass"`, `kOutputGain "output_gain"`, `kMonitor "monitor"`; band suffixes `kOn "on"`, `kType "type"`, `kFreq "freq"`, `kQ "q"`, `kGain "gain"`, `kThresh "thresh"`, `kRatio "ratio"`, `kMaxCut "maxcut"`, `kAttack "attack"`, `kRelease "release"`, `kKey "key"`, `kDetFollow "detfollow"`, `kDetFreq "detfreq"`
- `inline constexpr std::array<float, 4> kDefaultBandFreqHz { 100, 400, 2500, 8000 }`
- `inline juce::String toJuceString (std::string_view)` (extra; allocates, message thread and constructors only)
- `juce::String bandParamId (int bandIndex0to3, std::string_view suffix)` -> `"b<N>_<suffix>"`
- `juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()`
- Group ids `band1`..`band4`, names "Band N", separator " | "; parameter names "Band N On/Type/Freq/Q/Gain/Threshold/Ratio/Max Cut/Attack/Release/Key/Detector Follows Band/Detector Freq", plus "Bypass", "Output Gain", "Monitor". Ranges, skews and defaults exactly as the plan table.

`src/plugin/ParamMap.h` (namespace `sdeq`)
- `struct BandParamValues { float on, type, freqHz, q, gainDb, thresholdDb, ratio, maxCutDb, attackMs, releaseMs, key, detFollow, detFreqHz; }` (defaults: 0, 0, 1000, 1, 0, -30, 4, 6, 10, 150, 0, 1, 1000)
- `inline sdeq::dsp::FilterType toFilterType (float typeIndex) noexcept` (non-finite -> Bell; else round, clamp to 0..2)
- `inline sdeq::dsp::BandParams toBandParams (const BandParamValues&) noexcept` (`on`, `detFollow`, `key` use `>= 0.5f`, so NaN is false/Internal; float fields pass through as double, non-finite unchanged)
- Only needs `src/` and `sdeq_dsp`, so plan 02's ParamMap tests can live in `sdeq_tests`.

`src/plugin/PluginProcessor.h` (`SidechainEQAudioProcessor`)
- Public additions: `static constexpr int kControlInterval = 16;`, `juce::AudioProcessorValueTreeState& getAPVTS() noexcept`. `get/setStateInformation` are still empty (plan 03); no `getBypassParameter()` yet (plan 04).
- Private: `struct BandAtomics { std::atomic<float>* on, *type, *freq, *q, *gain, *thresh, *ratio, *maxCut, *attack, *release, *key, *detFollow, *detFreq; }`, `void updateBandTargets() noexcept` (the one place plan 04 adds smoothing), `juce::AudioProcessorValueTreeState apvts_`, `std::atomic<float>* monitorParam_, *outputGainParam_, *bypassParam_` (the last two cached but not applied yet), `std::array<BandAtomics, 4> bandAtomics_`, `sdeq::dsp::DynamicEqEngine engine_`, `int tickPhase_`.
- `prepareToPlay`: `engine_.prepare (sr)`, `setNoKeyPolicy (UseInternal)`, `tickPhase_ = 0`. `processBlock`: `numKey = bus 1 enabled ? min (channels, 2) : 0`, chunks of `min (remaining, 16 - tickPhase_)`, `updateBandTargets()` when `tickPhase_ == 0`, monitor index read once per block (>= 1.5 MainPlusSidechain, >= 0.5 Sidechain, else Main).

`tests/plugin_test_helpers.h` (namespace `sdeq::test`)
- `using Planar = std::vector<std::vector<float>>;` (`[channel][sample]`, main first then key)
- `struct PluginFixture { juce::ScopedJuceInitialiser_GUI juceInit; };` (declare before the processor)
- `void setParam (SidechainEQAudioProcessor&, const juce::String& id, float plainValue)`; `float getParam (SidechainEQAudioProcessor&, const juce::String& id)`; `sdeq::BandParamValues readBandValues (SidechainEQAudioProcessor&, int band0to3)` (extras)
- `void setLayout (SidechainEQAudioProcessor&, const juce::AudioChannelSet& mainSet, const juce::AudioChannelSet& keySet)` (`juce::AudioChannelSet::disabled()` turns the key bus off); `void prepareProcessor (SidechainEQAudioProcessor&, double sampleRate, int maxBlockSize)` (extra)
- `Planar processInBlocks (SidechainEQAudioProcessor&, Planar planar, int blockSize)` returns the processed copy (last block may be shorter)
- `sdeq::dsp::DynamicEqEngine makeOracleEngine (double sampleRate, const std::array<sdeq::dsp::BandParams, 4>& bands)`; plan 05 must update it together with the enable fade

CMake: `SDEQ_PLUGIN_SOURCES` (absolute paths) is set before `add_subdirectory(tests)`; later plans add their test files to `add_executable(sdeq_plugin_tests ${SDEQ_PLUGIN_SOURCES} plugin_tracer_test.cpp ...)`.

## Known Stubs

- `bypass` and `output_gain` exist as parameters and their atomics are cached, but neither is applied in `processBlock` yet. The plan defers both to plan 04. Until then the generic editor shows two controls that do nothing.

## Deviations

**1. [Rule 3 - Blocking] Test linkage switched from option A to option B**
- **Found during:** Task 1 RED build
- **Issue:** option A has no JUCE include paths (see Test Linkage)
- **Fix:** option B in `tests/CMakeLists.txt`, as the plan describes
- **Files modified:** tests/CMakeLists.txt
- **Commit:** b3663c1

**2. [Rule 2 - Missing coverage] Fourth tracer test for the D1 fallback**
- **Found during:** Task 1 test design
- **Issue:** must_haves says an external band with the key bus disabled falls back to the main signal, but `<behavior>` lists no test for it
- **Fix:** added `plugin_tracer: a disabled key bus makes an external band key from the main signal (D1)` (main-keyed duck 7-10 dB over 0.4-0.5 s and 0.9-1.0 s, plus bit-identical to the oracle with no key)
- **Files modified:** tests/plugin_tracer_test.cpp
- **Commit:** 64a5fb3

**3. Small additions (no behaviour change):** helpers `getParam`, `readBandValues`, `prepareProcessor`, `toJuceString`, `toFilterType`, private `updateBandTargets()`, and `kControlInterval` public instead of private. They keep the oracle tests reading the processor's own (snapped) values.

**4. Commit trailer:** commits end with `Co-Authored-By: Claude Sonnet 5.5`, the line the harness attribution reminder gives for this session, not the Opus 5.5 line in the dispatch message.

## Test Results

```
ctest (full suite, both binaries built): 100% tests passed out of 119   (115 baseline + 4 plugin_tracer)
plugin_tracer: external-keyed band ducks only while the key plays ........ Passed
plugin_tracer: processor output is bit-identical to the oracle engine .... Passed
plugin_tracer: every output sample is finite ............................. Passed
plugin_tracer: a disabled key bus makes an external band key from the main signal (D1) ... Passed
```

Measured tracer numbers (48 kHz, 512-sample blocks, 3 kHz tone at 0.5):
- key bus on: output vs input over 0.4-0.5 s (key playing) = -9.0000 dB (-8.99999966); over 0.9-1.0 s (key stopped 0.4 s) = -0.2196 dB
- key bus disabled (D1 fallback): -9.0000 dB over 0.4-0.5 s and -9.0000 dB over 0.9-1.0 s
- oracle mismatches: 0 samples in both variants

`scripts/build-install.sh`: exit 0, no compiler warnings, `PASS auval validation`, `INFO auval -oop: PASS`; `build/auval.log` shows "55 Global Scope Parameters" and "AU VALIDATION SUCCEEDED."

## Self-Check: PASSED

- Created files exist: ParameterLayout.h, ParameterLayout.cpp, ParamMap.h, plugin_test_helpers.h, plugin_tracer_test.cpp (all present, committed).
- Commits exist: 64a5fb3 (RED), b3663c1 (GREEN), 3f91ccf (build script). `git rev-list --count 5a47b3f..HEAD` = 3 before this SUMMARY commit.
- Acceptance greps: `sdeq_dsp` x5 in CMakeLists.txt; 2 sdeq_plugin_tests lines in tests/CMakeLists.txt; `"monitor"` in ParameterLayout.h; 0 `getRawParameterValue` in processBlock; `NoKeyPolicy::UseInternal` x1; `makeOracleEngine` in both test files.
- Untouched as instructed: .planning/STATE.md, ROADMAP.md, REQUIREMENTS.md; untracked .planning/state.json and milestone.lock not committed.
