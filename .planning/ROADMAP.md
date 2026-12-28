# Roadmap: Sidechain Dynamic EQ

## Overview

This roadmap goes from nothing to a portfolio-ready AU dynamic EQ that ducks a band on one track when another track (the sidechain) is active in that band.

The order follows risk first, then dependencies:
1. Prove Logic will load a sidechain-capable AU built on this machine. This is the biggest unknown.
2. Build the DSP as a JUCE-free library, driven by offline tests: filters first, then the dynamics engine.
3. Wire it into the plugin for the first real in-Logic test of the core idea.
4. Add monitoring, the custom UI and the spectrum analyzer.
5. Harden, add CI and package for GitHub.

Every phase ends at a natural testing point:
- **Automated tests** (ctest, auval, pluginval) run everywhere they can.
- **In-Logic checks** are short manual checklists for Charlie, or computer-use with permission.

## Phases

**Phase Numbering:**
- Integer phases (1, 2, 3): Planned milestone work
- Decimal phases (2.1, 2.2): Urgent insertions (marked with INSERTED)

- [x] **Phase 1: Toolchain & Logic Spike** - Pass-through AU with a sidechain bus, built without Xcode, signed, passing auval, and routing a track in Logic's Side Chain menu (go/no-go) (completed 2026-11-19)
- [x] **Phase 2: Filter Core** - JUCE-free bell/shelf filters, proven correct and click-free under modulation by offline tests (completed 2026-11-23)
- [x] **Phase 3: Dynamics Engine** - Band-filtered detector, gain computer, ballistics and 4-band engine with internal/external keying, all tested offline (completed 2026-11-24)
- [x] **Phase 4: Plugin Integration & First Logic Test** - Engine running in the AU with parameters, state, fallbacks; audible sidechain ducking in Logic (core value gate) (completed 2026-12-27)
- [ ] **Phase 5: Monitoring & Audio-to-UI Bus** - Detector listen, delta listen, and the lock-free data path the UI will read
- [ ] **Phase 6: Custom UI — Curve & Meters** - Draggable EQ curve with live gain reduction, key-level meters, sidechain indicator
- [ ] **Phase 7: Spectrum Analyzer** - Main + sidechain spectrum overlay showing masking, within a measured CPU budget
- [ ] **Phase 8: Hardening & Portfolio Release** - CI, GarageBand check, README with screenshots and audio demos

## Phase Details

### Phase 1: Toolchain & Logic Spike

**Goal**: Prove, with a pass-through AU, that this machine can build a plugin that Logic Pro 11 loads with a working Side Chain menu. Settle the toolchain (CLT + CMake/Ninja, or the Xcode fallback) and lay the repo skeleton every later phase builds on.
**Depends on**: Nothing (first phase)
**Requirements**: HOST-01, HOST-02, HOST-03, HOST-04, HOST-05, HOST-06
**Success Criteria** (what must be TRUE):
  1. One command builds an arm64 AUv2 `.component`, signs it ad-hoc and installs it. Either no Xcode was needed, or the Xcode fallback decision is recorded.
  2. `auval -v aufx <sub> <manuf>` reports PASS, and the AU codes are frozen and documented.
  3. In Logic 11.0.1 the plugin loads on a stereo track and on a mono track, the Side Chain menu lists other tracks, and a sidechain-monitor probe makes the chosen track's audio audible. This is a manual check by Charlie.
  4. `scripts/reset-au.sh` clears the AU cache and reinstalls, and a rebuilt plugin shows up in Logic without manual cache surgery.
  5. The repo skeleton exists: CMake + CPM + JUCE 9.0.5 pinned, Catch2 smoke test green under `ctest`, AGPLv3 license, `.gitignore`.

**Plans**: 3/3 plans complete

Plans:
**Wave 1**
- [x] 01-01-PLAN.md — Toolchain bootstrap (.venv cmake/ninja behind a PyPI check), CMake + CPM + Catch2 smoke test, TDD of the layout predicate

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 01-02-PLAN.md — AU identity decision, pass-through AU with sidechain bus and Monitor probe, build-install + verify-au scripts, auval PASS, CLT verdict

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 01-03-PLAN.md — reset-au.sh, LICENSE/README, Charlie's Logic checklist, PHASE1-DECISIONS.md and go/no-go

**Research flag**: Heavy. Open questions:
- Does the CLT-only AU build work, and is ad-hoc signing enough on Sonoma with Logic 11?
- Should the sidechain bus be enabled by default (`true` vs `false`)? Try both.
- Which AU codes to freeze?

**Go/no-go**: If the CLT build fails within the time-box, install Xcode and continue. If Logic won't show the Side Chain menu, stop and re-plan before any DSP work.

### Phase 2: Filter Core

**Goal**: A JUCE-free `dsp/` static library with Cytomic TPT state-variable filters (bell, low shelf, high shelf, band-pass) and an analytic `EqResponse`. Proven correct and click-free by offline tests.
**Depends on**: Phase 1 (repo skeleton and test harness). It does not depend on Logic.
**Requirements**: FILT-01, FILT-02, FILT-03
**Success Criteria** (what must be TRUE):
  1. Each filter type's measured magnitude response matches the RBJ/analytic reference within tolerance at 44.1, 48 and 96 kHz, across 20 Hz–20 kHz and a range of Q and gain values.
  2. Sweeping gain per sample or per sub-block gives no clicks and no instability. A test checks there are no NaN/Inf values and no discontinuities above a threshold.
  3. `EqResponse` (the curve the UI will draw) matches the filter's measured response.
  4. Denormal and silence tests pass, and `ctest` runs the whole filter suite in seconds with no DAW.

**Plans**: 4/4 plans complete

Plans:
**Wave 1**
- [x] 02-01-PLAN.md — sdeq_dsp lib, four TPT SVF types, cookbook oracle, FILT-01 design, Bell response tracer (wave 1)

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 02-02-PLAN.md — EqResponse vs oracle and measured filter, denormal/silence/block-invariance robustness (wave 2)
- [x] 02-04-PLAN.md — FILT-02 response grid at 44.1/48/96 kHz, permanent negative control, 15 s runtime gate (wave 2)

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 02-03-PLAN.md — FILT-03 gain modulation: J metric, sub-block bound, hard-step, torture, phase gate (wave 3)

**Cross-cutting constraints:**
- Every threshold test logs a CALIBRATION line; tolerance changes are backed by measured numbers in the SUMMARY (D-05)

**Research flag**: Standard pattern. Verify the SVF coefficients against the Cytomic paper.

### Phase 3: Dynamics Engine

**Goal**: Complete the offline engine:
- Band-filtered level detector, gain computer and attack/release ballistics.
- The `Band` and the 4-band `DynamicEqEngine`, with per-band internal/external key routing and optional independent detector frequency.

**Depends on**: Phase 2
**Requirements**: FILT-04, DYN-01, DYN-02, DYN-03, DYN-04, DYN-06, DYN-07, DYN-08, QUAL-01
**Success Criteria** (what must be TRUE):
  1. In an offline test, a key tone inside a band's detector range produces the expected gain reduction (threshold, ratio and max cut honored). A tone outside it produces none, for both internal and external keying.
  2. Step-response tests show attack and release times match their settings within tolerance. A 60 Hz key shows no pumping or distortion beyond a THD limit.
  3. Output is identical across block sizes (1, 7, 64, 513, 4096) and correct at 44.1, 48 and 96 kHz.
  4. A disabled band is bit-transparent, and an engine with all bands at rest nulls against the input.
  5. Setting the detector frequency independently moves where the band listens without moving where it cuts.

**Plans**: 5/5 plans complete

Plans:
**Wave 1**
- [x] 03-01-PLAN.md — Tracer (key -> detector -> gain computer -> ballistics -> band gain), gain computer G1, ballistics B1-B3

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 03-02-PLAN.md — Detector calibration and band-pass response (DYN-02), static curve, DYN-06 oracle sweep at 3 rates

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 03-03-PLAN.md — Step-response timing, 60 Hz THD with teeth (DYN-07), independent detector frequency (DYN-03)

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 03-04-PLAN.md — DynamicEqEngine: series bands, pre-EQ key, disabled-band transparency, at-rest null, key routing and no-key policy (FILT-04, DYN-04)

**Wave 5** *(blocked on Wave 4 completion)*
- [x] 03-05-PLAN.md — Block-size and sample-rate invariance (DYN-08), robustness, QUAL-01 phase gate, Phase 4 hand-off

**Cross-cutting constraints:**
- Every threshold test logs a CALIBRATION line; a failing threshold with a correct implementation stops the plan and is reported (D-05, D-17)

**Research flag**: Standard pattern.

### Phase 4: Plugin Integration & First Logic Test

**Goal**: Run the engine inside the AU with a parameter layout, smoothing, state, bypass and output gain. Handle robust sidechain fallbacks. Ships with a simple custom editor (Charlie's request; the interactive UI stays Phase 6). This phase is the first end-to-end test of the core value in Logic.
**Depends on**: Phase 1, Phase 3
**Requirements**: HOST-07, DYN-05, CTRL-01, CTRL-02, CTRL-03, CTRL-04, QUAL-02, QUAL-03
**Success Criteria** (what must be TRUE):
  1. Offline `processBlock` tests pass for these layouts: stereo + stereo sidechain, stereo + disabled sidechain, mono + mono sidechain, and mono + disabled sidechain. An external band with no sidechain never outputs NaN or garbage.
  2. pluginval (strictness ≥ 5) and `auval` pass. The plugin reports 0 latency and 0 tail.
  3. **In Logic:**
     - A guitar bus ducks around 2–4 kHz only while the vocal plays.
     - A bass ducks around 60–120 Hz on each kick.
     - Both are audible and automatable.
  4. Saving and reopening the Logic project restores every setting. A golden test fails if any parameter ID ever changes.
  5. What Logic sends when no sidechain source is selected is recorded, and the fallback behavior is decided and tested.

**Plans**: 7/7 plans complete

Plans:
**Wave 1**
- [x] 04-01-PLAN.md — Tracer: 55-param layout drives the engine in processBlock; sdeq_plugin_tests + makeOracleEngine helper; IN-02 link; auval

**Wave 2** *(blocked on Wave 1 completion)*
- [x] 04-02-PLAN.md — ParamMap unit tests, IN-01/IN-04 engine tidy, HOST-07 latency/tail + all-bands-off transparency

**Wave 3** *(blocked on Wave 2 completion)*
- [x] 04-03-PLAN.md — Charlie's freeze decision, golden param file (CTRL-01), state save/restore (CTRL-02)

**Wave 4** *(blocked on Wave 3 completion)*
- [x] 04-04-PLAN.md — Control-rate smoothing, bypass crossfade + output gain, no-alloc proof (CTRL-03/04)

**Wave 5** *(blocked on Wave 4 completion)*
- [x] 04-05-PLAN.md — Band enable fade + first-block rule F4, IN-03 key-presence, layout matrix + no-key fallback (DYN-05, QUAL-02)

**Wave 6** *(blocked on Wave 5 completion)*
- [x] 04-06-PLAN.md — Key probe diagnostics, Logic protocol and decisions docs

**Wave 7** *(blocked on Wave 6 completion)*
- [x] 04-07-PLAN.md — pluginval (approval gate) + full gate (QUAL-03), Charlie's Logic run

**Research flag**: Light. Logic's no-source sidechain behavior and its bypass semantics.

### Phase 5: Monitoring & Audio-to-UI Bus

**Goal**: Add the listening tools:
- Detector listen: solo what a band's detector hears.
- Delta listen: hear only what's being removed.

Also build the lock-free audio-to-UI transport (sample FIFOs plus gain-reduction and key-level atomics) that the custom UI will read.
**Depends on**: Phase 4
**Requirements**: MON-01, MON-02
**Success Criteria** (what must be TRUE):
  1. With detector listen on for a band, the output is that band's filtered key signal. This is verified offline and by ear in Logic.
  2. With delta listen on, the output nulls against (input − processed). This is verified offline and by ear in Logic.
  3. Unit tests of the FIFO and atomics cover wrap-around, overflow (drop, never block) and concurrent producer/consumer. The audio thread still does no allocation or locking.

**Plans**: TBD
**Research flag**: Light. Current JUCE `AbstractFifo` API.

### Phase 6: Custom UI — Curve & Meters

**Goal**: Replace the generic editor with a custom one:
- The combined EQ curve, with draggable band nodes.
- Live gain reduction drawn on the curve.
- Per-band gain-reduction and key-level meters.
- A sidechain-connected indicator.

**Depends on**: Phase 5
**Requirements**: UI-01, UI-02, UI-03, UI-05, MON-03, MON-04
**Success Criteria** (what must be TRUE):
  1. The drawn curve matches `EqResponse`, with a test comparing sampled points.
  2. Dragging a node changes frequency and gain or threshold, a modifier or scroll changes Q, and the change shows up as Logic automation.
  3. During playback in Logic, gain reduction animates on the curve, and each band's key-level meter moves relative to its threshold.
  4. The editor clearly shows when no sidechain is connected.

**Plans**: TBD
**Research flag**: Light. Ask whether to run `/gsd:ui-phase` for a UI design contract first.

### Phase 7: Spectrum Analyzer

**Goal**: A live spectrum of the main and sidechain signals overlaid behind the curve, so masking is visible. The FFT runs on the UI thread from the FIFO.
**Depends on**: Phase 6
**Requirements**: UI-04, UI-06
**Success Criteria** (what must be TRUE):
  1. A known test tone appears at the correct frequency and level in an offline `SpectrumAnalyzer` test, with no `juce::Graphics` dependency.
  2. In Logic, the main and sidechain spectra are both visible, and the overlap region is readable for the vocal/guitar and kick/bass cases.
  3. With the editor open during playback, there are no dropouts. Plugin CPU with the editor open is measured and recorded within an agreed budget.

**Plans**: TBD
**Research flag**: Light. JUCE `dsp::FFT`, `VBlankAttachment` vs `Timer`, and path caching.

### Phase 8: Hardening & Portfolio Release

**Goal**: Make the project public-ready:
- CI on GitHub Actions.
- A second-host check in GarageBand.
- Edge-case hardening.
- A README with screenshots and before/after audio demos for both use cases.

**Depends on**: Phase 7
**Requirements**: QUAL-04, QUAL-05, QUAL-06
**Success Criteria** (what must be TRUE):
  1. A push to GitHub runs CI on macOS arm64 (build, ctest, ad-hoc sign, pluginval, and auval as best-effort) and uploads the component, and it passes.
  2. The plugin loads and ducks correctly in GarageBand.
  3. The README lets a stranger build, install (including the quarantine note) and hear what the plugin does from embedded demo audio and screenshots.
  4. Edge cases pass: 0-sample blocks, a sample-rate change mid-session and extreme automation.

**Plans**: TBD
**Research flag**: Standard pattern. Re-read the JUCE 9 license terms before making the repo public.

## Progress

**Execution Order:** 1 → 2 → 3 → 4 → 5 → 6 → 7 → 8. Phase 2 depends only on Phase 1's skeleton, not on Logic results.

| Phase | Plans Complete | Status | Completed |
|-------|----------------|--------|-----------|
| 1. Toolchain & Logic Spike | 3/3 | Complete    | 2026-11-19 |
| 2. Filter Core | 4/4 | Complete    | 2026-11-23 |
| 3. Dynamics Engine | 5/5 | Complete    | 2026-11-24 |
| 4. Plugin Integration & First Logic Test | 7/7 | Complete    | 2026-12-27 |
| 5. Monitoring & Audio-to-UI Bus | 0/TBD | Not started | - |
| 6. Custom UI — Curve & Meters | 0/TBD | Not started | - |
| 7. Spectrum Analyzer | 0/TBD | Not started | - |
| 8. Hardening & Portfolio Release | 0/TBD | Not started | - |
