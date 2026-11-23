---
phase: 03-dynamics-engine
plan: "03"
subsystem: dsp
tags: [dynamics, band, tdd, blocked]
provides: [runBand, BandTrace, thdDb]
key-files:
  created: [tests/dyn_test_helpers.h, tests/dyn_band_dynamics_test.cpp]
  modified: [tests/dyn_test_utils.h, tests/dyn_band_test.cpp, tests/CMakeLists.txt]
key-decisions:
  - "STOPPED in Task 1 (D-05/D-17): S3 rate-spread threshold 0.05 ms fails with 0.312 ms measured; tolerance not loosened"
requirements-completed: [DYN-07, DYN-03]
actuals:
  tasks: 0
  commits: 2
status: blocked
---

# Phase 3 Plan 03: Band dynamics - PARTIAL (blocked in Task 1)

Shared band runner and THD helper delivered; S3 step-response timing meets the 10% accuracy but fails the 0.05 ms cross-rate spread threshold, so the plan stopped. Tasks 2 and 3 were not started.

## Accomplishments
- tests/dyn_test_helpers.h: BandTrace, runBand; dyn_band_test.cpp now uses it.
- thdDb in dyn_test_utils.h; both oracle self-tests pass (RED stub failed first).
- dyn_band_dynamics_test.cpp: 2 oracle tests, S3 step, LF floor, silent key (all pass except the S3 spread CHECK).

## Calibration
| Test | Threshold | Measured worst | Margin |
|------|-----------|----------------|--------|
| S3 attack error | 0.10 | 0.0576 | 1.74x LOW |
| S3 release error | 0.10 | 0.00332 | 30x |
| S3 rate spread (ms) | 0.05 | 0.312 | 0.16x FAIL |
| LF attack floor (1 ms, 60 Hz) | >= 16 ms | 30.752 ms at all 3 rates | ok |

Per setting (attack ms at 44.1/48/96k): 20/100: 20.851/20.817/20.825; 20/300: 21.151/21.130/21.104; 50/100: 50.944/50.953/50.904; 50/300: 51.927/51.830/51.857; 300/100: 293.655/293.857/293.967 (spread 0.312). Release: about setting + 0.32 ms, spread <= 0.003 ms.

## Diagnosis
Symmetric settings spread only 0.005 ms (20/20: 20.232/20.231/20.227; 300/300: 300.086/300.085/300.081). The spread appears only with asymmetric attack/release: the 8 kHz mean-square ripple on the dB target makes the ballistics alternate attack/release branches, and the resulting nonlinearity depends on the ripple's phase against the sample grid, which differs per rate. Implementation matches the plan (floors, onePoleCoef); this is a threshold/design question, not a coding bug.

## Deviations
Stopped per D-05/D-17; no tolerance loosened. Possible resolutions for the planner: relax spread to a measured-justified bound (about 0.4 ms / 1.5%), measure with equal attack/release ripple suppression, or smooth the target.

## Test Results
Full suite: 1 failing (dyn band step: attack and release times match the settings, spread CHECK); others pass (oracle thd 2/2, LF floor, silent key pass).

## Self-Check: PASSED (files and commits exist; status blocked)
