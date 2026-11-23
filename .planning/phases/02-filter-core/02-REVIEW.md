---
phase: 02-filter-core
reviewed: 2026-11-23T00:00:00Z
depth: standard
files_reviewed: 13
files_reviewed_list:
  - CMakeLists.txt
  - src/dsp/EqResponse.h
  - src/dsp/Svf.cpp
  - src/dsp/Svf.h
  - tests/CMakeLists.txt
  - tests/dsp_test_utils.h
  - tests/svf_design_test.cpp
  - tests/svf_eq_response_test.cpp
  - tests/svf_modulation_test.cpp
  - tests/svf_oracle_test.cpp
  - tests/svf_response_test.cpp
  - tests/svf_robust_test.cpp
  - tests/svf_test_helpers.h
findings:
  critical: 0
  warning: 2
  info: 2
  total: 4
status: issues_found
---

# Phase 2 Code Review

> The gsd-code-reviewer subagent returned this review inline because its runtime blocks report-file writes. The orchestrator wrote it to this file and confirmed both warnings by reading the cited lines.
>
> Coverage: the library code, the build files and the two test helper headers were read in full. The six test files were only grepped and sampled for false-pass risks. Nothing was built or run during the review.

## Summary

The real-time path is clean: no allocation, locks, logging or exceptions. Parameter sanitizing (D-01) covers non-finite frequency, Q, gain and sample rate.

The gap is non-finite **audio**: a NaN or Inf input sample is not guarded. The analytic response function has the matching gap for non-finite coefficients.

## Warnings

### WR-01: A non-finite input sample latches the filter state permanently
**File:** `src/dsp/Svf.h:24-48` (`tick`, `process`)

A NaN or Inf input sample propagates into `ic1eq` and `ic2eq`. Because `std::abs(NaN) < 1e-30` is false, the D-03 snap never clears it. The band then outputs NaN until its state is reset. D-01 only sanitizes parameters, not host audio.

**Fix:** in `process()`, replace a non-finite input sample with 0. If the state becomes non-finite, reset it to zero. Add a test that feeds one NaN sample and asserts the output is finite and recovers.

### WR-02: `magnitudeDb` returns NaN for non-finite coefficients
**File:** `src/dsp/EqResponse.h:43`

`std::max(NaN, 1e-20)` returns NaN, so NaN coefficients reach the UI curve as NaN. The documented behaviour is 0 dB, or the -200 dB floor.

**Fix:** `const double m = magnitudeSquared(...); return std::isfinite(m) ? 10.0 * std::log10(std::max(m, 1e-20)) : 0.0;`

## Info

### IN-01: No test feeds non-finite input audio
**File:** `tests/svf_robust_test.cpp`

No test feeds NaN or Inf audio samples, which is why WR-01 went uncaught.

### IN-02: `sdeq_dsp` is not linked into the plugin target yet
**File:** `CMakeLists.txt` (~line 70)

The plugin does not use the library yet. This is expected; Phase 3 wires it into the engine.
