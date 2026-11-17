# Project Research Summary

**Project:** Sidechain Dynamic EQ (working title)
**Domain:** Audio plugin (JUCE AUv2 effect) for Logic Pro 11 on Apple Silicon; sidechain-keyed dynamic EQ
**Researched:** 2026-11-17
**Confidence:** MEDIUM (versions and DSP patterns are solid; toolchain, signing and Logic sidechain behavior are unproven and must be settled by a spike)

> Orchestrator note: the synthesizer subagent returned this document inline (write blocked) and the orchestrator persisted it. One change from the synthesizer's version: after synthesis, Charlie moved **detector listen, sidechain level meter, delta listen, and independent detector frequency** into v1, so they are no longer listed under Defer.

## Executive Summary

This is a 2-4 band minimum-phase dynamic EQ, built as an AUv2 effect with JUCE 9.0.5 and C++20. Each band has a band-filtered detector that can be keyed by its own input or by Logic's single external sidechain bus. Experts build this as a JUCE-free DSP core (Cytomic TPT state-variable filters, a dB-domain gain computer with attack/release ballistics) wrapped by a thin plugin layer. The core is offline-testable with Catch2. The audio thread talks to the UI only through a lock-free FIFO and atomics. The per-band internal/external source switch plus zero latency is the main differentiator against TDR Nova (global switch) and Trackspacer (external only). The category's top complaint, latency, is avoided by design.

Recommended approach: prove the host integration first, then build the DSP behind tests, then wire it into the plugin, then build the UI. The biggest unknown is not the DSP. It is whether a CLT-only CMake + Ninja build (no Xcode) produces an AU that is ad-hoc signed, passes `auval`, loads in Logic 11.0.1 on Sonoma 14.3.1, and shows the Side Chain menu. Every source on this is forum-level evidence, mostly from older macOS versions. Phase 1 is therefore a go/no-go spike with a time-box and an Xcode fallback. `auval` does not exercise the sidechain, so Logic is the only real test of Core Value.

Key risks and mitigations:
1. **Sidechain bus declared wrong** (menu missing or "Failed to load"): copy the NoiseGate-style layout, keep the main bus mono/stereo, and re-test in Logic.
2. **Stale Logic/AU cache mistaken for a code bug:** script `reset-au.sh` and bump the AU version on every layout change.
3. **Zipper noise and low-frequency detector pumping:** use TPT SVFs, sub-block coefficient updates and frequency-aware minimum times.
4. **Real-time safety:** cached atomic parameter pointers, FIFOs, no FFT in `processBlock`.
5. **Frozen identifiers:** AU identity codes and parameter IDs must not change later, because that breaks saved Logic projects.

## Key Findings

### Recommended Stack (details: STACK.md)

- **JUCE 9.0.5**, pinned by tag via CPM.cmake. Fall back to 8.x if 9 shows an AU regression.
- **CMake 4.4.5 + Ninja 1.13.2** from Homebrew, on the existing Apple clang 15 (Command Line Tools, no Xcode).
  - Output is AUv2 (`.component`), arm64 only locally.
  - No AUv3, since it needs the Xcode generator.
  - The CLT-only AU build is unproven, so Phase 1 spikes it with Xcode as the fallback.
- **CPM.cmake 0.43.2 + Catch2 3.16.1** for offline DSP tests via `ctest`.
- **APVTS** for parameters and state.
- **`juce::dsp::FFT`** for the analyzer: order 11, Hann window, run on the UI timer thread.
- **Validation:**
  - pluginval 1.0.4 at strictness 5+ is the dependable headless check.
  - `auval` must never be run with `-comp`. In CI it is best-effort only.
- **Signing:** `codesign -s -` (ad-hoc) is the minimum on arm64. Still needs confirmation in Logic 11.0.1.
- **CI:** GitHub Actions `macos-14` (arm64) runs build, ctest, pluginval and artifact upload.
- **License:** AGPLv3 for the repo. This rests on forum evidence, so re-check before going public.

### Expected Features (details: FEATURES.md)

**Table stakes (v1):**
- 2-4 bands (bell plus low/high shelf), each with frequency, Q, threshold, ratio or max cut, attack and release.
- Band-filtered detector.
- Per-band internal/external key source, falling back to internal when no sidechain is connected.
- Logic Side Chain menu works, and the plugin passes `auval`.
- Live gain-reduction (GR) indication, and an EQ curve with draggable nodes.
- Bypass, output gain, automation and state recall, smoothed parameters, real-time safety.
- Zero latency (minimum-phase only).

**Differentiators in v1 (Charlie's choice):**
- Spectrum analyzer with main and sidechain overlay. This is the highest UI-risk item.
- GR drawn as a shaded area on the curve.
- Sidechain level meter per band.
- Detector listen (band-filtered key solo).
- Delta listen (hear only what's removed).
- Independent detector frequency, so a band's detector can listen somewhere other than where it cuts.
- Offline test suite and CI, plus README with demo audio.

**Defer / out of scope:**
- Auto or program-dependent release.
- Linear-phase or spectral processing, mid/side, upward expansion, more than 4 bands.
- AI unmasking.
- VST3/AAX/Windows builds, notarization, preset browser.

### Architecture Approach (details: ARCHITECTURE.md)

Dependencies run one way: `ui -> plugin -> dsp`.

- `dsp/` is a static library with no JUCE headers. It takes raw `float* const*` pointers, so tests build in seconds with no AU and no DAW.
- `EqResponse` lives in `dsp/`, so the drawn curve is guaranteed to match the audio filter.
- **Per-band chain:**
  1. Key select (internal or sidechain).
  2. Static band-pass SVF on the detector path, centered on the detector frequency (defaults to band frequency).
  3. Level detector.
  4. Gain computer.
  5. Ballistics, in dB.
  6. The resulting gain modulates the SVF bell/shelf in the audio path.
- Detection is linked across L/R and reads the pre-EQ key.
- The processor owns the FIFOs and atomics; the editor only reads them.

**Components:**
- `PluginProcessor` + ParameterLayout: bus layout, `ParamSnapshot`, state.
- `DynamicEqEngine` + `Band`.
- `Svf` (Cytomic TPT) + `EqResponse`. RBJ is used only as a test oracle.
- `AudioToUiBus`: SPSC FIFOs plus GR and key-level atomics.
- UI: `EqCurveView`, `SpectrumView` + `SpectrumAnalyzer`, band controls.

### Critical Pitfalls (details: PITFALLS.md)

1. **Side Chain menu missing or "Failed to load".**
   - Declare the sidechain as the 2nd input bus, and keep the main bus mono/stereo with in == out.
   - Accept a sidechain that is disabled, mono or stereo, and never reject a layout Logic proposes.
   - Leave the channel-configurations field empty.
2. **Stale AU cache mistaken for a bug.** `scripts/reset-au.sh` should:
   - Remove the component, delete both caches, and `killall -9 AudioComponentRegistrar`.
   - Reinstall, then run `auval -a`.

   Also bump the version on every layout change.
3. **AU identity codes and signing.**
   - Type is `aufx`. Choose unique manufacturer (with an uppercase letter) and subtype codes, and freeze them in Phase 1.
   - Ad-hoc sign after every build.
   - No dialogs or filesystem access in the constructor, because Logic sandboxes plugins on Apple Silicon.
4. **CLT-only build may fail.** Spike it first with a time-box; if it fails, install Xcode.
5. **Untrustworthy sidechain buffer.**
   - Check that the bus is enabled and its channel count every block.
   - Fall back to the internal key, sum mono, and sanitize non-finite values.
   - Logic reportedly feeds the host track when no source is selected. Verify this.
6. **DSP traps.**
   - Zipper noise: TPT SVF with sub-block coefficient updates.
   - Low-frequency detector pumping: frequency-aware minimum attack/release.
   - Denormals: `ScopedNoDenormals`.
   - Sample-rate and block-size assumptions: test over 44.1/48/96 kHz and blocks of 1/7/64/513/4096.

## Implications for Roadmap

Phase boundaries fall at natural testing points, per Charlie's preference. The suggested structure follows the dependency order: host proof, DSP core, plugin integration, UI, hardening.

1. **Toolchain + Logic spike (go/no-go).**
   - Build: a pass-through AUv2 with a sidechain bus, using CMake + Ninja on CLT.
   - Prove: ad-hoc signed, `auval` passes, loads in Logic, and the Side Chain menu routes audio.
   - Set up: repo skeleton, CPM, Catch2 smoke test, `reset-au.sh`, build/install script, frozen AU codes.
   - Test point: auval passes, the menu is visible, and sidechain audio is audible through a probe.
2. **DSP core (offline TDD).**
   - Build: SVF, EqResponse, detector, gain computer, ballistics, Band, Engine (including key routing and independent detector frequency).
   - Test: magnitude vs RBJ, step timing, threshold/ratio/max-cut, in-band vs out-of-band keying, null, silence/NaN/denormals, block-size and sample-rate matrix, low-frequency THD.
   - Test point: green offline suite.
3. **Plugin integration + first audible Logic test.**
   - Build: APVTS with stable IDs and a golden-ID test, ParamSnapshot, smoothing, state, sidechain fallbacks, bypass, output gain, using the generic editor.
   - Test: 4-channel offline `processBlock` tests, pluginval, auval.
   - Logic checklist: vocal-vs-guitar, kick-vs-bass, save/load, automation.
   - Test point: Core Value acceptance gate.
4. **Monitoring features + audio-to-UI bus.**
   - Build: detector listen, delta listen, the FIFOs and GR/key-level atomics.
   - Test: unit tests for each.
   - Possibly merge into Phase 3 or Phase 5 (now 6).
5. **Custom UI, curve.**
   - Build: EqCurveView with draggable nodes and shaded GR, band controls, sidechain level meters.
6. **Custom UI, spectrum.**
   - Build: the analyzer with main and sidechain overlay.
   - Test: the analyzer is unit-tested, and CPU is measured with the editor open in Logic.
7. **Hardening + portfolio release.**
   - Test: auval matrix, a GarageBand second-host check, edge cases.
   - Build: full CI, README with screenshots, demo audio and the quarantine note.

**Research flags:**
- **Phase 1:** heavy. CLT AU build, signing, sidechain default-enabled flag, cache behavior.
- **Phase 3:** light. What Logic sends with no sidechain source, and bypass behavior.
- **UI phases:** light. Current JUCE FIFO, FFT and VBlank APIs.
- **DSP and release phases:** standard patterns.

## Confidence Assessment

| Area | Confidence | Notes |
|------|------------|-------|
| Stack | MEDIUM | Versions verified (HIGH); CLT-only AU build and ad-hoc signing in Logic unproven |
| Features | MEDIUM | Nova manual verified; Pro-Q/F6/smart:EQ/Neutron from general knowledge |
| Architecture | MEDIUM-HIGH | Established patterns; JUCE API details marked VERIFY |
| Pitfalls | MEDIUM | Logic/AU items from forum anecdotes |

### Gaps to Address

- **CLT-only AU build** (Phase 1): time-boxed spike, with Xcode as the fallback.
- **Ad-hoc signing in Logic 11.0.1 on Sonoma 14.3.1** (Phase 1): confirm with `codesign -dv`, auval, and a Logic load.
- **Sidechain bus default-enabled flag:** the research files conflict (STACK/ARCH say `true`, PITFALLS says `false`). In Phase 1, try both and record which one shows the menu.
- **AU identity codes:** the files conflict (`Scdq`/`Sceq` vs `Chrl`/`Sdeq`). Pick one pair in Phase 1 and freeze it.
- **What Logic sends with no sidechain source selected** (Phase 3).
- **auval in CI:** best-effort with `continue-on-error`. pluginval is the reliable check.
- **In-Logic checks are manual:** Charlie does them, or computer-use with permission. They are explicit checklist items.
- **Licensing:** re-read the JUCE 9 EULA before making the repo public.

## Sources

**Primary (HIGH):**
- JUCE GitHub releases (9.0.5, 2026-11-02), JUCE `LICENSE.md` and `CMake API.md`.
- pluginval README.
- GitHub tags for Catch2, CPM and pluginval.
- Local `brew`/`xcrun` checks.
- TDR Nova manual.

**Secondary (MEDIUM):**
- JUCE forum threads 44676, 69000, 42845, 26256, 34685, 63755.
- Pamplejuce.
- KVR Trackspacer thread and oeksound latency page.
- Cytomic SVF papers and RBJ cookbook (training knowledge).

**Tertiary (LOW):**
- JUCE forum snippets 68185, 68058, 59902, 30676, 23719, 68573.
- FabFilter, Waves, Sonible and iZotope specifics (general knowledge).

---
*Research completed: 2026-11-17*
*Ready for roadmap: yes*
