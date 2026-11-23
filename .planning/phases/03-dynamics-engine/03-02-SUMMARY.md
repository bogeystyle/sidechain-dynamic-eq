---
phase: 03-dynamics-engine
plan: "02"
status: partial
subsystem: dsp
tags: [detector, calibration, band, tdd]
provides: [detector tests D1-D4, band S2 sweep and D-11 tests, toneWithFade, wholePeriodWindow]
key-files:
  created: [tests/dyn_detector_test.cpp]
  modified: [tests/dyn_test_utils.h, tests/dyn_band_test.cpp, tests/CMakeLists.txt, src/dsp/LevelDetector.h]
key-decisions:
  - "Stopped at S1 (D-05/D-17): maxCut is applied per sample before ballistics, so ripple clipped at the cap biases the mean; tolerance not loosened"
requirements-completed: [DYN-02, DYN-06, DYN-01]
actuals: {tasks: 2, commits: 5}
---

# Phase 03 Plan 02: detector calibration and band static curve (PARTIAL)

Tasks 1 and 2 done (detector calibrated, stereo link bit-exact, one real FMA defect fixed); Task 3 tests written, S2 and D-11 pass, S1 fails at 0.116 dB at cap-adjacent points and is reported, not loosened.

## Accomplishments
- D1/D2: detector level matches the sine-peak scale and the cookbook band-pass oracle. Added a levelDb() factor-2 check (the plan measured only meanSquare, so a missing factor 2 passed).
- D3/D4 and empty-key edges: all pass. Defect fixed in LevelDetector.h: `p += y*y` compiled to an FMA, so swapping L and R changed the level in the last bit; the square now sits in its own statement.
- D-11 static-minus-reduction coefficients (9 runs) and S2 sweep (186 runs) pass.

## Calibration
| Test | Threshold | Measured worst | Margin |
|------|-----------|----------------|--------|
| detector tone level | 0.05 dB | 5.4e-13 | huge |
| detector bandpass response | 0.15 dB | 6.6e-05 | 2270x |
| detector stereo link (5) | 0.01 dB | 4.4e-16 | huge |
| band sweep >= f_det | 0.1 dB | 0.0204 | 4.9x LOW |
| band sweep < f_det | 0.5 dB | 0.138 | 3.6x LOW |
| band static curve (S1) | 0.05 dB | 0.116 | 0.43x FAIL |

## Deviations
1. [Rule 1] FMA channel-order defect in LevelDetector (fixed, commit d88cc1c).
2. [Test addition] levelDb() cross-check in D1/D2.
3. OPEN, S1 failure (stopped per D-05/D-17). Points above 0.05 dB, all with the unclipped expected reduction at or near the cap or on the steady-state ripple: T-16 R2 cut3 exp 3.000 got 2.884; T-22 R2 cut6 exp 6.000 got 5.884; T-16 R20 cut6 exp 5.700 got 5.606; the rest (T-16/-22/-40 uncapped) are 0.02-0.03 dB low (the known +0.02 dB level bias times slope). Cause: the 2f mean-square ripple (about +-0.6 dB level) is clipped by the per-sample max cut before the ballistics average it, so the mean sits about ripple/pi (about 0.1 dB at ratio 2) below the cap. Needs a decision: oracle/grid change (avoid points within ripple of the cap, or widen tolerance with recorded numbers) or apply the cap after ballistics.

## Test Results
Teeth: factor-2 removal fails both D1/D2; stereo-link test failed before the FMA fix. Last full run: all tests pass except `dyn band static curve: steady reduction matches the oracle` (committed RED).

## Self-Check: FAILED (S1 open)
