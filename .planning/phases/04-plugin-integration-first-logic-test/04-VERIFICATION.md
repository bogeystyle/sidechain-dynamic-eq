---
phase: 04-plugin-integration-first-logic-test
verified: 2026-12-28T00:50:11Z
status: passed
score: 5/5 roadmap criteria, 8/8 requirements, 44/45 plan truths (1 backstop truth unverified, non-blocking)
behavior_unverified: 2026-12-28T00:50:11Z
overrides_applied: 0
covered_files:
  - ".planning/phases/04-plugin-integration-first-logic-test/04-01-PLAN.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-01-SUMMARY.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-02-PLAN.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-02-SUMMARY.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-03-PLAN.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-03-SUMMARY.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-04-PLAN.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-04-SUMMARY.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-05-PLAN.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-05-SUMMARY.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-06-PLAN.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-06-SUMMARY.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-07-PLAN.md"
  - ".planning/phases/04-plugin-integration-first-logic-test/04-07-SUMMARY.md"
  - "CMakeLists.txt"
  - "VERSION"
  - "scripts/build-install.sh"
  - "scripts/pluginval.sha256"
  - "scripts/validate-pluginval.sh"
  - "src/dsp/Band.cpp"
  - "src/dsp/Band.h"
  - "src/dsp/DynamicEqEngine.cpp"
  - "src/dsp/DynamicEqEngine.h"
  - "src/plugin/CurveModel.h"
  - "src/plugin/KeyProbe.cpp"
  - "src/plugin/KeyProbe.h"
  - "src/plugin/MonitorMix.h"
  - "src/plugin/ParamMap.h"
  - "src/plugin/ParameterLayout.cpp"
  - "src/plugin/ParameterLayout.h"
  - "src/plugin/PluginProcessor.cpp"
  - "src/plugin/PluginProcessor.h"
  - "src/plugin/PluginState.cpp"
  - "src/plugin/PluginState.h"
  - "src/plugin/Smoothing.h"
  - "src/plugin/editor/BandStrip.cpp"
  - "src/plugin/editor/BandStrip.h"
  - "src/plugin/editor/CurveView.cpp"
  - "src/plugin/editor/CurveView.h"
  - "src/plugin/editor/KnobScale.h"
  - "src/plugin/editor/PluginEditor.cpp"
  - "src/plugin/editor/PluginEditor.h"
  - "src/plugin/editor/SliderText.h"
  - "src/plugin/editor/ValueFormat.h"
  - "tests/CMakeLists.txt"
  - "tests/alloc_counter.cpp"
  - "tests/alloc_counter.h"
  - "tests/curve_model_test.cpp"
  - "tests/dyn_band_fade_test.cpp"
  - "tests/dyn_engine_keypresence_test.cpp"
  - "tests/golden/params.golden"
  - "tests/knob_scale_test.cpp"
  - "tests/monitor_mix_test.cpp"
  - "tests/param_map_test.cpp"
  - "tests/plugin_bypass_gain_test.cpp"
  - "tests/plugin_editor_test.cpp"
  - "tests/plugin_host_props_test.cpp"
  - "tests/plugin_keyprobe_test.cpp"
  - "tests/plugin_layout_matrix_test.cpp"
  - "tests/plugin_nokey_test.cpp"
  - "tests/plugin_param_dump.h"
  - "tests/plugin_params_golden_test.cpp"
  - "tests/plugin_rt_safety_test.cpp"
  - "tests/plugin_smoothing_test.cpp"
  - "tests/plugin_state_test.cpp"
  - "tests/plugin_test_helpers.h"
  - "tests/plugin_tracer_test.cpp"
  - "tests/smoothing_test.cpp"
  - "tests/value_format_test.cpp"
covered_digest: "v3:sha256:1499bb73ba2850ef790b29520dc1d0c81b96856313f998c4e7debd649c228eb3"
---

# Phase 4: Plugin Integration & First Logic Test - Verification

**Goal:** run the engine inside the AU with parameters, smoothing, state, bypass, output gain and sidechain fallbacks, and test the core value in Logic.
**Status:** passed. Initial verification, refreshed for the delta `0ead0b3..dfcc705`. Nothing was built; existing binaries were tested (installed AU is 0.1.7, matching VERSION).

Delta: shelf markers at half gain, typed thousands and seconds parsing, curve repaint on sample-rate change, pluginval.app signature check, fixed test version string. `src/dsp`, `ParameterLayout.*`, `tests/golden` and `PluginProcessor.cpp` are unchanged. No verdict changes.

Checks run: `ctest` 224/224 passed; `build/auval.log` shows Latency and Tail verified and `AU VALIDATION SUCCEEDED`; `build/pluginval/console.log` shows strictness 5, 19 test groups, `SUCCESS`.

## Roadmap success criteria

| # | Criterion | Status | Evidence |
|---|-----------|--------|----------|
| 1 | Layout tests; no NaN without sidechain | VERIFIED | `plugin_layout_matrix_test.cpp` runs stereo/mono with stereo/mono/disabled key (band 4 External), asserts finite and bit-equal to the engine; NaN extra channels covered; `plugin_nokey` passes |
| 2 | pluginval and auval pass; 0 latency, 0 tail | VERIFIED | logs above; `plugin_host_props` at 44.1/48/96 kHz |
| 3 | Logic: guitar and bass ducking, audible and automatable | VERIFIED (user report) | `docs/PHASE4-DECISIONS.md` Logic findings: "Everything else I believe is working", on computer speakers. Code side: external-key tracer test and automatable-parameter test pass |
| 4 | Save/reopen restores; golden test guards IDs | VERIFIED | Logged `state-save` and `state-load` both `c34285fb ok=1`; `plugin_params_golden` compares against `tests/golden/params.golden` and literal AU IDs; `plugin_state` tests pass |
| 5 | No-source behaviour recorded; fallback decided and tested | VERIFIED | Logic sends the track's own audio (stereo); `UseInternal` set in `prepareToPlay`; disabled-bus test in `plugin_nokey` |

## Requirements

| ID | Status | Evidence |
|----|--------|----------|
| HOST-07 | SATISFIED | host-props test; auval Latency and Tail |
| DYN-05 | SATISFIED | `PluginProcessor.cpp` key presence plus `UseInternal`; nokey and layout tests |
| CTRL-01 | SATISFIED | golden file, AU ID literals, automatable check; automation confirmed by user |
| CTRL-02 | SATISFIED | `writeState`/`readState` wired; state tests; Logic fingerprints equal |
| CTRL-03 | SATISFIED | output gain and 10 ms bypass crossfade in `processBlock`; `plugin_bypass_gain` |
| CTRL-04 | SATISFIED | 16-sample smoothing; `plugin_smoothing` and `plugin_rt_safety` pass; no logging or locking seen in `processBlock` (the allocation counter sees `operator new` only, accepted as IN-03) |
| QUAL-02 | SATISFIED | layout matrix |
| QUAL-03 | SATISFIED | pluginval strictness 5 SUCCESS |

No orphaned requirements. All eight still read "Pending" in REQUIREMENTS.md.

## Must-have truths

| Plan | Result | Evidence |
|------|--------|----------|
| 04-01 | 5/5 | tracer tests, auval, engine wired in `processBlock` |
| 04-02 | 4/4 | `param_map` and host-props tests |
| 04-03 | 9/10 | golden and state tests. Unverified: the backstop truth that Logic automation replays at the same plain values after a rebuild (only the normalised round trip is tested) |
| 04-04 | 8/8 | smoothing, bypass/gain and rt-safety tests |
| 04-05 | 9/9 | layout, nokey, band-fade and key-presence tests |
| 04-06 | 4/4 | keyprobe tests, protocol and decisions docs, Logic log findings |
| 04-07 | 5/5 | checksum- and signature-gated `validate-pluginval.sh`, gate logs, Logic findings. The user's download approval is taken from the record; it cannot be checked from code |

No unreferenced TBD/FIXME/XXX markers (the only `XXX` hit is a `mktemp` template).

## Recorded deviations

Recorded: first-tick snap for output gain and bypass; exact-tenth snap before the freeze; custom editor (`docs/superpowers/specs/2026-12-02-stopgap-editor-design.md`); unexplained bypass click; mono and bounce not tested; speaker-only listening.

## Human verification

Nothing blocks the phase goal. The user has already reported on the Logic run.

## Non-blocking follow-ups

1. Judge ducking again on good headphones.
2. Test a mono track and a bounce with Side Chain = None.
3. Reopen the Logic bypass click if it returns.
4. After the next rebuild, play back existing automation and confirm the values match.
5. pluginval logs `WARNING: Disabling non-main buses failed`; the disabled-key layouts pass offline, but the cause was not investigated. The latest log also has `WARNING: Current program is -1`.
6. Mark the eight requirements complete in REQUIREMENTS.md.
7. Shelf resonance at high Q: revisit in Phase 6.

---
_Verifier: Claude (gsd-verifier)_
