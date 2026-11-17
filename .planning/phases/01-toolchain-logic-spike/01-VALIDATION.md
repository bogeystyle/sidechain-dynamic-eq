---
phase: "1"
slug: "toolchain-logic-spike"
# status lifecycle: draft (seeded by plan-phase) → validated (set by validate-phase §6)
status: draft
nyquist_compliant: false
wave_0_complete: false
created: "2026-11-18"
---

# Phase 1 — Validation Strategy

> Per-phase validation contract for feedback sampling during execution. Seeded from `01-RESEARCH.md` § Validation Architecture.

---

## Test Infrastructure

| Property | Value |
|----------|-------|
| **Framework** | Catch2 3.16.1 via CPM + `ctest` (CMake 4.4.5, Ninja 1.13.2 from a project-local venv) |
| **Config file** | none — Wave 0 installs (`CMakeLists.txt`, `tests/CMakeLists.txt`) |
| **Quick run command** | `ctest --test-dir build --output-on-failure` |
| **Full suite command** | `scripts/build-install.sh && scripts/verify-au.sh && ctest --test-dir build --output-on-failure` |
| **Estimated runtime** | quick ~5 s; full ~2–5 min on first JUCE configure, ~30–60 s incremental |

---

## Sampling Rate

- **After every task commit:** Run `ctest --test-dir build --output-on-failure` (once the test target exists)
- **After every plan wave:** Run the full suite command
- **Before `/gsd:verify-work`:** Full suite green AND Charlie's Logic checklist signed off AND `docs/PHASE1-DECISIONS.md` complete
- **Max feedback latency:** 60 seconds (incremental build + verify)

---

## Per-Task Verification Map

Requirement-level map; the planner binds task IDs (`1-PP-TT`) to these rows.

| Requirement | Behavior | Test Type | Automated Command | File Exists | Status |
|-------------|----------|-----------|-------------------|-------------|--------|
| HOST-01 | arm64 AUv2 `aufx` built from CLI; plist codes equal `docs/AU-IDS.md` | smoke (script) | `scripts/verify-au.sh` (lipo arm64; plist type/subtype/manufacturer check) | ❌ W0 | ⬜ pending |
| HOST-02 | Ad-hoc signed, installed, `auval` PASS | integration | `scripts/verify-au.sh` (`codesign --verify --deep --strict`; `Signature=adhoc`; `auval -v aufx Sdeq Chrl` exit 0 + `AU VALIDATION SUCCEEDED.`) | ❌ W0 | ⬜ pending |
| HOST-03 | Loads on a stereo track in Logic | manual | Checklist step 1 | ❌ W0 (checklist) | ⬜ pending |
| HOST-04 | Side Chain menu lists tracks and routes audio | manual | Checklist steps 2–3 | ❌ W0 (checklist) | ⬜ pending |
| HOST-05 | Reset script clears cache and reinstalls | integration + manual | `scripts/reset-au.sh` exit 0, then `auval -l \| grep -cE 'aufx +Sdeq +Chrl'` prints 1; checklist step 8 | ❌ W0 | ⬜ pending |
| HOST-06 | Mono/stereo main × disabled/mono/stereo sidechain accepted | unit + auval + manual | `ctest --test-dir build -R layout`; `auval -v` channel tests; checklist steps 5–6 | ❌ W0 | ⬜ pending |

*Status: ⬜ pending · ✅ green · ❌ red · ⚠️ flaky*

---

## Wave 0 Requirements

- [ ] `CMakeLists.txt`, `cmake/CPM.cmake` (vendored v0.43.2, sha256 verified), `tests/CMakeLists.txt`, `tests/smoke_test.cpp`, `tests/layout_rules_test.cpp`, `src/plugin/LayoutRules.h`
- [ ] `scripts/bootstrap-toolchain.sh`, `scripts/build-install.sh`, `scripts/verify-au.sh`, `scripts/reset-au.sh`
- [ ] `docs/AU-IDS.md`, `docs/PHASE1-DECISIONS.md`, `LICENSE`, `.gitignore`
- [ ] Toolchain install: bootstrap script (cmake/ninja into `.venv`, human-verify checkpoint before install); Catch2 + JUCE via CPM at configure time

---

## Manual-Only Verifications

| Behavior | Requirement | Why Manual | Test Instructions |
|----------|-------------|------------|-------------------|
| Plugin loads on stereo + mono tracks | HOST-03, HOST-06 | Logic can't be driven headlessly; Charlie chose to do in-Logic checks himself | Research § "Logic manual checklist for Charlie" steps 1, 5–6 |
| Side Chain menu lists tracks; sidechain audible via Monitor=Sidechain | HOST-04 | `auval` doesn't exercise the sidechain | Checklist steps 2–3 |
| Rebuilt plugin appears in Logic after `reset-au.sh` without manual cache surgery | HOST-05 | Requires Logic's plug-in scan | Checklist step 8 |

---

## Validation Sign-Off

- [ ] All tasks have `<automated>` verify or Wave 0 dependencies
- [ ] Sampling continuity: no 3 consecutive tasks without automated verify
- [ ] Wave 0 covers all MISSING references
- [ ] No watch-mode flags
- [ ] Feedback latency < 60s
- [ ] `nyquist_compliant: true` set in frontmatter

**Approval:** pending
