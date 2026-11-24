---
phase: 03-dynamics-engine
plan: "02"
status: complete
subsystem: dsp
tags: [detector, calibration, band, tdd]
provides: [detector tests D1-D4, band S1/S2/D-11 tests, toneWithFade, wholePeriodWindow, reductionRippleDb]
key-files:
  created: [tests/dyn_detector_test.cpp]
  modified: [tests/dyn_test_utils.h, tests/dyn_band_test.cpp, tests/CMakeLists.txt, src/dsp/LevelDetector.h]
key-decisions:
  - "D-20: max cut clamps the per-sample target before the ballistics; cap-adjacent static points use a derived one-sided ripple-clipping bound"
requirements-completed: [DYN-02, DYN-06, DYN-01]
actuals: {tasks: 3, commits: 7}
---

# Phase 03 Plan 02: detector calibration and band static curve

Detector level is calibrated to the sine-peak scale and the band-pass oracle, stereo link is bit-exact, and the band static curve, static-minus-reduction coefficients and 186-point sweep hold at three sample rates.

## Accomplishments
- D1/D2: detector level matches the cookbook band-pass oracle; added a levelDb() factor-2 cross-check (the plan measured only meanSquare, so a missing factor 2 passed).
- D3/D4 and empty-key edges pass. Defect fixed in LevelDetector.h: `p += y*y` compiled to an FMA, so swapping L and R changed the level in the last bit.
- S1 (72 runs), D-11 (9 runs), S2 (186 runs) pass.

## Calibration
| Test | Threshold | Measured worst | Margin |
|------|-----------|----------------|--------|
| detector tone level | 0.05 dB | 5.4e-13 | huge |
| detector bandpass response | 0.15 dB | 6.6e-05 | 2270x |
| detector stereo link (5) | 0.01 dB | 4.4e-16 | huge |
| band static curve, uncapped (55 pts) | 0.05 dB | 0.0259 | 1.93x LOW |
| band static curve, cap-adjacent (17 pts), shortfall vs bound 0.05 + ripple/pi | ratio-2 bound 0.168 dB | 0.116 (T-16 R2 cut3; T-22 R2 cut6 also 0.116; T-16 R20 cut6 0.094) | 1.45x LOW |
| band sweep >= f_det | 0.1 dB | 0.0204 | 4.9x LOW |
| band sweep < f_det | 0.5 dB | 0.138 | 3.6x LOW |

## Deviations
1. [Rule 1] FMA channel-order defect in LevelDetector (commit d88cc1c).
2. levelDb() cross-check added to D1/D2 (teeth: removing the factor 2 fails both).
3. D-20: cap-adjacent static points use a derived one-sided ripple-clipping bound; measured numbers recorded (D-05). Max cut clamps the target before the ballistics (D-10/D-11 unchanged), so a ripple clipped at the cap lowers the mean by at most ripple/pi; never an over-cut. Points with expected + ripple < maxCut keep the two-sided 0.05 dB tolerance; cap-adjacent points assert max <= maxCut and shortfall <= 0.05 + ripple/pi. Helper `reductionRippleDb(ratio)` in tests/dyn_test_utils.h derives the ripple (h = 0.157, 0.74 dB peak level swing times 1 - 1/ratio).

## Note for 03-03
Step-timing and THD tests must keep steady states away from max cut, or account for the D-20 ripple/pi bound.

## Test Results
- `-R "^dyn"`: 100% tests passed out of 18, total 0.75 s.
- Full suite: 100% tests passed out of 80, total 8.40 s.
- grep gate on src/dsp: empty. No src/plugin edits.

## Self-Check: PASSED
