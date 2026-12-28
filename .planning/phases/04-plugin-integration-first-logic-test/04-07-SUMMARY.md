---
phase: 04-plugin-integration-first-logic-test
plan: "07"
subsystem: validation
tags: [pluginval, auval, logic, uat]
provides: [pluginval gate, Logic findings, final DYN-05 decision]
key-files:
  created: [scripts/validate-pluginval.sh, scripts/pluginval.sha256]
  modified: [.gitignore, docs/PHASE4-DECISIONS.md, src/plugin/KeyProbe.h, src/plugin/PluginProcessor.cpp]
key-decisions:
  - "Charlie approved the pluginval v1.0.4 download"
  - "NoKeyPolicy::UseInternal stays (D1): Logic sends the track's own audio with Side Chain = None"
requirements-completed: [HOST-07, QUAL-03]
actuals: {tasks: 3}
---

# Plan 04-07: validation gate and Logic run

Run inline by the orchestrator. Build 0.1.6 passes 221/221 tests, auval (Latency and Tail properties verified) and pluginval strictness 5 (19 groups, editor tests included).

## pluginval
9,202,795 bytes, matching the GitHub release API. SHA-256 3c4c533bda0c5059eea3ddaea752d757ee2025041f0f47e6bcb0e87f6082b29f. GitHub publishes no digest for the asset, so the hash was recorded on first download. Signed by Tracktion Software Corp (YLB5W3GE5T), notarized. Flags used: --strictness-level 5 --output-dir --validate (v1.0.4 has no --validate-in-process).

## Charlie's Logic run (2026-12-02 on 0.1.3, 2026-12-27 on 0.1.5)
- Ducking, automation: "Everything else I believe is working", on computer speakers. Not yet judged on good headphones.
- Save and reopen: pass, fingerprints equal (c34285fb, ok=1).
- Side Chain = None: the track's own audio. Silent sidechain: no reduction.
- Logic's bypass clicked on 0.1.3 and did not on 0.1.5. No sound-path change explains it, so it is recorded as unexplained.

## Not covered
Mono tracks and bouncing with Side Chain = None were not tested in Logic.

## Deviations
- Added render-gap and reset counters to the key probe to diagnose the bypass click (tests first).
- Charlie asked for a usable editor during the Logic run. Built from docs/superpowers/specs/2026-12-02-stopgap-editor-design.md; Phase 6 still owns the interactive UI.

## Self-Check: PASSED
