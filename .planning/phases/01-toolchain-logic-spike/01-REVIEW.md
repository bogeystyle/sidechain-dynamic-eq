---
phase: 01-toolchain-logic-spike
reviewed: 2026-11-19T00:00:00Z
depth: standard
files_reviewed: 16
files_reviewed_list:
  - CMakeLists.txt
  - tests/CMakeLists.txt
  - scripts/bootstrap-toolchain.sh
  - scripts/build-install.sh
  - scripts/bump-version.sh
  - scripts/reset-au.sh
  - scripts/verify-au.sh
  - src/plugin/LayoutRules.h
  - src/plugin/MonitorMix.h
  - src/plugin/PluginProcessor.h
  - src/plugin/PluginProcessor.cpp
  - tests/layout_rules_test.cpp
  - tests/monitor_mix_test.cpp
  - tests/scripts/bump_version_test.sh
  - tests/smoke_test.cpp
  - .gitignore
findings:
  critical: 0
  warning: 7
  info: 5
  total: 12
status: issues_found
---

# Phase 1 Code Review

> The gsd-code-reviewer subagent returned this review inline because its runtime blocks report-file writes. The orchestrator persisted it. All findings come from reading the code; nothing was executed. The vendored `cmake/CPM.cmake` was out of scope.

## Summary

The real-time path is sound:
- `processBlock` does no allocation, locking or logging. `os_log` is called only in `prepareToPlay`.
- `applyMonitor` is `noexcept`. It indexes safely for mono, stereo, null and zero-channel sidechains, and averages a stereo sidechain into a mono main.

The destructive `rm -rf` and `find` targets in the scripts are guarded:
- `?*.component` plus `basename` protects the bundle removal.
- The cache wipe is anchored to `$HOME` and runs `find -mindepth 1 -maxdepth 1`.

Most findings are about script robustness, plus one untested gate and supply-chain pinning.

## Warnings

### WR-01: `verify-au.sh` exits silently on a VERSION without a trailing newline
**File:** `scripts/verify-au.sh:38`

`IFS=. read -r MAJ MIN PAT _ < VERSION` returns 1 at EOF without a newline, and `set -e` then kills the script with no FAIL line. A leading-zero component (`0.1.08`) is read as octal. A malformed `1.0` silently sets PAT to 0.

**Fix:** strip whitespace, validate against `^([0-9]+)\.([0-9]+)\.([0-9]+)$`, and use `10#` arithmetic.

### WR-02: The one-command build never runs the tests it builds
**File:** `scripts/build-install.sh:28`

It builds `sdeq_tests` but never runs `ctest`, so a failing test can still be installed and pass `verify-au.sh`.

**Fix:** run `ctest --test-dir build --output-on-failure --no-tests=error` before installing.

### WR-03: `reset-au.sh` only parses its mode flag in first position
**File:** `scripts/reset-au.sh:14-17`

In `reset-au.sh -DFOO=1 --light`, `--light` is forwarded to CMake.

**Fix:** loop over all arguments, consume `--full` and `--light` wherever they appear, and forward the rest.

### WR-04: `reset-au.sh` is destructive before the build is known to work
**File:** `scripts/reset-au.sh:35-41`

It removes the installed bundle and wipes the AU cache, then builds. A failed configure or compile leaves no plugin and a slow rescan.

**Fix:** build first, then remove the bundle, clear the cache, restart the registrar and install.

### WR-05: `bump-version.sh` changes VERSION's mode and leaks a temp file on failure
**File:** `scripts/bump-version.sh:35-37`

`mktemp` creates a 0600 file, and `mv` turns a 0644 VERSION into 0600. A symlinked VERSION becomes a regular file. There is no cleanup trap. There is also no check that `MIN < 256`, even though the AU version packs `MIN << 8`.

**Fix:** copy the original file's mode, add `trap 'rm -f "$TMPF"' EXIT`, and fail when `MIN >= 256`.

### WR-06: `--bump-patch` changes VERSION before the build is attempted
**File:** `scripts/build-install.sh:16-21`

A failed configure or build burns a patch number. Repeated failures eat into the 255 ceiling.

**Fix:** set a `BUMP=1` flag and bump only after a successful build, or document the burn.

### WR-07: The Monitor parameter state is not saved with the project
**File:** `src/plugin/PluginProcessor.h:31-32`

`getStateInformation` and `setStateInformation` are empty, so Monitor resets to Main whenever the project reloads. That is acceptable for the spike. State save and restore is CTRL-02, planned for Phase 4.

**Fix:** use APVTS state in Phase 4.

## Info

### IN-01: Supply-chain pinning uses mutable tags and versions
**Files:** `scripts/bootstrap-toolchain.sh:53`, `CMakeLists.txt:20`, `tests/CMakeLists.txt:1`

pip pins versions but not hashes, and ambient `PIP_INDEX_URL` can redirect it. JUCE and Catch2 are pinned by tag, not commit SHA.

**Fix:** use `--isolated` with a hashed requirements file, and pin to SHAs.

### IN-02: The `TOOL_SOURCE` indirection does nothing
**File:** `scripts/bootstrap-toolchain.sh:12-20`

The `case` has a single branch.

**Fix:** inline it or add a comment.

### IN-03: The registration count can pass too early
**File:** `scripts/verify-au.sh:55-60`

The loop breaks at the first count ≥1, so a late duplicate registration is missed. `|| true` also hides `auval -l` failures.

**Fix:** recount after a short delay and require exactly 1.

### IN-04: `prepareToPlay` logs in Release builds
**File:** `src/plugin/PluginProcessor.cpp:24`

The call is fine off the audio thread, but it is unconditional.

**Fix:** guard it with a compile definition, or remove it after Phase 1.

### IN-05: The layout predicate checks channel counts only
**Files:** `src/plugin/LayoutRules.h:7-10`, `src/plugin/PluginProcessor.cpp:31-33`

A discrete-2 channel set is accepted as stereo. That is harmless for pass-through, but it should be compared against `mono()` and `stereo()` before the DSP depends on channel order.
