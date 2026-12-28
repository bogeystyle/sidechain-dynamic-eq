---
phase: 04-plugin-integration-first-logic-test
plan: "04"
subsystem: plugin
tags: [smoothing, bypass, output-gain, rt-safety, allocation-counter]
provides:
  - "ControlSmoother and the smoothed 16-sample control grid"
  - "Global bypass (host bypass parameter, 10 ms crossfade) and smoothed output gain"
  - "sdeq_rt_tests allocation-counting executable"
key-files:
  created:
    - src/plugin/Smoothing.h
    - tests/plugin_bypass_gain_test.cpp
    - tests/smoothing_test.cpp
    - tests/plugin_smoothing_test.cpp
    - tests/alloc_counter.cpp
    - tests/alloc_counter.h
    - tests/plugin_rt_safety_test.cpp
  modified:
    - src/plugin/PluginProcessor.h
    - src/plugin/PluginProcessor.cpp
    - tests/CMakeLists.txt
    - scripts/build-install.sh
key-decisions:
  - "First-tick snap (rule F4) covers bands, output gain and bypass; it lives in processBlock's tick via snapOnNextTick_"
  - "Bypass mix is exactly 1.0 or 0.0 outside the ramp; at 1.0 the output is a dry copy"
requirements-completed: [CTRL-03, CTRL-04, HOST-07]
actuals:
  tasks: 3
  commits: 5
plan_head_before: ec5df0c7f20424eae4233ef2cc9317e941bd4ab3
plan_head_after: 51dc77d0c5846591c487fd7e8cf1be5f52e77a85
---

# Phase 04 Plan 04: Smoothing, bypass, output gain and RT safety Summary

Band parameters move through 20 ms one-pole smoothers on a block-size-independent 16-sample grid, bypass crossfades to an exact dry copy, output gain is smoothed per sample, and the audio thread is shown to make zero operator-new calls in all four layouts.

## Accomplishments
- `ControlSmoother` (Linear/Log, exact snap); freq and Q smoothed in the log domain, gain/threshold/ratio/max cut linear.
- processBlock: dry copy per chunk, engine, monitor, per-sample output gain, bypass crossfade. `reset()` clears the engine only; `getBypassParameter()` returns the APVTS bypass bool.
- `sdeq_rt_tests` with a global operator new/delete counter (all variants); `scripts/build-install.sh` builds it.

## Measurements
- Click bound: measured max step after a -24 dB band-gain jump 0.032709 (before: 0.032709), bound 0.043723.
- Block sizes 1, 7, 16, 64, 480, 4096: bit-identical output across a 2 s run with parameter changes at sample 30000.
- Output gain +6 dB and -12 dB: within 0.01 dB (test asserts <= 0.01).
- Tick cost: real-time fraction 0.0112 (0.112 s for 10 s of 48 kHz stereo, all bands on, every tick redesigning), limit 0.25.
- Allocations over 1000 blocks: 0 in stereo+key, stereo, mono+key, mono. A control test confirms the counter sees operator new.
- RT grep gate over processBlock, Smoothing.h, ParamMap.h: clean.

## Interfaces for later plans
- `snapOnNextTick_` is set in prepareToPlay and consumed at the first control tick in processBlock (`updateBandTargets (snap)` and `updateGlobalTargets (snap)`). Plan 05 hooks the enable-fade snap onto the same flag.
- `makeOracleEngine` is unchanged: the first-tick snap makes the processor equal an engine set to the final params.
- `outputGainSmoother_` (per-sample, linear gain), `bypassMix_`, `bypassTarget_`, `dry_` (2 x 16 floats).

## Deviations
- **[Orchestrator-directed]** Output gain and bypassMix_ snap at the first control tick (with the band smoothers) instead of in prepareToPlay. Added test "plugin_bypass_gain: output gain and bypass set after prepareToPlay apply at the first sample".
- **[Rule 3]** Added `tests/alloc_counter.h` (shared NoAllocScope declarations); not in the plan's file list.
- NaN test injects NaN into the main input while fully bypassed (no test hook), as directed.
- getBusBuffer did not allocate; processBlock unchanged in that respect.

## Test Results
- Full ctest: 100% tests passed out of 159 (sdeq_tests, sdeq_plugin_tests, sdeq_rt_tests).
- `scripts/build-install.sh`: PASS auval validation (and auval -oop).

## Self-Check: PASSED
Created files exist; commits ee81cc1, 7fe58e1, 664a1b5, e335358, 51dc77d are on the branch.
