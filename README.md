# Sidechain Dynamic EQ

[![CI](https://github.com/bogeystyle/sidechain-dynamic-eq/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/bogeystyle/sidechain-dynamic-eq/actions/workflows/ci.yml)

A dynamic EQ for Logic Pro that fixes frequency masking. Each of its four bands can listen to **another track** through Logic's Side Chain menu, and cuts only while that track has energy in the band's own frequency range. Duck 2-4 kHz on a guitar bus while the vocal sings, or 60-120 Hz on a bass each time the kick hits, and leave everything else alone.

![The plugin's editor: an EQ curve dipping below its dashed setting while two bands duck, four band cards with live meters, and one row of knobs for the selected band](docs/images/editor.png)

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
- **Listen:** press a band's Listen button to hear exactly what its detector reacts to. It is never saved, so a reopened project always plays the full track.
- **Delta:** hear only what the EQ is changing. A test proves it equals the input minus the output, bit for bit.
- **Live curve:** the curve moves with the ducking, and a dashed line shows the setting it returns to. A test checks it against the gain measured from the plugin's output.
- **Set bands on the graph:** drag a band's numbered point for frequency and gain, scroll on it for Q, double-click it for on/off. Drag the white mark on a Key bar to set the threshold against the live level. The host records each drag as one automation move.
- **Live meters:** each band shows the level it hears against its threshold, and how much it is cutting.
- **Sidechain status:** the window says whether a sidechain is really connected, and warns when a band is waiting for one.
- **Real-time safe:** a test counts heap allocations on the audio path and requires zero.
- **Automation-safe:** the 55 parameters are locked by a golden-file test, so an update can't quietly change a saved project.

Why it works this way, and what was measured: [docs/DESIGN.md](docs/DESIGN.md).

## Status

In development. The engine, the plugin and an editor work in Logic Pro 11. Next: a spectrum analyzer for both signals, so masking is visible.

**Known limits**

- Shelves overshoot at high Q: a -12 dB low shelf at Q 6 also boosts by about 13 dB near its corner.
- Clicks on Logic's own bypass button were heard in one early build and not since. The cause wasn't found.

## Testing

317 automated tests run offline without a DAW. Every pull request builds on a clean Apple Silicon Mac and must pass them, Apple's `auval`, and [pluginval](https://github.com/Tracktion/pluginval) at strictness 5. Logic itself can't be automated, so it has a short [manual checklist](docs/LOGIC-TESTING.md).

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

The Audio Unit identity codes are frozen in [docs/AU-IDS.md](docs/AU-IDS.md).

## License

SPDX-License-Identifier: AGPL-3.0-only

JUCE is used under the AGPLv3, so this project is AGPLv3 as well. See [LICENSE](LICENSE).
