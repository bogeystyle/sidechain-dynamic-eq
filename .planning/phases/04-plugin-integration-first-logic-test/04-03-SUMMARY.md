---
phase: 04-plugin-integration-first-logic-test
plan: "03"
subsystem: plugin
tags: [parameters, golden, state, automation-contract, juce]
provides:
  - frozen 55-parameter golden table (tests/golden/params.golden)
  - sdeq::state helpers and versioned get/setStateInformation
key-files:
  created:
    - tests/golden/params.golden
    - src/plugin/PluginState.h
    - src/plugin/PluginState.cpp
    - tests/plugin_param_dump.h
    - tests/plugin_params_golden_test.cpp
    - tests/plugin_state_test.cpp
  modified:
    - src/plugin/ParameterLayout.cpp
    - src/plugin/PluginProcessor.h
    - src/plugin/PluginProcessor.cpp
    - CMakeLists.txt
    - tests/CMakeLists.txt
key-decisions:
  - "Human (Task 1): 'Fix 0 dB, then freeze' - the 55-parameter table is frozen as built, with one pre-freeze fix and no change to any ID, name, range, interval, skew, default or choice."
  - "0.1 dB rows (output_gain, bN_gain, bN_thresh, bN_maxcut) use one tenthDbRange helper: null conversion functions plus a captureless snap that rounds to the nearest tenth in double, clamps to [start,end], never -0.0f; interval stays 0.1f, skew 1."
  - "Golden file is written with LF endings; choice lists are final (no append-safe claim)."
requirements-completed: [CTRL-01, CTRL-02]
commits: 5
plan_head_before: 232e1d168efd6d399eb4a9ad43404e3f6d77eebd
plan_head_after: 22f7f837ca111a7d5425d174545a2a9142e98042
actuals:
  tasks: 3
  commits: 5
status: complete
---

# Phase 04 Plan 03: Parameter freeze and plugin state Summary

Frozen 55-row parameter golden file with exact-tenth dB snapping, plus versioned APVTS state save/restore that defaults absent params and rejects garbage.

## Accomplishments
- tests/golden/params.golden (55 data lines + FROZEN/reserved comments); tests for golden equality, AU-ID literals, hash collisions with reserved IDs, automatable, count, extremes (finite output), 11-point round trip.
- Exact-tenth fix: every k/10 round-trips exactly, gain defaults are exactly 0.0f, four idle External bands with silent key null bit-exactly.
- PluginState (kStateVersion=1, migrateState, sanitizeAndResetAbsent, stateFingerprint, writeState, readState); os_log fp lines on the message thread only.

## Human Decision
Task 1 resolved by Charlie: "Fix 0 dB, then freeze". Measured problem: JUCE's float interval snap gave 3.57628e-07 dB at 0 dB (236/481 gain tenths inexact), so idle bands differed from input (-150 dBFS). Fixed as above before generating the golden. No rows edited otherwise.

## Interfaces for later plans
- sdeq::state::{kStateVersion, migrateState, sanitizeAndResetAbsent, stateFingerprint, writeState, readState} (src/plugin/PluginState.h), in SDEQ_PLUGIN_SOURCES.
- tests/plugin_param_dump.h: dumpParameterTable(), goldenHeader(); compile definition SDEQ_GOLDEN_DIR; SDEQ_GOLDEN_WRITE=1 writes the golden then fails.
- Logs: "SDEQ state-save fp=%08x n=%d", "SDEQ state-load fp=%08x n=%d ok=%d". AU IDs: monitor 1236319578, bypass 2920836328, output_gain 3470156797, b1_freq 2569729192.
- Appending a parameter requires a new golden line (versionHint 2+); existing lines never change.

## Deviations from Plan
- [Rule 1 - Bug] golden written with CRLF by JUCE replaceWithText; fixed to LF (commit 3a92aee). Golden test failed on first generation; no tolerance loosened.
- RED for Task 3 omits the fingerprint test (it needs the new header); added in GREEN.

## Test Results
- RED: tenths test 2440 inexact tenths (first output_gain k=-156 got -15.5999994); idle null 34154 differing samples; state tests (round trip, version, absent, unknown, versions) failed against the empty stubs.
- GREEN: all plugin_params_* (6) and plugin_state (7) pass; full ctest 139/139 passed.
- processBlock contains no os_log/ValueTree/String use.

## Self-Check: PASSED
Created files exist; commits e283e7c, e07f7d2, 3a92aee, 086121b, 22f7f83 are on the branch.
