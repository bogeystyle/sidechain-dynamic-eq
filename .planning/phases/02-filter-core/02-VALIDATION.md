---
phase: "2"
slug: "filter-core"
# status lifecycle: draft (seeded by plan-phase) → validated (set by validate-phase §6)
# audit-milestone §5.5 distinguishes NOT-VALIDATED (draft) from PARTIAL (validated + nyquist_compliant: false) (#2117)
status: draft
nyquist_compliant: false
wave_0_complete: false
created: "2026-11-19"
---

# Phase 2: Validation Strategy

> This is the per-phase validation contract for feedback sampling during execution. It was seeded from the Validation Architecture section of `02-RESEARCH.md`.

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | Catch2 3.16.1 via CPM, run through `ctest` with `catch_discover_tests` (CMake 4.4.5 and Ninja 1.13.2 from `.venv`) |
| **Config file** | `tests/CMakeLists.txt`. Wave 0 adds the `sdeq_dsp` link and the new test sources. |
| **Quick run command** | `cd /Users/cstautberg/ClaudeProjects/sidechain-dynamic-eq && PATH="$PWD/.venv/bin:$PATH" cmake --build build --target sdeq_tests && .venv/bin/ctest --test-dir build --output-on-failure --no-tests=error -R "^svf"` |
| **Full suite command** | `cd /Users/cstautberg/ClaudeProjects/sidechain-dynamic-eq && PATH="$PWD/.venv/bin:$PATH" cmake --build build --target sdeq_tests && .venv/bin/ctest --test-dir build --output-on-failure --no-tests=error` |
| **Estimated runtime** | Filter suite: a few seconds. Build: about 10–30 s incremental. |

`--no-tests=error` is mandatory whenever `-R` is used, because plain `ctest -R` exits 0 when no test matches (STATE.md decision).

---

## Sampling Rate

- **After every task commit:** run the quick command, narrowed to the task's `-R "^svf <area>"` pattern.
- **After every plan wave:** run the full suite command.
- **Before `/gsd:verify-work`:** the full suite must be green, including the `[slow]` corner cases.
- **Max feedback latency:** 60 seconds.

---

## Per-Task Verification Map

The planner assigns task IDs. Each row maps a requirement area to its ctest filter.

| Task ID | Plan | Wave | Requirement | Threat Ref | Secure Behavior | Test Type | Automated Command | File Exists | Status |
|---------|------|------|-------------|------------|-----------------|-----------|-------------------|-------------|--------|
| TBD | TBD | 0/1 | (oracle and metric self-tests) | — | N/A | unit | `... -R "^svf oracle"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 1 | FILT-01 | — | Non-finite params ignored; clamps hold | unit | `... -R "^svf design"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 1 | FILT-02 | — | N/A | unit | `... -R "^svf response"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 1 | FILT-02 (criterion 3: EqResponse) | — | N/A | unit | `... -R "^svf eq response"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 2 | FILT-03 | — | Output stays finite and bounded under modulation | unit | `... -R "^svf modulation"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 2 | Criterion 4 (denormals, silence, stereo) | — | No NaN/Inf/subnormal state | unit | `... -R "^svf robust"` | ❌ W0 | ⬜ pending |

*Status: ⬜ pending · ✅ green · ❌ red · ⚠️ flaky*

---

## Wave 0 Requirements

- [ ] `sdeq_dsp` static library target (JUCE-free, `src/dsp/`), linked into `sdeq_tests`
- [ ] `tests/dsp_test_utils.h` holding:
  - the RBJ oracle (complex evaluation plus a DF1 biquad)
  - an impulse-response runner
  - Goertzel
  - `settleLength`
  - the J smoothness metric
  - gain trajectories
- [ ] Oracle sanity tests and metric self-tests are written first, so they are trusted before they judge the filter:
  - the RBJ peaking response at f0 equals the gain in dB;
  - the shelf response at f0 equals half the gain in dB;
  - J flags an injected step.
- [ ] Calibration log: each threshold test prints its worst observed error, which confirms a margin of at least 10x (resolves research A3).

---

## Manual-Only Verifications

All phase behaviors have automated verification. Phase 2 does not involve Logic.

---

## Validation Sign-Off

- [ ] All tasks have `<automated>` verify or Wave 0 dependencies
- [ ] Sampling continuity: no 3 consecutive tasks without automated verify
- [ ] Wave 0 covers all MISSING references
- [ ] No watch-mode flags
- [ ] Feedback latency < 60s
- [ ] `nyquist_compliant: true` set in frontmatter

**Approval:** pending
