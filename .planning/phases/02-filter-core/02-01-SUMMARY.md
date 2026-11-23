---
phase: 02-filter-core
plan: "01"
subsystem: dsp
tags: [dsp, svf, cytomic-tpt, rbj-oracle, goertzel, catch2, tdd, cmake]
provides:
  - "sdeq_dsp: framework-free static library (src/dsp/), PUBLIC include root src, C++20, strict warnings, no plugin-framework link"
  - "sdeq::dsp::FilterType, SvfCoeffs, SvfState, SvfDesign, makeCoeffs, tick, process, reset"
  - "Bell, LowShelf, HighShelf and 0 dB-peak BandPass Cytomic TPT designs (double coefficients and state, float I/O)"
  - "D-01 parameter policy: fc [5 Hz, 0.49 fs], Q [0.1, 18], gain +-48 dB; non-finite or sampleRate <= 0 keeps the previous value"
  - "Independent RBJ cookbook oracle plus IR and Goertzel measurement helpers (tests/dsp_test_utils.h, tests/svf_test_helpers.h)"
  - "Bell response tracer at 48 kHz proving the measurement path end to end (full FILT-02 grid is plan 02-04)"
key-files:
  created:
    - src/dsp/Svf.h
    - src/dsp/Svf.cpp
    - tests/dsp_test_utils.h
    - tests/svf_test_helpers.h
    - tests/svf_oracle_test.cpp
    - tests/svf_design_test.cpp
    - tests/svf_response_test.cpp
  modified:
    - CMakeLists.txt
    - tests/CMakeLists.txt
key-decisions:
  - "makeCoeffs clamps (D-01) were written in Task 2 GREEN, after their failing test, not in Task 1 (the plan's step 3 described them in the Task 1 declaration). Final state is identical."
  - "SvfDesign and makeCoeffs share designFromPrewarp and prewarp(), so gain-only, Q and type changes are bit-identical to a full design (verified with ==, 392 comparisons)."
  - "settleLength returns the largest size_t for poles on or outside the unit circle, so the caller's IR-length cap rejects the case instead of casting inf/NaN to size_t."
  - "No tolerance was changed. Every threshold test logs a CALIBRATION line; the smallest margin is 281x."
requirements-completed: [FILT-01, FILT-02]
status: complete
actuals:
  tokens: 11450   # chars/4 over the added lines of the realized diff (45801 chars)
  tasks: 2
  commits: 4
plan_head_before: 9459c0b90445c499ac2fe538cf5d3293f5c6d558
plan_head_after: ce1c99096f50811859bcf7047da37a8d7b94ad6f
---

# Phase 2 Plan 01: Filter Core Summary

Framework-free `sdeq_dsp` library with Bell, LowShelf, HighShelf and BandPass Cytomic TPT SVFs (double coefficients, float I/O), a test-only RBJ cookbook oracle, and the Bell tracer proving IR + Goertzel magnitude against that oracle to 7.3e-10 dB (double) and 2.5e-6 dB (float).

**Scope note for `requirements-completed`:** FILT-01 is fully satisfied at library level. FILT-02 is only the measurement path plus the Bell slice at 48 kHz (8 configs). The 44.1/48/96 kHz grid over all types that ROADMAP criterion 1 rests on is plan 02-04, so FILT-02 should not be treated as closed until that plan lands.

## Accomplishments

- `sdeq_dsp` static library wired into CMake and linked into `sdeq_tests`; `src/dsp` includes only `<cmath>`, `<algorithm>`, `<numbers>` and `dsp/` headers (grep gate clean). No framework link, no unsafe math flags.
- All four designs implemented from the research Design table. For all four types at 48 kHz, fc 1000, Q {0.7071, 4}, gain +-24 dB, the double-path first sample equals the cookbook `b0/a0` (worst 3.6e-15) and the closed-form anchors hold (Bell at fc = gain, shelves at fc = gain/2, LowShelf DC = gain and Nyquist = 0 dB, HighShelf the reverse, BandPass at fc = 0 dB; worst 8.3e-10 dB).
- `SvfDesign` parameter policy: D-01 clamps, non-finite keeps previous (NaN, +inf, -inf on every setter and on `setup`), `sampleRate <= 0` ignored, stored frequency re-clamped when the sample rate drops, setters in any of 24 orders equal one `setup()` call.
- Bit-exact unity: Bell, LowShelf and HighShelf at 0 dB give `y == x` for 10000 noise samples (18 configs), paired with +24 dB changing the signal, and the gain-only path returns to exact unity.
- Test infrastructure for later plans: `WorstError` (NaN-safe worst tracking), `describe`, `probeFreqs`, `impulseResponseDouble/Float`, `settleLength` with a cap-friendly sentinel.
- Tracer gate: Task 1 re-verified end to end (ctest, 4/4) before expanding to Task 2.

## Calibration

D-05: no tolerance was loosened or tightened. Margin = tolerance / measured worst. All are above the 10x goal (A3).

| Test | Threshold | Measured worst | Margin |
|------|-----------|----------------|--------|
| svf response: bell double path (dB) | 1e-6 | 7.279e-10 | 1.37e3 |
| svf response: bell float path (dB) | 0.01 | 2.472e-06 | 4.05e3 |
| svf design: first sample vs cookbook b0/a0 | 1e-12 | 3.553e-15 | 281 |
| svf design: anchors (dB) | 0.01 | 8.281e-10 | 1.21e7 |
| svf oracle: peaking at f0 (dB) | 1e-9 | 5.684e-14 | 1.76e4 |
| svf oracle: shelf at f0 (dB) | 1e-9 | 3.078e-13 | 3.25e3 |
| svf oracle: shelf plateau (dB) | 0.01 | 3.230e-05 | 310 |
| svf oracle: bandpass at f0 (dB) | 1e-9 | 2.623e-13 | 3.81e3 |
| svf oracle: goertzel short fir | 1e-12 | 8.882e-16 | 1.13e3 |
| svf oracle: sine fit amplitude | 1e-9 | 3.331e-16 | 3e6 |

Notes for later calibration decisions: the design-anchor tolerance (0.01 dB, as the plan states) sits 1.2e7 above the measured error, so it could be tightened toward the 1e-6 dB double-path value if 02-04 wants a sharper gate. The shelf plateau figure (3.2e-5 dB) is the cookbook's real distance from its plateau at 1 Hz / 0.4999 fs, not numerical error.

## Deviations from Plan

**1. [Sequencing, TDD] makeCoeffs clamps moved from Task 1 to Task 2 GREEN.** Plan step 3 listed the clamps in the Task 1 declaration, but no Task 1 test exercises them and Task 2's `<done>` owns them. They were written after the failing clamp tests (which include direct `makeCoeffs` edge checks). End state matches the plan.

**2. [Rule 2 - robustness] `settleLength` sentinel and `n == 0` guard.** With the RED stub, poles sit on the unit circle and the length would be `ceil(-inf)` cast to `size_t` (undefined behavior). `settleLength` now returns the largest `size_t` in that case so `REQUIRE (n <= cap)` fails cleanly (RED showed `18446744073709551615 <= 2097152` failing), and `impulseResponseFloat` guards `n == 0`. Commits 50302eb.

**3. [Rule 2 - UB safety] `clampFreq` keeps bounds ordered.** `std::clamp` requires `lo <= hi`; `min(5, 0.49 fs)` keeps that true at absurdly low sample rates. Commit ce1c990.

**4. [Rule 1 - vacuous test] Setter-order test passed against the RED stubs.** Both sides were the same pass-through (HighShelf not designed yet), the "pass-through stub satisfies the test" pitfall. Added non-degeneracy assertions to it and to the gain-only test before the RED commit; both now fail at RED for the right reason. Commit a5d32dd.

**5. Additions beyond the plan (small, all in tests):** `WorstError` helper (std::max would drop NaN); oracle self-test for `sineAmplitude` (a 02-04 helper); a band-pass attenuation check so an all-pass oracle cannot pass; a ninth design test for the documented defaults; setter-order covers all 24 permutations instead of 3.

**6. RED-state notes.** The empty-process and stereo-isolation tests failed at RED (they depend on `SvfDesign`, then a stub) instead of passing immediately. The RED build showed a transient `-Wunused-private-field` for `prewarp_` against the stub; the GREEN build is warning-free.

**7. Commit trailer.** The plan asks for `Co-Authored-By: Claude Opus 5.5`; the dispatching harness's attribution rule and the actual executing model are Claude Sonnet 5.5, so commits carry that trailer.

## Known gaps handed to later plans

- The D-03 denormal snap in `tick` is implemented as specified but only covered indirectly here (bell response and unity tests still pass with it). Its direct tests (D1 to D4) are plan 02-02.
- Release builds define NDEBUG, so tests use CHECK/REQUIRE only (grep gate clean).

## Test Results

```
ctest -R "^svf":   100% tests passed out of 15    Total Test time (real) = 0.04 sec
ctest (full):      100% tests passed out of 27    Total Test time (real) = 0.13 sec
```

Baseline before this plan was 12/12; the 15 new tests are 5 `svf oracle`, 9 `svf design`, 1 `svf response`. Task 1 verify (`^svf (oracle|response)`) passed 4/4 at its GREEN commit; Task 2 verify (`^svf (oracle|design)`) passed 14/14.

## Commits

- 50302eb test(02-01): add cookbook oracle and failing bell response test
- 85a3f7a feat(02-01): sdeq_dsp library with Bell TPT SVF
- a5d32dd test(02-01): add failing FILT-01 design tests
- ce1c990 feat(02-01): shelves, bandpass and SvfDesign parameter policy

## Known Stubs

None. The RED stub bodies for `makeCoeffs` and `SvfDesign` are all replaced.

## Self-Check: PASSED

Created files exist (`src/dsp/Svf.h`, `src/dsp/Svf.cpp`, `tests/dsp_test_utils.h`, `tests/svf_test_helpers.h`, `tests/svf_oracle_test.cpp`, `tests/svf_design_test.cpp`, `tests/svf_response_test.cpp`), and the four 02-01 commits above are ancestors of HEAD with each `test(...)` commit older than its `feat(...)` commit. All acceptance greps (include allowlist, oracle purity, flags, hot path, assert, CMake wiring) print nothing or the expected counts.
