# Phase 4: Plugin Integration & First Logic Test - Pattern Map

**Mapped:** 2026-11-24
**Files analyzed:** 17
**Analogs found:** 14 / 17 (non-git project; tracked-source gate N/A, all analogs are working-tree source)

## File Classification

| New/Modified File | Role | Data Flow | Closest Analog | Match |
|---|---|---|---|---|
| `src/plugin/PluginProcessor.{h,cpp}` (modify) | processor | request-response (audio) | itself (Phase 1) | exact |
| `src/plugin/ParameterLayout.{h,cpp}` | config | transform | `PluginProcessor.cpp:15-17` (monitor param) | role-match |
| `src/plugin/ParamMap.h` | utility | transform | `src/plugin/MonitorMix.h` (pure inline, header-only) | role-match |
| `src/plugin/Smoothing.h` | utility | transform | `src/plugin/MonitorMix.h` | role-match |
| `src/plugin/PluginState.{h,cpp}` | service | file-I/O (state blob) | none in repo | none |
| `src/plugin/KeyProbe.{h,cpp}` | service | event-driven | `PluginProcessor.cpp` os_log use | partial |
| `src/dsp/DynamicEqEngine.h` (IN-01, IN-04 doc) | model | transform | itself | exact |
| `CMakeLists.txt` (modify) | config | - | itself, lines 45-66 | exact |
| `tests/CMakeLists.txt` (modify) | config | - | itself | exact |
| `tests/plugin_layout_matrix_test.cpp`, `plugin_nokey_test.cpp` | test | transform | `tests/dyn_engine_invariance_test.cpp` | role-match |
| `tests/plugin_params_golden_test.cpp` + `tests/golden/params.golden` | test | transform | `tests/layout_rules_test.cpp` | role-match |
| `tests/plugin_state_test.cpp`, `plugin_bypass_gain_test.cpp`, `plugin_smoothing_test.cpp`, `plugin_host_props_test.cpp` | test | transform | `tests/layout_rules_test.cpp` + `dyn_engine_invariance_test.cpp` | role-match |
| `tests/dyn_engine_keypresence_test.cpp` | test | transform | `tests/dyn_engine_invariance_test.cpp` | exact |
| `tests/alloc_counter.cpp` / `plugin_rt_safety_test.cpp` | test | - | none | none |
| `scripts/validate-pluginval.sh` | script | batch | `scripts/verify-au.sh` | exact |
| `docs/PHASE4-LOGIC-PROTOCOL.md`, `docs/PHASE4-DECISIONS.md` | doc | - | `docs/AU-IDS.md` | partial |

## Pattern Assignments

### `src/plugin/PluginProcessor.cpp` (modify)

**Existing constructor, buses and monitor param** (lines 8-18) - keep `{ "monitor", 1 }` EXACTLY (AU ID 1236319578); replace `addParameter(monitor=new...)` with an APVTS built from `createParameterLayout()` that still contains `monitor`:
```cpp
SidechainEQAudioProcessor::SidechainEQAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(),
                                      SDEQ_SIDECHAIN_DEFAULT_ON != 0))
{
    addParameter (monitor = new juce::AudioParameterChoice (
                      { "monitor", 1 }, "Monitor",
                      juce::StringArray { "Main", "Sidechain", "Main + Sidechain" }, 0));
}
```
Member `juce::AudioParameterChoice* monitor` (PluginProcessor.h:35) becomes cached `std::atomic<float>*` pointers (anti-pattern: `getRawParameterValue` in processBlock). NB: APVTS must be constructed in the init list (needs `*this`); BusesProperties stays as the base init.

**Key-presence rule and bus access** (processBlock, lines 40-52) - reuse verbatim, then add engine process before `applyMonitor` (monitor override runs before output gain):
```cpp
juce::ScopedNoDenormals noDenormals;
auto main = getBusBuffer (buffer, true, 0);
auto sidechain = getBusBuffer (buffer, true, 1);
const auto* scBus = getBus (true, 1);
const int numSidechain = (scBus != nullptr && scBus->isEnabled()) ? sidechain.getNumChannels() : 0;
sdeq::applyMonitor (static_cast<sdeq::MonitorMode> (monitor->getIndex()),
                    main.getArrayOfWritePointers(), main.getNumChannels(),
                    sidechain.getArrayOfReadPointers(), numSidechain, buffer.getNumSamples());
```
Pass `key=nullptr` when `numSidechain==0`.

**Layout predicate** (lines 33-38, keep): delegates to `sdeq::isSupportedLayout(mainIn, mainOut, sc)`.

**Logging** (line 4, 22): `#include <os/log.h>`; `os_log (OS_LOG_DEFAULT, "SDEQ ...")`. Only in prepareToPlay / message thread; never in processBlock.

**Header changes** (PluginProcessor.h): `getStateInformation/setStateInformation` currently empty inline (lines 32-33) - move to .cpp; add `getBypassParameter()` override; `getTailLengthSeconds() { return 0.0; }` stays (line 23); never call `setLatencySamples`. `createPluginFilter()` (cpp end) is where `KeyProbeLogger` Timer is started.

---

### `src/plugin/ParameterLayout.{h,cpp}` (config, transform)

**Analog:** `PluginProcessor.cpp:15-17` for ParameterID form `{ "id", 1 }` + `juce::StringArray` choices; RESEARCH.md lines 179-188 for float/group shape; the 55-ID table is RESEARCH.md lines 329-356 (copy IDs/ranges/defaults from it, do not invent).
```cpp
using P = juce::ParameterID;
layout.add (std::make_unique<juce::AudioParameterBool> (P { "bypass", 1 }, "Bypass", false));
auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("band1", "Band 1", " | ");
g->addChild (std::make_unique<juce::AudioParameterFloat> (
    P { "b1_freq", 1 }, "Band 1 Freq",
    juce::NormalisableRange<float> (20.0f, 20000.0f, 0.0f, 1.0f).withCentre (1000.0f), 100.0f));
```
Confirm `withCentre` spelling in JUCE 9 header first. IDs as `constexpr std::string_view`. Choice order is ABI (monitor, type, key): append only.

### `src/plugin/ParamMap.h`, `Smoothing.h` (utility, transform)

**Analog:** `src/plugin/MonitorMix.h` - header-only, `namespace sdeq`, `inline ... noexcept`, no JUCE dependency, doc comment per function stating edge cases (lines 1-20). Target type `sdeq::dsp::BandParams` (Band.h:15-32, plain doubles, `operator==` defaulted so unchanged params no-op in `Band::setParams`). Engine API (DynamicEqEngine.h:23-39): `prepare(sr)`, `setBandParams(band, params)`, `setNoKeyPolicy(NoKeyPolicy::UseInternal)`, `process(main, numMain, key, numKey, numSamples, grTrace=nullptr)`. Keep ParamMap free of JUCE types (take floats) so tests need no APVTS.

### `src/plugin/PluginState.{h,cpp}`, `KeyProbe.{h,cpp}`

PluginState: no analog; use RESEARCH.md skeleton lines 190-205 (copyState, stateVersion, `copyXmlToBinary`/`getXmlFromBinary`, pure `migrate`, `resetAbsentParamsToDefault`). KeyProbe: no timer/atomics analog; use relaxed `std::atomic` stores in processBlock, logger on message thread via `os_log` as in PluginProcessor.cpp:22.

---

### `CMakeLists.txt` (modify)

**Analog:** itself. Existing (lines 45-66):
```cmake
target_sources(SidechainEQ PRIVATE src/plugin/PluginProcessor.cpp)   # add new .cpp files here
target_include_directories(SidechainEQ PRIVATE src)
target_link_libraries(SidechainEQ
    PRIVATE juce::juce_audio_utils            # add: sdeq_dsp  (IN-02)
    PUBLIC juce::juce_recommended_config_flags ...)
add_library(sdeq_dsp STATIC src/dsp/Svf.cpp src/dsp/Band.cpp src/dsp/DynamicEqEngine.cpp)
target_compile_options(sdeq_dsp PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
```
`sdeq_dsp` is defined AFTER SidechainEQ; `target_link_libraries` by name is fine regardless of order. Keep pure helpers (ParamMap, Smoothing, PluginState migrate) header-only/JUCE-free where possible so `sdeq_tests` can include them with `src` on the include path.

### `tests/CMakeLists.txt` (modify)

**Analog:** itself (lines 7-16):
```cmake
add_executable(sdeq_tests smoke_test.cpp layout_rules_test.cpp ... dyn_engine_robust_test.cpp)
target_include_directories(sdeq_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sdeq_tests PRIVATE sdeq_dsp Catch2::Catch2WithMain)
catch_discover_tests(sdeq_tests DISCOVERY_MODE PRE_TEST)
```
Tests needing the processor (layout matrix, nokey, bypass, rt_safety) need JUCE: put them in a separate `sdeq_plugin_tests` executable linked to `SidechainEQ` (shared-code target) + `sdeq_dsp` + Catch2, with its own `catch_discover_tests(... DISCOVERY_MODE PRE_TEST)`. Test names must carry the `plugin_` prefix so `ctest -R "plugin_"` works (Catch names are test-case strings: `TEST_CASE("plugin_layout_matrix ...")`). Keep the `alloc_counter` operator-new replacement in its own executable/TU so it does not affect the rest. Golden file path via `target_compile_definitions(... SDEQ_GOLDEN_DIR="${PROJECT_SOURCE_DIR}/tests/golden")`.

### Plugin tests (test, transform)

**Analog A (structure):** `tests/layout_rules_test.cpp` lines 1-12: project include first, then `<catch2/catch_test_macros.hpp>`, header comment naming the requirement, `static_assert` for compile-time contracts, `TEST_CASE("area: behaviour")` with `CHECK`/`CHECK_FALSE`.

**Analog B (engine oracle + block-split invariance):** `tests/dyn_engine_invariance_test.cpp` lines 1-35:
```cpp
#include "dsp/DynamicEqEngine.h"
#include "dsp_test_utils.h"
#include "dyn_test_utils.h"
namespace {
using sdeq::dsp::BandParams; using sdeq::dsp::DynamicEqEngine; using sdeq::dsp::FilterType;
using Chans = std::vector<std::vector<float>>;
struct Run { Chans out; Chans gr; };
BandParams mk (FilterType type, double f, double q, double gain, double thr, double ratio,
               double maxCut, double attack, double release, bool ext, double detHz = 0.0) { ... }
```
Reuse `mk(...)` shape and `Chans` helpers for `dyn_engine_keypresence` (extend this file or copy it) and for the "settled processor == direct engine" oracle. `tests/dsp_test_utils.h` provides noise/tone generators and `sdeq::test` helpers (RNG, measurement); `dyn_test_helpers.h:runBand` is the per-sample driver pattern.

**Layout matrix:** use RESEARCH.md lines 207-218 (`setBusesLayout`, `setRateAndBufferSizeDetails`, `prepareToPlay`, buffer sized `max(totalIn,totalOut)`), construct `SidechainEQAudioProcessor` directly (no MessageManager; probe logger only started in `createPluginFilter`). Block sizes for invariance: 1, 7, 16, 64, 480, 4096.

### `scripts/validate-pluginval.sh` (script, batch)

**Analog:** `scripts/verify-au.sh` lines 1-25 - copy header, `set -euo pipefail`, `ROOT` resolution, `fail()/pass()` helpers, bundle discovery:
```bash
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
fail() { echo "FAIL $1: $2" >&2; exit 1; }
pass() { echo "PASS $1"; }
if [ "$#" -ge 1 ]; then DEST="$1"; else
    BUNDLE="$(cat "$ROOT/build/au-bundle-path.txt")"
    DEST="$HOME/Library/Audio/Plug-Ins/Components/$(basename "$BUNDLE")"
fi
[ -d "$DEST" ] || fail bundle "$DEST not found"
mkdir -p "$ROOT/build"
```
Then call `pluginval --strictness-level 5 --output-dir build/pluginval "$DEST"` (flag spelling from `--help`, RESEARCH.md line 245 area); exit 0 = pass. pluginval binary downloaded into `tools/pluginval/` (untrusted, separate dir, verify sha256).

---

## Shared Patterns

### Real-time safety (processBlock)
Source: `PluginProcessor.cpp:40-52` + RESEARCH.md Anti-Patterns. No alloc, locks, `os_log`, `String`, `ValueTree`, `getRawParameterValue` in processBlock; cache `std::atomic<float>*` in ctor; fixed `std::array` scratch (dry copy); `juce::ScopedNoDenormals` first line.

### Header-only pure helper style
Source: `src/plugin/MonitorMix.h` / `LayoutRules.h`: `#pragma once`, `namespace sdeq`, `inline ... noexcept`, documented edge cases, constexpr where possible (`static_assert(sdeq::isSupportedLayout(1,1,2))`).

### Compile-time channel contract (IN-02)
Add in processor .cpp: `static_assert (DynamicEqEngine::kMaxChannels == 2 && kMaxAudioChannels == DynamicEqEngine::kMaxChannels && kMaxKeyChannels == DynamicEqEngine::kMaxChannels)`; add `#include <cstddef>` in DynamicEqEngine.h. IN-01: delete `sampleRate_` (DynamicEqEngine.h:47) and its assignment in `prepare`. IN-04: doc comment above `process` (DynamicEqEngine.h:34-37) per RESEARCH.md "Other items".

### Warnings
`sdeq_dsp` is built with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`; new JUCE-free headers included by it or by tests should also be clean under those flags (explicit `static_cast` between double/float/int).

### Test conventions
Catch2 3.16.1, `TEST_CASE("plugin_xxx: ...")`, `PRE_TEST` discovery, floats compared with explicit tolerances or bit-exact where the plan says so.

## No Analog Found

| File | Role | Data Flow | Reason |
|---|---|---|---|
| `src/plugin/PluginState.{h,cpp}` | service | state I/O | Phase 1 state functions are empty stubs |
| `src/plugin/KeyProbe.{h,cpp}` | service | event-driven | no Timer/atomic probe exists; use RESEARCH.md "Key probe design" |
| `tests/alloc_counter.cpp` | test | - | no global operator-new replacement exists; RESEARCH.md lines 220-224 |
| `tests/golden/params.golden` + dump helper | test | - | no golden-file tests exist yet |

## Metadata

**Analog search scope:** src/plugin, src/dsp, tests, scripts, root CMakeLists.txt
**Files read:** PluginProcessor.{h,cpp}, CMakeLists (root, tests), MonitorMix.h, Band.h, DynamicEqEngine.h, layout_rules_test.cpp, dyn_engine_invariance_test.cpp (head), dyn_test_helpers.h (head), verify-au.sh (head), RESEARCH.md sections
**Extraction date:** 2026-11-24
