# Phase 1: Toolchain & Logic Spike - Research

**Researched:** 2026-11-18
**Domain:** JUCE 9.0.5 AUv2 build on Command Line Tools (CMake + Ninja), ad-hoc signing, AU registration/cache, Logic Pro 11 Side Chain menu
**Confidence:** MEDIUM-HIGH for build/sign/validate mechanics (read from JUCE source and probed on this machine); MEDIUM for "Logic accepts it" (only the manual spike can prove that)

<user_constraints>
## User Constraints (no CONTEXT.md exists - taken from the plan-phase orchestrator prompt, ROADMAP.md and STATE.md)

### Locked Decisions
- Plan WITHOUT a discuss-phase. The planner picks defaults (plugin display name, AU manufacturer/subtype codes) and LISTS THEM FOR REVIEW by Charlie.
- Charlie performs ALL in-Logic checks manually (checkpoint pauses with a checklist). Claude does not drive Logic.
- Stack (STATE.md [Init]): AUv2 via JUCE 9.0.5, CMake + CPM, Ninja on Command Line Tools with Xcode as fallback. ROADMAP success criterion 5: CMake + CPM + JUCE 9.0.5 pinned, Catch2 smoke test green under `ctest`, AGPLv3 license, `.gitignore`.
- Go/no-go (ROADMAP): "If the CLT build fails within the time-box, install Xcode and continue. If Logic won't show the Side Chain menu, stop and re-plan before any DSP work."
- Machine facts: macOS 14.3.1 Sonoma, Apple Silicon arm64, Logic Pro 11.0.1 at "/Applications/Logic Pro X.app", GarageBand installed, Apple clang 15 via Command Line Tools ONLY (no Xcode), Homebrew present, no cmake/ninja yet, Python 3.13, empty `~/Library/Audio/Plug-Ins/Components`.

### Claude's Discretion
- Plugin display name, AU manufacturer/subtype codes (research recommends; planner lists for review).
- Sidechain bus default-enabled flag (`true` vs `false`): "Try both" per ROADMAP; research gives the order and procedure.
- Probe design, script layout, how to bootstrap cmake/ninja.

### Deferred Ideas (OUT OF SCOPE)
- Any DSP, parameters/state design, custom UI, spectrum (Phases 2-7); pluginval and CI (Phases 4/8); GarageBand check (Phase 8); VST3/AUv3/Windows; notarization/Developer ID; x86_64/universal builds.
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|------------------|
| HOST-01 | AUv2 effect (`aufx`, arm64) built from CLI with frozen codes | `juce_add_plugin(... FORMATS AU AU_MAIN_TYPE kAudioUnitType_Effect ...)`; explicit codes (JUCE default PLUGIN_CODE is random); CLT SDK pre-flight passed; no Rez step exists in JUCE 9 |
| HOST-02 | Ad-hoc signed, installed to `~/Library/Audio/Plug-Ins/Components`, `auval -v aufx <sub> <manuf>` passes | JUCE signs only when its copy step is enabled; use explicit `codesign --force --deep --sign -` in the install script; `auval` output/exit-code format captured on this machine |
| HOST-03 | Loads in Logic 11.0.1 on a stereo track | Manual checklist; evidence ladder if it fails (cache, duplicate copies, signature, `AU_SANDBOX_SAFE`) |
| HOST-04 | Side Chain menu appears and routes a track | Declare sidechain as 2nd input bus (NoiseGate pattern); JUCE AU wrapper calls `enableAllBuses()`; probe param makes routed audio audible |
| HOST-05 | One-command script resets AU cache and reinstalls | Verified cache paths on this machine; registrar runs as the user (no sudo); `auval -a` is unusable here (hangs), use `auval -l` / `-v` |
| HOST-06 | Mono or stereo main + disabled/mono/stereo sidechain loads | JUCE's AU channel probing holds the sidechain at its current layout while varying main in/out: `isBusesLayoutSupported` must treat sidechain independently of main |
</phase_requirements>

## Project Constraints (from .claude/CLAUDE.md and ~/.claude/CLAUDE.md)

- Tech: C++ with JUCE (AU target). Host acceptance environment: Logic Pro 11 on Apple Silicon.
- Real-time safety: no allocation, locks or logging on the audio thread (applies to the probe's `processBlock`; diagnostics only in `prepareToPlay`).
- Process: TDD for code (RED, GREEN, REFACTOR); each phase ends in something testable; one phase at a time; verify before declaring done (run the real check, show output).
- Cost: subagent token use well under 1M per workflow; cheapest capable model per subagent.
- GSD workflow enforcement: repo edits go through GSD commands (execute-phase), not ad hoc.
- Give a time estimate up front for anything over 2 minutes; if a build or test is quiet for 3 minutes, check it is still running; set a ~5 minute status check for long runs.
- Commits: one clean commit per PR; confirm before rewriting pushed history; no ticket tracker is configured.

## Summary

The CLT-only build risk in earlier research is smaller than assumed. JUCE 9.0.5 no longer generates AU resource forks, so the `Rez` step that STACK.md worried about does not exist: JUCE's own CMake scripts contain no `Rez` reference, and BREAKING_CHANGES.md records "Resource forks are no longer generated for Audio Unit plug-ins." The AU registers through the `AudioComponents` Info.plist entry, and JUCE bundles Apple's AudioUnitSDK (`modules/juce_audio_plugin_client/AU/AudioUnitSDK`). A pre-flight on this machine found the system frameworks a JUCE AU build normally links (AudioUnit, AudioToolbox, CoreAudio, CoreAudioKit, CoreMIDI, Accelerate, AppKit, QuartzCore, Carbon, CoreServices, Security) and the headers `AudioUnit/AudioUnit.h`, `AudioToolbox/AUComponent.h`, `CoreAudioKit/AUViewController.h` present in the Command Line Tools SDK (14.4); that this is the complete set JUCE needs is not proven until the first build. The AU format itself needs only the Ninja generator; AUv3 (not used) is the only format that needs Xcode. A CLT-only failure is therefore unlikely, and Xcode would not fix the failure classes that actually happen (cache, signing, bus layout).

The real environment risk is different: Homebrew no longer builds bottles for macOS 14 (cmake and ninja have bottles only for arm64 sequoia/tahoe/golden_gate/linux), so `brew install cmake ninja` would compile from source on an unsupported Tier 3 configuration. Recommended bootstrap: pinned PyPI wheels (`cmake==4.4.5`, `ninja==1.13.2`, the versions STACK.md named) in a project-local venv, behind a human-verify checkpoint because the package-legitimacy seam rated both SUS (heuristics only: freshness and unknown download stats; both projects are 10+ years old under the scikit-build org). First-party GitHub release binaries are the alternative.

Three source-verified facts resolve the open questions. (1) The sidechain default flag: JUCE's AU wrapper calls `juceFilter->enableAllBuses()` at construction ("audio units do not have a notion of enabled or un-enabled buses"), so the `true`/`false` default is largely moot for AUv2; JUCE's own NoiseGate example uses the default (`true`); the historic forum failures were stale Logic caches or an over-strict `isBusesLayoutSupported`, not the flag. (2) Mono support: the AU wrapper derives supported channel configs by varying only main bus 0 while leaving the sidechain at its current (enabled, stereo) layout, so a predicate that couples sidechain width to main width silently removes mono. (3) Signing: JUCE ad-hoc signs only when its copy step is enabled, and only if `codesign --verify` fails; do an explicit `codesign --force --deep --sign -` in the install script and verify, instead of relying on that.

**Primary recommendation:** Build with `FORMATS AU`, explicit codes, `COPY_PLUGIN_AFTER_BUILD FALSE`; one script does configure, build, ad-hoc sign, verify (`lipo`, `codesign`, plist, `auval`), install; a second script resets caches and reinstalls; a 3-way "Monitor" choice parameter (Main / Sidechain / Main+Sidechain) on the generic editor is the audible probe; time-box the CLT build and record the go/no-go in a decision file.

### Corrections to prior project research (planner must apply)

| Prior claim (file) | Finding | Source |
|---|---|---|
| "Install CMake/Ninja from Homebrew" (STACK.md, SUMMARY.md) | No Sonoma bottle; Tier 3 | `brew install --dry-run ninja` output; formulae.brew.sh bottle tags |
| Rez needed / present on CLT (STACK.md Q2) | JUCE 9 has no Rez/resource-fork step | JUCE CMake scripts, BREAKING_CHANGES.md:3064 |
| Sidechain default `true` vs `false` conflict | AU wrapper enables all buses at construction | AU_1.mm:122-123 |
| `project(... LANGUAGES C CXX OBJCXX)` (STACK.md skeleton) | JUCE's own example and root use default/`C CXX`; OBJCXX not needed | examples/CMake/AudioPlugin/CMakeLists.txt, CMakeLists.txt:37 |
| `FORMATS AU Standalone` | Use `FORMATS AU` only in Phase 1 (fewer variables; Standalone cannot test sidechain) | judgment |
| `auval -a` in reset script (PITFALLS #2) | Hangs >4 min here (instantiates every AU incl. Waves shell); use `auval -l` and `auval -v` | probe on this machine |
| CPM `gh:juce-framework/JUCE#9.0.5` | Correct: `#` means GIT_TAG; `@9.0.5` would look for tag `v9.0.5` (does not exist) | CPM.cmake:461-462, 717-719; ls-remote |

## Architectural Responsibility Map

(This phase has no web tiers; tiers here are build, scripts, plugin, OS, host.)

| Capability | Primary Tier | Secondary Tier | Rationale |
|------------|-------------|----------------|-----------|
| Dependency pinning (JUCE, Catch2, CPM) | Build system (CMake/CPM) | - | Tag-pinned, reproducible, no IDE |
| AU identity (type/subtype/manufacturer/version) | Build system (`juce_add_plugin` generates Info.plist) | OS AU registry | Codes live in one place (CMake); scripts read them back from the built plist |
| Ad-hoc sign + install + verify | Shell scripts | JUCE POST_BUILD (only if copy step on) | Explicit and testable; ordering is deterministic |
| AU registration and cache | macOS (AudioComponentRegistrar, `~/Library/Caches/AudioUnitCache`) | Logic Plug-In Manager | Reset script manipulates; nothing to code |
| Bus-layout policy | Plugin core (pure predicate, unit-tested) | JUCE AU wrapper channel probing | Offline testable with Catch2 |
| Sidechain monitor probe | Plugin audio thread (`processBlock`) | Generic editor (message thread) | Makes routed audio audible |
| Side Chain menu and routing | Host (Logic) | - | Plugin only declares the second input bus |
| Validation | `auval` + `ctest` (automated) | Logic checklist (manual) | `auval` does not exercise sidechain routing |

## Standard Stack

### Core
| Library | Version | Purpose | Why Standard |
|---------|---------|---------|--------------|
| JUCE | 9.0.5, tag `9.0.5`, commit `d60b7a78030661574a615b586d9325ba7a7fa7dd` (2026-11-02) [VERIFIED: git ls-remote + clone `git log -1`] | AUv2 wrapper, sidechain buses, generic editor | Project decision; tag has no `v` prefix |
| CMake | 4.4.5 via PyPI wheel (Kitware first-party 4.5.0 and Homebrew 4.5.0 exist) [VERIFIED: pypi.org JSON, GitHub API, formulae.brew.sh] | Build config | JUCE needs 3.22+; JUCE docs: use a CMake newer than the toolchain [CITED: docs/CMake API.md:8-10] |
| Ninja | 1.13.2 via PyPI wheel (`macosx_10_9_universal2`); first-party `ninja-mac.zip` v1.13.2 [VERIFIED: pypi.org JSON, GitHub API] | Generator | Works on CLT; Xcode generator not needed for AU |
| CPM.cmake | v0.43.2, vendored at `cmake/CPM.cmake`, sha256 `49a3bef91ceb65bb66d57255e12d1ffd22abc2f6408fa9fe4534c544a2f232aa`, 46027 bytes [VERIFIED: downloaded release asset, `shasum -a 256`] | Dependency fetch | Vendor the file; no download at configure time |
| Catch2 | v3.16.1, peeled commit `08092139210881f01a34e60c5f2fd6afa0ea4024` [VERIFIED: git ls-remote `^{}`] | Smoke + unit tests | `Catch2::Catch2WithMain`, `catch_discover_tests` |
| Apple clang / SDK | clang 15.0.0 (clang-1500.3.9.4), CLT 15.3.0.0.1.1708646388, SDK 14.4 [VERIFIED: probe] | Compiler | C++20 supported; Phase 1 code needs only C++17 |

### Supporting
| Tool | Version | Purpose | When to Use |
|------|---------|---------|-------------|
| `auval` | 1.10.0 (system) [VERIFIED: `auval -h`] | AU validation | Gate in verify script; never `-comp`, never `-a` here |
| `codesign`, `lipo`, `plutil`/PlistBuddy, `ditto`, `xattr` | system | Sign, arch check, plist read, copy, xattr strip | install/verify scripts |
| `os_log` (`<os/log.h>`) | system | Layout diagnostics from `prepareToPlay` | Optional evidence of the layouts Logic picks |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| PyPI wheels in venv | First-party Kitware `cmake-4.5.0-macos-universal.tar.gz` + `ninja-mac.zip` v1.13.2 (GitHub releases) | No PyPI trust question, but needs checksum + unpack code in the bootstrap script |
| PyPI wheels | `brew install cmake ninja` | Tier 3: no bottle, compiles from source, unsupported; avoid |
| `COPY_PLUGIN_AFTER_BUILD FALSE` + script install | `COPY_PLUGIN_AFTER_BUILD TRUE` | One-liner, JUCE verifies and re-signs on failure, but sign state unverified and `reset-au.sh` needs an install function anyway |
| Tag pin | SHA pin in `GIT_TAG` | SHA defeats `GIT_SHALLOW` (full clone); record the SHA in docs instead |
| Xcode fallback | Xcode 15.4 | [ASSUMED] newest Xcode that runs on macOS 14.3.1 (16 needs 14.5+); same compiler as CLT 15.3, so it adds little |

**Installation (bootstrap, one-time, behind human-verify checkpoint):**
```bash
python3 -m venv .venv-tools
.venv-tools/bin/python -m pip install "cmake==4.4.5" "ninja==1.13.2"
.venv-tools/bin/cmake --version && .venv-tools/bin/ninja --version
```
Scripts prepend `.venv-tools/bin` to PATH when present.

**Version verification (done this session):** `git ls-remote --tags` confirmed `9.0.5` (JUCE), `v3.16.1` (Catch2), `v0.43.2` (CPM) exist; PyPI JSON: cmake latest 4.4.5, ninja 1.13.2, both with macOS universal2 wheels.

## Package Legitimacy Audit

Seam run: `gsd-tools query package-legitimacy check --ecosystem pypi cmake ninja`.

| Package | Registry | Age | Downloads | Source Repo | Verdict | Disposition |
|---------|----------|-----|-----------|-------------|---------|-------------|
| cmake | PyPI | 10 yrs (first upload 2016-11-09, 115 releases; latest published 2026-11-14) | unknown (seam could not fetch) | github.com/scikit-build/cmake-python-distributions; Homepage cmake.org | SUS (reasons: too-new, unknown-downloads) | Flagged - planner must add `checkpoint:human-verify` before install |
| ninja | PyPI | 11 yrs (first upload 2015-02-04, 25 releases) | unknown (seam could not fetch) | github.com/scikit-build/ninja-python-distributions; Download URL github.com/ninja-build/ninja/releases | SUS (reason: unknown-downloads) | Flagged - planner must add `checkpoint:human-verify` before install |
| JUCE, Catch2, CPM.cmake | GitHub tags via CPM (not npm/PyPI/crates) | - | - | juce-framework/JUCE, catchorg/Catch2, cpm-cmake/CPM.cmake | Not covered by the seam | Verified by `git ls-remote`; tags and SHAs recorded above |

**Packages removed due to SLOP verdict:** none
**Packages flagged SUS:** `cmake`, `ninja` (PyPI). The SUS reasons are freshness/telemetry heuristics; corroboration is the 10+ year history and the scikit-build org repos. Checkpoint content: confirm both PyPI project pages link to the repos above, then install pinned versions. No `postinstall` exists for wheels. If Charlie declines, use the first-party GitHub binaries (Alternatives).

## Architecture Patterns

### System Architecture Diagram

```
 cmake/ninja (venv)           scripts/build-install.sh                       macOS                         Logic Pro 11
 ------------------           ------------------------                       -----                         ------------
 CPM -> JUCE 9.0.5 -+
 CPM -> Catch2 -----+--> cmake -G Ninja (Release, arm64, target 12.0)
                    |        |
                    |        v
                    |   ninja: SidechainEQ_AU  --> build/SidechainEQ_artefacts/Release/.../SidechainDynamicEQ.component
                    |        |                      (Info.plist AudioComponents: aufx / Sdeq / Chrl / version)
                    |        v
                    |   xattr -cr ; codesign --force --deep --sign - ; codesign --verify ; lipo -archs == arm64
                    |        |
                    |        v
                    |   ditto -> ~/Library/Audio/Plug-Ins/Components/   --> AudioComponentRegistrar registers
                    |        |                                              (cache: ~/Library/Caches/AudioUnitCache)
                    |        v                                                       |
                    |   auval -v aufx Sdeq Chrl  (exit 0 + "AU VALIDATION SUCCEEDED.")  |
                    |                                                                   v
 ctest -> sdeq_tests (Catch2, no plugin linked) <---- LayoutRules.h (pure predicate)    Plug-In Manager validates
                                                           |                            Side Chain menu appears (2nd input bus)
 scripts/reset-au.sh: remove bundle -> clear AudioUnitCache -> killall -9 registrar      track A -> plugin(main) ; track B -> plugin(sidechain)
                      -> reinstall -> auval -l / -v                                      Monitor: Main | Sidechain | Main+Sidechain
```

### Recommended Project Structure
```
CMakeLists.txt                 # flags, CPM, JUCE, plugin target, include(CTest), add_subdirectory(tests)
cmake/CPM.cmake                # vendored v0.43.2 (hash above)
src/plugin/PluginProcessor.{h,cpp}   # bus layout, probe, generic editor
src/plugin/LayoutRules.h       # pure, JUCE-free: isSupportedLayout(mainIn, mainOut, sidechain)
src/dsp/                       # empty placeholder; Phase 2+ (JUCE-free static lib)
tests/CMakeLists.txt, smoke_test.cpp, layout_rules_test.cpp
scripts/bootstrap-toolchain.sh build-install.sh verify-au.sh reset-au.sh
docs/AU-IDS.md                 # FROZEN codes + version policy
docs/PHASE1-DECISIONS.md       # toolchain verdict, signing verdict, sidechain-flag verdict, Xcode decision
LICENSE (AGPLv3 text)  .gitignore  README.md (minimal)
```

### Suggested plan breakdown (planner decides)
1. **01-01 Skeleton + toolchain + test harness:** bootstrap script (+ SUS checkpoint), CPM vendoring, CMake skeleton, Catch2 smoke test green, LICENSE, .gitignore. Time-boxed configure of JUCE.
2. **01-02 Pass-through AU:** TDD `LayoutRules.h`, processor + probe, `build-install.sh`, `verify-au.sh`, `AU-IDS.md`; ends at `auval` PASS. CLT go/no-go decision recorded here.
3. **01-03 Reset script + Logic checkpoint:** `reset-au.sh`, Charlie's checklist (below), `PHASE1-DECISIONS.md`, sidechain `true`/`false` A/B only if the menu is missing after a verified clean reset.

### Pattern 1: Plugin target (canonical, from JUCE's own example)
```cmake
cmake_minimum_required(VERSION 3.22)

# Before project(): macOS settings. 12.0 matches JUCE 9's Projucer default (BREAKING_CHANGES.md:89-105).
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "")
project(SidechainEQ VERSION 0.1.0)            # default languages C CXX, as in JUCE's example
set(CMAKE_CXX_STANDARD 20)                    # escape hatch: 17 if JUCE trips on Apple clang 15 libc++
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(cmake/CPM.cmake)
CPMAddPackage(NAME JUCE GITHUB_REPOSITORY juce-framework/JUCE GIT_TAG 9.0.5 GIT_SHALLOW TRUE)  # tag has no 'v'
include(CTest)                                # top level, so `ctest --test-dir build` sees subdirectory tests

juce_add_plugin(SidechainEQ
    COMPANY_NAME "Charlie"                    # REVIEW: AU display name becomes "<COMPANY_NAME>: <PLUGIN_NAME>"
    PLUGIN_MANUFACTURER_CODE Chrl             # REVIEW + FREEZE
    PLUGIN_CODE Sdeq                          # REVIEW + FREEZE (never leave default: it is random per configure)
    FORMATS AU
    AU_MAIN_TYPE kAudioUnitType_Effect
    PLUGIN_NAME "Sidechain Dynamic EQ"
    PRODUCT_NAME "SidechainDynamicEQ"         # no spaces: simpler script paths
    BUNDLE_ID com.chrl.sidechaindynamiceq     # REVIEW placeholder
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE             # install via scripts/build-install.sh (sign first)
    NEEDS_WEB_BROWSER FALSE NEEDS_CURL FALSE)

target_sources(SidechainEQ PRIVATE src/plugin/PluginProcessor.cpp)
target_include_directories(SidechainEQ PRIVATE src)
target_compile_definitions(SidechainEQ PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(SidechainEQ
    PRIVATE juce::juce_audio_utils
    PUBLIC  juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Let scripts find the bundle without guessing the artefacts path (genex used by JUCE itself, JUCEUtils.cmake:1311 and 1235)
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/au-bundle-path.txt" CONTENT "$<TARGET_BUNDLE_DIR:SidechainEQ_AU>")

add_subdirectory(tests)
```
Build with `-DCMAKE_BUILD_TYPE=Release` (single-config Ninja: no build type means Debug-like JUCE asserts; never test a Debug AU in Logic). Target for the AU: `SidechainEQ_AU` (JUCEUtils.cmake:1221 `set(target_name ${shared_code_target}_${kind})`); `SidechainEQ_All` builds all formats.

### Pattern 2: Bus declaration + layout rule + probe (JUCE NoiseGate pattern, mono-safe)
```cpp
// src/plugin/LayoutRules.h  -- pure, JUCE-free, unit-tested in Catch2 (HOST-06)
#pragma once
namespace sdeq {
constexpr bool isSupportedLayout (int mainIn, int mainOut, int sidechain) noexcept
{
    return mainIn == mainOut && (mainIn == 1 || mainIn == 2)       // main: mono or stereo, in == out
        && (sidechain == 0 || sidechain == 1 || sidechain == 2);   // sidechain: disabled/mono/stereo, INDEPENDENT of main
}
}
```
```cpp
// PluginProcessor.cpp (API details [ASSUMED] from training; the compiler is the check)
SidechainEQAudioProcessor::SidechainEQAudioProcessor()
    : AudioProcessor (BusesProperties()
          .withInput  ("Input",     juce::AudioChannelSet::stereo())
          .withOutput ("Output",    juce::AudioChannelSet::stereo())
          .withInput  ("Sidechain", juce::AudioChannelSet::stereo()))   // 3rd arg defaults to true, as in NoiseGate
{
    addParameter (monitor = new juce::AudioParameterChoice ({ "monitor", 1 }, "Monitor",
                      juce::StringArray { "Main", "Sidechain", "Main + Sidechain" }, 0));   // default = transparent pass-through
}

bool SidechainEQAudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const int sc = l.inputBuses.size() > 1 ? l.inputBuses.getReference (1).size() : 0;   // size() == 0 when disabled
    return sdeq::isSupportedLayout (l.getMainInputChannelSet().size(), l.getMainOutputChannelSet().size(), sc);
}

void SidechainEQAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int mode = monitor->getIndex();                 // 0 Main, 1 Sidechain, 2 Main + Sidechain
    if (mode == 0) return;                                // in-place main in == main out

    auto main = getBusBuffer (buffer, true, 0);
    auto sc   = getBusBuffer (buffer, true, 1);
    const auto* scBus = getBus (true, 1);
    const int nSc = (scBus != nullptr && scBus->isEnabled()) ? sc.getNumChannels() : 0;
    const int n = buffer.getNumSamples();

    for (int ch = 0; ch < main.getNumChannels(); ++ch)
    {
        auto* out = main.getWritePointer (ch);
        if (nSc == 0) { if (mode == 1) juce::FloatVectorOperations::clear (out, n); continue; }   // no SC: Sidechain mode is silent
        const auto* in = sc.getReadPointer (juce::jmin (ch, nSc - 1));                            // mono SC feeds both channels
        if (mode == 1) juce::FloatVectorOperations::copy (out, in, n); else juce::FloatVectorOperations::add (out, in, n);
    }
}
// Also: getTailLengthSeconds() = 0.0, latency 0, acceptsMidi/producesMidi false, hasEditor true,
//       createEditor() = new juce::GenericAudioProcessorEditor (*this), empty state methods are fine for the spike.
// Optional evidence: in prepareToPlay only, os_log (OS_LOG_DEFAULT, "SDEQ sr=%.0f block=%d mainIn=%d mainOut=%d sc=%d", ...)
//   watch with: log stream --predicate 'eventMessage CONTAINS "SDEQ"' --level info
```
Why this shape: JUCE's AU wrapper builds the AU's supported channel list by replacing only `inputBuses[0]` and `outputBuses[0]` with each candidate set while the sidechain keeps its current layout, then calling `checkBusesLayoutSupported` (juce_AU_Shared.h:395-448). Because `enableAllBuses()` runs first, "mono main + stereo sidechain" is probed; a predicate that rejects it drops mono from the AU's channel configs and Logic cannot load it on a mono track.

Build-stamp trick (optional, [ASSUMED] to show in Logic's preset menu): return `"Build 0.1.1"` from `getProgramName (0)` so Charlie can see which build Logic loaded.

### Pattern 3: One-command install and reset (outline; planner writes the scripts)
```bash
# scripts/build-install.sh  (set -euo pipefail; quote every path; PATH="$ROOT/.venv-tools/bin:$PATH")
cmake -S "$ROOT" -B "$ROOT/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
cmake --build "$ROOT/build" --target SidechainEQ_AU
BUNDLE="$(cat "$ROOT/build/au-bundle-path.txt")"
DEST="$HOME/Library/Audio/Plug-Ins/Components/$(basename "$BUNDLE")"
rm -rf "$DEST" && ditto "$BUNDLE" "$DEST"
xattr -cr "$DEST"                                   # BEFORE signing (detritus breaks codesign)
codesign --force --deep --sign - "$DEST"            # ad-hoc seal of the installed bundle
codesign --verify --deep --strict --verbose=2 "$DEST"
# then scripts/verify-au.sh "$DEST"
```
```bash
# scripts/verify-au.sh "$DEST"   -- codes are READ from the plist, never hard-coded
exe="$DEST/Contents/MacOS/$(basename "$DEST" .component)"
[ "$(lipo -archs "$exe")" = "arm64" ]                                     # HOST-01
type=$(/usr/libexec/PlistBuddy -c 'Print :AudioComponents:0:type' "$DEST/Contents/Info.plist")
sub=$(/usr/libexec/PlistBuddy -c 'Print :AudioComponents:0:subtype' "$DEST/Contents/Info.plist")
man=$(/usr/libexec/PlistBuddy -c 'Print :AudioComponents:0:manufacturer' "$DEST/Contents/Info.plist")
# assert aufx/Sdeq/Chrl == docs/AU-IDS.md; codesign -dvv output contains Signature=adhoc
perl -e 'alarm 120; exec @ARGV' auval -v "$type" "$sub" "$man" | tee build/auval.log   # exit 0 and
grep -q 'AU VALIDATION SUCCEEDED' build/auval.log                                     # HOST-02
auval -l | grep -cE "$type +$sub +$man"                                                # expect exactly 1 registration
```
```bash
# scripts/reset-au.sh  (refuse to run while Logic is open: pgrep -x "Logic Pro X")
rm -rf "$HOME/Library/Audio/Plug-Ins/Components/SidechainDynamicEQ.component"
find "$HOME/Library/Caches/AudioUnitCache" -mindepth 1 -maxdepth 1 -exec rm -rf {} + 2>/dev/null || true
rm -f  "$HOME/Library/Caches/com.apple.audiounits.cache"      # older flat location (absent on this machine; harmless)
killall -9 AudioComponentRegistrar 2>/dev/null || true         # runs as the user: no sudo (verified via ps)
sleep 2 ; # reinstall (reuse the install+sign function), then auval -l and auval -v
```
Cache tiers: the default reset above also forces Logic to rescan every Audio Unit on next launch (this machine has Waves, Melodyne, Serum, Vital, Guitar Rig, Keyscape, Auto-Tune components in `/Library/Audio/Plug-Ins/Components`, so expect a slow first launch). Offer `--light` (remove bundle, kill registrar, reinstall, `auval -v`, skip deleting `AudioUnitCache`) for iteration; document that `--full` is the "no manual cache surgery" path for success criterion 4.

Escalation ladder when Logic still shows an old build or "failed validation": (1) bump `VERSION` patch + `reset-au.sh`; (2) Plug-In Manager: select plugin, "Reset & Rescan Selection"; (3) Logic Pro > Settings > Plug-In Manager > "Full Audio Unit Reset", relaunch Logic [CITED: support.apple.com/en-us/122179]; (4) delete stray duplicate copies (`.component`, `.appex`, stray `.app`), empty Trash, reboot.

### Pattern 4: Catch2 + CPM + ctest, no plugin linked
```cmake
# tests/CMakeLists.txt  (include(CTest) is already at top level)
CPMAddPackage("gh:catchorg/Catch2@3.16.1")                  # VERSION 3.16.1 -> GIT_TAG v3.16.1 by CPM default
list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/extras")  # required for include(Catch) under FetchContent/CPM [CITED: Catch2 docs]
include(Catch)
add_executable(sdeq_tests smoke_test.cpp layout_rules_test.cpp)
target_include_directories(sdeq_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sdeq_tests PRIVATE Catch2::Catch2WithMain)
catch_discover_tests(sdeq_tests DISCOVERY_MODE PRE_TEST)    # safe on Ninja AND the Xcode fallback (docs: required there on Apple Silicon)
```
```cpp
// tests/smoke_test.cpp
#include <catch2/catch_test_macros.hpp>
TEST_CASE ("toolchain smoke") { REQUIRE (1 + 1 == 2); }
// tests/layout_rules_test.cpp: RED first (HOST-06 matrix)
#include "plugin/LayoutRules.h"
TEST_CASE ("layout rules") {
    for (int main : { 1, 2 }) for (int sc : { 0, 1, 2 }) REQUIRE (sdeq::isSupportedLayout (main, main, sc));  // sidechain independent of main
    REQUIRE_FALSE (sdeq::isSupportedLayout (1, 2, 0));  REQUIRE_FALSE (sdeq::isSupportedLayout (6, 6, 0));
    REQUIRE_FALSE (sdeq::isSupportedLayout (2, 2, 3));
}
```
Run: `ctest --test-dir build --output-on-failure` (seconds; Catch2 compiles in under a minute).

### Anti-Patterns to Avoid
- **Coupling sidechain channel count to main** in `isBusesLayoutSupported` (breaks mono; see above).
- **Relying on `COPY_PLUGIN_AFTER_BUILD` for signing:** JUCE signs only inside that step, and only if `codesign --verify` fails.
- **`auval -comp`** (Component Manager, unsupported on arm64) and **`auval -a`** (instantiates every AU; hung here).
- **Debug builds in Logic**; **file/dialog/network work in the constructor** (Logic sandboxes plugins on Apple Silicon).
- **Hard-coding AU codes in scripts**; read them from the built Info.plist so CMake is the single source.
- **`brew install cmake ninja`** on this macOS version.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| AU Info.plist / registration | Custom plist or resource fork | `juce_add_plugin` (writes `AudioComponents`: name, factoryFunction, manufacturer, type, subtype, version) | JUCE 9 has no Rez step; plist keys generated in juce_PlistOptions.cpp:334-344 |
| AU version integer | Manual hex | `VERSION` in `project()`/`juce_add_plugin` | JUCE derives it from the first 3 version segments |
| Test discovery | Custom ctest registration | `catch_discover_tests` | Maintained, handles listing |
| Parameter UI for probe | Custom editor | `juce::GenericAudioProcessorEditor` | Zero UI work in Phase 1 |
| Dependency fetching | Own download logic | CPM.cmake (vendored, hash-pinned) | Cache, tags |
| AU validation | Own checks | `auval` (+ `-oop` informational) | Apple's reference validator |

## Common Pitfalls

### Pitfall 1: Homebrew cmake/ninja on Sonoma
**What goes wrong:** `brew install` compiles from source or errors. **Why:** "Homebrew no longer builds bottles for this configuration ... Tier 3". **Avoid:** venv wheels (or first-party binaries). **Warning sign:** brew compiles cmake for minutes.

### Pitfall 2: Default PLUGIN_CODE is random
**What goes wrong:** every reconfigure yields a "new" AU; Logic shows duplicates. **Avoid:** pass both codes; freeze in `docs/AU-IDS.md`. Rules from JUCE: manufacturer has at least one upper-case letter; plugin code exactly one upper-case letter; GarageBand wants upper-case first, lower-case rest (`Chrl`, `Sdeq` comply).

### Pitfall 3: CPM and JUCE's tag
JUCE tags have no `v` prefix. `gh:juce-framework/JUCE@9.0.5` makes CPM look for `v9.0.5` and fail. Use `GIT_TAG 9.0.5` or `#9.0.5`.

### Pitfall 4: Mono silently unsupported
See Pattern 2. **Warning sign:** Logic offers the plugin on stereo tracks but not mono, or `auval` fails its 1-channel test.

### Pitfall 5: Stale cache, duplicate copies, `auval -a` hang
Forum evidence: a rescan did not fix a missing Side Chain menu; renaming the plugin did, which points at a stale cached channel configuration [CITED: forum.juce.com/t/where-is-my-sidechain-chooser/26256, thread dated Feb 2018, MEDIUM]. Keep exactly one installed copy; use `auval -l` to check registration (fast, 767 lines here) and `auval -v` for validation.

### Pitfall 6: Signing order and false alarms
`xattr -cr` before `codesign`; sign the installed copy; verify after copy. `spctl --assess` rejecting an ad-hoc bundle is expected and not a failure signal for locally built plugins [ASSUMED]. JUCE's own `-adhoc_codesign` linker flag is applied only for the Xcode generator on arm64 (JUCEUtils.cmake:1510-1516), so under Ninja the bundle's signature state comes from the default linker behavior plus JUCE's conditional step: do not assume, verify.

### Pitfall 7: Evidence that a locally built AU can pass `auval` yet fail in Logic
A Logic 11.0.1 / macOS 14.7 forum report: the plugin passed `auval` but failed in Logic until a signed installer built on another machine was used; the author also noted `auval` scanned the whole drive and old builds conflicted [CITED: forum.juce.com/t/testing-in-logic-pro/63755, MEDIUM; cause unresolved]. Treat "auval PASS" as necessary, not sufficient; the Logic checklist is the gate.

### Pitfall 8: Deployment target set after `project()`
Ignored. Set `CMAKE_OSX_DEPLOYMENT_TARGET` before `project()` or on the command line.

### Pitfall 9: Catch2 discovery when binaries are unsigned
Under the Xcode generator on Apple Silicon default discovery fails; `DISCOVERY_MODE PRE_TEST` avoids it [CITED: Catch2 docs/cmake-integration.md].

## Time-box and go/no-go (question 8)

Estimates (all [ASSUMED] unless noted): first configure with JUCE fetch 1-3 min (network-bound); first Release build of a minimal JUCE AU on Apple Silicon 1-4 min; incremental builds seconds; `auval` on a JUCE AU seconds (Apple's AUDynamicsProcessor took 0.346 s total here [VERIFIED]). If any step is quiet for 3 minutes, check the process (Charlie's rule).

Time-box for the CLT-only build: stop and decide after 2 hours of wall-clock, or after 3 diagnosed failures that all point at missing Xcode components, whichever is first. Record the decision in `docs/PHASE1-DECISIONS.md`.

| Signal | Class | Action |
|---|---|---|
| `juce_add_plugin` unknown / JUCE not found / git clone error | Fixable config | Fix CPM/network; check tag `9.0.5` |
| `xcrun: error` / invalid developer directory / empty `CMAKE_OSX_SYSROOT` | Fixable config | `xcode-select -p`; pass `-DCMAKE_OSX_SYSROOT="$(xcrun --show-sdk-path)"`; reinstall CLT if broken |
| "AudioUnit plugin code identifiers invalid" / `Manu`-style code errors | Fixable config | Fix codes (rules above) |
| C++20 errors inside JUCE headers on Apple clang 15 | Fixable config | Drop to `CMAKE_CXX_STANDARD 17` |
| `auval` FAIL (layouts, latency/tail, params) | Our code | Fix processor; Xcode irrelevant |
| Logic: no menu, "failed validation", old behavior | Cache/signing/bus | Escalation ladder; Xcode irrelevant |
| `fatal error: '<Framework>/<Header>.h' file not found` for a system framework | CLT insufficient (pre-flight says unlikely: all frameworks present) | Xcode fallback |
| A JUCE step requires `xcodebuild`, `actool`, `ibtool` or the Xcode generator for AU | CLT insufficient | Xcode fallback |
| Link failures on libc++/SDK paths after `xcode-select -r` and CLT reinstall | CLT insufficient | Xcode fallback |

Xcode fallback ([ASSUMED] Xcode 15.4 is the newest that installs on macOS 14.3.1): same scripts keep working because CMake follows `xcode-select`; keep the Ninja generator (use `-G Xcode` only if needed, and then Catch2 `PRE_TEST` discovery is mandatory). Record the verdict either way.

## Sidechain default flag: procedure (question 4)

1. Build with JUCE's default (`true`, identical to NoiseGate), `isBusesLayoutSupported` as in Pattern 2, clean reset (`reset-au.sh --full`), version bump.
2. If the Side Chain menu is present: record "true works; wrapper enables all buses anyway". The `false` variant is then optional: ROADMAP says "try both", it costs about 10 minutes of Charlie's time (flip constant, bump version, `reset-au.sh --full`, re-run checklist steps 1-3), and it adds a recorded data point; planner decides. If both show the menu, keep `true` (matches JUCE's example) and close the question.
3. If the menu is missing: first re-verify cache hygiene (duplicate copies, Plug-In Manager "Full Audio Unit Reset"), and check that `auval -v` passes. Only then flip a single compile-time constant to `false`, bump the version, `reset-au.sh --full`, retest, record the result.
4. If both fail with a clean cache: stop and re-plan (ROADMAP go/no-go). Do not start DSP.

Evidence quality: JUCE source (HIGH) says the wrapper enables all buses; forum posts are anecdotal (MEDIUM): one 2018 post speculated that Logic "doesn't offer buses that are already activated as side chain" but the poster's fix was renaming the plugin (stale cache); a 2019 post (JUCE 5.4.2) showed an over-strict `layouts.inputBuses.size() != 1` check caused `ca_require: ValidFormat ... InvalidFormat` and removing it made the sidechain combo box appear, and that removing the sidechain input from the NoiseGate example removed the combo box (menu is driven by declared input buses) [CITED: forum.juce.com/t/logic-requiring-a-sidechain-input-failed-to-load-audio-unit/34685].

## AU codes and version (question 6)

- Recommended defaults for review: type `aufx`, manufacturer `Chrl`, subtype `Sdeq`. Alternates if Charlie dislikes them: `Cstb` / `Sdyn`. A local collision check against `auval -l` (767 registered components on this machine) found none of `Sdeq`, `Chrl`, `Cstb`, `Scdq`, `Sceq` [VERIFIED: probe]. Global uniqueness cannot be verified (no public registry) [ASSUMED low risk].
- `auval` invocation uses the order TYPE SUBT MANU: `auval -v aufx Sdeq Chrl` [VERIFIED: `auval -h` usage line `-v TYPE SUBT MANU`].
- AU version integer = `(major<<16) + (minor<<8) + bugfix` from the first three segments of `VERSION`: `0.1.0` is `0x100`, `0.1.1` is `0x101`. Keep every segment under 256. Bump the patch to force a re-registration; never change codes after freeze (Logic treats it as a different plugin, saved projects lose the instance).
- Freeze file `docs/AU-IDS.md`: type, subtype, manufacturer, plugin name, version policy, and the line "changing any code breaks existing Logic projects."

## Logic manual checklist for Charlie (HOST-03/04/06 + HOST-05)

Run with Logic 11.0.1; use Release build; note the build stamp.
1. Create a stereo audio track A (loop) and a second audio track B with a clearly different sound. Insert "Charlie: Sidechain Dynamic EQ" on A (Audio FX > Audio Units). Expect: loads, no error dialog (HOST-03).
2. The plug-in header shows a Side Chain popup (default None); the popup lists track B (HOST-04).
3. Select B. Set Monitor = Sidechain: you hear B, not A. Monitor = Main + Sidechain: both. Monitor = Main: only A (transparent).
4. Side Chain = None, Monitor = Sidechain: write down what you hear (silence, A itself, or noise). This answers a Phase 4 question for free.
5. Repeat 1-3 on a mono audio track. Plug-in loads (mono in/out or Logic's mono-to-stereo toggle) and the menu is present (HOST-06).
6. Try a mono source track B with stereo A, and the reverse (sidechain mono/stereo).
7. Bypass, remove, save and reopen the project: no crash (state is not required in this phase).
8. HOST-05: bump the patch version, run `scripts/build-install.sh`, quit Logic, run `scripts/reset-au.sh`, reopen Logic: the new build stamp shows without opening Plug-In Manager cleanups by hand. If it does not, use the escalation ladder and report which rung was needed.

## Code Examples

See Patterns 1-4 above. Excerpts that back the discrete values used there (JUCE 9.0.5 @ d60b7a7, read this session):

```
docs/CMake API.md:512-516  `FORMATS` ... Valid values are `Standalone Unity VST3 AU AUv3 AAX VST LV2`. `AU` and `AUv3` plugins will only be enabled when building on macOS; `AUv3` plugins will only be enabled when using the Xcode generator.
docs/CMake API.md:524-533  `PLUGIN_MANUFACTURER_CODE` ... must contain at least one upper-case letter. GarageBand 10.3 requires the first letter to be upper-case, and the remaining letters to be lower-case. Defaults to `Manu`.
                           `PLUGIN_CODE` ... must contain exactly one upper-case letter ... Defaults to a random code that changes each time the build is configured.
docs/CMake API.md:608-612  `AU_MAIN_TYPE` - Should be one of: `kAudioUnitType_Effect`, `kAudioUnitType_FormatConverter`, ...
docs/CMake API.md:619-621  `AU_SANDBOX_SAFE` - Adds the appropriate entries to an AU plugin's Info.plist. ... Defaults to `FALSE`.
docs/CMake API.md:777-794  JUCE_COPY_PLUGIN_AFTER_BUILD will cause plugins to be installed immediately after building. This is not always appropriate, if extra build steps (such as signing or modifying the plugin bundle) must be executed before the install.
examples/CMake/AudioPlugin/CMakeLists.txt  NEEDS_WEB_BROWSER FALSE / NEEDS_CURL FALSE / JUCE_WEB_BROWSER=0 / JUCE_USE_CURL=0 / juce::juce_audio_utils / juce::juce_recommended_config_flags / juce::juce_recommended_lto_flags / juce::juce_recommended_warning_flags
extras/Build/CMake/JUCEUtils.cmake:125   set_property(GLOBAL PROPERTY JUCE_AU_COPY_DIR     "$ENV{HOME}/Library/Audio/Plug-Ins/Components")
extras/Build/CMake/JUCEUtils.cmake:1041 _juce_adhoc_sign("${target}")          (inside juce_enable_copy_plugin_step)
extras/Build/CMake/checkBundleSigning.cmake  COMMAND "${JUCE_XCRUN}" codesign --verify "${src}"  ...  execute_process(COMMAND "${JUCE_XCRUN}" codesign -f -s - "${src}")
extras/Build/CMake/JUCEUtils.cmake:1510-1516 if("${CMAKE_GENERATOR};${CMAKE_SYSTEM_NAME};${CMAKE_SYSTEM_PROCESSOR}" STREQUAL "Xcode;Darwin;arm64") target_link_options(${target_name} PRIVATE LINKER:-adhoc_codesign)
extras/Build/CMake/JUCEUtils.cmake:1221 set(target_name ${shared_code_target}_${kind})
extras/Build/CMake/JUCEUtils.cmake:2151 set(base_folder "${CMAKE_CURRENT_BINARY_DIR}/${target}_artefacts")
examples/Plugins/NoiseGatePluginDemo.h:63-65 BusesProperties().withInput  ("Input",     AudioChannelSet::stereo()) .withOutput ("Output",    AudioChannelSet::stereo()) .withInput  ("Sidechain", AudioChannelSet::stereo())
examples/Plugins/NoiseGatePluginDemo.h:74  // the sidechain can take any layout, the main bus needs to be the same on the input and output
modules/juce_audio_processors_headless/processors/juce_AudioProcessor.h:1499 BusesProperties withInput  (const String& name, const AudioChannelSet& defaultLayout, bool isActivatedByDefault = true) const;
modules/juce_audio_plugin_client/juce_audio_plugin_client_AU_1.mm:122-123 // audio units do not have a notion of enabled or un-enabled buses / juceFilter->enableAllBuses();
modules/juce_audio_processors_headless/format_types/juce_AU_Shared.h:443-448 copy.inputBuses.getReference (0) = inputLayout; ... copy.outputBuses.getReference (0) = outputLayout; ... processor.checkBusesLayoutSupported (copy)
extras/Build/juce_build_tools/utils/juce_PlistOptions.cpp:334-340 addPlistDictionaryKey (*dict, "name", pluginManufacturer + ": " + pluginName); ... "manufacturer" ... "type" ... "subtype" ... "version", getAUVersionAsHexInteger (*this)
extras/Build/juce_build_tools/utils/juce_VersionNumbers.cpp:48-50 auto value = (segments[0].getIntValue() << 16) + (segments[1].getIntValue() << 8) + segments[2].getIntValue();
BREAKING_CHANGES.md:3064 Resource forks are no longer generated for Audio Unit plug-ins.
BREAKING_CHANGES.md:89-105 The default macOS and iOS deployment targets set by the Projucer have been increased to macOS 12.0 and iOS 15.0 respectively.
CMakeLists.txt:33,37  cmake_minimum_required(VERSION 3.22)   project(JUCE VERSION 9.0.5 LANGUAGES C CXX)
CPM.cmake:461-462 "For git repos we interpret #... as a tag or branch or commit hash" ; CPM.cmake:717-719 set(CPM_ARGS_GIT_TAG v${CPM_ARGS_VERSION})
auval -h: "-v TYPE SUBT MANU", "-l lists all available AudioUnits of any type without instantiating them", "-oop load the AudioUnit out-of-process.", "returns: OK: 0, AU failed: -1, Unauthorised (open): 4 (init): 5, General Err: 1, Fatal Err: 2"
auval -v aufx dcmp appl (Apple AU, this machine): "* * PASS" / "AU VALIDATION SUCCEEDED." / exit 0 / 0.346 s total
```
JUCE 9.0.5's BREAKING_CHANGES lists no AU- or CMake-related change in 9.0.0-9.0.5 (all entries are ValueTree, JSON, XML, ZipFile, ThreadPool, OpenGL, Drawable, Windows/Linux items, plus the Projucer deployment-target note). JUCE 9 splits a `juce_audio_processors_headless` module (the AU shared helpers and `AudioProcessor` now live there); `juce::juce_audio_utils` pulls it in, no action needed.

## State of the Art

| Old Approach | Current Approach | When Changed | Impact |
|--------------|------------------|--------------|--------|
| AU resource forks via Rez | plist `AudioComponents` only, Apple AudioUnitSDK bundled | JUCE 7.x era (BREAKING_CHANGES.md:3064) | CLT-only builds need no Rez |
| Homebrew bottles for every supported-ish macOS | No arm64_sonoma bottles for cmake/ninja | Homebrew 7 / macOS 14 now Tier 3 | Use wheels or first-party binaries |
| `auval -comp` | plain `auval -v`, optional `-oop` | arm64 | `-comp` unsupported |

**Deprecated/outdated:** `auval -a` as a registration check on machines with many AUs (use `-l`); Projucer/Xcode projects for this repo.

## Assumptions Log

| # | Claim | Section | Risk if Wrong |
|---|-------|---------|---------------|
| A1 | An ad-hoc signed `.component` built by Ninja on CLT loads in Logic 11.0.1 on Sonoma 14.3.1 | Summary, Pitfall 7 | Phase blocker; mitigated by checklist and escalation ladder; unproven until the spike |
| A2 | Under Ninja the linker leaves a linker-signed (ad-hoc) Mach-O in an unsealed bundle, and `codesign --verify` on it may pass so JUCE would not re-sign | Pitfall 6 | Explicit `codesign --force --deep --sign -` in the script covers both outcomes |
| A3 | Bumping the AU version makes Logic/registrar re-validate; Logic's own validation record location is not known | Pattern 3 | Reset script + Plug-In Manager "Reset & Rescan Selection" are the fallback |
| A4 | `AU_SANDBOX_SAFE TRUE` might help if Logic's Apple Silicon sandbox blocks the plugin | Pitfall 7 | Only an escalation item; not default |
| A5 | Timing estimates (configure, build, auval on JUCE AU) | Time-box | Planner over/under-budgets |
| A6 | Xcode 15.4 is the newest Xcode installable on macOS 14.3.1 | Alternatives | Fallback plan detail only |
| A7 | JUCE API usage in the code skeleton (`AudioParameterChoice`, `BusesLayout::inputBuses`, `FloatVectorOperations`, `GenericAudioProcessorEditor`) | Pattern 2 | Compile error caught immediately |
| A8 | `spctl` rejection of ad-hoc local bundles is expected and irrelevant | Pitfall 6 | Minor |
| A9 | Expected `codesign -dvv` contains `Signature=adhoc`; `lipo -archs` prints `arm64` | Pattern 3 | Adjust grep in verify script |
| A10 | `getProgramName (0)` build stamp shows in Logic's preset menu | Pattern 2 | Cosmetic; use `os_log` instead |
| A11 | CPM exposes `Catch2_SOURCE_DIR` and Catch2's extras path needs the explicit append | Pattern 4 | One-line fix |
| A12 | AU code collision risk outside this machine is low | AU codes | Rename before freeze |
| A13 | Logic UI wording ("Side Chain" popup in the plug-in header) | Checklist | Cosmetic |
| A14 | Recommended SPDX id `AGPL-3.0-only` matches how JUCE states "AGPLv3" | Planner defaults | Legal wording; Charlie confirms before going public |
| A15 | `auval -v ... -oop` is informative about sandbox behavior | Pattern 3 | Treat as non-gating until proven |

## Open Questions (RESOLVED)

1. **Does ad-hoc signing suffice in Logic 11.0.1 on Sonoma 14.3.1?** RESOLVED (assigned to plan 01-03): Charlie's Logic checklist (01-03 Task 3, steps 1 and 8) answers it empirically, using the prepared escalation ladder if needed; the result goes in the Signing section of `docs/PHASE1-DECISIONS.md`. Background: a Big Sur-era report says ad-hoc fixed an unsigned AU; a Sonoma 14.7 report shows a locally built AU passing `auval` but failing in Logic with an unresolved cause.
2. **Sidechain flag `true` vs `false`.** RESOLVED: try `true` first, based on source evidence (JUCE's AU wrapper enables all buses). 01-03 Task 3 asks Charlie to choose explicitly between an empirical A/B run (`ab`) and accepting the waiver (`waive-ab`). The A/B run is mandatory if the menu is missing after a verified clean reset (01-03 Task 4).
3. **What does Logic send with no source selected?** RESOLVED (deferred to Phase 4): checklist step 4 records a free data point, and Phase 4 defines the behavior.
4. **Does `-oop` auval predict Logic's sandboxed hosting?** RESOLVED (non-gating): 01-02 `verify-au.sh` runs it and reports the result as INFO only. The result is recorded in the decisions file.
5. **Charlie review items:** RESOLVED (assigned): 01-02 Task 1 `checkpoint:decision` freezes the display name, COMPANY_NAME, codes and BUNDLE_ID, and confirms minimum macOS 12.0. The SPDX id `AGPL-3.0-only` is a planner default listed in 01-03's review items, and Charlie confirms it before the repo goes public.

## Environment Availability

Probed on this machine (read-only; nothing installed, no builds run).

| Dependency | Required By | Available | Version | Fallback |
|------------|------------|-----------|---------|----------|
| macOS / arch | all | yes | 14.3.1 (23D60), arm64 | - |
| Apple clang + CLT SDK | build | yes | clang 15.0.0, CLT 15.3, SDK 14.4; frameworks AudioUnit, AudioToolbox, CoreAudio, CoreAudioKit, CoreMIDI, Accelerate, AppKit, QuartzCore, Carbon, CoreServices, Security and headers `AudioUnit/AudioUnit.h`, `AudioToolbox/AUComponent.h`, `CoreAudioKit/AUViewController.h` present | Xcode 15.4 |
| `Rez` | (not needed by JUCE 9) | yes (`/Library/Developer/CommandLineTools/usr/bin/Rez`) | - | - |
| git | CPM | yes | 2.39.3 | - |
| Python | venv bootstrap | yes | 3.13.0 (python.org framework) | first-party binaries |
| cmake | build | no | - | PyPI wheel 4.4.5 (SUS gate) or Kitware 4.5.0 tarball |
| ninja | build | no | - | PyPI wheel 1.13.2 (SUS gate) or `ninja-mac.zip` 1.13.2 |
| Homebrew | (do not use for cmake/ninja) | yes (7.0.13, `/opt/homebrew/bin/brew`) | no Sonoma bottles | - |
| auval | validation | yes | 1.10.0 | - |
| codesign, lipo, spctl, ditto, xattr | sign/verify/install | yes | system | - |
| Logic Pro | manual checks | yes | 11.0.1 (`com.apple.logic10`, binary "Logic Pro X"), not running during probes | - |
| GarageBand | Phase 8 only | yes | - | - |
| pluginval | Phase 4 only | no | - | install then |
| Network to github.com | CPM, bootstrap | yes (ls-remote, release downloads worked) | - | pre-populate `CPM_SOURCE_CACHE` |
| AU cache paths | reset script | `~/Library/Caches/AudioUnitCache/{com.apple.audiounits.cache, com.apple.audiounits.sandboxed.cache, Logs}` exist; `~/Library/Caches/com.apple.audiounits.cache` absent | - | - |
| Third-party AUs | affects rescan time | 7 in `/Library/Audio/Plug-Ins/Components` (Auto-Tune Artist, Guitar Rig 6, Keyscape, Melodyne, Serum, SpliceBridge, Vital) plus Waves shell | `auval -a` hung >4 min and was killed | use `auval -l` and `auval -v` |

**Missing dependencies with no fallback:** none.
**Missing with fallback:** cmake, ninja (bootstrap via venv wheels, behind human-verify checkpoint).

## Validation Architecture

(`workflow.nyquist_validation: true` in `.planning/config.json`.)

### Test Framework
| Property | Value |
|----------|-------|
| Framework | Catch2 3.16.1 via CPM + `ctest` (CMake 4.4.5) |
| Config file | `tests/CMakeLists.txt` (none yet; Wave 0) |
| Quick run command | `ctest --test-dir build --output-on-failure` (seconds) |
| Full suite command | `scripts/build-install.sh && scripts/verify-au.sh` then `ctest --test-dir build --output-on-failure`; Logic checklist is manual |

### Phase Requirements -> Test Map
| Req ID | Behavior | Test Type | Automated Command | File Exists? |
|--------|----------|-----------|-------------------|-------------|
| HOST-01 | arm64 AUv2 effect built from CLI, codes match frozen doc | smoke (script) | `scripts/verify-au.sh` (lipo `arm64`; plist type `aufx`, subtype and manufacturer equal `docs/AU-IDS.md`) | Wave 0 |
| HOST-02 | Ad-hoc signed, installed, `auval` PASS | integration | `scripts/verify-au.sh` (`codesign --verify --deep --strict`, `Signature=adhoc`, `auval -v aufx Sdeq Chrl` exit 0 + `AU VALIDATION SUCCEEDED.`) | Wave 0 |
| HOST-03 | Loads on a stereo track in Logic | manual | Checklist step 1 (Charlie) | Wave 0 (checklist) |
| HOST-04 | Side Chain menu lists tracks and routes audio | manual | Checklist steps 2-3 | Wave 0 (checklist) |
| HOST-05 | Reset script clears cache and reinstalls | integration + manual | `scripts/reset-au.sh` exits 0 and `auval -l \| grep -cE 'aufx +Sdeq +Chrl'` prints 1; manual checklist step 8 | Wave 0 |
| HOST-06 | Mono/stereo main x disabled/mono/stereo sidechain accepted | unit + auval + manual | `ctest -R layout` (pure predicate matrix); `auval -v` 1/2-channel tests; checklist steps 5-6 | Wave 0 |

### Sampling Rate
- **Per task commit:** `ctest --test-dir build --output-on-failure`
- **Per wave merge:** `scripts/build-install.sh && scripts/verify-au.sh` plus ctest
- **Phase gate:** all automated checks green AND Charlie's checklist signed off AND `docs/PHASE1-DECISIONS.md` complete before `/gsd:verify-work`

### Wave 0 Gaps
- [ ] `CMakeLists.txt`, `cmake/CPM.cmake` (vendored, verify sha256), `tests/CMakeLists.txt`, `tests/smoke_test.cpp`, `tests/layout_rules_test.cpp`, `src/plugin/LayoutRules.h`
- [ ] `scripts/bootstrap-toolchain.sh`, `build-install.sh`, `verify-au.sh`, `reset-au.sh`
- [ ] `docs/AU-IDS.md`, `docs/PHASE1-DECISIONS.md`, `LICENSE`, `.gitignore`
- [ ] Framework install: bootstrap script (cmake/ninja), Catch2 via CPM at configure time

## Security Domain

`security_enforcement` is enabled (ASVS level 1, block on high). This phase has no network service or user data; the relevant surface is supply chain and scripts.

### Applicable ASVS Categories
| ASVS Category | Applies | Standard Control |
|---------------|---------|-----------------|
| V1 Architecture / V14 Config & supply chain | yes | Tag-pinned deps, vendored CPM with recorded sha256, SHA recorded for JUCE/Catch2, human-verify gate for SUS packages |
| V2/V3 Auth, Session | no | - |
| V4 Access Control | partial | Scripts touch only `~/Library/Audio/Plug-Ins/Components` and `~/Library/Caches/AudioUnitCache`; never `sudo` |
| V5 Input Validation | partial | Scripts quote all paths, `set -euo pipefail`, guard `rm -rf` to exact known paths, no `eval`, no `curl | sh` |
| V6 Cryptography | no | Ad-hoc signing is integrity-of-bundle only, not trust; do not hand-roll anything |

### Known Threat Patterns
| Pattern | STRIDE | Standard Mitigation |
|---------|--------|---------------------|
| Dependency substitution (moved tag, typosquatted package) | Tampering | Pin tags, record commit SHAs, verify CPM hash, SUS checkpoint, prefer first-party binaries |
| Unquoted or empty variable in `rm -rf` | Tampering/DoS | Fixed absolute paths built from `$HOME`, `set -u`, no globs on variables |
| Downloaded archives executed from their own directory | Elevation | Extract to a fresh directory, run tools by absolute path |
| Stale or duplicate AU copies loaded instead of the new build | Spoofing | Keep one install location, `auval -l` count check, reset script |
| Plugin does file/network I/O in the host process | Information disclosure | No I/O in constructor; Logic sandboxes on Apple Silicon; `os_log` only |
| Quarantined or unsigned binaries shared later | Tampering | Out of scope until Phase 8 (README quarantine note) |

## Sources

### Primary (HIGH confidence)
- JUCE 9.0.5 source, sparse clone at commit d60b7a78030661574a615b586d9325ba7a7fa7dd (docs/CMake API.md, BREAKING_CHANGES.md, extras/Build/CMake/JUCEUtils.cmake and checkBundleSigning.cmake, extras/Build/juce_build_tools/utils/juce_PlistOptions.cpp and juce_VersionNumbers.cpp, examples/CMake/AudioPlugin/CMakeLists.txt, examples/Plugins/NoiseGatePluginDemo.h, modules/juce_audio_plugin_client/juce_audio_plugin_client_AU_1.mm, modules/juce_audio_processors_headless/format_types/juce_AU_Shared.h and processors/juce_AudioProcessor.h) - https://github.com/juce-framework/JUCE/tree/9.0.5
- Local probes on this machine: `sw_vers`, `xcrun`, SDK framework listing, `auval -h`, `auval -l`, `auval -v aufx dcmp appl`, `brew install --dry-run ninja`, cache directory listings, `ps` owner of AudioComponentRegistrar
- git ls-remote for tags `9.0.5`, `v3.16.1`, `v0.43.2`; CPM.cmake v0.43.2 release asset (hash and source read)
- PyPI JSON (cmake, ninja), GitHub releases API (Kitware/CMake v4.5.0, ninja-build/ninja v1.13.2), formulae.brew.sh bottle tags

### Secondary (MEDIUM confidence)
- https://support.apple.com/en-us/122179 (Reset & Rescan Selection, Full Audio Unit Reset, AudioUnitCache removal)
- https://forum.juce.com/t/where-is-my-sidechain-chooser/26256 ; https://forum.juce.com/t/logic-requiring-a-sidechain-input-failed-to-load-audio-unit/34685 ; https://forum.juce.com/t/testing-in-logic-pro/63755
- Catch2 docs (cmake-integration.md at v3.16.1; its snippet shows v3.8.1 as the example tag)
- https://forum.juce.com/t/default-au-from-projucer-fails-auval-on-apple-silicon-big-sur-dtk-solved/42845 (via prior research; search snippets only this session)

### Tertiary (LOW confidence)
- Web search summary on ad-hoc AU signing in Logic (no definitive answer found); JUCE forum thread 64307 (ad-hoc signing and later real codesigning) seen only in search results

Tool notes: Context7 required authentication and the GitHub MCP failed to connect, so primary sources were read directly from the cloned repository. The research-plan/research-store seam was not used (no external search provider is configured; it would only have cached digests).

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH - versions, tags and SHAs checked against the remotes and registries.
- Build/sign/validate mechanics: HIGH for what JUCE does (source read), MEDIUM for how the produced bundle's signature state looks under Ninja (not built here).
- Logic behavior (menu, ad-hoc acceptance, cache): MEDIUM-LOW - forum anecdotes only; the manual spike is the evidence.
- Pitfalls: MEDIUM-HIGH.

**Research date:** 2026-11-18
**Valid until:** 2026-12-18 (30 days; re-check JUCE patch releases, PyPI cmake/ninja pins and Homebrew support policy if the phase slips)
