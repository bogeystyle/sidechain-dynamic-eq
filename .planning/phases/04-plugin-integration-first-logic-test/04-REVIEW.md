---
phase: 04-plugin-integration-first-logic-test
reviewed: 2026-11-25T00:00:00Z
depth: standard
files_reviewed: 15
files_reviewed_list:
  - src/plugin/ParameterLayout.h
  - src/plugin/ParameterLayout.cpp
  - src/plugin/ParamMap.h
  - src/plugin/PluginState.h
  - src/plugin/PluginState.cpp
  - src/plugin/Smoothing.h
  - src/plugin/KeyProbe.h
  - src/plugin/KeyProbe.cpp
  - src/plugin/PluginProcessor.h
  - src/plugin/PluginProcessor.cpp
  - src/plugin/MonitorMix.h
  - src/dsp/Band.h
  - src/dsp/Band.cpp
  - src/dsp/DynamicEqEngine.h
  - src/dsp/DynamicEqEngine.cpp
findings:
  critical: 0
  warning: 4
  info: 3
  total: 7
status: issues_found
---

# Phase 4: Code Review Report

**Depth:** standard. ParameterLayout.* was not read in detail (frozen table, out of scope).
No audio-thread allocation, lock or std::function was found. The 16-sample control grid, chunking and dry_ sizing are correct.

## Warnings

### WR-01: parseFinite is locale-dependent (R1)
**File:** `src/plugin/PluginState.cpp:23`
**Issue:** `std::strtod` uses LC_NUMERIC. JUCE writes `value` with '.'. If the host process has a comma-decimal locale, "0.5" parses as 0 and stops at '.', so `*end != '\0'`. Every fractional parameter then counts as absent and is reset to its default. The load is silently wrong, with `ok=1` logged.
**Fix:** use a locale-independent parse. For example `out = text.trim().getDoubleValue();` plus a check that the text is numeric. Or use `std::from_chars` (double, Apple clang 15 libc++ may lack it) or `std::istringstream` imbued with `std::locale::classic()`.

### WR-02: KeyProbeLogger lifetime depends on the destructor running on the message thread
**File:** `src/plugin/KeyProbe.cpp:36-39`, `src/plugin/PluginProcessor.cpp:280-294`
**Issue:** The Timer is started in `createPluginFilter` and stopped in the destructor, and both must run on the message thread (header comment only, not enforced). If the host destroys the processor on another thread, `stopTimer()` cannot wait for an in-flight `timerCallback`. That callback reads `probe_`, a member of the dying processor, which is a use-after-free. auval and some hosts instantiate off the main thread.
**Fix:** make the logger own a copy-free shared state: `std::shared_ptr<KeyProbe>` held by processor and logger. Alternatively, assert `juce::MessageManager::existsAndIsCurrentThread()` in both and skip the logger otherwise.

### WR-03: sanitizeAndResetAbsent can write to a non-PARAM node (R2)
**File:** `src/plugin/PluginState.cpp:47-59`
**Issue:** `getChildWithProperty(kId, id)` matches a child of any type. If a non-PARAM child has `id` == a parameter id, the code finds it, fails `hasType(kParam)`, skips the append and sets `value` on that wrong node. No PARAM child exists, so `replaceState` keeps the instance's current value instead of the default. This only happens with a corrupt or foreign blob. Duplicate PARAM ids: the first is validated, and APVTS also uses the first, so this is consistent. A bad second duplicate is left in the tree, which is harmless.
**Fix:** look up by type and id:
```cpp
juce::ValueTree child;
for (auto c : state) if (c.hasType (kParam) && c[kId].toString() == id) { child = c; break; }
```
Also remove non-PARAM children that carry an `id` property.

### WR-04: reset() applies a hard state clear with a gain step (R7)
**File:** `src/dsp/Band.cpp:97-103`, `src/plugin/PluginProcessor.cpp:97-100`
**Issue:** `Band::reset` zeroes `audioState_`, the detector and the ballistics. It then sets the gain to `mix_*gainDb`, dropping the current reduction in one sample. If a host calls `reset()` during playback (relocate or loop), an active band shows a step: the reduction jumps to 0 and the SVF state clears. A low-frequency band with a large gain gives an audible click. `mix_` is used consistently (`mix_*gainDb` equals `fadedGainDb(0)`), so the enable fade itself is not corrupted. `tickPhase_`, `bypassMix_` and the smoothers are intentionally untouched.
**Fix:** low priority. Either accept it, or clear only the detector and ballistics in `reset()` and leave `audioState_`.

## Info

### IN-01: NaN/Inf on the key bus reaches the output in Monitor modes (R4)
**File:** `src/plugin/MonitorMix.h:39-47`
**Issue:** The engine sanitizes non-finite input: Svf `tick` treats it as 0, and LevelDetector.h:93 resets a non-finite power. So Monitor = Main is safe whenever a band is active. `applyMonitor` copies or adds key samples unchecked. With Sidechain or Main + Sidechain and bypass off, NaN/Inf passes through the output gain to the host. Bypass is unaffected because it takes an exact dry copy (PluginProcessor.cpp:246). This needs a garbage key from the host and only affects a diagnostic mode.
**Fix:** `if (!std::isfinite (s)) s = 0.0f;` in the monitor loops, or accept it.

### IN-02: Raw sampleRate used by smoothers and bypass ramp while Band ignores invalid rates
**File:** `src/plugin/PluginProcessor.cpp:85-93`, `src/dsp/Band.cpp:51`
**Issue:** `Band::prepare` rejects non-finite or non-positive rates and keeps 48000. `ControlSmoother::prepare` and `bypassRamp_` use the raw value. At 0 the result is benign (coeff 1, ramp inf, both clamp to target). At a negative rate, `coeff_` is negative and the smoothers diverge. This is not realistic for a real host.
**Fix:** guard with `if (!(sampleRate > 0)) sampleRate = 48000.0;` at the top of `prepareToPlay`.

### IN-03: The allocation test cannot see malloc-based allocation
**File:** `tests/alloc_counter.cpp:1-2`
**Issue:** The file states that it counts only `operator new`. JUCE `HeapBlock` and `AudioBuffer` use malloc, so `sdeq_rt_tests` can pass while the audio thread allocates through them. I read no such path in the processor.
**Fix:** also interpose `malloc` or `free` (macOS `malloc_zone`) while the counting scope is alive, or document the limit in the test name.

## Verdicts for R1-R7
- R1: CONFIRMED for strtod (WR-01). REFUTED for snprintf in `stateFingerprint`: it only feeds a log line, and save and load use the same locale.
- R2: CONFIRMED, low reach (WR-03). Duplicate PARAM ids are consistent with APVTS (first wins).
- R3: NOT VERIFIED as a defect. The golden file carries 9-digit values (e.g. `0.229904547`, `100.000031`) produced by `convertFrom0to1` and float math, compared byte for byte. It could differ on another libm. I did not read the dump code, so no finding.
- R4: PARTIALLY CONFIRMED (IN-01). The engine sanitizes non-finite input, only the monitor copy leaks.
- R5: REFUTED. 0 samples makes the loop a no-op; the probe counts the block and logs Silent. More samples than prepared is fine because chunks are at most 16 and dry_ is sized to 16. `isSupportedLayout` forces mainIn == mainOut. Before `prepareToPlay` was not verified (detector and SVF defaults unread).
- R6: PARTIALLY CONFIRMED (WR-02). The logger touches only atomics, so `setStateInformation` and `replaceState` do not race it. Member order destroys the logger before `keyProbe_`. The off-thread destruction risk is real.
- R7: PARTIALLY CONFIRMED (WR-04). The gain step and state clear are real if the host resets mid-stream. The `mix_` interaction is correct.
- Also checked, no issue: rapid enable toggling (`becameEnabled` requires `mix_ == 0`), a second `prepareToPlay` mid-fade (prepare re-seeds `mix_` from `params_`, and the first tick snaps), and the control grid across blocks.

_Reviewed: 2026-11-25_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_

## Fix Log

| Finding | Commits (test, fix) | Test | Result |
|---------|---------------------|------|--------|
| WR-01 | e87e56a, b9daf2f | plugin_state: round trip is locale independent (WR-01) | RED under de_DE, GREEN |
| WR-02 | e41f5c1, 94605fc | plugin_keyprobe: off-thread destruction defers the logger to the message thread (WR-02) | RED (compile: no keyProbeHandle), GREEN; crash not forceable |
| WR-03 | 5748f8a, 4712ec8 | plugin_state: non-PARAM child ... (WR-03) | RED, GREEN |
| IN-01 | 06a32e1, 4855e2f (+803d3d9 updated old NaN-leak test) | monitor mix: non-finite key samples never reach the output (IN-01) | RED, GREEN |
| IN-02 | 36061a0, 2151a99 | plugin_host_props: invalid sample rates ... (IN-02) | RED (ramp test), GREEN |
