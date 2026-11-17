<!-- GSD:project-start source:PROJECT.md -->

## Project

**Sidechain Dynamic EQ (working title)**

An Audio Unit plugin for Logic Pro: a multi-band **dynamic EQ** where each band can be keyed by an external sidechain signal (another track) or by its own input. It's built to fix frequency masking in a mix: duck the vocal range (e.g. 2–4 kHz) on a guitar bus only while the vocal is present, or duck the low end (e.g. 60–120 Hz) on a bass only when the kick hits. It's for Charlie's own mixing first, and secondarily a public GitHub portfolio/resume project.

**Core Value:** A band's gain cut is driven by the sidechain track's energy **in that band's frequency range**, and it works reliably when loaded in Logic Pro with Logic's Side Chain menu.

### Constraints

- **Tech stack:** C++ with JUCE (AU target) — industry standard, AU sidechain bus support built in
- **Host:** Logic Pro 11 on Apple Silicon is the acceptance environment
- **Real-time safety:** no allocation/locks/logging on the audio thread
- **Process:** TDD for DSP code; each phase ends in something testable; one phase at a time
- **Cost:** subagent token use stays well under 1M per workflow

<!-- GSD:project-end -->

<!-- GSD:stack-start source:research/STACK.md -->

## Technology Stack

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

- Evidence for:
- Evidence against, or unknowns:
- **Do not target AUv3 or use `FORMATS AUv3`.** The project is AUv2 (`.component`), which is what Logic uses.
- Spike recipe:
- Universal binaries: `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` is supported. Build **arm64-only** locally. Add x86_64 only if you go public.
- Info.plist: JUCE generates it, including the `AudioComponents` entry. Set the 4-char `PLUGIN_MANUFACTURER_CODE` with at least one uppercase letter, and a unique `PLUGIN_CODE`. (HIGH, CMake API docs)
- Fallback: install full Xcode only if the spike fails. Ninja on top of Xcode's toolchain still works, so the build scripts need not change.

### Q3. Code signing on Apple Silicon

- Apple silicon will not run unsigned arm64 code, so **ad-hoc signing is the minimum**. A JUCE forum thread (Big Sur, Apple Silicon) found an unsigned AU failed auval and Logic, and `codesign -s -` fixed it. (MEDIUM, forum)
- JUCE's CMake build on arm64 may ad-hoc sign by default. Verify with `codesign -dv ~/Library/Audio/Plug-Ins/Components/*.component`.
- **Sequoia and later are less clear.** A JUCE forum thread asks whether ad-hoc AUs still load in GarageBand on macOS 15. There was no resolution in the results. This machine runs macOS 14.3.1, so this is lower risk but not proven for Logic 11.
- Recipe, run after each build:
- Developer ID signing and notarization are only for distribution to other people. They are out of scope for now.
- No source states that ad-hoc is enough in Logic 11 specifically. The Phase 1 spike must confirm it, since in-DAW loading is the real test. Logic can also cache a bad plugin, so reset it in the Plug-In Manager.

### Q4. Test framework and dependency management

- **Catch2 v3.16.1.** Reasons:
- Do not use JUCE `UnitTest`. It has poor CI integration and weak assertions, and it needs a runner. Do not use GoogleTest either. It has no gain over Catch2 here and the fixtures and macros are heavier.
- Structure the DSP as plain C++ classes that do not depend on the plugin. Link a `SidechainEQ_DSP` static library to both the plugin and the test executable. Tests can then run with no GUI and no DAW. Use `juce_audio_basics` and `juce_dsp` only, with `juce::ScopedNoDenormals` in the processor.
- **Dependency management: CPM.cmake v0.43.2.** It is a thin wrapper over FetchContent that adds caching (`CPM_SOURCE_CACHE`) and version pinning in one line, and Pamplejuce uses it. Pin JUCE by tag (`juce-framework/JUCE#9.0.5`), and use `GIT_SHALLOW`. A git submodule is the alternative. Pamplejuce tracks JUCE `develop` as a submodule, which I recommend against because it drifts. Prefer CPM with a tag.

### Q5. Plugin validation beyond auval

- **pluginval v1.0.4** supports VST/VST3/AU. It is headless on macOS: `pluginval --strictness-level 5 --validate-in-process <path>`. It returns exit code 0 on pass and 1 on fail. (HIGH, README)
- **auval** does not drive the sidechain input (per PROJECT.md). Logic is the only true sidechain test. Add a **Standalone or offline test** that calls `processBlock` with a 4-channel buffer (2 main plus 2 sidechain) to cover the external-key path in CI.
- Layout rules: declare `BusesProperties().withInput("Input", stereo).withOutput("Output", stereo).withInput("Sidechain", stereo, true)`, which makes the sidechain the second input bus, and implement `isBusesLayoutSupported` to allow main mono/stereo, with the sidechain disabled or mono/stereo.

### Q6. CI on GitHub Actions

- Standard template: **Pamplejuce** (CPM, Catch2 v3, pluginval, and signing and notarization steps). It builds on macOS, Windows and Linux. The page I fetched did not mention runner images, Ninja, or auval. I recommend borrowing from it and not forking it, because it brings VST3, Windows and Linux, which are out of scope. (MEDIUM)
- Recommended workflow, single job on `macos-14` (Apple Silicon):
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

# Toolchain (CLT already present)

# Dependencies are fetched by CPM at configure time. Nothing else to install.

# Optional local pluginval:

#   download v1.0.4 from https://github.com/Tracktion/pluginval/releases

# CMakeLists.txt skeleton

## What NOT to use

- **Projucer / Xcode projects:** no Xcode installed and Projucer is legacy.
- **AUv3:** needs the Xcode generator and is unnecessary.
- **`auval -comp`:** uses the deprecated Component Manager, which fails on ARM64.
- **JUCE `develop` branch as a submodule:** drifts and breaks CI. Pin to a tag.
- **JUCE Starter or closed-source licensing:** terms are unverified and add EULA obligations.
- **Heavy FFT libraries (FFTW is GPL):** unnecessary.

## Phase 1 spike checklist (resolves the open items)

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

<!-- GSD:stack-end -->

<!-- GSD:conventions-start source:CONVENTIONS.md -->

## Conventions

Conventions not yet established. Will populate as patterns emerge during development.
<!-- GSD:conventions-end -->

<!-- GSD:architecture-start source:ARCHITECTURE.md -->

## Architecture

Architecture not yet mapped. Follow existing patterns found in the codebase.
<!-- GSD:architecture-end -->

<!-- GSD:skills-start source:skills/ -->

## Project Skills

No project skills found. Add skills to any of: `.claude/skills/`, `.agents/skills/`, `.cursor/skills/`, `.github/skills/`, or `.codex/skills/` with a `SKILL.md` index file.
<!-- GSD:skills-end -->

<!-- GSD:workflow-start source:GSD defaults -->

## GSD Workflow Enforcement

Before using Edit, Write, or other file-changing tools, start work through a GSD command so planning artifacts and execution context stay in sync.

Use these entry points:
- `/gsd-fast` for a trivial task inline, with no subagents and no PLAN.md
- `/gsd-quick` for small fixes, doc updates, and ad-hoc tasks
- `/gsd-debug` for investigation and bug fixing
- `/gsd-execute-phase` for planned phase work

Do not make direct repo edits outside a GSD workflow unless the user explicitly asks to bypass it.
<!-- GSD:workflow-end -->

<!-- GSD:profile-start -->

## Developer Profile

> Profile not yet configured. Run `/gsd-profile-user` to generate your developer profile.
> This section is managed by `generate-claude-profile` -- do not edit manually.
<!-- GSD:profile-end -->
