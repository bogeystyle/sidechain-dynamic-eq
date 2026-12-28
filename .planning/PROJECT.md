# Sidechain Dynamic EQ (working title)

## What This Is

An Audio Unit plugin for Logic Pro: a multi-band **dynamic EQ** where each band can be keyed by an external sidechain signal (another track) or by its own input. It's built to fix frequency masking in a mix: duck the vocal range (e.g. 2–4 kHz) on a guitar bus only while the vocal is present, or duck the low end (e.g. 60–120 Hz) on a bass only when the kick hits. It's for Charlie's own mixing first, and secondarily a public GitHub portfolio/resume project.

## Core Value

A band's gain cut is driven by the sidechain track's energy **in that band's frequency range**, and it works reliably when loaded in Logic Pro with Logic's Side Chain menu.

## Requirements

### Validated

- ✓ The detector for each band hears only that band's frequency range (band-filtered detector) — Phase 3 (offline tests; in-Logic check is Phase 4)
- ✓ Automated DSP tests (offline, no DAW) for filters, detector, and gain computer — Phases 2–3 (115 ctest cases)

- ✓ Builds as an AUv2 effect and loads in Logic Pro 11 on Apple Silicon — Phases 1, 4
- ✓ Logic's Side Chain menu routes another track into the plugin — Phases 1, 4
- ✓ Four dynamic EQ bands (bell, low/high shelf), each keyed internally or by the sidechain — Phase 4 (heard on computer speakers; good headphones still to do)
- ✓ Passes `auval`, and pluginval at strictness 5 — Phase 4

### Active

- [ ] Custom UI with an EQ curve display showing bands and live gain reduction
- [ ] Live spectrum analyzer showing main and sidechain signals so masking is visible
- [ ] Portfolio-ready repo: README with screenshots/audio demo, build instructions, CI build

### Out of Scope

- True multiband (crossover-split) compression — dynamic EQ chosen; better fit for masking, no crossover phase issues
- VST3/AAX/Windows/Linux builds — Logic Pro only (AU); revisit if going public
- Commercial distribution, notarized installer, licensing — personal + portfolio use for now
- Multiple independent sidechain sources per plugin instance — Logic gives one sidechain input per instance; per-band choice is internal vs that one external key
- Linear-phase mode, mid/side processing, upward expansion — nice-to-haves, not v1

## Context

- **Machine:** macOS 14.3.1 (Sonoma), Apple Silicon (arm64). Logic Pro 11.0.1 installed (app bundle still named "Logic Pro X.app"). GarageBand also installed (also hosts AUs — handy for a second test host).
- **Toolchain present:** Apple clang 15 (Command Line Tools only), Homebrew, Python 3.13. **No full Xcode, no CMake/Ninja.** Whether JUCE AU builds work with CLT + CMake/Ninja (no Xcode) must be proven in Phase 1; fallback is installing Xcode.
- **No third-party AU components installed** in `~/Library/Audio/Plug-Ins/Components` yet.
- **Logic sidechain facts (from JUCE forum research):** sidechain must be the 2nd input bus; main bus should be mono/stereo; `auval` does not exercise the sidechain, so Logic itself is the only true test; Logic may cache a bad plugin — reset in Plug-In Manager or bump version/manufacturer code. Unconfirmed: whether ad-hoc signed (unsigned) AUs validate in current Logic on Apple Silicon.
- **Claude can build and test everything except clicking around inside Logic.** In-DAW checks (Side Chain menu, sound) are manual steps for Charlie, or done via computer-use with permission.
- Charlie mixes in Logic; use cases are specific (vocal vs guitar bus, kick vs bass).

## Constraints

- **Tech stack:** C++ with JUCE (AU target) — industry standard, AU sidechain bus support built in
- **Host:** Logic Pro 11 on Apple Silicon is the acceptance environment
- **Real-time safety:** no allocation/locks/logging on the audio thread
- **Process:** TDD for DSP code; each phase ends in something testable; one phase at a time
- **Cost:** subagent token use stays well under 1M per workflow

## Key Decisions

| Decision | Rationale | Outcome |
|----------|-----------|---------|
| Dynamic EQ instead of true multiband | Masking use cases want a movable, tight band; no crossover phase shift; less complex | — Pending |
| Audio Unit via JUCE | Logic only loads AU; JUCE handles AU wrapper + sidechain bus | — Pending |
| De-risk Logic loading first (spike before DSP) | Biggest unknown is toolchain/signing/sidechain in Logic, not the DSP | ✓ Good: Phase 1 verdict GO |
| Full spectrum analyzer in v1 UI | Charlie's choice — shows masking visually, strong demo value | — Pending |
| Phases split at natural testing points | Charlie's preference over a fixed phase count | — Pending |
| Detector: band-pass (Q = band Q) into a short mean-square (0.5 cycles of f_det); attack/release smoothing in dB after a fixed 6 dB soft-knee gain computer | Fast, accurate in-band detection; timing is defined as time constants | ✓ Good (Phase 3): 60 Hz key THD −47.8 dB worst; times within 6% of settings. Charlie judges the feel by ear in Phase 4 |
| Max cut clamps the reduction before smoothing (D-20) | Avoids release wind-up | ✓ Accepted: under-reaches max cut by ≤ ~0.12 dB, never over-cuts |
| Per-sample engine loop with no block-rate logic | Bit-identical output at any host block size | ✓ Good (Phase 3): identical at 1–4096 samples and random splits |
| 55 parameters frozen by a golden file; choice lists final | Saved Logic automation depends on IDs and ranges | ✓ Charlie's decision (Phase 4) |
| No-sidechain fallback: use the track's own audio; a silent sidechain gives no reduction | Matches what Logic sends with Side Chain = None | ✓ Final (Phase 4) |
| Simple custom editor in Phase 4 | Charlie couldn't test with 55 plain sliders | ✓ Phase 6 builds on it |

## Evolution

This document evolves at phase transitions and milestone boundaries.

**After each phase transition** (via `/gsd-transition`):
1. Requirements invalidated? → Move to Out of Scope with reason
2. Requirements validated? → Move to Validated with phase reference
3. New requirements emerged? → Add to Active
4. Decisions to log? → Add to Key Decisions
5. "What This Is" still accurate? → Update if drifted

**After each milestone** (via `/gsd:complete-milestone`):
1. Full review of all sections
2. Core Value check — still the right priority?
3. Audit Out of Scope — reasons still valid?
4. Update Context with current state

---
*Last updated: 2026-12-27 after Phase 4*
