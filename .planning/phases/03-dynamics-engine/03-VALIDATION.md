---
phase: "3"
slug: "dynamics-engine"
# status lifecycle: draft (seeded by plan-phase) → validated (set by validate-phase §6)
# audit-milestone §5.5 distinguishes NOT-VALIDATED (draft) from PARTIAL (validated + nyquist_compliant: false) (#2117)
status: draft
nyquist_compliant: false
wave_0_complete: false
created: "2026-11-23"
---

# Phase 3: Validation Strategy

> This is the per-phase validation contract for feedback sampling during execution. It was seeded from the Validation Architecture section of `03-RESEARCH.md`.

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | Catch2 3.16.1 via CPM, run through `ctest` with `catch_discover_tests` (CMake 4.4.5 and Ninja from `.venv`) |
| **Config file** | `tests/CMakeLists.txt` (new test sources go in the `sdeq_tests` list; `sdeq_dsp` is already linked) and root `CMakeLists.txt` (new `.cpp` files go in `add_library(sdeq_dsp STATIC ...)`) |
| **Quick run command** | `cd /Users/cstautberg/ClaudeProjects/sidechain-dynamic-eq && PATH="$PWD/.venv/bin:$PATH" cmake --build build --target sdeq_tests && .venv/bin/ctest --test-dir build --output-on-failure --no-tests=error -R "^dyn"` |
| **Full suite command** | `cd /Users/cstautberg/ClaudeProjects/sidechain-dynamic-eq && PATH="$PWD/.venv/bin:$PATH" cmake --build build --target sdeq_tests && .venv/bin/ctest --test-dir build --output-on-failure --no-tests=error` |
| **Estimated runtime** | `^dyn`: under 10 s expected, gated at 30 s. Build: about 10–30 s incremental. |

`--no-tests=error` is mandatory whenever `-R` is used, because plain `ctest -R` exits 0 when no test matches (STATE.md decision).

---

## Sampling Rate

- **After every task commit:** run the quick command, narrowed to the task's `-R "^dyn <area>"` pattern.
- **After every plan wave:** run the full suite command (the 62 Phase 1–2 tests must stay green).
- **Before `/gsd:verify-work`:** the full suite must be green, `^dyn` must finish under 30 s, every threshold test must have logged its calibration line, and the real-time grep gate over `src/dsp` must be empty.
- **Max feedback latency:** 60 seconds.

---

## Per-Task Verification Map

The planner assigns task IDs. Each row maps a requirement area to its ctest filter (case IDs refer to 03-RESEARCH.md "Test Design").

| Task ID | Plan | Wave | Requirement | Threat Ref | Secure Behavior | Test Type | Automated Command | File Exists | Status |
|---------|------|------|-------------|------------|-----------------|-----------|-------------------|-------------|--------|
| TBD | TBD | 0/1 | (oracle and helper self-tests) | — | N/A | unit | `... -R "^dyn oracle"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 1 | DYN-01 (G1, B1–B3, S1) | — | Non-finite level or params never reach the gain | unit | `... -R "^dyn (gain computer\|ballistics)"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 1 | DYN-02 (D1–D4) | — | NaN/Inf key decays to a finite, zero level | unit | `... -R "^dyn detector"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 2 | DYN-06 (S2) | — | N/A | unit | `... -R "^dyn band sweep"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 2 | DYN-07 (S3, S4 incl. teeth test) | — | N/A | unit | `... -R "^dyn band (step\|thd)"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 2 | DYN-03 (S5) | — | N/A | unit | `... -R "^dyn band detector freq"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 3 | DYN-04 (E3, E7) | — | Null key follows the defined policy, never garbage | unit | `... -R "^dyn engine key"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 3 | FILT-04 (E1, E2, E8) | — | N/A | unit | `... -R "^dyn engine (disabled\|rest)"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 3 | DYN-08 (E4, E5) | — | N/A | unit | `... -R "^dyn engine (block\|rate)"` | ❌ W0 | ⬜ pending |
| TBD | TBD | 3 | QUAL-01 (E6 + full suite) | — | No NaN/Inf out for any bad input | suite | `... -R "^dyn engine robust"` then full suite | ❌ W0 | ⬜ pending |

*Status: ⬜ pending · ✅ green · ❌ red · ⚠️ flaky*

---

## Wave 0 Requirements

- [ ] `tests/dyn_test_utils.h` holding:
  - an independent soft-knee oracle (piecewise, not calling the library) and `expectedGrDb`
  - tone and burst builders
  - `crossingTime` with linear interpolation
  - `thdDb` built on `sineAmplitude`
  - `runPartitioned` (fixed and seeded random partitions, including 0-length blocks)
  - trace comparators using `==`
- [ ] Oracle sanity tests first, so the helpers are trusted before they judge the engine: gain-computer anchors, THD of a pure sine far below -100 dB, the crossing helper on an exact exponential.
- [ ] Calibration log: one `logCalibration` line per threshold test, worst values recorded in each SUMMARY (D-05).
- [ ] CMake wiring for the new `.cpp` and test sources.

---

## Manual-Only Verifications

All phase behaviors have automated verification. Phase 3 does not involve Logic.

---

## Validation Sign-Off

- [ ] All tasks have `<automated>` verify or Wave 0 dependencies
- [ ] Sampling continuity: no 3 consecutive tasks without automated verify
- [ ] Wave 0 covers all MISSING references
- [ ] No watch-mode flags
- [ ] Feedback latency < 60s
- [ ] `nyquist_compliant: true` set in frontmatter

**Approval:** pending
