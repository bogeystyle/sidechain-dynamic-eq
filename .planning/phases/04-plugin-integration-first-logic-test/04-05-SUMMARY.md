---
phase: 04-plugin-integration-first-logic-test
plan: "05"
subsystem: plugin
tags: [dsp, band-fade, key-presence, layout-matrix, no-key-fallback]
provides:
  - Opt-in band enable/disable fade (engine default 0 ms, plugin 5 ms) with first-tick snap
  - IN-03 closed by test (D4: no detector reset)
  - QUAL-02 layout matrix and DYN-05 no-key fallback tests
key-files:
  created:
    - tests/dyn_band_fade_test.cpp
    - tests/dyn_engine_keypresence_test.cpp
    - tests/plugin_layout_matrix_test.cpp
    - tests/plugin_nokey_test.cpp
  modified:
    - src/dsp/Band.h
    - src/dsp/Band.cpp
    - src/dsp/DynamicEqEngine.h
    - src/dsp/DynamicEqEngine.cpp
    - src/plugin/PluginProcessor.cpp
    - tests/plugin_test_helpers.h
    - tests/CMakeLists.txt
key-decisions:
  - "D4 branch taken: no detector reset on key presence flip (flip step equals the continuous-key step exactly)"
  - "With fade 0 the Band snaps mix_ in setParams, so a disabled band is skipped the same sample as in Phase 3"
  - "mix_ snaps to exactly 0 or 1 within 1e-9 so the band is skipped exactly 240 samples after a 5 ms disable"
requirements-completed: [DYN-05, QUAL-02, CTRL-04]
actuals:
  tasks: 3
  commits: 3
---

# Phase 04 Plan 05: Band enable fade, key-presence, layout and no-key tests Summary

Opt-in per-band enable fade (5 ms in the plugin, exact Phase 3 behavior at 0), plus key-presence, five-layout and no-key test suites.

## Accomplishments
- Band `mix_` scales the audio gain; band skipped only when `!active()`; F3 (no reset on mid-fade re-enable) and F4 (`snapEnableFades` on the first tick) implemented; `makeOracleEngine` mirrors both.
- 6 fade tests, 3 keypresence tests, 6 layout-matrix tests (5 layouts + NaN-channel test), 4 no-key tests.
- No processor bug found by the layout/no-key tests.

## Measurements (max sample step)
| Test | hard switch (fade 0) | bound | faded (5 ms) |
|---|---|---|---|
| fade-out, 1 kHz cos, switch at peak 24000 | 0.675864 | 0.146149 | 0.117474 (= tone step) |
| fade-in, 100 Hz cos through -12 dB low shelf, peak 48000 | 0.109461 | 0.019318 | 0.008744 |
| re-enable halfway (24000 off, 24120 on, both peaks) | 0.675864 | 0.146149 | 0.057354 |
- Fade-in needed the slow tone plus a shelf: a Bell resets from zero state and enters gently even when hard (1 kHz Bell hard=0.1433 < bound), so the bound stays and the signal got harder.
- D4 keypresence flip: flip=0.067891 at both flips, bound (continuous key step) 0.067891, plain tone step 0.191342. No reset added.
- nokey control: a loud 3 kHz key gives band 3 max GR 9.000 dB (silent key: exactly 0 at every sample).

## Interfaces for later plans
- `DynamicEqEngine::setEnableFadeMs(ms)` / `snapEnableFades()`; `Band::active()`.
- Any new oracle must use `makeOracleEngine()` (fade 5 ms + snap).

## Deviations
- RED test commits were not made separately: implementation and tests were written together and committed per task (3 commits).
- Fade-in test uses a 100 Hz tone and low shelf instead of the plan's 1 kHz Bell (see Measurements).

## Test Results
ctest 179/179 passed (was 160). src/dsp RT grep gate empty. auval PASS (scripts/build-install.sh).

## Self-Check: PASSED
