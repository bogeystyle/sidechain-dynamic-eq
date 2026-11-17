# Technology Stack

**Project:** Sidechain Dynamic EQ (AUv2 for Logic Pro 11, Apple Silicon)
**Researched:** 2026-11-17
**Overall confidence:** MEDIUM. Versions are verified. The CLT-only AU build and the ad-hoc signing behavior in Logic are NOT proven by any official source, so Phase 1 must prove them empirically.

## Recommended Stack

### Core Framework
| Technology | Version | Purpose | Why | Confidence |
|------------|---------|---------|-----|------------|
| JUCE | 9.0.5 (tag; latest release 2026-11-02, GitHub API). Pin by tag. | Plugin framework, AUv2 wrapper, sidechain buses, UI, dsp module | Industry standard. Per the JUCE forum, JUCE 9 keeps the JUCE 8 tiers, prices and EULA. Pamplejuce already tracks 9.x. | HIGH (version), MEDIUM (9 vs 8 AU behavior) |
| C++ | C++20 (`CMAKE_CXX_STANDARD 20`) | Language | Apple clang 15 handles it. JUCE 8/9 support it. | HIGH |
| CMake | 4.4.5 (brew). Minimum JUCE requires is 3.22. | Build config | JUCE's CMake API is the supported path. Projucer is legacy. | HIGH |
| Ninja | 1.13.2 (brew) | Build generator | Fast, needs no Xcode. See Q2. | HIGH |
| Apple clang | 15 (CLT) | Compiler | Already installed. | HIGH |

### Database
None. Plugin state goes through `AudioProcessorValueTreeState` (APVTS). No other persistence.

### Infrastructure
| Technology | Version | Purpose | Why | Confidence |
|------------|---------|---------|-----|------------|
| GitHub Actions `macos-14` (arm64) runner | n/a | CI build, tests, pluginval | Matches the Apple Silicon target. Pamplejuce runs the same kind of CI. | MEDIUM |
| pluginval | v1.0.4 (GitHub API, latest) | Format-agnostic plugin validation | Supports AU. Run headless at strictness 5 or higher. | HIGH |
| `auval` (Apple, ships with macOS) | n/a | AU validation | Required by the project. Run without `-comp`. | HIGH |
| `codesign -s -` (ad-hoc) | n/a | Minimum signing for arm64 | See Q3. | MEDIUM |

### Supporting Libraries
| Library | Version | Purpose | When to Use |
|---------|---------|---------|-------------|
| Catch2 | v3.16.1 (Homebrew stable and GitHub latest) | DSP unit tests | Always. Fetch via CPM, not brew, so CI matches local. |
| CPM.cmake | v0.43.2 (GitHub latest) | Dependency fetch | Fetch Catch2 and JUCE. |
| `juce::dsp::FFT` + `juce::dsp::WindowingFunction` | bundled | Spectrum analyzer | v1. Adequate (see Q7). |
| `juce::dsp::IIR` / `StateVariableTPTFilter` | bundled | Band filters and detector filters | Use for the detector band-pass. Write the EQ bell and shelf biquads yourself so they are testable. |
| `juce::AudioProcessorValueTreeState` | bundled | Parameters and state | Always. |

## Answers to the Specific Questions

### Q1. JUCE version and license
- Latest is **JUCE 9.0.5** (2026-11-02). The repo LICENSE.md says the JUCE modules are dual-licensed: **AGPLv3** or the commercial JUCE licence (JUCE 9 EULA). Examples are ISC. (HIGH, official repo)
- The JUCE forum announcement ("JUCE 9: No pricing or EULA changes") says the tiers, prices and EULA are the same as JUCE 8. (MEDIUM, forum post)
- **Recommendation:** license the repo as **AGPLv3**. This is free, it needs no account, and it fits a public GitHub portfolio. The whole project then has to be AGPLv3 with source available, which is fine here. If you use AGPLv3, the EULA does not bind you (forum consensus; MEDIUM). Do not use a permissive LICENSE file for the repo, because it would be incompatible with linking AGPL JUCE.
- The Starter tier is reportedly free below about $20k revenue. That number came from a forum user's summary and is **unverified (LOW)**, and it comes with EULA conditions such as the splash screen. Skip it. Revisit only if you ever want closed-source or commercial distribution. This matches the out-of-scope list in PROJECT.md.

### Q2. CLT-only AU build with CMake and Ninja
**Verdict: probably yes, unproven. Treat it as a Phase 1 spike with Xcode as a fallback.**
- Evidence for:
  - **Rez is present:** `xcrun -f Rez` resolves to `/Library/Developer/CommandLineTools/usr/bin/Rez`, and the SDK is `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk` (checked on this machine). The AU wrapper needs Rez for `AUResources.r`.
  - **The old Xcode-path bug was fixed:** the JUCE forum thread "CMake macOS CommandlineTools support" reports a fix that switched the Rez paths to `CMAKE_OSX_SYSROOT`, apparently in JUCE 6.1.x. It works for CLT-only and full Xcode (MEDIUM, forum).
  - **Ninja builds AU targets:** a JUCE forum post shows an AU target built with `-G Ninja`.
- Evidence against, or unknowns:
  - There is **no official statement** that CLT-only AU builds are supported. Nobody confirmed it on JUCE 9.
  - The CMake API docs say **AUv3 needs the Xcode generator**. AUv2 does not.
  - A permissions-related Rez error showed up once when CMake was installed as root into `/usr/local` (forum). Use Homebrew's user-owned prefix.
- **Do not target AUv3 or use `FORMATS AUv3`.** The project is AUv2 (`.component`), which is what Logic uses.
- Spike recipe:
  ```bash
  brew install cmake ninja
  cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
  cmake --build build --target SidechainEQ_AU
  ```
  Use `FORMATS AU Standalone` in `juce_add_plugin`, `AU_MAIN_TYPE kAudioUnitType_Effect`, and `COPY_PLUGIN_AFTER_BUILD TRUE`. This installs to `~/Library/Audio/Plug-Ins/Components`.
- Universal binaries: `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` is supported. Build **arm64-only** locally. Add x86_64 only if you go public.
- Info.plist: JUCE generates it, including the `AudioComponents` entry. Set the 4-char `PLUGIN_MANUFACTURER_CODE` with at least one uppercase letter, and a unique `PLUGIN_CODE`. (HIGH, CMake API docs)
- Fallback: install full Xcode only if the spike fails. Ninja on top of Xcode's toolchain still works, so the build scripts need not change.

### Q3. Code signing on Apple Silicon
- Apple silicon will not run unsigned arm64 code, so **ad-hoc signing is the minimum**. A JUCE forum thread (Big Sur, Apple Silicon) found an unsigned AU failed auval and Logic, and `codesign -s -` fixed it. (MEDIUM, forum)
- JUCE's CMake build on arm64 may ad-hoc sign by default. Verify with `codesign -dv ~/Library/Audio/Plug-Ins/Components/*.component`.
- **Sequoia and later are less clear.** A JUCE forum thread asks whether ad-hoc AUs still load in GarageBand on macOS 15. There was no resolution in the results. This machine runs macOS 14.3.1, so this is lower risk but not proven for Logic 11.
- Recipe, run after each build:
  ```bash
  codesign --force --deep -s - ~/Library/Audio/Plug-Ins/Components/SidechainEQ.component
  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/SidechainEQ.component
  killall -9 AudioComponentRegistrar 2>/dev/null
  auval -v aufx <PLUGIN_CODE> <MANU_CODE>   # do NOT pass -comp
  ```
- Developer ID signing and notarization are only for distribution to other people. They are out of scope for now.
- No source states that ad-hoc is enough in Logic 11 specifically. The Phase 1 spike must confirm it, since in-DAW loading is the real test. Logic can also cache a bad plugin, so reset it in the Plug-In Manager.

### Q4. Test framework and dependency management
- **Catch2 v3.16.1.** Reasons:
  - The tests are offline DSP tests: build a filter and detector, feed sine and noise, assert magnitude, gain reduction and timing. The Catch2 `Approx` and matchers are a good fit.
  - It is what Pamplejuce uses (as 3.x).
  - The `ctest` integration works through `catch_discover_tests`.
  - It gives readable output in GitHub Actions.
- Do not use JUCE `UnitTest`. It has poor CI integration and weak assertions, and it needs a runner. Do not use GoogleTest either. It has no gain over Catch2 here and the fixtures and macros are heavier.
- Structure the DSP as plain C++ classes that do not depend on the plugin. Link a `SidechainEQ_DSP` static library to both the plugin and the test executable. Tests can then run with no GUI and no DAW. Use `juce_audio_basics` and `juce_dsp` only, with `juce::ScopedNoDenormals` in the processor.
- **Dependency management: CPM.cmake v0.43.2.** It is a thin wrapper over FetchContent that adds caching (`CPM_SOURCE_CACHE`) and version pinning in one line, and Pamplejuce uses it. Pin JUCE by tag (`juce-framework/JUCE#9.0.5`), and use `GIT_SHALLOW`. A git submodule is the alternative. Pamplejuce tracks JUCE `develop` as a submodule, which I recommend against because it drifts. Prefer CPM with a tag.

### Q5. Plugin validation beyond auval
- **pluginval v1.0.4** supports VST/VST3/AU. It is headless on macOS: `pluginval --strictness-level 5 --validate-in-process <path>`. It returns exit code 0 on pass and 1 on fail. (HIGH, README)
  - Strictness 5 is "the lowest level for host compatibility". Use 5 in CI and try 8 to 10 locally. Higher levels add fuzzing and repeated state restore.
  - It loads the plugin in a JUCE host, runs the bus-layout and parameter tests, and checks that the plugin survives `prepareToPlay` and `processBlock` calls with varying block sizes.
  - **Sidechain:** the README does not say anything about sidechain layouts. It does exercise supported bus layouts (MEDIUM, from my knowledge of JUCE's `checkBusesLayoutSupported` use, not verified in this research). Treat pluginval as a crash and layout check, not as proof that Logic's Side Chain menu works.
- **auval** does not drive the sidechain input (per PROJECT.md). Logic is the only true sidechain test. Add a **Standalone or offline test** that calls `processBlock` with a 4-channel buffer (2 main plus 2 sidechain) to cover the external-key path in CI.
- Layout rules: declare `BusesProperties().withInput("Input", stereo).withOutput("Output", stereo).withInput("Sidechain", stereo, true)`, which makes the sidechain the second input bus, and implement `isBusesLayoutSupported` to allow main mono/stereo, with the sidechain disabled or mono/stereo.

### Q6. CI on GitHub Actions
- Standard template: **Pamplejuce** (CPM, Catch2 v3, pluginval, and signing and notarization steps). It builds on macOS, Windows and Linux. The page I fetched did not mention runner images, Ninja, or auval. I recommend borrowing from it and not forking it, because it brings VST3, Windows and Linux, which are out of scope. (MEDIUM)
- Recommended workflow, single job on `macos-14` (Apple Silicon):
  1. checkout, then `brew install ninja` (CMake is already on the runner)
  2. cache `~/.cache/CPM` and the build dir
  3. `cmake -B build -G Ninja` then `cmake --build build`
  4. `ctest --test-dir build --output-on-failure`
  5. `codesign -s -` the `.component`, then run pluginval at strictness 5
  6. upload the `.component` zip as an artifact
- **auval in CI:** `auval` needs the component to be registered, so copy it to `~/Library/Audio/Plug-Ins/Components`, ad-hoc sign it, and run `auval -v aufx ...`. This usually works on GitHub macOS runners. I have **no verified source for it**, so mark it best-effort (`continue-on-error: true`) until proven. pluginval is the dependable headless check. (LOW to MEDIUM)
- Hosted runners have no Logic. In-DAW tests are always manual.

### Q7. FFT and spectrum analyzer
- **`juce::dsp::FFT` is adequate.** Use order 11 (2048 points) at 44.1 or 48 kHz, a Hann window via `WindowingFunction`, and 50 to 75 percent overlap. Convert to dB, smooth with attack and release ballistics, and map to a log-frequency axis.
- Run the analyzer for two signals (main and sidechain). Use a lock-free FIFO (`juce::AbstractFifo` or a pre-sized ring buffer) to move samples from the audio thread to the UI thread. The UI thread runs the FFT in a `Timer` callback at 30 to 60 Hz. The audio thread never allocates or locks.
- Alternatives: **KFR** or **pffft** are faster, and **FFTW** is GPL. None is needed at 2048 points, and each adds a dependency. juce::dsp::FFT uses Apple vDSP on macOS anyway (I believe, from the JUCE source layout; not re-verified).
- Do not draw the spectrum from the processor. Keep it in the editor.

## Alternatives Considered

| Category | Recommended | Alternative | Why Not |
|----------|-------------|-------------|---------|
| Framework | JUCE 9.0.5 | JUCE 8.0.x | 8.x is a fallback if 9 shows an AU regression. 9 is current, and the forum says the tiers and EULA are unchanged. Pin and fall back if needed. |
| Framework | JUCE | iPlug2, Rust (nih-plug) | JUCE is the resume-relevant standard and has the AU wrapper plus sidechain support. nih-plug does not do AUv2. |
| Build | CMake + Ninja | Projucer, Xcode project | Projucer is legacy and Xcode is not installed. |
| Test | Catch2 v3 | GoogleTest, JUCE UnitTest | See Q4. |
| Deps | CPM.cmake | Submodule, raw FetchContent | See Q4. |
| License | AGPLv3 | JUCE Starter or Indie | Free, no splash screen, fits open source. |
| Format | AUv2 | AUv3 | AUv3 needs the Xcode generator, and Logic loads AUv2 fine. |

## Installation

```bash
# Toolchain (CLT already present)
brew install cmake ninja

# Dependencies are fetched by CPM at configure time. Nothing else to install.
# Optional local pluginval:
#   download v1.0.4 from https://github.com/Tracktion/pluginval/releases
```

```cmake
# CMakeLists.txt skeleton
cmake_minimum_required(VERSION 3.22)
project(SidechainEQ VERSION 0.1.0 LANGUAGES C CXX OBJCXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0)   # set before project() in practice
include(cmake/CPM.cmake)
CPMAddPackage("gh:juce-framework/JUCE#9.0.5")
CPMAddPackage("gh:catchorg/Catch2@3.16.1")
juce_add_plugin(SidechainEQ
  FORMATS AU Standalone
  AU_MAIN_TYPE kAudioUnitType_Effect
  PLUGIN_MANUFACTURER_CODE Scdq PLUGIN_CODE Sceq
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE
  COPY_PLUGIN_AFTER_BUILD TRUE)
```

## What NOT to use
- **Projucer / Xcode projects:** no Xcode installed and Projucer is legacy.
- **AUv3:** needs the Xcode generator and is unnecessary.
- **`auval -comp`:** uses the deprecated Component Manager, which fails on ARM64.
- **JUCE `develop` branch as a submodule:** drifts and breaks CI. Pin to a tag.
- **JUCE Starter or closed-source licensing:** terms are unverified and add EULA obligations.
- **Heavy FFT libraries (FFTW is GPL):** unnecessary.

## Phase 1 spike checklist (resolves the open items)
1. `cmake -G Ninja` plus `--target ..._AU` succeeds with CLT only (Q2).
2. `codesign -dv` shows a valid ad-hoc signature, `auval -v` passes, and Logic lists the plugin (Q3).
3. The Side Chain menu appears with the 2-input-bus layout. Manual, in Logic.
4. CI on `macos-14` builds, runs ctest and pluginval. Try auval, best-effort (Q6).

## Sources
- JUCE releases, GitHub API (9.0.5, published 2026-11-02): https://github.com/juce-framework/JUCE/releases (HIGH)
- JUCE LICENSE.md (AGPLv3 or commercial, JUCE 9 EULA): https://github.com/juce-framework/JUCE/blob/master/LICENSE.md (HIGH)
- JUCE CMake API (min CMake 3.22, AU args, AUv3 needs Xcode, universal binaries): https://github.com/juce-framework/JUCE/blob/master/docs/CMake%20API.md (HIGH)
- JUCE 9: No pricing or EULA changes: https://forum.juce.com/t/juce-9-no-pricing-or-eula-changes/69000 (MEDIUM)
- CMake macOS CommandlineTools support: https://forum.juce.com/t/cmake-macos-commandlinetools-support/44676 (MEDIUM)
- Default AU from Projucer fails auval on Apple Silicon (ad-hoc signing fix, `-comp` note): https://forum.juce.com/t/default-au-from-projucer-fails-auval-on-apple-silicon-big-sur-dtk-solved/42845 (MEDIUM)
- AU in GarageBand on macOS 15, ad-hoc signing: https://forum.juce.com/t/au-plugin-not-showing-up-in-garageband-on-macos-15-sequoia-is-there-a-free-workaround/68573 (LOW, unresolved)
- Pamplejuce: https://github.com/sudara/pamplejuce (MEDIUM)
- pluginval: https://github.com/Tracktion/pluginval (HIGH, README)
- Local checks on this machine: brew info cmake, ninja, catch2; `xcrun -f Rez`; `xcrun --show-sdk-path` (HIGH)
- GitHub API for latest tags of Catch2 (v3.16.1), CPM.cmake (v0.43.2), pluginval (v1.0.4) (HIGH)
