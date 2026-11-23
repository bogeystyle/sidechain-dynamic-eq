---
phase: 03-dynamics-engine
plan: "05"
subsystem: dsp
tags: [dynamics, block-invariance, sample-rate, robustness, qual-01, phase-gate]
provides:
  - block-size invariance proof (DYN-08, E4)
  - cross-rate agreement proof (DYN-08, E5)
  - non-finite and channel-mismatch robustness (E6, QUAL-01)
  - phase calibration table and Phase 4 hand-off
key-files:
  created:
    - tests/dyn_engine_invariance_test.cpp
    - tests/dyn_engine_robust_test.cpp
  modified:
    - tests/dyn_test_utils.h
    - tests/CMakeLists.txt
    - .planning/phases/02-filter-core/02-REVIEW-DISPOSITION.md
key-decisions:
  - "randomPartition draws one block in eight as zero-length (uniform [0,700] almost never produces 0)"
  - "E5 attack cross-rate spread 0.034 ms (asymmetric 20/100 ms) passes the plan's 0.05 ms bound; D-21 split not needed"
requirements-completed: [DYN-08, QUAL-01]
plan_head_before: 0957548646b822c6910fbcbbd16c88737c79a4b5
plan_head_after: 1639731eec1461e3287fe967993d4ec90c77448b
actuals:
  tasks: 3
  commits: 4
status: complete
---

# Phase 3 Plan 05: Invariance, Robustness and Phase Gate Summary

The 4-band stereo engine is bit-identical across host block sizes 1/7/64/513/4096 and a seeded random partition with zero-length blocks at 44.1/48/96 kHz, agrees across rates within 0.1 dB and 0.05 ms, and survives NaN/inf audio and channel mismatches with no library change.

## Accomplishments

- `fixedPartition` and `randomPartition` in `tests/dyn_test_utils.h` (no dsp includes).
- E4: 18 comparisons (6 partitions x 3 rates), every output sample and every GR trace value `==` the single 2^15 block reference, setBandParams re-applied before every block; max GR reached 12.000 dB (the max-cut cap), above the 3 dB requirement.
- E4 teeth: nudging attackMs by 1e-9 on odd blocks in the harness gave 18/18 mismatches (first bad `fixed1@44100`); reverted.
- E5: steady GR vs oracle and 20/100 ms timing at three rates, all within thresholds, no library change.
- E6: NaN/+inf/-inf bursts (main at 0.2 s, key at 0.4 s) never produce a non-finite sample; after 2^20 zeros all bands read reductionDb 0.0 / levelDb -120.0 and the last 1000 samples are exactly 0.0f. Channel mismatches (mono main + stereo key, stereo main + mono key, numMain 3, numKey 3, numKey 0 with non-null array) stay finite, channel 3 is untouched, extra key channels ignored.
- E6 teeth: removing both Svf finite guards (input and state; they are redundant layers, removing only one is not detected) fails the NaN test; reverted.
- Note: a disabled band passes non-finite host samples through unchanged (bit-transparency, research pitfall 4); intended and not asserted against.
- IN-02 disposition row now reads "Deferred to Phase 4 plan 1 (03-05 D-16)".

## Calibration

Phase Calibration (all `^dyn` CALIBRATION lines, margin = tolerance / worst; LOW = under 10x). RESEARCH prototype values in brackets where they exist.

| Test | Worst | Tolerance | Margin | Flag |
|---|---|---|---|---|
| ballistics time constants (B1) | 1.02e-3 | 1 | 977 | |
| ballistics detector-cycle floor (B2) | 1.02e-3 | 1 | 977 | |
| ballistics hold reaches 12 dB (B3) | 4.3e-12 | 1e-6 | 2.4e5 | |
| band detector freq 1k probe dB | 2.97e-11 | 0.2 | 6.7e9 | |
| band detector freq 4k probe dB | 1.95e-5 | 0.1 | 5.1e3 | |
| band detector freq 4k key dB | 8.78e-3 | 0.1 | 11.4 | |
| band static curve uncapped | 2.59e-2 | 0.05 | 1.93 | LOW |
| band static curve cap-adjacent (shortfall/bound) | 0.690 | 1.0 | 1.45 | LOW |
| band step attack error | 5.76e-2 | 0.1 | 1.74 | LOW [prototype +4.9%] |
| band step release error | 1.64e-2 | 0.1 | 6.09 | LOW [prototype +0.3%] |
| band step symmetric rate spread (ms) | 4.38e-3 | 0.05 | 11.4 | |
| band step asymmetric rate spread (fraction) | 2.35e-3 | 0.01 | 4.25 | LOW (D-21) |
| low-frequency attack floor | 30.752 ms at 44.1/48/96 kHz | n/a | n/a | info (1 ms setting) |
| band sweep at or above f_det | 2.04e-2 | 0.1 | 4.91 | LOW |
| band sweep below f_det | 0.138 | 0.5 | 3.62 | LOW |
| THD 10/100 ms | -56.99 dB, pk-pk 0.033 dB | | | info [prototype -56 dB] |
| THD 0.5/5 ms and 0.1/1 ms | -47.78 dB, pk-pk 0.1035 dB | | | info [prototype -47 dB, pk-pk 0.04-0.11] |
| band THD ratio | 4.08e-3 | 1e-2 | 2.45 | LOW |
| band THD pk-pk dB | 0.1035 | 0.5 | 4.83 | LOW |
| THD teeth, floors off | -11.02 dB, pk-pk 7.79 dB | | | info [prototype -10.4 dB] |
| band tracer | 2.04e-2 | 0.05 | 2.45 | LOW |
| detector bandpass response | 6.6e-5 | 0.15 | 2.3e3 | |
| detector stereo link | 4.4e-16 | 0.01 | 2.3e13 | |
| detector tone level | 5.4e-13 | 0.05 | 9.3e10 | |
| gain computer knee lower edge | 7.9e-31 | 1e-12 | 1.3e18 | |
| gain computer knee upper edge | 0 | 1e-12 | inf | |
| gain computer knee continuity | 7.5e-10 | 1e-8 | 13.3 | |
| gain computer grid vs oracle | 7.1e-15 | 1e-12 | 141 | |
| oracle helpers (crossing rising/falling, soft knee anchors) | 0 | | inf | |
| engine key internal GR vs oracle (dB) | 2.04e-2 | 0.1 | 4.9 | LOW |
| engine key external GR vs oracle (dB) | 2.04e-2 | 0.1 | 4.9 | LOW |
| engine key probe cut vs mean GR (dB) | 9.4e-4 | 0.2 | 213 | |
| engine release-to-null (time constants) | 16.58 | 20 | 1.21 | LOW [prototype 16.3 tau] |
| **engine rate steady GR error (dB), new** | 2.05e-2 | 0.1 | 4.89 | LOW |
| **engine rate steady GR spread (dB), new** | 1.10e-4 | 0.1 | 910 | |
| **engine rate attack error, new** | 4.26e-2 | 0.1 | 2.35 | LOW |
| **engine rate release error, new** | 3.22e-3 | 0.1 | 31 | |
| **engine rate attack spread (ms), new** | 3.40e-2 | 0.05 | 1.47 | LOW (asymmetric 20/100 ms, D-21) |
| **engine rate release spread (ms), new** | 1.74e-3 | 0.05 | 28.7 | |
| **engine block max GR, new** | 12.000 dB over 18 comparisons, 0 mismatches | exact | n/a | |

Most LOW margins are physical effects the thresholds were sized around (detector ripple, D-20, D-21), not noise; thresholds were not loosened (D-05/D-17).

## Phase 4 Hand-off

Recommended parameter ranges (D-15; Phase 4 freezes them, Phase 3 implements engine clamps only):

| Parameter | Range | Default | Engine clamp |
|---|---|---|---|
| Knee | 6 dB fixed, not exposed | 6 | n/a |
| Threshold | -80..0 dB | -30 | |
| Ratio | 1..20 | 4 | [1, 100] |
| Max cut | 0..24 dB | 6 | [0, 48] |
| Attack | 0.5..250 ms, log skew | 10 | |
| Release | 5..2500 ms, log skew | 150 | |
| Static gain | +-24 dB (static + max cut <= 48) | 0 | |
| Band / detector fc | 20 Hz..20 kHz (detector follows band by default) | | |
| Bell Q | 0.3..10 | 1.0 | |
| Shelf Q | 0.3..2.0 | 0.707 | |
| DetectorTuning | integrationCycles 0.5 / floor 0.2 ms / 1.0 | | |

- **IN-02 (D-16):** Phase 4 plan 1 adds `target_link_libraries(SidechainEQ PRIVATE sdeq_dsp)` together with the first `DynamicEqEngine::process` call in processBlock, mirroring the `applyMonitor` argument shape. An unreferenced static library proves nothing.
- **DYN-05 (D-13):** engine default `NoKeyPolicy::UseInternal`; `NoReduction` available; both tested. Phase 4 decides after recording what Logic sends with no sidechain source.
- **Smoothing in Phase 4** must be driven by sample counters, not blocks, or DYN-08 breaks.
- **Meter/listen taps (D-14):** `Band::levelDb`, `reductionDb`, `detectorOutput(ch)`, and the `process` grTrace.
- **Known limitation (D-06):** shelf bands detect with a band-pass at the shelf fc and Q.
- **Recorded decisions to carry:** D-20 (max cut clamps the per-sample target before ballistics; steady reduction within the level ripple of max cut under-reaches by up to A/pi, measured 0.116 dB at 1 kHz, ratio 2); D-21 (attack != release makes timing slightly rate-dependent: 0.312 ms spread at 300/100 ms, 0.235% of setting; symmetric settings are rate-exact, 0.0044 ms); release-to-exact-null takes 16.58 release time constants.
- **For Charlie to judge by ear in Phase 4:** detector Q = band Q (A1); attack/release as time constants, not 10-90% (A2); fixed 6 dB knee (A7); the 1/f_det attack floor (16.7 ms at 60 Hz; measured 30.75 ms effective at a 1 ms setting); the detector ripple trade-off (`DetectorTuning.integrationCycles`; D-20/D-21 are its side effects).

## Deviations

1. **[Rule 1 - Test helper] randomPartition distribution.** The plan's "uniform in [0, maxBlock]" yields about 0.13 expected zero-length blocks for (32768, 700), failing the plan's own "at least 3 zero-length blocks" requirement. Changed to one block in eight zero-length, the rest uniform in [1, maxBlock]. Helper only; no threshold touched.
2. **Tasks 2 tests passed first time**, so there is no separate RED/GREEN pair for Task 2 (one `test(03-05)` commit, no library change); teeth shown by library mutation, reverted.

Otherwise none; no src/dsp change, D-21 split not needed.

## Test Results

- `ctest -R "^dyn"` (49 tests): `100% tests passed out of 49`, `Total Test time (real) = 1.64 sec` (gate < 30 s).
- Full suite: `100% tests passed out of 111`, `Total Test time (real) = 9.31 sec`.
- Grep gate `grep -rnE 'malloc|operator new|mutex|throw |std::vector|std::string|printf|cout' src/dsp`: empty.
- `git diff --stat f1283d1^..HEAD -- src CMakeLists.txt`: empty.

## Self-Check: PASSED
