# Sidechain Dynamic EQ

An Audio Unit (AUv2) dynamic EQ plugin for Logic Pro. Each band can be keyed by an external sidechain track (via Logic's Side Chain menu) or by its own input, so a band only cuts while the keying signal has energy in that band's frequency range. Phase 1 is a pass-through spike that proves the toolchain, the Logic sidechain routing and the reinstall workflow.

## Requirements

- Apple Silicon Mac, macOS 12 or later
- Xcode Command Line Tools (full Xcode is not needed)
- Logic Pro 11 for the in-host checks

## Build, test, install

```sh
scripts/bootstrap-toolchain.sh                           # cmake + ninja into .venv
scripts/build-install.sh                                 # build, install, ad-hoc sign, verify
.venv/bin/ctest --test-dir build --output-on-failure     # unit and script tests
scripts/reset-au.sh                                      # clear AU cache, reinstall, re-verify (quit Logic first)
```

`scripts/reset-au.sh --light` keeps the AU cache (faster iteration). `--bump-patch` raises the patch in `VERSION` so Logic re-registers the rebuilt plugin: `scripts/reset-au.sh --bump-patch`. Other arguments pass through to CMake.

The Audio Unit identity codes are frozen in [docs/AU-IDS.md](docs/AU-IDS.md). Phase 1 results are in [docs/PHASE1-DECISIONS.md](docs/PHASE1-DECISIONS.md).

## License

SPDX-License-Identifier: AGPL-3.0-only

JUCE is used under the AGPLv3, so this project is AGPLv3 as well. See [LICENSE](LICENSE).
