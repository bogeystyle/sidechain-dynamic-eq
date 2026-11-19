---
phase: 01-toolchain-logic-spike
plan: 01
subsystem: infra
tags: [cmake, ninja, cpm, catch2, ctest, venv, pypi, tdd, layout-rules, host-06]

# Dependency graph
requires: []
provides:
  - "Project-local .venv with pinned cmake 4.4.5 and ninja 1.13.2 (PyPI wheels, wheels only), installed by an idempotent bootstrap script"
  - "Vendored CPM.cmake v0.43.2, sha256 and size verified"
  - "Root CMake build (arm64, macOS 12.0, C++20) with a Catch2 v3.16.1 harness under ctest (target sdeq_tests), green from a fresh clone"
  - "sdeq::isSupportedLayout, a constexpr JUCE-free predicate for the HOST-06 bus layout rule, test-driven red then green"
affects: [01-02 (adds JUCE and the plugin target on this skeleton), 01-03 (scripts and docs built on the same .venv and ctest)]

# Actuals (#2632) - chars/4 over the realized diff, same scale as the plan estimate.
# 13599 tokens is the whole diff; about 11.5k of it is the vendored CPM.cmake (46027 bytes). Without it: 1709.
# commits is MEASURED: git rev-list --count plan_head_before..plan_head_after (#3968).
actuals:
  tokens: 13599
  tasks: 3
  commits: 4
  plan_head_before: 6319559bec42e523468f6a245908038e426c5f5f
  plan_head_after: b10b70472eae32083411078bebd6ef8568bd5b4e
plan_head_before: 6319559bec42e523468f6a245908038e426c5f5f
plan_head_after: b10b70472eae32083411078bebd6ef8568bd5b4e

# Tech tracking
tech-stack:
  added: [cmake 4.4.5 (PyPI wheel), ninja 1.13.2 (PyPI wheel, Kitware build), CPM.cmake v0.43.2 (vendored), Catch2 v3.16.1 (via CPM)]
  patterns:
    - "Tools run from the project-local .venv/bin, never from a system package manager"
    - "Header-only, include-free logic under src/ with Catch2 tests that include it via the src include dir"
    - "ctest registration through catch_discover_tests with DISCOVERY_MODE PRE_TEST"

key-files:
  created:
    - scripts/bootstrap-toolchain.sh
    - cmake/CPM.cmake
    - CMakeLists.txt
    - tests/CMakeLists.txt
    - tests/smoke_test.cpp
    - tests/layout_rules_test.cpp
    - src/plugin/LayoutRules.h
    - .gitignore
  modified: []

key-decisions:
  - "Install cmake 4.4.5 and ninja 1.13.2 from PyPI into .venv (Charlie: approved), wheels only via --only-binary=:all:"
  - "The bootstrap version check prefix-matches ninja because the PyPI wheel reports 1.13.2.git.kitware.jobserver-pipe-1"
  - "Matrix tests use CHECK with one line per layout so a wrong implementation reports every bad cell at once"
  - "Tracer verified from a fresh clone of the committed HEAD as well as in place"

patterns-established:
  - "Bootstrap prints 'toolchain ok' and exits 0 when the pinned tools are already present"
  - "RED for a constexpr predicate may be a static_assert build failure, but ctest -R on its own exits 0 when no tests are found, so it is not RED evidence"

requirements-completed: [HOST-01, HOST-06]  # copied from the plan frontmatter; REQUIREMENTS.md stays pending until 01-02 and 01-03 finish (shared-ID gate #2388)

# Coverage metadata (#1602) - one entry per shipped deliverable.
coverage:
  - id: D1
    description: "Idempotent bootstrap script that installs the pinned cmake 4.4.5 and ninja 1.13.2 (PyPI wheels, wheels only) into the project-local .venv; toolchain prerequisite for HOST-01"
    requirement: "HOST-01"
    verification:
      - kind: integration
        ref: "scripts/bootstrap-toolchain.sh: first run in a fresh project installs and prints 'toolchain installed', second run prints 'toolchain ok' and exits 0"
        status: pass
    human_judgment: false
  - id: D2
    description: "Vendored CPM.cmake v0.43.2, hash and size verified before vendoring"
    verification:
      - kind: other
        ref: "shasum -a 256 cmake/CPM.cmake equals 49a3bef91ceb65bb66d57255e12d1ffd22abc2f6408fa9fe4534c544a2f232aa and wc -c prints 46027"
        status: pass
    human_judgment: false
  - id: D3
    description: "Root CMake build (arm64, macOS 12.0, C++20, CPM, CTest) with a Catch2 v3.16.1 harness; configure, build and ctest are green from a fresh clone of the committed HEAD using only .venv tools; toolchain prerequisite for HOST-01"
    requirement: "HOST-01"
    verification:
      - kind: e2e
        ref: "Task 2 verify chain (bootstrap, cmake -G Ninja, build sdeq_tests, ctest) in the repo and in a fresh clone: tests/smoke_test.cpp#toolchain smoke"
        status: pass
    human_judgment: false
  - id: D4
    description: "sdeq::isSupportedLayout accepts main 1->1 and 2->2 with sidechain 0, 1 or 2 independent of main width, rejects everything else, and is usable at compile time (HOST-06, unit level only)"
    requirement: "HOST-06"
    verification:
      - kind: unit
        ref: "tests/layout_rules_test.cpp#layout rules: supported matrix"
        status: pass
      - kind: unit
        ref: "tests/layout_rules_test.cpp#layout rules: rejected layouts"
        status: pass
    human_judgment: false
  - id: D5
    description: ".gitignore keeps .venv/ and build/ out of git and they were never committed"
    verification:
      - kind: other
        ref: "git check-ignore -q .venv && git check-ignore -q build; git ls-files -- .venv build is empty; no commit in history touches either path"
        status: pass
    human_judgment: false

# Metrics
duration: 15min
completed: 2026-11-18
status: complete
---

# Phase 01 Plan 01: Toolchain bootstrap, Catch2 harness and layout predicate Summary

**Pinned cmake 4.4.5 and ninja 1.13.2 (PyPI wheels, wheels only, approved by Charlie) bootstrapped into a project-local .venv, a CPM-vendored Catch2 v3.16.1 ctest harness that is green from a fresh clone, and a constexpr JUCE-free `sdeq::isSupportedLayout` for HOST-06 written test-first**

## Performance

- **Duration:** 15 min (this continuation; Task 1 was resolved earlier by the orchestrator and took no executor time)
- **Started:** 2026-11-17T23:41:22Z (UTC, the first command of this run; local date 2026-11-18)
- **Completed:** 2026-11-17T23:56:00Z
- **Tasks:** 3 of 3 (Task 1 checkpoint resolved by the orchestrator, Tasks 2 and 3 executed here)
- **Files created:** 8, modified: 0 (exactly the plan's `files_modified` list)

## Task 1 checkpoint: Charlie's reply (recorded before any install)

Task 1 was a `checkpoint:human-verify` with `gate="blocking-human"` on the PyPI `cmake` and `ninja` packages. The orchestrator relayed Charlie's reply in the continuation prompt, to be quoted verbatim:

> **"approved (PyPI)"**

That is `approved` (use the PyPI wheels), not `first-party`, so `TOOL_SOURCE=pypi` and `EXPECTED_CMAKE=4.4.5`. This reply arrived before Task 2 began and the first `pip install` ran after it, so the plan's prohibition "never install the PyPI packages before Charlie approves" holds. I did not see Charlie's reply directly; it reached me through the orchestrator. Before installing I also checked the public PyPI JSON metadata myself: `cmake` 4.4.5 lists Source `github.com/scikit-build/cmake-python-distributions` and Homepage `cmake.org`; `ninja` 1.13.2 lists Source `github.com/scikit-build/ninja-python-distributions`; neither release is yanked, neither has runtime dependencies, and both ship `py3-none-macosx_*_universal2` wheels that work here.

## Accomplishments

- **Toolchain:** `scripts/bootstrap-toolchain.sh` installs `cmake==4.4.5` and `ninja==1.13.2` into `.venv` and prints `toolchain ok` on any later run. Verified three ways: the real `.venv`, a fresh scratch project (first run installs, second run says ok), and an isolated test of the version-match rule. Nothing came from Homebrew: the build cache holds no `/opt/homebrew` or `/usr/local` path, and the script has zero `brew` mentions outside comments.
- **Build skeleton:** root `CMakeLists.txt` sets macOS 12.0 and arm64 before `project()` (Pitfall 8) and C++20; the built test binary is `arm64` with `minos 12.0`. `include(CTest)` is at top level so subdirectory tests register.
- **Test harness:** Catch2 v3.16.1 via CPM. The fetched commit is `08092139210881f01a34e60c5f2fd6afa0ea4024`, byte-identical to the peeled SHA recorded in research (the T-1-02 audit).
- **Tracer proven end to end:** the plan's `<verify>` chain exits 0 in the repo and in a fresh `git clone` of the committed HEAD (`100% tests passed out of 1`).
- **HOST-06 at unit level:** `sdeq::isSupportedLayout` is proven by a test that was red before it was green. The final suite is `100% tests passed out of 3` (toolchain smoke, layout rules: supported matrix, layout rules: rejected layouts).

### Exact tool versions

| Tool | Version | Source |
|------|---------|--------|
| cmake | 4.4.5 | PyPI wheel `cmake-4.4.5-py3-none-macosx_10_10_universal2.whl` |
| ninja | package 1.13.2; binary reports `1.13.2.git.kitware.jobserver-pipe-1` | PyPI wheel `ninja-1.13.2-py3-none-macosx_10_9_universal2.whl` |
| Python / pip (venv) | 3.13.0 (python.org framework) / 24.2 | system |
| Apple clang / SDK | 15.0.0 (clang-1500.3.9.4) / 14.4 | Command Line Tools |
| Catch2 | v3.16.1 (`08092139210881f01a34e60c5f2fd6afa0ea4024`) | CPM, GitHub |
| CPM.cmake | v0.43.2, sha256 `49a3bef91ceb65bb66d57255e12d1ffd22abc2f6408fa9fe4534c544a2f232aa` | vendored |

## Task Commits

Each task was committed atomically:

1. **Task 1: Charlie confirms the PyPI packages** - no commit (checkpoint, no files)
2. **Task 2: Tracer, bootstrap to green ctest smoke test** - `05fc83a` (feat)
3. **Task 3: Test-drive isSupportedLayout (tdd)**:
   - RED - `c7bec41` (test)
   - GREEN - `3a2d651` (feat)
   - REFACTOR - `b10b704` (refactor)

**Plan metadata:** this SUMMARY and the STATE/ROADMAP update are committed by the `docs(01-01)` commits that follow the task commits (a commit cannot name its own hash).

### Tracer feedback gate (Task 2)

Auto mode was off (`workflow._auto_chain_active` and `workflow.auto_advance` both false), `human_verify_mode` was `end-of-phase`, the tracer `<verify>` is automated-only, and the task carries no `gate="blocking-human"`. By `checkpoints.md` that is row 3: re-run `<verify>`, halt on failure, continue on success with no checkpoint. Both the literal re-run and the fresh-clone run passed, so the log line was `Tracer verified end-to-end - expanding` and Task 3 started.

## TDD Gate Compliance

Task 3 is `tdd="true"` inside a `type: execute` plan, and `workflow.tdd_mode` is off, so the strict `check tdd-red-evidence` classifier was not required. The cycle was followed and evidenced by hand.

- **RED (`c7bec41`).** The test file has two `TEST_CASE`s covering every line of the behavior block, plus `static_assert(sdeq::isSupportedLayout(1, 1, 2))`; the header was a stub returning `false`.
  - *Evidence:* the build fails with exactly one clang error, `static assertion failed due to requirement 'sdeq::isSupportedLayout(1, 1, 2)'`. The plan explicitly accepts a `static_assert` build failure as red.
  - *Semantic assessment:* valid. The failing assertion is the planned one, on the planned predicate, for the intended reason (the stub rejects everything). There were no syntax, include, or fixture errors, and the target was not zero-discovery.
  - *Runtime view (scratch copy without the `static_assert`, not committed):* `layout rules: supported matrix` fails on all 6 assertions, each naming its layout and reporting `false`. `layout rules: rejected layouts` passes against the stub (8 assertions), as a stub that always returns false satisfies it trivially; it guards GREEN against an over-permissive implementation.
  - *Trap recorded:* after the failed build, `ctest -R layout` printed `No tests were found!!!` and **exited 0**; only `--no-tests=error` exited non-zero (8). That is zero-test discovery, so it is not RED evidence. The compile error is.
- **GREEN (`3a2d651`).** Minimal implementation per research Pattern 2, with no includes. The Task 3 `<verify>` exits 0, `ctest -R layout` runs 2 tests and both pass, and the full suite passes (3 of 3).
- **REFACTOR (`b10b704`).** A two-line comment explaining why the sidechain width must not depend on the main width (JUCE's AU wrapper probes main widths with the sidechain held at its current layout). The plan lists this as conditional; I judged it needed because it records the one non-obvious invariant behind the Pitfall 4 anti-pattern. Comment only; the suite re-ran green.
- **Mutation sanity check (scratch, not committed).** Five wrong implementations were compiled against the real test: accepts everything, sidechain coupled to main (the anti-pattern), ignores main-out width, no upper bound on sidechain, accepts main width 0. All five were killed (the coupled one at compile time by the `static_assert` and at runtime by 2 assertions), and the real header passed as the control.

## Files Created/Modified

- `scripts/bootstrap-toolchain.sh` - idempotent pinned install of cmake and ninja into `.venv`, PyPI wheels only
- `cmake/CPM.cmake` - vendored CPM v0.43.2
- `CMakeLists.txt` - root build: arm64, macOS 12.0, C++20, CPM, CTest, tests subdirectory
- `tests/CMakeLists.txt` - Catch2 v3.16.1 via CPM, `sdeq_tests`, `catch_discover_tests(... DISCOVERY_MODE PRE_TEST)`
- `tests/smoke_test.cpp` - `toolchain smoke`
- `tests/layout_rules_test.cpp` - HOST-06 layout matrix and a compile-time check
- `src/plugin/LayoutRules.h` - `constexpr bool sdeq::isSupportedLayout(int mainIn, int mainOut, int sidechain) noexcept`
- `.gitignore` - `.venv/`, `build/`, `.cache/`, `Testing/`, `.DS_Store`, `*.component`

## Decisions Made

- Used the PyPI wheels Charlie approved, pinned exactly, and installed wheels only (`--only-binary=:all:`). The first-party download branch from the plan was not written because Charlie did not choose it.
- The bootstrap compares `ninja --version` by prefix (pinned version, bare or followed by a dotted suffix) because the wheel is Kitware's build.
- `CHECK` instead of `REQUIRE` in the two matrix tests, one explicit line per layout, so a failing implementation reports every wrong cell and the line count satisfies the plan's `grep -c` criterion naturally (15).
- Verified the tracer from a fresh clone as well as in place, because only the clone proves the committed content is self-sufficient.

## Deviations from Plan

### Auto-fixed Issues

**1. [Rule 1 - Bug] ninja's version string carries a Kitware suffix, so the bootstrap's own check failed**
- **Found during:** Task 2, first run of `scripts/bootstrap-toolchain.sh`
- **Issue:** The install succeeded (`Successfully installed cmake-4.4.5 ninja-1.13.2`, `pip show` reports `Version: 1.13.2`), but the script's post-install check failed with `ninja: 1.13.2.git.kitware.jobserver-pipe-1 (want 1.13.2)`, and the idempotent `toolchain ok` path could never have been reached. Root cause: the scikit-build ninja wheel ships Kitware's ninja build, and the project's own PyPI description says so (`ninja 1.13.2.g7659b.kitware.jobserver-pipe-1`). The plan and research assumed a bare `1.13.2`, taken from PyPI metadata rather than from running the binary.
- **Fix:** the check now accepts the pinned version bare or followed by a dotted suffix (`1.13.20`, `1.13.3`, `1.13` and empty are still rejected).
- **Files modified:** `scripts/bootstrap-toolchain.sh`
- **Verification:** isolated test of the rule; the real `.venv` prints `toolchain ok`; a fresh scratch project installs from nothing and then prints `toolchain ok`.
- **Committed in:** `05fc83a` (the bug was found and fixed before the first commit, so the commit holds the corrected script)
- **Acceptance criterion affected:** Task 2 says `.venv/bin/ninja --version` prints `1.13.2`. Literally it prints `1.13.2.git.kitware.jobserver-pipe-1`. The intent (pinned 1.13.2) is met: the output starts with `1.13.2` and `pip show` agrees.

**2. [Rule 2 - Missing Critical] Restricted the pip install to wheels**
- **Found during:** Task 2, writing the install line
- **Issue:** The plan's command was a plain `pip install "cmake==4.4.5" "ninja==1.13.2"`. If no wheel matched the machine, pip would silently fall back to building an sdist, which runs build backend code and pulls in further PyPI packages, none of which were part of what Charlie approved. Threat T-1-SC (high, mitigate) is about exactly this install.
- **Fix:** added `--only-binary=:all:`. I checked the PyPI metadata first: both pins have universal2 wheels that apply here, so it cannot block the planned install.
- **Files modified:** `scripts/bootstrap-toolchain.sh`
- **Verification:** both installs (real `.venv` and the fresh scratch project) used the wheels and succeeded.
- **Committed in:** `05fc83a`

### Other deviations (not Rule 1-3)

**3. Commit trailer.** The plan and the orchestrator say to end commits with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`. This executor is Sonnet 5.5, and its harness attribution instruction is `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`. Neither of Charlie's CLAUDE.md files contains a trailer rule, so I used the Sonnet line on every commit rather than attribute my work to a different model. Nothing is pushed and there is no remote, so if Charlie wants the Opus string the messages can be reworded before any push.

---

**Total deviations:** 2 auto-fixed (1 bug, 1 missing critical), plus 1 attribution discrepancy and 1 omitted-by-design branch (first-party download, not chosen).
**Impact on plan:** Both fixes were needed for the install to be correct and to match what was approved. No scope creep; all 8 files are exactly the plan's list.

## Issues Encountered

- **`ctest -R <name>` exits 0 when nothing matches.** Observed on CMake 4.4.5: `No tests were found!!!`, exit 0. Plan 01-03's Task verify chain ends in `... && .venv/bin/ctest --test-dir build --output-on-failure -R bump_version` with no `--no-tests=error`, so a missing test would pass that chain vacuously (its `fails_when` relies on someone reading the output). Plans 01-02 and 01-03 were not changed, since they are outside this plan.
- **No git identity is configured.** Commits show an auto-derived committer (`C Stautberg <cstautberg@Cs-MacBook-Pro.local>`). I did not touch git config. Worth setting `user.name` and `user.email` and resetting the author on these commits before the repo is made public.
- **pip notice:** pip 24.2 inside the venv reports 26.3 is available. Not upgraded; it was not part of the approval.
- **Optional hardening, not done:** pinning wheel hashes with `--require-hashes` would also defend against index-level tampering. Exact pins plus PyPI's immutable releases are what the plan asked for.

## Authentication Gates

None. (Task 1 was a package-legitimacy checkpoint, not an authentication gate.)

## User Setup Required

None - no external service configuration required.

## Next Phase Readiness

Ready for 01-02. The `.venv` toolchain, vendored CPM, top-level `include(CTest)`, and the `sdeq_tests` target are in place for 01-02 to extend. It still needs to add JUCE through CPM (tag `9.0.5` has no `v` prefix, Pitfall 3) before the plugin target, and `sdeq::isSupportedLayout` is ready for `isBusesLayoutSupported`.

Things 01-02 and 01-03 should know:
- Do not compare `ninja --version` for equality with `1.13.2`. I checked: neither plan does today.
- Use `ctest ... --no-tests=error` wherever a `-R` filter must match something.
- HOST-01 and HOST-06 are declared by sibling plans too, so they stay unchecked in REQUIREMENTS.md until 01-02 and 01-03 finish.

---
*Phase: 01-toolchain-logic-spike*
*Completed: 2026-11-18*

## Self-Check: PASSED

- All 8 key files exist on disk (`scripts/bootstrap-toolchain.sh`, `cmake/CPM.cmake`, `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/smoke_test.cpp`, `tests/layout_rules_test.cpp`, `src/plugin/LayoutRules.h`, `.gitignore`).
- All 4 task commits are ancestors of HEAD: `05fc83a`, `c7bec41`, `3a2d651`, `b10b704`; `check evaluation-scope --plan 01-01 --commits-only` resolves them on this branch.
- Plan-level verification re-run: bootstrap exits 0 (`toolchain ok`); `ctest` prints `100% tests passed out of 3`; `git ls-files -- .venv build` is empty and no commit in history touches either path.
- Stub scan over the plan's files (excluding vendored CPM) found no TODO, FIXME, placeholder or stub text; the RED stub was replaced in GREEN.
