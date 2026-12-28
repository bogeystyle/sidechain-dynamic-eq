# Sidechain Dynamic EQ

[![CI](https://github.com/bogeystyle/sidechain-dynamic-eq/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/bogeystyle/sidechain-dynamic-eq/actions/workflows/ci.yml)

A dynamic EQ for Logic Pro that fixes frequency masking. Each of its four bands can listen to **another track** through Logic's Side Chain menu, and cuts only while that track has energy in the band's own frequency range. Duck 2-4 kHz on a guitar bus while the vocal sings, or 60-120 Hz on a bass each time the kick hits, and leave everything else alone.

![The plugin's editor: a combined EQ curve on a logarithmic frequency axis, above four band strips](docs/images/editor.png)

Audio Unit (AUv2), C++20 and JUCE 9, Apple Silicon.

## How it works

```
 sidechain track ──► band-pass detector ──► gain computer ──► attack / release
 (or own input)      (per band)             (6 dB soft knee)        │
                                                                    ▼
 main input ─────────────────────────────► band 1 ► band 2 ► band 3 ► band 4 ──► output
```

- **Filters:** topology-preserving state-variable filters (bell, low and high shelf), so moving a control doesn't click.
- **Same sound at any buffer size:** parameters update on a fixed 16-sample grid, and output is bit-identical at block sizes from 1 to 4096.
- **Real-time safe:** a test counts heap allocations on the audio path and requires zero.
- **Automation-safe:** the 55 parameters are locked by a golden-file test, so an update can't quietly change a saved project.

## Status

In development. The engine, the plugin and a first editor work in Logic Pro 11.

| Phase | | |
|---|---|---|
| 1 | Toolchain and Logic spike | done |
| 2 | Filter core | done |
| 3 | Dynamics engine | done |
| 4 | Plugin integration and first Logic test | done |
| 5 | Monitoring and audio-to-UI data path | next |
| 6 | Interactive curve with live gain reduction | |
| 7 | Spectrum analyzer | |
| 8 | Hardening and release | |

The current editor shows the static EQ curve. Live gain reduction arrives in Phase 6.

## Testing

224 automated tests run offline without a DAW. Every pull request builds on a clean Apple Silicon Mac and must pass them, Apple's `auval`, and [pluginval](https://github.com/Tracktion/pluginval) at strictness 5. Results from Logic itself are in [docs/PHASE4-DECISIONS.md](docs/PHASE4-DECISIONS.md).

## Requirements

- Apple Silicon Mac, macOS 12 or later
- Xcode Command Line Tools (full Xcode is not needed)
- Logic Pro 11 for the in-host checks

## Build, test, install

```sh
scripts/bootstrap-toolchain.sh                           # cmake + ninja into .venv
scripts/build-install.sh                                 # build, install, ad-hoc sign, verify
.venv/bin/ctest --test-dir build --output-on-failure     # unit and script tests
scripts/fetch-pluginval.sh                               # once: download the pinned pluginval
scripts/validate-pluginval.sh                            # pluginval at strictness 5
scripts/reset-au.sh                                      # clear AU cache, reinstall, re-verify (quit Logic first)
```

`scripts/reset-au.sh --light` keeps the AU cache (faster iteration). `--bump-patch` raises the patch in `VERSION` so Logic re-registers the rebuilt plugin: `scripts/reset-au.sh --bump-patch`. Other arguments pass through to CMake.

The Audio Unit identity codes are frozen in [docs/AU-IDS.md](docs/AU-IDS.md). Phase 1 results are in [docs/PHASE1-DECISIONS.md](docs/PHASE1-DECISIONS.md).

## License

SPDX-License-Identifier: AGPL-3.0-only

JUCE is used under the AGPLv3, so this project is AGPLv3 as well. See [LICENSE](LICENSE).
