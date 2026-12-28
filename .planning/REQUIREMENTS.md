# Requirements: Sidechain Dynamic EQ

**Defined:** 2026-11-17
**Core Value:** A band's gain cut is driven by the sidechain track's energy in that band's frequency range, and it works reliably when loaded in Logic Pro with Logic's Side Chain menu.

## v1 Requirements

### Host Integration (HOST)

- [x] **HOST-01**: Plugin builds as an AUv2 effect (`aufx`, arm64) from the command line with frozen manufacturer/subtype codes
- [x] **HOST-02**: Built component is ad-hoc signed, installs to `~/Library/Audio/Plug-Ins/Components`, and passes `auval -v aufx <sub> <manuf>`
- [x] **HOST-03**: Plugin loads in Logic Pro 11.0.1 on a stereo audio track without errors
- [x] **HOST-04**: Logic's Side Chain menu appears in the plugin header and routes a chosen track into the plugin
- [x] **HOST-05**: A one-command script resets Logic's AU cache and reinstalls the plugin
- [x] **HOST-06**: Plugin accepts mono or stereo main bus and a disabled, mono, or stereo sidechain without failing to load
- [x] **HOST-07**: Plugin reports zero latency and zero tail time

### Filters (FILT)

- [x] **FILT-01**: Each band can be a bell, low shelf, or high shelf with frequency (20 Hz–20 kHz), Q/width, and static gain
- [x] **FILT-02**: Filter magnitude response matches the analytic/RBJ reference within a stated tolerance at 44.1, 48, and 96 kHz
- [x] **FILT-03**: Modulating band gain every sample/sub-block produces no clicks, zipper noise, or instability
- [x] **FILT-04**: The plugin has 4 bands, each can be enabled/disabled; a disabled band is bit-transparent

### Dynamics (DYN)

- [x] **DYN-01**: Each band has threshold, ratio, max cut (range), attack, and release controls
- [x] **DYN-02**: Each band's detector hears only a band-pass filtered copy of its key signal
- [x] **DYN-03**: Each band's detector frequency defaults to the band frequency and can optionally be set independently
- [x] **DYN-04**: Each band chooses its key source: internal (own input) or external (sidechain)
- [x] **DYN-05**: An external-keyed band falls back to internal (or no reduction — decided in Phase 3) when no sidechain is connected, never producing garbage or NaN
- [x] **DYN-06**: A tone in the key signal inside a band's detector range causes gain reduction; a tone outside it does not
- [x] **DYN-07**: Attack/release timing measured from a step input matches the set values within tolerance, with no audible pumping/distortion on low-frequency (60 Hz) keys
- [x] **DYN-08**: Output is identical regardless of host block size (1 to 4096 samples) and is correct at 44.1/48/96 kHz

### Plugin Controls & State (CTRL)

- [x] **CTRL-01**: All parameters are automatable in Logic and use stable IDs that never change between versions
- [x] **CTRL-02**: Plugin state saves and restores with a Logic project
- [x] **CTRL-03**: Plugin has global bypass and output gain
- [x] **CTRL-04**: Parameter changes are smoothed and the audio thread does no allocation, locking, or logging

### Monitoring (MON)

- [ ] **MON-01**: User can solo a band's detector signal (detector listen) to hear exactly what triggers it
- [ ] **MON-02**: User can enable delta listen to hear only what the plugin is removing
- [ ] **MON-03**: Each band shows a live sidechain/key level meter relative to its threshold
- [ ] **MON-04**: Each band shows live gain reduction

### UI (UI)

- [ ] **UI-01**: Custom editor shows the combined EQ curve, matching the actual audio response
- [ ] **UI-02**: User can drag band nodes on the curve to set frequency and gain/threshold, and adjust Q
- [ ] **UI-03**: Live gain reduction is drawn on the curve (shaded area / moving node)
- [ ] **UI-04**: Live spectrum analyzer shows the main signal and the sidechain signal overlaid, so masking is visible
- [ ] **UI-05**: Editor indicates whether a sidechain is connected
- [ ] **UI-06**: Editor open in Logic adds no glitches and stays within a reasonable CPU budget (measured)

### Quality & Release (QUAL)

- [x] **QUAL-01**: Offline Catch2 test suite covers DSP (filters, detector, gain computer, engine) and runs via `ctest` without a DAW
- [x] **QUAL-02**: Offline `processBlock` tests cover main + stereo/mono/disabled sidechain layouts
- [x] **QUAL-03**: pluginval (strictness ≥ 5) passes
- [ ] **QUAL-04**: GitHub Actions CI builds, runs tests and pluginval on macOS arm64, and uploads the built component
- [ ] **QUAL-05**: README includes screenshots, before/after audio demo of both use cases, build/install instructions, and quarantine note
- [ ] **QUAL-06**: Plugin also loads and works in GarageBand (second host check)

## v2 Requirements

- **DYN2-01**: Auto / program-dependent release
- **FMT-01**: VST3 build for other DAWs
- **DIST-01**: Notarized installer for sharing

## Out of Scope

| Feature | Reason |
|---------|--------|
| True multiband (crossover) compression | Dynamic EQ chosen; no crossover phase issues |
| Linear-phase / spectral processing | Adds latency — top complaint in the category |
| AI / automatic unmasking | Opaque, needs inter-instance comms; manual workflow wanted |
| Multiple external sidechains | Logic gives one sidechain bus per instance |
| Mid/side, upward expansion, >4 bands | Scope; revisit after v1 |
| AUv3, AAX, Windows/Linux | Logic-only; AUv3 needs Xcode generator |
| Preset browser, A/B, undo UI | Logic provides presets/settings |

## Traceability

| Requirement | Phase | Status |
|-------------|-------|--------|
| HOST-01 | Phase 1 | Complete |
| HOST-02 | Phase 1 | Complete |
| HOST-03 | Phase 1 | Complete |
| HOST-04 | Phase 1 | Complete |
| HOST-05 | Phase 1 | Complete |
| HOST-06 | Phase 1 | Complete |
| FILT-01 | Phase 2 | Complete |
| FILT-02 | Phase 2 | Complete |
| FILT-03 | Phase 2 | Complete |
| FILT-04 | Phase 3 | Complete |
| DYN-01 | Phase 3 | Complete |
| DYN-02 | Phase 3 | Complete |
| DYN-03 | Phase 3 | Complete |
| DYN-04 | Phase 3 | Complete |
| DYN-06 | Phase 3 | Complete |
| DYN-07 | Phase 3 | Complete |
| DYN-08 | Phase 3 | Complete |
| QUAL-01 | Phase 3 | Complete |
| HOST-07 | Phase 4 | Complete |
| DYN-05 | Phase 4 | Complete |
| CTRL-01 | Phase 4 | Complete |
| CTRL-02 | Phase 4 | Complete |
| CTRL-03 | Phase 4 | Complete |
| CTRL-04 | Phase 4 | Complete |
| QUAL-02 | Phase 4 | Complete |
| QUAL-03 | Phase 4 | Complete |
| MON-01 | Phase 5 | Pending |
| MON-02 | Phase 5 | Pending |
| UI-01 | Phase 6 | Pending |
| UI-02 | Phase 6 | Pending |
| UI-03 | Phase 6 | Pending |
| UI-05 | Phase 6 | Pending |
| MON-03 | Phase 6 | Pending |
| MON-04 | Phase 6 | Pending |
| UI-04 | Phase 7 | Pending |
| UI-06 | Phase 7 | Pending |
| QUAL-04 | Phase 8 | Pending |
| QUAL-05 | Phase 8 | Pending |
| QUAL-06 | Phase 8 | Pending |

**Coverage:**
- v1 requirements: 39 total
- Mapped to phases: 39
- Unmapped: 0 ✓

---
*Requirements defined: 2026-11-17*
*Last updated: 2026-11-17 after initial definition*
