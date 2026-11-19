# Phase 1 decisions

## Toolchain

- Verdict: GO. Command Line Tools were enough; Xcode was not installed.
- Time used: about 195 s to the first passing build (configure with JUCE fetch, first build, first test run).
- cmake 4.4.5 and ninja 1.13.2 from PyPI wheels (wheels only), in a project-local `.venv`; approved by Charlie.
- Apple clang 15.0.0 (clang-1500.3.9.4), macOS SDK 14.4, C++20.
- JUCE 9.0.5, commit `d60b7a78030661574a615b586d9325ba7a7fa7dd`. CPM.cmake v0.43.2 (vendored), Catch2 v3.16.1.

## Signing

- Install step runs `codesign --force --deep --sign -` after copying, then `codesign --verify --deep --strict`.
- Research A2: the freshly built Ninja bundle already carried a linker ad-hoc signature (`flags=0x20002(adhoc,linker-signed)`) before the install-time re-sign.
- `auval -v aufx Sdeq Chrl -oop`: PASS (non-gating); in-process auval also PASS.
- Logic accepts the ad-hoc build: YES, confirmed in Logic Pro 11.0.1 on macOS 14.3.1 (plugin loaded and ran; Charlie: "Everything in logic worked").

## AU identity

See [AU-IDS.md](AU-IDS.md): `aufx` / `Sdeq` / `Chrl`, frozen. Approval: Charlie said "whatever you recommend" (plan 01-02 Task 1); the orchestrator selected the defaults.

## Sidechain default flag

Kept: `SDEQ_SIDECHAIN_DEFAULT_ON=ON` (default). It works: Logic's Side Chain menu is present and lists tracks. The `false` run (Task 4 A/B) was waived by Charlie at the Task 3 checkpoint ("waiver accepted", recommended by the orchestrator), on the source evidence that JUCE's AU wrapper calls enableAllBuses() at construction (AU_1.mm:122-123). Keep ON.

## Logic checklist results

Charlie's reply: steps 1-7 PASS, "Everything in logic worked". Plugin loaded on stereo and mono tracks; Side Chain menu present and listing tracks; Monitor routing audible as expected.

| Step | What | Result |
|------|------|--------|
| 1 | Loads on stereo track, build stamp visible (HOST-03) | PASS |
| 2 | Side Chain popup lists track B (HOST-04) | PASS |
| 3 | Monitor modes audible as expected (HOST-04) | PASS |
| 4 | Side Chain = None, Monitor = Sidechain observation | Observed: track A itself is heard (see Phase 4 data point) |
| 5 | Mono track: loads, Side Chain menu present (HOST-06) | PASS |
| 6 | Mono/stereo source and main combinations (HOST-06) | PASS |
| 7 | Bypass, remove, save, reopen: no crash | PASS |
| 8 | `reset-au.sh --bump-patch` shows new build stamp (HOST-05) | PASS: 0.1.1 -> 0.1.2, verify-au.sh all PASS (version 258, auval); after relaunching Logic the preset menu showed Build 0.1.2 |

## Reset

- `scripts/reset-au.sh`: `--full` is the default (removes the installed bundle, empties `~/Library/Caches/AudioUnitCache`, restarts AudioComponentRegistrar, rebuilds, reinstalls, verifies). `--light` skips the cache deletion for iteration. It refuses to run while Logic is open (exit 2).
- Escalation ladder: (1) version bump + reset; (2) Plug-In Manager "Reset & Rescan Selection"; (3) Logic Pro > Settings > Plug-In Manager > "Full Audio Unit Reset"; (4) delete stray duplicate copies, empty Trash, reboot.
- Rung needed: none. Rung 1 (version bump + reset) was enough; Charlie: "build says 0.1.2 on relaunch confirmed".
- Observation: on the first Logic launch after a `--full` reset, Logic showed "8 Audio Unit plug-ins did not pass the Apple AU validation". Traced via `~/Library/Caches/AudioUnitCache/Logs/AUScan18-11-2026_22-00-26.plist`: all 8 were pre-existing Waves "DTS Neural" UpMix/DownMix/Mono2Stereo plugins ("validation result can't open"); "Sidechain Dynamic EQ validation result success". Cause of the dialog: `reset-au.sh` defaults to `--full`, which wipes the whole AU cache and forces Logic to rescan every AU.
- Follow-up proposal (NOT decided): make `--light` the default for routine rebuilds, with a full rescan only when needed. No code changed in this plan.

## Phase 4 data point

Logic's output with Side Chain = None and Monitor = Sidechain: Charlie heard **track A itself**. Logic feeds the host track's own audio as the sidechain when no source is selected. This informs the DYN-05 fallback design.

## Probe parameter note

`monitor` is a spike-only parameter. Phase 4 defines the real parameter IDs and the golden test.

## Go/no-go

Verdict: GO

Evidence: steps 1-3 and 5 passed with the default flag value (ON); steps 6-7 passed; step 8 needed no manual cleanup (no escalation rung). The plugin loads in Logic Pro 11.0.1 on macOS 14.3.1 with the ad-hoc signed build, the Side Chain menu appears, and the version-bump reset flow gives a visible new build stamp.
