---
phase: 04-plugin-integration-first-logic-test
plan: "06"
subsystem: plugin
tags: [diagnostics, sidechain, logic, docs]
provides: [KeyProbe, KeyProbeLogger, Logic protocol, decisions record]
key-files:
  created: [src/plugin/KeyProbe.h, src/plugin/KeyProbe.cpp, tests/plugin_keyprobe_test.cpp, docs/PHASE4-LOGIC-PROTOCOL.md, docs/PHASE4-DECISIONS.md]
  modified: [src/plugin/PluginProcessor.h, src/plugin/PluginProcessor.cpp, src/plugin/Smoothing.h, CMakeLists.txt, tests/CMakeLists.txt]
key-decisions:
  - "The protocol uses /usr/bin/log: plain log is a zsh builtin and fails"
  - "The key probe is diagnostics only and never changes the sound (D3)"
requirements-completed: [DYN-05, CTRL-04]
actuals: {tasks: 2, commits: 3}
---

# Plan 04-06: key probe and Logic protocol

Console now shows what Logic routes into the sidechain. Run inline by the orchestrator (Charlie chose to stay under 1M tokens).

## Accomplishments
- `classifyKey` (absent, silent, identicalToMain, distinct) and `KeyProbe` (relaxed atomics, lock-free asserted) published once per block, before main is overwritten.
- `KeyProbeLogger` polls at 2 Hz on the message thread, started from `createPluginFilter` (A7 holds: no prepareToPlay fallback needed).
- `docs/PHASE4-LOGIC-PROTOCOL.md` (six steps, results table) and `docs/PHASE4-DECISIONS.md` (D, P, S, F defaults, the freeze, empty Logic findings).

## Deviations
- RED evidence: the test build failed on the missing header before implementation (8d2abdd).
- `Smoothing.h` float-compare warning, hidden by cached objects in plan 04, fixed with std::equal_to. A forced recompile of src and tests has no warnings.
- `log` in the plan's command is a zsh builtin; the docs use /usr/bin/log.
- One extra test: the key is compared with the main input, not the processed output.

## Test Results
- Full ctest 188/188; `plugin_rt_safety` still 0 allocations; RT grep gate clean; auval passes.
- Logger driven with a real run loop outside Logic: one line per change for silent, identicalToMain and distinct.

## Self-Check: PASSED
