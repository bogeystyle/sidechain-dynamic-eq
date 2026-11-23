---
phase: 02-filter-core
plan: "02"
subsystem: dsp
tags: [svf, eq-response, denormals, robustness, catch2]
provides:
  - "sdeq::dsp::EqResponse::magnitudeSquared / magnitudeDb from SvfCoeffs"
  - "svf eq response: and svf robust: test suites"
key-files:
  created:
    - src/dsp/EqResponse.h
    - tests/svf_eq_response_test.cpp
    - tests/svf_robust_test.cpp
  modified:
    - tests/CMakeLists.txt
key-decisions:
  - "EqResponse reads only SvfCoeffs (D-02); denormals handled only by the tick snap (D-03); no tolerance was moved (D-05)"
requirements-completed: [FILT-02]
status: complete
plan_head_before: 85ed93bc247da4edf7d67587e16ee3a6da795d0c
plan_head_after: ed15d42
actuals:
  tasks: 3
  commits: 4
---

# Phase 02 Plan 02: EqResponse and robustness Summary

Closed-form EqResponse (one tan per call, same SvfCoeffs as tick) matches the cookbook oracle within 5.2e-9 dB and the measured float filter within 3.0e-5 dB, and the D-03 denormal snap is proven by exact-zero decay, silence, subnormal-input and block-invariance tests.

## Accomplishments
- `src/dsp/EqResponse.h`: clamps f to [0, fs/2], returns 0 dB for non-finite input or fs <= 0, pass-through for g == 0, -200 dB floor.
- 5 `svf eq response:` tests (bell anchor, 1170-config cookbook grid, 144-config measured grid, closed-form anchors, UI guards).
- 5 `svf robust:` tests (D1 impulse decay, D2 low-frequency extreme, D3 silence, D4 subnormal input, B1 block invariance).

## Calibration
| Test | Threshold | Measured worst | Margin |
|------|-----------|----------------|--------|
| svf eq response: bell at fc equals gain | 1e-9 dB | 7.1e-15 | 1.4e5 |
| svf eq response: matches cookbook across the grid (1080 + 90) | 1e-6 dB | 5.19e-9 | 193 |
| svf eq response: matches the measured filter (144) | 0.01 dB | 2.97e-5 | 337 |
| svf eq response: closed-form anchors (tight) | 1e-9 dB | 7.1e-15 | 1.4e5 |
| svf eq response: closed-form anchors (fs/2) | 1e-6 dB | 0 | inf |

D2 run: N = 30,252,477 (3 x settleLength 10,084,159 at eps 1e-32), first all-zero state index 6,457,157 (limit N/2 = 15.1M), runtime 0.19 s.
D1/D3/D4/B1 are exact-equality tests with no tolerance.

Teeth checks (temporary, reverted, EqResponse.h and Svf.h unchanged in git):
- Dropping `/ c.g` in EqResponse: bell anchor worst 23.9 dB, cookbook grid 80.8 dB, measured filter 66.9 dB, all failed.
- Snap threshold set to 0 in tick: D1 failed, D2 failed (first all-zero index never reached, = N).

## Deviations
None - plan executed exactly as written. The tests passed on first run after the Task 1 implementation, so there was no separate calibrate commit and no library change in Tasks 2 and 3. The test commits are not RED-first for Tasks 2 and 3 for that reason; teeth were shown by the mutation checks above.

## Test Results
- `ctest -R "^svf"`: 100% tests passed out of 25, Total Test time (real) = 0.76 sec.
- Full suite: 100% tests passed out of 37, Total Test time (real) = 0.65 sec.
- Include allowlist and fpcr/fenv/asm greps over src/dsp print nothing.

## Self-Check: PASSED
