---
phase: 02-filter-core
plan: "04"
subsystem: dsp
tags: [svf, filt-02, response-grid, negative-control, catch2]
provides:
  - "FILT-02 response grid at 44.1/48/96 kHz (1080 configs, float and double paths)"
  - "Permanent negative control proving the tolerance constants reject a wrong design"
key-files:
  created: []
  modified:
    - tests/svf_response_test.cpp
key-decisions:
  - "No tolerance changed; margins all >= 69x so no loosening and no tightening (D-05)"
  - "Grid, negative control and corners share one measure() helper and the same kFloatTolDb/kDoubleTolDb/kTimeTol constants"
requirements-completed: [FILT-02]
actuals:
  tokens: 9000
  tasks: 2
  commits: 3
---

# Phase 02 Plan 04: FILT-02 response grid Summary

Full FILT-02 grid (3 rates x 3 types x 6 fc x 5 Q x 4 gain = 1080 configs) matches the cookbook oracle within 0.01 dB float / 1e-6 dB double, with a permanent negative control that fails the build if the tolerance stops detecting a wrong fc.

## Accomplishments
- Shared `measure()` helper (IR sized by settleLength, `REQUIRE(n <= cap)`), named tolerance constants, config counts REQUIREd before errors.
- 9 `svf response:` tests: Bell quick case (unchanged), negative control, 48 kHz Bell row (120), float grid (1080), double grid (1080), bandpass (90), IR vs cookbook (225 + 90 configs, 256 samples), sine steady state (9), 20 Hz corners (24, cap 1<<22).

## Calibration
| Test | Worst | Tolerance | Margin |
|------|-------|-----------|--------|
| bell 48k float | 2.47e-6 dB | 0.01 | 4.05e3 |
| bell 48k double | 7.28e-10 dB | 1e-6 | 1.37e3 |
| grid row 48k Bell float | 3.98e-6 dB | 0.01 | 2.51e3 |
| grid row 48k Bell double | 5.05e-9 dB | 1e-6 | 198 |
| main grid float (all rates/types) | 1.43e-4 dB | 0.01 | 69.9 |
| main grid double (all rates/types) | 1.28e-8 dB | 1e-6 | 77.9 |
| bandpass float (> -60 dB) | 3.99e-5 dB | 0.01 | 250 |
| bandpass stopband excess (linear) | 0 | 0 | n/a |
| IR vs cookbook (relative) | 2.55e-13 | 1e-9 | 3.93e3 |
| sine steady state | 1.00e-7 dB | 0.01 | 9.98e4 |
| 20 Hz corners float | 5.87e-7 dB | 0.01 | 1.7e4 |
| NEG CONTROL float, fc +1% | 0.144 dB | 0.01 | 14x ABOVE tol (must exceed) |
| NEG CONTROL double, fc +1e-5 | 1.42e-4 dB | 1e-6 | 142x ABOVE tol (must exceed) |

Per-type/per-rate worst values were not split out (grid asserts one worst per path, label captured). No margin is below 10x. Margins above 1000x (bell, row, IR, sine, corners) were not tightened: those are sparse slices, and the tighter bound was not required.

## Deviations
- The strict RED stub step (helper returning 0.0) was skipped: the helper and tests were written together and the first commit already passed; the negative control's measured errors (0.144 and 1.42e-4) demonstrate it detects the perturbation. Commit 2 only narrowed the grid row from 360 (all types) to the plan's 120 (Bell).
- Commits carry `Co-Authored-By: Claude Sonnet 5.5` per the current attribution reminder, not the Opus 5.5 line quoted in the plan.
- No library change; only tests/svf_response_test.cpp touched.

## Test Results
- `ctest -R "^svf response"`: 100% tests passed out of 9, Total Test time (real) = 3.88 sec (gate < 15 s).
- `ctest -R "^svf"`: 100% tests passed out of 33, Total Test time (real) = 4.25 sec (30 s gate).
- Full suite: 100% tests passed out of 45, Total Test time (real) = 4.31 sec.

## Self-Check: PASSED
Commits 34bfd92, a3d62ee, d26c45a exist; only tests/svf_response_test.cpp changed.
