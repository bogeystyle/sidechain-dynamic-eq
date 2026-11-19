---
phase: 01-toolchain-logic-spike
plan: 02
subsystem: plugin-build
tags: [juce, audio-unit, auv2, codesign, auval, catch2, sidechain]
requires:
  - phase: 01-01
    provides: toolchain bootstrap, sdeq::isSupportedLayout, Catch2 harness
provides:
  - CLT-only JUCE 9.0.5 AUv2 build, ad-hoc signed, installed, auval PASS
  - sdeq::applyMonitor (tested) and Monitor probe parameter
  - scripts/build-install.sh and scripts/verify-au.sh
  - docs/AU-IDS.md (frozen AU identity)
affects: [01-03]
tech-stack:
  added: [JUCE 9.0.5 (CPM, commit d60b7a78030661574a615b586d9325ba7a7fa7dd)]
  patterns: [JUCE-free header-only routing helper, codes parsed from docs not hard-coded]
key-files:
  created:
    - VERSION
    - src/plugin/PluginProcessor.h
    - src/plugin/PluginProcessor.cpp
    - src/plugin/MonitorMix.h
    - tests/monitor_mix_test.cpp
    - scripts/build-install.sh
    - scripts/verify-au.sh
    - docs/AU-IDS.md
  modified:
    - CMakeLists.txt
    - tests/CMakeLists.txt
key-decisions:
  - "AU identity frozen: aufx / Sdeq / Chrl, Logic name 'Charlie: Sidechain Dynamic EQ'"
  - "Mono main with stereo sidechain gets 0.5*(L+R) in the Monitor probe"
  - "build-install.sh and verify-au.sh poll auval -l up to 30 s for the asynchronous registration"
status: complete
metrics:
  duration: ~25 min
actuals:
  tokens: 40000
  tasks: 4
  commits: 5
  plan_head_before: ecd76d65431660e5c68c4f6096bd895fdf91c506
  plan_head_after: c88993eaae8137d1d0071b18e1a08067b6142623
plan_head_before: ecd76d65431660e5c68c4f6096bd895fdf91c506
plan_head_after: c88993eaae8137d1d0071b18e1a08067b6142623
commits: 5
---

# Phase 1 Plan 02: Pass-through AU on CLT, signed, auval PASS Summary

A one-command (`scripts/build-install.sh`) Release arm64 AUv2 build of JUCE 9.0.5 on Command Line Tools only, ad-hoc signed, installed and gated by auval, with a test-driven Monitor probe (`sdeq::applyMonitor`) and a frozen AU identity.

## Task 1 decision (quoted)

Charlie said "whatever you recommend"; the orchestrator recommended and selected `defaults`: type `aufx`, manufacturer `Chrl`, subtype `Sdeq`, PLUGIN_NAME "Sidechain Dynamic EQ", COMPANY_NAME "Charlie", PRODUCT_NAME SidechainDynamicEQ, BUNDLE_ID com.chrl.sidechaindynamiceq, minimum macOS 12.0.

## CLT verdict: GO

- Wall-clock for Task 2 (first configure with JUCE fetch, first build, debug): about 195 s to the first passing run; no Xcode needed. Task 3 (Xcode install): not needed.
- Apple clang 15.0.0 (clang-1500.3.9.4), macOS SDK 14.4 (`xcrun --show-sdk-version` printed 14.4), `xcode-select -p` = /Library/Developer/CommandLineTools. C++20 compiled JUCE headers without trouble.
- JUCE commit fetched: `d60b7a78030661574a615b586d9325ba7a7fa7dd`, matching the expected T-1-04 value.
- Pre-sign state (research A2): the freshly built, pre-codesign bundle already carried a linker ad-hoc signature (`flags=0x20002(adhoc,linker-signed)`); the install step still re-signs it with `codesign --force --deep --sign -` for the copied bundle.
- `auval -v aufx Sdeq Chrl`: exit 0, `AU VALIDATION SUCCEEDED.`, including the 1-channel and 2-channel tests (HOST-06). `-oop` validation (non-gating): PASS.
- `auval -l` shows exactly one registration; one installed `.component`.

## Commits

| Commit | Message |
|--------|---------|
| 241b7c5 | feat(01-02): minimal pass-through AU with sidechain bus |
| b4fb641 | test(01-02): add failing monitor mix tests (RED, 5 of 8 failed) |
| e421659 | feat(01-02): implement sdeq::applyMonitor (GREEN, 8/8) |
| b95ba68 | feat(01-02): wire monitor probe parameter to applyMonitor |
| c88993e | feat(01-02): freeze AU identity and add verify-au gate |

## Verification evidence

- `scripts/build-install.sh` exits 0; final output is verify-au.sh PASS lines: arch arm64, codes match docs/AU-IDS.md, version 256, signature adhoc verified, registration count 1, auval validation.
- `ctest --test-dir build --no-tests=error`: 100% passed (11 tests: smoke, layout, 8 monitor mix).
- Prohibition greps: no `sudo`, no all-components/Component-Manager auval modes, no frozen code appears in any script, `CMAKE_BUILD_TYPE=Release` present, `MonitorMix.h` has 0 includes.

## Deviations from Plan

**1. [Rule 1 - Bug] auval ran before the system had registered the freshly installed bundle**
- **Found during:** Task 2, first run (auval: "didn't find the component"; `auval -l` showed it a few seconds later).
- **Fix:** build-install.sh polls `auval -l` (up to 30 s) before validating; verify-au.sh does the same for its registration check.
- **Commit:** 241b7c5, c88993e

**2. [Rule 1 - Bug] `grep -q` after `codesign -dvv` under pipefail reported a false FAIL (SIGPIPE)**
- **Found during:** Task 5. **Fix:** capture the output in a variable and match with `case`. **Commit:** c88993e

**3. Commit trailer:** used `Claude Sonnet 5.5` (the model actually writing), not the `Claude Opus 5.5` named in the plan, per the dispatch instruction.

## Notes

- The Monitor routing is only unit-tested offline plus auval's render tests; audible behaviour and Logic's Side Chain menu are checked by Charlie in plan 01-03. processBlock does no allocation, locks, logging or I/O; os_log is only in prepareToPlay.
- `getArrayOfReadPointers()` on a disabled sidechain bus is never dereferenced: `numSidechain` is passed as 0.
- Untracked `.planning/milestone.lock` and `.planning/state.json` pre-existed and are not part of this plan.

## Known Stubs

None.

## Threat Flags

None. T-1-04 (JUCE commit verified), T-1-05 (DEST basename guard), T-1-06 (single-registration gate), T-1-07 (no I/O besides prepareToPlay os_log) mitigated as planned.

## Self-Check: PASSED

All five commits exist on the branch; all created files present.
