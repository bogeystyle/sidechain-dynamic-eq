---
phase: 03-dynamics-engine
plan: "03"
subsystem: dsp
tags: [dynamics, band, ballistics, thd, detector-frequency, tdd]
provides: [runBand, BandTrace, thdDb, S3/S4/S5 band tests]
key-files:
  created: [tests/dyn_test_helpers.h, tests/dyn_band_dynamics_test.cpp]
  modified: [tests/dyn_test_utils.h, tests/dyn_band_test.cpp, tests/CMakeLists.txt]
key-decisions:
  - "D-21: S3 cross-rate spread split: symmetric settings <= 0.05 ms (rate-independence proof); asymmetric settings <= 1% of the setting (branch-switching bias of the 2 f_det ripple). 10% per-rate accuracy unchanged."
requirements-completed: [DYN-07, DYN-03]
actuals:
  tasks: 3
  commits: 6
status: complete
---

# Phase 3 Plan 03: Band timing, 60 Hz THD and independent detector frequency

Band step response matches attack/release within 10% at 44.1/48/96 kHz, a 60 Hz key ducks a 60 Hz band at THD <= -47 dB with 0.10 dB gain ripple, and the independent detector frequency moves where the band listens without moving where it cuts. No src/ changes were needed.

## Accomplishments
- tests/dyn_test_helpers.h: BandTrace, runBand; dyn_band_test.cpp uses it. thdDb in dyn_test_utils.h with two oracle self-tests.
- S3 (21 runs incl. 20/20 and 300/300), LF floor, silent key; S4 THD/ripple plus floors-off teeth; S5 plus five DYN-03 edge tests (11 new band tests, 2 oracle tests).

## Calibration
| Test | Threshold | Measured worst | Margin |
|------|-----------|----------------|--------|
| S3 attack error (fraction) | 0.10 | 0.0576 | 1.74x LOW |
| S3 release error (fraction) | 0.10 | 0.0164 (20/20; asym worst 0.0033) | 6.1x LOW |
| S3 symmetric rate spread (ms) | 0.05 | 0.0044 | 11.4x |
| S3 asymmetric rate spread (fraction of setting) | 0.01 | 0.00235 (0.312 ms at 300 ms attack) | 4.25x LOW |
| LF attack floor, 1 ms at 60 Hz | >= 16 ms | 30.752 ms at all rates | 1.9x LOW |
| S4 THD ratio (linear) | 0.01 | 0.00408 | 2.45x LOW |
| S4 GR pk-pk (dB) | 0.5 | 0.1035 | 4.83x LOW |
| S5 4 kHz key vs oracle (dB) | 0.1 | 0.0088 | 11.4x |
| S5 1 kHz probe vs -meanGR (dB) | 0.2 | 3.0e-11 | >1e9 |
| S5 4 kHz probe vs cookbook (dB) | 0.1 | 1.9e-5 | >5e3 |

THD per setting (identical across rates to 0.01 dB): 10/100 ms -56.99 dB, pk-pk 0.033 dB, mean GR 6.005; 0.5/5 and 0.1/1 ms -47.78 dB, pk-pk 0.1035 dB, mean GR 5.674 (floors make both settings identical). Teeth: floors off at 0.1/1 ms, 48 kHz: THD -11.02 dB, pk-pk 7.79 dB (test requires > -40).
Attack per setting at 44.1/48/96k (ms): 20/100: 20.851/20.817/20.825; 20/300: 21.151/21.130/21.104; 50/100: 50.944/50.953/50.904; 50/300: 51.927/51.830/51.857; 300/100: 293.655/293.857/293.967. Release about setting + 0.32 ms. Symmetric: 20/20 20.232/20.231/20.227, 300/300 300.086/300.085/300.081.

## Teeth checks (library mutations, reverted)
- Ballistics coefficient with fs hard-wired to 48000: S3 asymmetric spread 0.617 (limit 0.01), symmetric spread 176 ms, attack error 0.51: fails.
- Detector always follows band (Band.cpp detector-frequency selection): 4 of 6 detector-freq tests fail (coeffs/detector hz, cut position, independent detector, non-finite).
- THD teeth: floors-off DetectorTuning gives -11 dB.

## Deviations
**D-21 (orchestrator decision) [S3 spread]:** the planned single 0.05 ms cross-rate spread failed at 0.312 ms for asymmetric 300/100. Diagnosis: symmetric settings spread only 0.005 ms (coefficient math is rate-exact); with attack != release the 2 f_det mean-square ripple on the dB target is rectified by attack/release branch switching, and its size depends on how 8 kHz sits on each rate's grid. Split into (1) symmetric <= 0.05 ms and (2) asymmetric <= 1% of setting, per-rate 10% accuracy unchanged. Measured numbers above. Intermediate commit bc2798b/667c8b5 carried the failing version; fixed in 56d8a1e.
Otherwise none; no src/ files changed.

## Test Results
- `ctest -R "^dyn"`: 100% tests passed, 0 failed out of 31 (1.36 s).
- Full suite: 100% tests passed, 0 failed out of 93 (8.80 s).
- Grep gate on src/dsp empty; DetectorTuning defaults unchanged; no src/ diff.

## Self-Check: PASSED
