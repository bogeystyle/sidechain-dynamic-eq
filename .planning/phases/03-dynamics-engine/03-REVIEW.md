---
phase: 03-dynamics-engine
reviewed: 2026-11-24T00:00:00Z
depth: standard
files_reviewed: 19
files_reviewed_list:
  - src/dsp/GainComputer.h
  - src/dsp/Ballistics.h
  - src/dsp/LevelDetector.h
  - src/dsp/Band.h
  - src/dsp/Band.cpp
  - src/dsp/DynamicEqEngine.h
  - src/dsp/DynamicEqEngine.cpp
  - CMakeLists.txt
  - tests/CMakeLists.txt
  - tests/dyn_test_utils.h
  - tests/dyn_test_helpers.h
  - tests/dyn_gain_computer_test.cpp
  - tests/dyn_ballistics_test.cpp
  - tests/dyn_detector_test.cpp
  - tests/dyn_band_test.cpp
  - tests/dyn_band_dynamics_test.cpp
  - tests/dyn_engine_test.cpp
  - tests/dyn_engine_invariance_test.cpp
  - tests/dyn_engine_robust_test.cpp
findings:
  critical: 0
  warning: 3
  info: 5
  total: 8
status: issues_found
---

# Phase 3: Code Review Report

**Reviewed:** 2026-11-24
**Depth:** standard
**Files Reviewed:** 19
**Status:** issues_found

## Summary

The seven src/dsp files and both CMake files were read in full. dyn_test_utils.h and dyn_test_helpers.h were also read in full. The test .cpp files were only grepped and sampled, as the budget required: the robust and invariance tests were read in part, and the rest were pattern-checked. Nothing was built or run.

The core is sound. Non-finite input is handled in layers. `tick()` sanitizes its input and resets the filter state on overflow. The detector guards a non-finite `p`. `Ballistics::step` treats a bad target as 0. `Band::sanitize` keeps the previous value for non-finite parameters. The engine is a single per-sample loop with no scratch buffers, so block-size invariance holds by construction. The oracles in dyn_test_utils.h use a different arithmetic form from the library and do not include any dsp/ header. The invariance test compares bit-exactly across 3 sample rates and 6 partitions, and the robust test asserts exact zero state after a long silent tail. I found no BLOCKER-level defects. The decisions D-20 and D-21 and the short mean-square integration are not flagged.

The three warnings are unclamped parameter ranges that can make the ballistics or the gain computer misbehave when the engine is driven directly with extreme values.

## Warnings

### WR-01: Unbounded attack/release times can stop the ballistics from engaging, or freeze a reduction forever

**File:** `src/dsp/Band.cpp:25-26` (with `src/dsp/Ballistics.h:12-18` and `:50-51`)
**Issue:** `sanitize` only applies `std::max (..., 0.0)` to `attackMs` and `releaseMs`, so there is no upper bound. Two failure modes follow.
1. Snap vs slow attack. From r = 0 the first attack step gives r = target * (1 - a). If that is below `kReductionSnapDb` (1e-6), the snap sets r back to 0 every sample. The band then never engages for targets below about 1e-6 / (1 - a). At 48 kHz, 1 s attack gives 1 - a of about 2.1e-5, so targets under about 0.05 dB never engage. A 10 s attack at 96 kHz leaves targets under about 1 dB dead.
2. Overflow to a = 1. With an extreme finite value such as 1e308 ms, `exp(-1/samples)` rounds to exactly 1.0. The one-pole then never moves. A release of that size latches the current reduction permanently, which defeats the D-08 guarantee of unity gain in finite time.

**Fix:** Clamp the times to an engine range in `sanitize`, for example `kMaxTimeMs = 10000.0`. Also drop the snap-to-0 when the target is above the snap threshold, so the attack can start. For example:
```cpp
r_ = target + a * (r_ - target);
if (target == 0.0 && ! (r_ >= kReductionSnapDb))
    r_ = 0.0;           // snap only while releasing
else if (! (r_ >= 0.0)) // NaN or tiny negative guard
    r_ = 0.0;
```

### WR-02: A threshold at or below the detector floor produces permanent gain reduction on silence

**File:** `src/dsp/Band.cpp:22` (with `src/dsp/LevelDetector.h:23` and `:98`)
**Issue:** The detector reports silence as `kLevelFloorDb` (-120 dB). `thresholdDb` is only checked for finiteness, with no range clamp. With `thresholdDb` of -150, `over` is +30 for silence, so a band with a NoReduction key, a disabled key, or a quiet input is cut by `s * 30`, up to `maxCutDb`. The inverse-sense result, a cut on no signal, is incorrect for a dynamic EQ. A caller or plugin-layer range of -60..0 hides this, but the engine API accepts arbitrary values.

**Fix:** Clamp the threshold in `sanitize` to a range whose lower edge sits above the floor plus half a knee, for example `std::clamp (thr, kLevelFloorDb + kKneeDb, 24.0)`. Alternatively, have `Band::updateGain` skip the gain computer (target = 0) when the level is at or below `kLevelFloorDb`.

### WR-03: Ballistics are updated even when the new parameters leave the effective coefficient unchanged, and `setTuning` has no no-op guard

**File:** `src/dsp/Band.cpp:72-77`
**Issue:** `Band::setParams` has a D-18 no-op guard (unchanged params leave state and arithmetic alone). `Band::setTuning` has no equivalent. A host calling `setDetectorTuning` every block with an unchanged value re-runs `setTuning` on every band, which recomputes `aMs_` and the ballistics coefficients. The results are identical, so the output is bit-identical. It is still wasted `exp` work that the project's own pattern avoids, and the band stores the tuning unsanitized (`tuning_ = tuning`), so a later reader of `tuning_` sees raw non-finite values. The sanitizing is repeated in two places (`LevelDetector::updateIntegration` and `flooredTauSec`).
**Fix:** Add `DetectorTuning::operator== = default` and return early when it is equal. Sanitize once in `Band::setTuning` before storing and forwarding.

## Info

### IN-01: `DynamicEqEngine::sampleRate_` is dead, and `prepare` stores an unvalidated rate

**File:** `src/dsp/DynamicEqEngine.cpp:7`, `src/dsp/DynamicEqEngine.h:47`
**Issue:** The member is written and never read. `Band::prepare` already validates the rate and keeps its own copy, so the engine copy can hold NaN or 0 while the bands hold the last valid rate.
**Fix:** Remove the member, or validate it the same way as `Band::prepare`.

### IN-02: Three separate channel-count constants with no consistency check

**File:** `src/dsp/LevelDetector.h:20`, `src/dsp/Band.h:12`, `src/dsp/DynamicEqEngine.h:21`
**Issue:** `kMaxKeyChannels`, `kMaxAudioChannels` and `DynamicEqEngine::kMaxChannels` are all 2, and the engine uses `kMaxChannels` for both audio and key frames. A change to one would silently overrun `keyFrame` or `audioState_`. `DynamicEqEngine.h` also uses `std::size_t` without including `<cstddef>`.
**Fix:** Add `static_assert (kMaxChannels <= kMaxAudioChannels && kMaxChannels <= kMaxKeyChannels);` and include `<cstddef>`.

### IN-03: Detector states go stale when the key source changes without an `externalKey` flip

**File:** `src/dsp/DynamicEqEngine.cpp:80-87`, `src/dsp/LevelDetector.h:68-69`
**Issue:** An external-keyed band switches between the host key, the internal fallback (UseInternal) and null silence (NoReduction) depending on whether the host supplies a key. `Band` resets the detector band-pass only when the `externalKey` parameter changes. When the host connects or disconnects the sidechain, the band-pass state belongs to a different signal, so there is a one-off transient. With null/0 key the band-pass states freeze (by design), so they resume from stale state when a key returns. This is mild and arguably intended, but it is not documented in `process()` or `NoKeyPolicy`.
**Fix:** Document it, or have the engine call `resetFilters` on the key-availability edge.

### IN-04: API-contract gaps in the engine header

**File:** `src/dsp/DynamicEqEngine.h:25-26`, `:36-37`
**Issue:** `bandParams()` and `band()` clamp an out-of-range index to band 0 or 3 instead of failing, which can hide caller bugs. `grTrace` must point at at least `kNumBands` entries, and the code indexes `grTrace[b]` unchecked, but the header does not say so. A single null key channel drops all key channels (`nk = 0`), including a valid channel 0.
**Fix:** State the `grTrace` length contract. Consider an assertion, or a documented behavior, for out-of-range indices and partial keys.

### IN-05: Test-side false-pass risks (low)

**File:** `tests/dyn_test_utils.h:61-62`, `tests/dyn_engine_robust_test.cpp:~96-110`
**Issue:**
- `crossingTime` returns 0.0 when the trace is already past the level at `start`. The doc comment states this. A mis-set `start` in a rise-time test would then pass with an error of 0 instead of failing.
- In the robust test, `bool finite = true;` is assigned and immediately overwritten before the tail loop, which makes the initialisation redundant.
- The robust test's tail check on exact zero covers only the last 1000 samples of the final block. This is adequate given the state checks above it.

Sampled evidence: grep found no `SKIP`, `[.]`, `[!mayfail]` or `[!shouldfail]` tags in the dyn tests, and the tolerances I inspected (`reductionRippleDb`, the oracle curves) are derived analytically rather than from the measured value. The remaining test .cpp files were not read in full.
**Fix:** Have the rise-time tests assert `y[start]` is on the near side of the level before calling `crossingTime`, and drop the redundant initialiser.

---

_Reviewed: 2026-11-24_
_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
