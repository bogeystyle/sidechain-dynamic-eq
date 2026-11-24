---
phase: 03-dynamics-engine
plan: "04"
subsystem: dsp
tags: [dynamic-eq, engine, key-routing, sidechain, tdd]
provides:
  - DynamicEqEngine (4 bands in series, pre-EQ internal key, per-band internal/external key)
  - NoKeyPolicy {UseInternal, NoReduction}
key-files:
  created:
    - src/dsp/DynamicEqEngine.h
    - src/dsp/DynamicEqEngine.cpp
    - tests/dyn_engine_test.cpp
  modified:
    - CMakeLists.txt
    - tests/CMakeLists.txt
key-decisions:
  - "D-12 series bands, double between bands, pre-EQ key snapshot, disabled band skipped, no scratch buffers"
  - "D-13 NoKeyPolicy default UseInternal; NoReduction feeds a null/0 key"
requirements-completed: [FILT-04, DYN-04, DYN-06]
plan_head_before: fe9d392b71e35731db8832879c7a820feba296d3
plan_head_after: 5303b8fec90e824de7a504004a904c69fb8459e2
actuals:
  tasks: 3
  commits: 4
status: complete
---

# Phase 3 Plan 04: DynamicEqEngine Summary

Four-band series dynamic EQ engine with per-band internal/external key routing, a defined no-key policy, and bit-exact tests for disabled-band transparency, the at-rest null, and key identities.

## Accomplishments
- `DynamicEqEngine` (fixed arrays, no allocation): `process(main, numMain, key, numKey, numSamples, grTrace)` mirrors `applyMonitor`; invalid calls return before touching audio or state.
- 9 new `dyn engine` tests (4 disabled/rest/robust in Task 1, 4 rest/disabled/block in Task 2, 5 key in Task 3; 13 total `dyn engine` tests).
- Engine matches a manual double-precision four-SvfDesign cascade bit for bit at max cut 0; disabled bands are bit-transparent anywhere in the chain; unchanged params and re-enable are state-exact; mono == stereo-identical, key channel swap is GR-identical.
- Teeth: removing the enable-edge reset in `Band::setParams` fails "a re-enabled band starts clean"; making NoReduction behave as UseInternal fails "absent external key follows the policy". Both reverted (src unchanged).

## Calibration
| Test | Threshold | Measured worst | Margin |
|------|-----------|----------------|--------|
| key internal GR vs oracle (dB) | 0.1 | 2.042e-02 | 4.9x LOW |
| key external GR vs oracle (dB) | 0.1 | 2.042e-02 | 4.9x LOW |
| probe cut vs mean GR (dB) | 0.2 | 9.402e-04 | 213x |
| release-to-null (time constants) | 20 | 16.58 | 1.21x LOW (structural bound, research predicted ~16.3) |

At-rest null: from the start, output == input and GR == 0.0 exactly at every sample (no residual). After the burst (ends at sample 24000, max GR 12.000 dB) the last nonzero float GR sample is index 63798 (n0), i.e. 16.58 release time constants; the output equals the input exactly from n0 on. The residual before n0 (sub-float GR) was not measured separately.

## Deviations
None - plan executed exactly as written. Tasks 2 and 3 tests passed first time (library already correct), so they have a single `test(...)` commit each, with teeth checks recorded above.

## Test Results
- `ctest -R "^dyn"`: 100% tests passed out of 44, Total Test time 1.50 sec
- Full suite: 100% tests passed out of 106, Total Test time 9.05 sec
- Grep gate over src/dsp: empty. No src/plugin edits.

## Self-Check: PASSED
