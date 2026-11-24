---
phase: 03-dynamics-engine
plan: "01"
subsystem: dsp
tags: [dynamics, gain-computer, soft-knee, ballistics, level-detector, band, tdd, catch2, oracle]
status: complete
requires:
  - phase: 02-filter-core
    provides: "SvfDesign/tick/SvfCoeffs (BandPass 0 dB peak, setGainDb early-out), dsp_test_utils.h oracle helpers"
provides:
  - "reductionDb: cut-only quadratic soft knee (W = 6 dB), ratio [1,100], max cut [0,48] applied last (DYN-01)"
  - "onePoleCoef, flooredTauSec, Ballistics: dB one-pole, release on tie, snap below 1e-6 dB, detector-cycle floor"
  - "LevelDetector + DetectorTuning: band-pass SvfDesign, mean-square, sine-peak referenced dB level"
  - "Band + BandParams: detector -> gain computer -> ballistics -> setGainDb every sample, meter taps (D-14)"
  - "dyn test group (QUAL-01): independent oracle softKneeOracleDb, expectedGrDb, crossingTime; 10 tests"
affects: [03-02, 03-03, 03-04, 03-05]
key-files:
  created:
    - src/dsp/Band.cpp
    - src/dsp/Band.h
    - src/dsp/GainComputer.h
    - src/dsp/Ballistics.h
    - src/dsp/LevelDetector.h
    - tests/dyn_test_utils.h
    - tests/dyn_band_test.cpp
    - tests/dyn_gain_computer_test.cpp
    - tests/dyn_ballistics_test.cpp
  modified:
    - CMakeLists.txt
    - tests/CMakeLists.txt
key-decisions:
  - "B1/B2 judge crossings at the exact fractions 1-1/e and 1/e, not the rounded 0.632/0.368 (the rounding alone is 3.15 samples at tau*fs = 9600)"
  - "B1 adds a release = 2 x attack pass so the attack and release branches cannot be confused (equal coefficients hide it)"
  - "reductionDb and LevelDetector also guard non-finite threshold/knee and a non-finite mean-square input (T-03-01)"
  - "Band::updateGain does not look at params.enabled; the engine (03-04) skips disabled bands"
requirements-completed: [DYN-01, QUAL-01]
actuals:
  tokens: 10085   # chars/4 over the added lines of src/, tests/ and CMakeLists.txt
  tasks: 3
  commits: 5
plan_head_before: 2eb2d11bae334132f70e97753bea3a12f02584b1
plan_head_after: 1cdb51bd24ae6c8ad6a3963bfe90dfd691601bef
completed: 2026-11-23
---

# Phase 03 Plan 01: Dynamics chain tracer, gain computer and ballistics Summary

One key tone now travels key -> band-pass detector -> soft-knee gain computer -> dB ballistics -> band gain and settles at the oracle's 9.0 dB reduction (measured 2.0e-2 dB off), and the gain computer (43,290-point grid, 1e-12) and ballistics (time constants within 1e-3 sample at 3 rates) are pinned to independent oracles.

## Accomplishments

- Tracer (Task 1): `GainComputer.h`, `Ballistics.h`, `LevelDetector.h`, `Band.h/.cpp` wired into `sdeq_dsp`; `dyn band tracer` passes and the band's audio `SvfCoeffs` are bit-identical to a fresh `SvfDesign::setup(Bell, 48000, 1000, 1, 0 - reductionDb())`. RED commit first (stubs, test failing at 0.0 vs 9.0), GREEN second.
- G1 (Task 2): five tests against `softKneeOracleDb`, a deliberately different (output-level) arithmetic form: anchors, 43,290-point grid, knee edges and continuity, clamps and identities, monotonicity, non-finite inputs. No library change was needed, so there is no `feat` commit for this task.
- B1-B3 (Task 3): time constants at tau {1, 10, 100} ms x fs {44.1, 48, 96} kHz, the detector-cycle floor (1 ms at 60 Hz measures 1/60 s), snap after 16.3 tau, the tie via `setCoefficients(0, 0)`, and NaN/inf/negative targets. `crossingTime` written RED-first (stub returned 0.0, three tests failed).
- Real-time grep gate over `src/dsp` prints nothing; the `sdeq_dsp` build has no warnings (-Wall -Wextra -Wpedantic -Wshadow -Wconversion); `src/plugin` untouched; no branch change.

## Calibration

Every `dyn` CALIBRATION line (`ctest -V -R "^dyn" | grep CALIBRATION`). Margin = tolerance / measured worst; under 10x is flagged LOW (D-05, D-17). No tolerance was edited at any point.

| Test | Threshold | Measured worst | Margin |
|------|-----------|----------------|--------|
| dyn band tracer (steady GR vs oracle 9.0 dB) | 0.05 dB | 2.042e-02 dB | 2.45 **LOW** |
| dyn gain computer: grid vs oracle (43290 points) | 1e-12 dB | 7.105e-15 dB | 141 |
| dyn gain computer: knee lower edge, next level up | 1e-12 dB | 7.889e-31 dB | 1.27e18 |
| dyn gain computer: knee upper edge agreement | 1e-12 dB | 0.0 | inf |
| dyn gain computer: knee edge continuity (1e-9 dB step) | 1e-8 dB | 7.5e-10 dB | 13.3 |
| dyn oracle: soft knee anchors | 1e-12 dB | 0.0 | inf |
| dyn oracle: crossing helper, rising | 1e-3 samples | 0.0 | inf |
| dyn oracle: crossing helper, falling | 1e-3 samples | 0.0 | inf |
| dyn ballistics: time constants (B1, 18 runs, both passes) | 1 sample | 1.023e-03 samples (signed +1.023e-03 attack and release) | 977 |
| dyn ballistics: detector-cycle floor (B2, 6 runs) | 1 sample | 1.023e-03 samples | 977 |
| dyn ballistics: hold reaches 12 dB (B3) | 1e-6 dB | 4.263e-12 dB | 2.35e5 |

LOW margin, tracer: this is a deterministic bias, not noise. The mean-square one-pole with tau = 0.5/f leaves a 2f ripple of relative amplitude 1/sqrt(1+(2*w*tau)^2) = 0.157 at 1 kHz; the log of that ripple has a mean of about -0.027 dB in level, times the slope s = 0.75, about 0.020 dB in reduction, matching the measured 2.04e-2. It cannot grow with run length. At f_det >= 2.5 kHz the 0.2 ms integration floor applies and the bias shrinks (RESEARCH measured 0.009 dB at 4 kHz, not assumed here, D-17). Plans 03-02..03-03 with a 1 kHz detector must budget about 0.02 dB for it. The continuity margin of 13.3 is structural (slope 0.75 x 1e-9 step), not noise.

### Teeth checks (mutate, confirm red, revert; every revert verified with `diff`)

| Mutation | Test that failed |
|----------|------------------|
| Task 1 RED: stubbed chain (`updateGain` returns 0) | dyn band tracer: measured 0.0 vs 9.0, coefficient equality also false |
| Drop the factor 2 in `std::max (2.0 * ms_, ...)` in LevelDetector.h | dyn band tracer: measured 6.72 dB vs 9.0 (error 2.278 dB) |
| Knee divisor `2.0 * width` -> `width` in GainComputer.h | dyn gain computer: grid vs oracle (worst 2.728 dB), knee boundaries (continuity 2.25 dB), clamps and identities (monotone check); anchors and non-finite stayed green, as they should |
| Task 3 RED: `crossingTime` stub returns 0.0 | dyn oracle: crossing helper (480 samples off), B1, B2; B3 does not use it and passed |
| Ballistics: attack coefficient for both branches | dyn ballistics: attack and release time constants (B1, release = 2 x attack pass) |
| Ballistics: snap threshold replaced by `r_ >= 0.0` | dyn ballistics: snap, tie and non-finite target (B3) |

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug in plan arithmetic] B1/B2 use exact crossing fractions**
- **Found during:** Task 3 design
- **Issue:** the plan's "0.632*9" and "0.368*v0" are rounded. 1 - 1/e is 0.632121, so the rounded level shifts the crossing by 3.3e-4 x tau*fs, which is 3.15 samples at 100 ms and 96 kHz and cannot meet the plan's own 1-sample tolerance.
- **Fix:** levels are `9*(1 - exp(-1))` and `v0*exp(-1)`. The tolerance stays 1 sample; measured worst is 1.0e-3.
- **Files modified:** tests/dyn_ballistics_test.cpp
- **Commit:** f5ab397

**2. [Rule 2 - Missing coverage] B1 second pass with release = 2 x attack**
- **Found during:** Task 3 teeth check planning
- **Issue:** B1 as specified uses attack = release, so the plan's own mutation (attack coefficient for both branches) cannot make B1 fail, and branch selection would be unguarded until 03-03/03-04.
- **Fix:** each (tau, fs) also runs with release = 2 tau (9 more runs, `REQUIRE` 9 + 9), checking the attack at tau*fs and the release at 2*tau*fs, same 1-sample tolerance. The mutation now fails B1.
- **Files modified:** tests/dyn_ballistics_test.cpp
- **Commit:** f5ab397

**3. [Rule 2 - Hardening] extra non-finite guards (T-03-01)**
- **Issue:** the plan sanitizes level, ratio and max cut only. A non-finite threshold or knee would give NaN, and a key beyond about 1e154 overflows y*y and would latch the mean-square in NaN.
- **Fix:** `reductionDb` returns 0 when level - threshold is non-finite and treats a non-finite knee as a hard knee (covered by `dyn gain computer: non-finite inputs`); `LevelDetector::step` zeroes a non-finite p. The overflow guard is not exercised by any test yet; 03-02 D4 could add a 1e155 key if wanted.
- **Files modified:** src/dsp/GainComputer.h, src/dsp/LevelDetector.h
- **Commit:** f97b83a

**4. [Attribution] commit trailer** is `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>` (the attribution instruction for this run) instead of the plan's `Claude Opus 5.5` text.

**Plan-allowed variations, not defects:** Task 2 changed no library code, so no `feat(03-01): gain computer passes G1` commit exists. Task 3's `feat` commit changes only `tests/dyn_test_utils.h` (`crossingTime`); `Ballistics.h` needed no change.

## Test Results

`.venv/bin/ctest --test-dir build --output-on-failure --no-tests=error -R "^dyn"`:

```
100% tests passed out of 10

Total Test time (real) =   0.03 sec
```

Full suite (`.venv/bin/ctest --test-dir build --output-on-failure --no-tests=error`; 62 earlier + 10 new):

```
100% tests passed out of 72

Total Test time (real) =   7.66 sec
```

## API for Plans 03-02..03-05

All in `sdeq::dsp`, include path `dsp/...`; `GainComputer.h`, `Ballistics.h`, `LevelDetector.h` are header-only, `Band` is .h/.cpp.

- `double reductionDb (levelDb, thresholdDb, ratio, kneeDb, maxCutDb) noexcept`; `kKneeDb = 6.0`, `kMaxRatio = 100.0`, `kMaxCutLimitDb = 48.0`. Inside `Band` call it qualified (`sdeq::dsp::reductionDb`): the accessor `Band::reductionDb()` hides the plain name.
- `double onePoleCoef (tauSec, sampleRate)`, `double flooredTauSec (userMs, detectorHz, minCycles)`, `kReductionSnapDb = 1e-6`.
- `Ballistics::{setCoefficients (attack, release), step (targetDb), value(), reset()}`; default coefficients 0 (instant).
- `DetectorTuning {integrationCycles 0.5, minIntegrationMs 0.2, minBallisticCycles 1.0}`; `kMaxKeyChannels = 2`, `kLevelFloorPower = 1e-12`, `kMeanSquareSnap = 1e-30`, `kLevelFloorDb = -120`.
- `LevelDetector::{prepare (fs, freqHz, q, tuning), setFrequency, setQ, setTuning, resetFilters(), reset(), step (const double* key, int numKey), levelDb(), meanSquare(), bandOutput (ch), frequencyHz(), q()}`. A null key or numKey 0 reads as silence and does not advance the band-pass states.
- `BandParams {enabled, type, freqHz, q, gainDb, thresholdDb, ratio, maxCutDb, attackMs, releaseMs, externalKey, detectorFollowsBand, detectorFreqHz}` with defaulted `operator==`; `kMaxAudioChannels = 2`.
- `Band::{prepare (fs), setParams, setTuning, reset(), updateGain (const double* key, int numKey), processAudio (ch, x), params(), levelDb(), reductionDb(), detectorOutput (ch), audioCoeffs(), detectorHz()}`. `updateGain` does not check `enabled`. `setParams` redesigns the audio filter with `gainDb - r` (D-11) and does not reset state except on the enabled false -> true edge (full reset) or an externalKey change (detector band-pass states only).
- Tests: `sdeq::test::{softKneeOracleDb, expectedGrDb, crossingTime}` in `tests/dyn_test_utils.h` (no `dsp/` include). Timing convention: index 0 after a step is one sample after it, so time in samples = `crossingTime (...) + 1`. Use exact fractions 1-1/e and 1/e, never 0.632/0.368.

Known limitation carried to the 03-05 hand-off (D-06): shelf bands use the same band-pass at the shelf fc and Q.

## Threat Flags

None. Pure arithmetic library code; no network, file or auth surface. T-03-01..T-03-03 mitigations are in place (non-finite key treated as silence by `tick`, non-finite level gives 0, NaN snaps to 0, fixed-size arrays, grep gate clean).

## Self-Check: PASSED

All nine created files exist, `Band.cpp` appears once in CMakeLists.txt, `tests/dyn_test_utils.h` includes no `dsp/` header, and the five task commits (9e1cb30, f97b83a, 85b2942, f5ab397, 1cdb51b) are ancestors of HEAD with the RED commit older than the GREEN commit for the tracer and for B1-B3.
