# Stopgap Editor Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the generic editor with a usable one: four band strips, a top row, and a static combined EQ curve.

**Architecture:** A JUCE-free `CurveModel` computes the combined response from the same `makeCoeffs` the audio uses. JUCE components (`BandStrip`, `CurveView`, `SidechainEQEditor`) bind to the APVTS through attachments only. Nothing touches the audio thread.

**Tech Stack:** C++20, JUCE 9.0.5 (juce_gui_basics via juce_audio_utils), Catch2 3.16.1, CMake/Ninja from .venv.

**Spec:** docs/superpowers/specs/2026-12-02-stopgap-editor-design.md

## Global Constraints

- The parameter table is frozen: never edit src/plugin/ParameterLayout.* or tests/golden/params.golden.
- No audio-thread changes: processBlock, the engine and src/dsp stay as they are.
- Attachments only (SliderAttachment, ButtonAttachment, ComboBoxAttachment); no raw parameter writes from the UI.
- Editor size 960 x 600, not resizable. LookAndFeel_V4 dark scheme.
- Curve: 20 Hz to 20 kHz on a log axis, -30 to +30 dB, 0 dB line, caption "Static EQ (ducking not shown)".
- Zero compiler warnings (-Wfloat-equal is on: use juce::exactlyEqual). Always `ctest --no-tests=error`.

## Review Focus

1. Opening and closing the editor repeatedly (pluginval does this): no leak, no dangling timer. Test: create and destroy the editor 20 times.
2. Curve before prepareToPlay (sample rate 0): it must use 48 kHz, not divide by zero. Test in CurveView.
3. Band frequency at 20 kHz with a 44.1 kHz host: the curve stays finite. Test in CurveModel.
4. Host automation while the editor is open: the controls follow. Test in the editor test.
5. All bands off: the curve is exactly 0 dB everywhere. Test in CurveModel.

---

### Task 1: CurveModel (JUCE-free)

**Files:**
- Create: `src/plugin/CurveModel.h` (header-only)
- Test: `tests/curve_model_test.cpp` (add to `sdeq_tests` in tests/CMakeLists.txt)

**Interfaces:**
- Produces: `namespace sdeq { struct CurveBand { bool on {}; sdeq::dsp::FilterType type { sdeq::dsp::FilterType::Bell }; double freqHz { 1000.0 }, q { 1.0 }, gainDb { 0.0 }; }; double combinedResponseDb (const std::array<CurveBand, 4>& bands, double sampleRate, double freqHz) noexcept; CurveBand toCurveBand (const BandParamValues& v) noexcept; }`. Sums `EqResponse::magnitudeDb (makeCoeffs (type, sampleRate, freqHz, q, gainDb), sampleRate, f)` over enabled bands. A non-positive or non-finite sampleRate counts as 48000. `toCurveBand` reuses `toBandParams` from ParamMap.h for on/type mapping.

- [ ] **Step 1: Write the failing tests** (names start "curve model: ")
  - all bands off → exactly 0.0 at 20, 1000, 20000 Hz
  - one Bell 1 kHz, Q 1, -12 dB → -12.0 at 1 kHz (within 0.01 dB) and > -0.5 at 20 Hz
  - two bands → equals the sum of each band's EqResponse::magnitudeDb at 100, 1000, 5000 Hz (within 1e-9)
  - Low Shelf at 20000 Hz, 44.1 kHz, -24 dB → finite at every 1/3-octave from 20 Hz to 20 kHz
  - sampleRate 0 → same result as 48000
  - toCurveBand of BandParamValues {on 1, type 2, freq 8000, q 0.7, gain 6} → on, HighShelf, 8000, 0.7, 6
- [ ] **Step 2: Run** `PATH="$PWD/.venv/bin:$PATH" cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build --target sdeq_tests` → build fails (header missing). Commit the RED tests.
- [ ] **Step 3: Implement** `src/plugin/CurveModel.h`.
- [ ] **Step 4: Run** `.venv/bin/ctest --test-dir build --no-tests=error -R "^curve model"` → all pass.
- [ ] **Step 5: Commit** `feat(editor): combined EQ response model`.

### Task 2: BandStrip and CurveView components

**Files:**
- Create: `src/plugin/editor/BandStrip.h`, `src/plugin/editor/BandStrip.cpp`, `src/plugin/editor/CurveView.h`, `src/plugin/editor/CurveView.cpp`
- Modify: `CMakeLists.txt` (append the two .cpp files to `SDEQ_PLUGIN_SOURCES`)
- Test: `tests/plugin_editor_test.cpp` (add to `sdeq_plugin_tests`)

**Interfaces:**
- Consumes: `sdeq::params::bandParamId`, the `k*` suffix constants, `CurveBand`, `combinedResponseDb`, `toCurveBand`.
- Produces:
  - `class BandStrip : public juce::Component` with `BandStrip (juce::AudioProcessorValueTreeState&, int bandIndex0to3)`, `const juce::StringArray& attachedParameterIds() const noexcept` (13 ids), `bool isDetectorFreqEnabled() const noexcept`. Controls: On (toggle), Type (combo), Freq, Q, Gain, Threshold, Ratio, Max Cut, Attack, Release (rotary knobs with text boxes and a label), Key (combo), Detector Follows Band (toggle), Detector Freq (knob, disabled while follow is on). Strip title "Band N".
  - `class CurveView : public juce::Component, private juce::Timer` with `CurveView (juce::AudioProcessorValueTreeState&, std::function<double()> sampleRate)`, `double responseDbAt (double freqHz) const` (same numbers it paints), and a 30 Hz timer that repaints only when one of the 20 curve-relevant raw values changed. Band markers at (freq, static gain) for enabled bands.
- [ ] **Step 1: Write the failing tests** (names start "plugin_editor: ")
  - a BandStrip for band 3 reports the 13 `b3_*` ids, each once
  - detector freq is disabled when `b2_detfollow` is 1 and enabled after setting it to 0 and pumping the run loop (`CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.2, false)`)
  - CurveView with `b1_on` 1, Bell 1 kHz, gain -12 → `responseDbAt (1000)` within 0.01 dB of `combinedResponseDb` for the same values at 48000
  - CurveView with a sample-rate function returning 0 → same as 48000 (Review Focus 2)
- [ ] **Step 2: Run** the build → fails. Commit RED.
- [ ] **Step 3: Implement** the two components.
- [ ] **Step 4: Run** `ctest --no-tests=error -R "^plugin_editor"` → pass.
- [ ] **Step 5: Commit** `feat(editor): band strip and static curve components`.

### Task 3: SidechainEQEditor wired into the processor

**Files:**
- Create: `src/plugin/editor/PluginEditor.h`, `src/plugin/editor/PluginEditor.cpp` (add to `SDEQ_PLUGIN_SOURCES`)
- Modify: `src/plugin/PluginProcessor.cpp` (`createEditor` returns `new SidechainEQEditor (*this)`)
- Test: `tests/plugin_editor_test.cpp`

**Interfaces:**
- Consumes: `BandStrip`, `CurveView`, `SidechainEQAudioProcessor::getAPVTS()`, `getSampleRate()`.
- Produces: `class SidechainEQEditor : public juce::AudioProcessorEditor` with `explicit SidechainEQEditor (SidechainEQAudioProcessor&)` and `juce::StringArray attachedParameterIds() const` (all 55). Top row: Bypass (toggle), Output Gain (knob), Monitor (combo); then the CurveView; then four BandStrips side by side. Size 960 x 600, not resizable.
- [ ] **Step 1: Write the failing tests**
  - `createEditor()` returns a `SidechainEQEditor` of size 960 x 600
  - `attachedParameterIds()` sorted equals every processor parameter id sorted, no duplicates (55)
  - create and destroy the editor 20 times while processing a block between each (Review Focus 1)
  - set `b1_gain` to -6 via `setValueNotifyingHost`, pump the run loop 0.2 s → the Band 1 gain knob shows -6 (Review Focus 4)
- [ ] **Step 2: Run** → fails. Commit RED.
- [ ] **Step 3: Implement** the editor and `createEditor`.
- [ ] **Step 4: Run** the full gate: `scripts/build-install.sh` (PASS auval), `scripts/validate-pluginval.sh` (PASS strictness 5, editor tests included), full `ctest --no-tests=error`, forced recompile with zero warnings, `^plugin_rt_safety` still zero allocations.
- [ ] **Step 5: Commit** `feat(editor): replace the generic editor`.
