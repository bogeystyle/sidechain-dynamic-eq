---
phase: 01-toolchain-logic-spike
plan: 03
subsystem: logic-spike
tags: [logic-pro, au-reset, version-bump, license, go-no-go]
requires:
  - phase: 01-02
    provides: installed ad-hoc signed AU, verify-au.sh, frozen AU identity
provides:
  - scripts/bump-version.sh, tested; --bump-patch in build-install.sh
  - scripts/reset-au.sh (--full default, --light)
  - LICENSE (AGPL-3.0), README.md
  - docs/PHASE1-DECISIONS.md with Logic results and Verdict GO
affects: [phase-02]
key-decisions:
  - "Phase 1 verdict: GO"
  - "Sidechain default flag stays ON; A/B (Task 4) waived by Charlie"
  - "Follow-up proposal (undecided): make --light the default reset mode"
status: complete
metrics:
  duration: ~1 session with human Logic checkpoint
actuals:
  tokens: 15000
  tasks: 5
  commits: 5
  plan_head_before: 236802fd369d276166ab8d7fd6e1bd29fac6bb9a
  plan_head_after: 20d92c6c33082b7aa066c50d106de783d8cfd0f4
plan_head_before: 236802fd369d276166ab8d7fd6e1bd29fac6bb9a
plan_head_after: 20d92c6c33082b7aa066c50d106de783d8cfd0f4
commits: 5
---

# Phase 1 Plan 03: Logic spike, reset flow and go/no-go Summary

A tested patch-bump plus one-command AU reset/reinstall flow, and a Logic Pro 11.0.1 checklist run that passed, giving Phase 1 an explicit GO.

## Task outcomes

| Task | Result | Commit |
|------|--------|--------|
| 1 tracer (bump-version RED, GREEN, reset-au.sh, --bump-patch; VERSION 0.1.0 to 0.1.1) | done | da4aa10, 0a91cce, 8fc5eef |
| 2 LICENSE, README, decisions draft | done | 99326a6 |
| 3 Logic checklist (checkpoint:human-verify) | Charlie: steps 1-7 PASS, "Everything in logic worked"; step 8 PASS | no commit |
| 4 conditional sidechain-flag A/B | SKIPPED, waiver accepted by Charlie (waive-ab) | none |
| 5 record results, verdict | done, VERSION 0.1.2 committed | 20d92c6 |

## Logic results

- Plugin loaded on stereo and mono tracks; Side Chain menu present and listing tracks; Monitor routing audible as expected.
- Step 4: with Side Chain = None and Monitor = Sidechain, Charlie heard track A itself. Logic feeds the host track's own audio as the sidechain when no source is selected. Phase 4 data point for the DYN-05 fallback design.
- Step 8: `scripts/reset-au.sh --bump-patch` took 0.1.1 to 0.1.2, verify-au.sh all PASS (version 258, auval); after relaunching Logic the preset menu showed Build 0.1.2 ("build says 0.1.2 on relaunch confirmed"). Escalation rung: none.
- Signing: Logic accepts the ad-hoc build (Logic 11.0.1, macOS 14.3.1).

## Verdict: GO

Rules met: steps 1-3 and 5 passed, step 8 needed no manual cleanup. Sidechain flag `SDEQ_SIDECHAIN_DEFAULT_ON=ON` kept; the OFF run was waived at the checkpoint, on the source evidence that JUCE's AU wrapper calls enableAllBuses() at construction.

## Observation and follow-up (not decided, no code changed)

After a `--full` reset, Logic's first launch showed "8 Audio Unit plug-ins did not pass the Apple AU validation". Per AUScan18-11-2026_22-00-26.plist all 8 were pre-existing Waves "DTS Neural" UpMix/DownMix/Mono2Stereo plugins ("validation result can't open"); "Sidechain Dynamic EQ validation result success". Cause: `reset-au.sh` defaults to `--full`, which wipes the whole AU cache and forces a rescan of every AU. Proposal: make `--light` the default for routine rebuilds and use full rescans only when needed.

## Deviations from Plan

- Task 4 skipped by design (waive-ab path); no code deviations.

## Known Stubs

None.

## Self-Check: PASSED

Commits da4aa10, 0a91cce, 8fc5eef, 99326a6, 20d92c6 exist on gsd/phase-01-toolchain-logic-spike; docs/PHASE1-DECISIONS.md has 0 PENDING and `Verdict: GO`; verify-au.sh PASS (version 258, auval).
