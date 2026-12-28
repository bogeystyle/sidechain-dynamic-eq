---
phase: "4"
slug: "plugin-integration-first-logic-test"
# status lifecycle: draft (seeded by plan-phase) → validated (set by validate-phase §6)
# audit-milestone §5.5 distinguishes NOT-VALIDATED (draft) from PARTIAL (validated + nyquist_compliant: false) (#2117)
status: draft
nyquist_compliant: false
wave_0_complete: false
created: "2026-11-24"
---

# Phase 4: Validation Strategy

> Per-phase validation contract for feedback sampling during execution. Source: 04-RESEARCH.md § Validation Architecture.

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | Catch2 3.16.1 (CPM) + ctest, discovery `PRE_TEST` |
| **Config file** | `tests/CMakeLists.txt` (Wave 0: link the `SidechainEQ` shared-code target and `sdeq_dsp` into the test binary) |
| **Quick run command** | `.venv/bin/cmake --build build --target sdeq_tests && .venv/bin/ctest --test-dir build --no-tests=error -R "plugin_"` |
| **Full suite command** | `.venv/bin/ctest --test-dir build --no-tests=error`, then `scripts/verify-au.sh` (auval) |
| **Estimated runtime** | ~60 s for the full ctest suite, plus about 30 s for auval |

---

## Sampling Rate

- **After every task commit:** build `sdeq_tests` and run that task's `-R` filter, always with `--no-tests=error`.
- **After every plan wave:** full ctest, then `scripts/verify-au.sh`.
- **Before `/gsd:verify-work`:** full ctest, auval, pluginval at strictness 5, and the Logic protocol signed off by Charlie.
- **Max feedback latency:** 120 s.

---

## Per-Requirement Verification Map

The planner fills in task IDs. Rows are keyed by requirement.

| Requirement | Behavior | Test Type | Automated Command | File Exists | Status |
|-------------|----------|-----------|-------------------|-------------|--------|
| HOST-07 | `getLatencySamples()==0`, `getTailLengthSeconds()==0` | unit | `ctest --no-tests=error -R plugin_host_props` | ❌ W0 | ⬜ pending |
| HOST-07 | auval verifies the Latency and Tail properties | script | `scripts/verify-au.sh` | ✅ | ⬜ pending |
| DYN-05 / QUAL-02 | 4 layouts produce finite output equal to the engine driven directly; a zero-filled key gives no reduction; a disabled key falls back to self-keying | unit | `ctest --no-tests=error -R "plugin_layout_matrix\|plugin_nokey"` | ❌ W0 | ⬜ pending |
| DYN-05 / IN-03 | Key presence flips at block edges: finite, identical across block sizes, no spike | unit | `ctest --no-tests=error -R dyn_engine_keypresence` | ❌ W0 | ⬜ pending |
| CTRL-01 | Golden file of IDs, AU hashes (no collisions), versionHints, ranges, skews, defaults and choices | golden | `ctest --no-tests=error -R plugin_params_golden` | ❌ W0 | ⬜ pending |
| CTRL-02 | State round trip; unknown params ignored; absent params set to defaults; garbage blob does not crash | unit | `ctest --no-tests=error -R plugin_state` | ❌ W0 | ⬜ pending |
| CTRL-03 | Settled bypass is bit-exact to input; crossfade step is bounded; output gain dB is accurate; no latency | unit | `ctest --no-tests=error -R plugin_bypass_gain` | ❌ W0 | ⬜ pending |
| CTRL-04 | Parameter jump gives a bounded step; output is the same at block sizes 1, 7, 16, 64, 480 and 4096; no allocation in `processBlock` | unit | `ctest --no-tests=error -R "plugin_smoothing\|plugin_rt_safety"` | ❌ W0 | ⬜ pending |
| QUAL-03 | pluginval at strictness 5 passes | script | `scripts/validate-pluginval.sh` (exit 0) | ❌ W0 (needs the download checkpoint) | ⬜ pending |

*Status: ⬜ pending · ✅ green · ❌ red · ⚠️ flaky*

---

## Wave 0 Requirements

- [ ] Link the test binary to `SidechainEQ`. One construct-and-process smoke test proves the wiring.
- [ ] `tests/alloc_counter.cpp`: a replacement `operator new` that counts allocations during `processBlock`.
- [ ] Parameter golden file plus a dump helper.
- [ ] `scripts/validate-pluginval.sh`.
- [ ] pluginval download checkpoint. Charlie approves `pluginval_macOS.zip` v1.0.4 from Tracktion's GitHub release, and its SHA-256 is recorded.
- [ ] `docs/PHASE4-LOGIC-PROTOCOL.md`: the in-Logic checklist.

---

## Manual-Only Verifications

| Behavior | Requirement | Why Manual | Test Instructions |
|----------|-------------|------------|-------------------|
| A guitar bus ducks around 2–4 kHz only while the vocal plays | core value, DYN-05 | Logic is the only host that routes the sidechain | Protocol step 2 |
| A bass ducks around 60–120 Hz on each kick | core value | As above | Protocol step 3 |
| Automation writes and reads back in Logic | CTRL-01 | Needs host automation | Protocol step 4 |
| Saving and reopening the project restores every setting | CTRL-02 | Needs a Logic project | Protocol step 5 (state fingerprints) |
| What Logic sends with Side Chain = None is recorded, and the fallback is decided | DYN-05 | Host behavior | Protocol step 6, result goes in `docs/PHASE4-DECISIONS.md` |
| Behavior of Logic's own bypass | CTRL-03 | Host behavior | Protocol step 7 |

---

## Validation Sign-Off

- [ ] All tasks have `<automated>` verify or Wave 0 dependencies
- [ ] Sampling continuity: no 3 consecutive tasks without automated verify
- [ ] Wave 0 covers all MISSING references
- [ ] No watch-mode flags
- [ ] Feedback latency < 120s
- [ ] `nyquist_compliant: true` set in frontmatter

**Approval:** pending
