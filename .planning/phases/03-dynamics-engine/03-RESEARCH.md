# Phase 3: Dynamics Engine - Research

**Researched:** 2026-11-23
**Domain:** Offline C++20 DSP on the Phase 2 Cytomic SVF: band-pass key detector, gain computer, attack/release ballistics, `Band`, 4-band `DynamicEqEngine`
**Confidence:** HIGH for topology, constants and test limits (measured with a scratch prototype linked against the real `Svf.cpp`; numbers below are prototype results the plan must re-measure under D-05). MEDIUM for UX parameter ranges and the shelf-band detector shape.

<user_constraints>
## User Constraints (from CONTEXT.md)

No `03-CONTEXT.md` exists (phase dir was empty at research time). The constraints below come from the orchestrator brief and are treated as locked.

### Locked Decisions
- sdeq_dsp is a JUCE-free static library in `src/dsp` (Cytomic TPT SVF: `SvfCoeffs`, caller-owned `SvfState`, `tick`/`process`, `SvfDesign` with a `setGainDb` hot path that reuses the cached tan).
- D-01 clamps: fc [5 Hz, 0.49*fs], Q [0.1, 18], gain +-48 dB, a non-finite value keeps the previous value. D-03: state below 1e-30 snaps to 0. D-04: per-sample gain update (K=1) is the reference. D-05: never loosen a test threshold without recording the measured numbers.
- Shelves update gain every sample (K=1) in this phase (sub-block hold measured 2.3-2.4x delta_K error for Q=8 shelves).
- Scope fence: Phase 4 owns JUCE parameter layout/IDs, host smoothing, state save/restore, bypass, output gain, processBlock bus layouts and the final DYN-05 decision. Phase 3 only needs a safe, defined behavior when the external key pointer is null.
- Project rules: TDD for DSP (RED, GREEN, REFACTOR); no allocation, locks or logging on the audio thread; `ctest --no-tests=error`.

### Claude's Discretion
Everything else: detector topology, knee, constants, API shape, test design, ranges to recommend, whether IN-02 lands here.

### Deferred Ideas (OUT OF SCOPE)
Parameter IDs/layout, host smoothing, state, bypass, output gain, bus layouts, DYN-05 final choice, meters/UI/analyzer, detector listen and delta listen (Phase 5), MIDI/oversampling, per-channel unlinked detection, auto/program-dependent release (DYN2-01).
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|------------------|
| FILT-04 | 4 bands, each enable/disable; disabled band bit-transparent | Disabled band is skipped entirely in a double-precision per-sample chain (Pattern 4); test E1 |
| DYN-01 | threshold, ratio, max cut, attack, release per band | `BandParams` POD, soft-knee gain computer (Pattern 2), ranges table; tests G1, S1 |
| DYN-02 | detector hears only a band-pass copy of its key | `SvfDesign` `FilterType::BandPass` at detector fc, Q = band Q (Pattern 1); tests D1, D2 |
| DYN-03 | detector freq defaults to band freq, optional independent | `detectorFollowsBand` + `detectorFreqHz`; test S5 |
| DYN-04 | key source internal or external per band | Pre-EQ internal key vs sidechain pointer, channel rules, null-key policy; test E3 |
| DYN-06 | tone in detector range reduces gain, outside does not | Oracle sweep S2 (cookbook band-pass + Giannoulis curve) |
| DYN-07 | step-response timing matches settings; no 60 Hz pumping | dB-domain smooth-branching ballistics, tau definition, LF floors; tests S3, S4 |
| DYN-08 | identical across block sizes 1..4096; correct at 44.1/48/96 | Pure per-sample state machine, no block-rate logic; tests E4, E5 |
| QUAL-01 | offline Catch2 suite for filters, detector, gain computer, engine via `ctest` | New test groups prefixed `dyn`; Validation Architecture |
</phase_requirements>

## Project Constraints (from CLAUDE.md)
- TDD for all DSP (RED then GREEN then REFACTOR); verify each step before the next; one issue at a time.
- No allocation, locks or logging on the audio thread: engine holds fixed-size `std::array`s only; gate `grep -rnE 'malloc|operator new|mutex|throw |std::vector|std::string|printf|cout' src/dsp` must stay empty (the Phase 2 gate was the first four terms, `[CITED: 02-03-SUMMARY.md]`).
- `sdeq_dsp` compiles with `target_compile_options(sdeq_dsp PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)` `[VERIFIED: CMakeLists.txt:66]`, so every float/double/int mix needs an explicit `static_cast`.
- GSD workflow: edits go through plans; subagent spend stays well under 1M tokens per workflow.

## Summary

Build the engine as one per-sample state machine: key (float) -> per-channel band-pass `SvfDesign` (detector) -> power-average across channels -> one-pole mean-square -> sine-peak-referenced dB -> soft-knee gain computer -> attack/release one-pole **on the gain reduction in dB** -> `audio.setGainDb(static - reduction)` -> `tick` per channel. Everything advances sample by sample, so block-size independence holds by construction, and the four bands run in series in double precision with the internal key taken from the **pre-EQ input**.

A scratch prototype (not project code) validated the chosen constants against the real SVF. With mean-square integration tau = max(0.5/f_det, 0.2 ms) and attack/release floors of one detector cycle (1/f_det), a 60 Hz tone cutting a 60 Hz bell shows THD (harmonics 2-5) of -56 dB at 10/100 ms and -47 dB at the most aggressive settings; with the floors off it is -10.4 dB, so the THD test has teeth. Measured 63.2% attack time lands 5-6% late at a 4 kHz detector (a fixed detector delay of about 0.6 ms) and release 0.3% late; both are independent of sample rate (44.1/48/96 kHz agree within 0.02 ms).

**Primary recommendation:** ballistics on dB gain reduction (not power-domain smoothing, which by analysis makes measured attack about 0.45x and release about 1.75x the setting), mean-square detector with frequency-scaled integration and floors, fixed 6 dB soft knee, tests built on an independent oracle (cookbook band-pass magnitude + Giannoulis curve), and defer the plugin link (IN-02) to Phase 4.

## Architectural Responsibility Map

| Capability | Primary Tier | Secondary Tier | Rationale |
|------------|-------------|----------------|-----------|
| Key band-pass, level, stereo link | `sdeq_dsp` LevelDetector | none | Pure math, offline-testable |
| Gain computer, ballistics | `sdeq_dsp` | none | Pure functions of dB values |
| Band gain = static - reduction | `sdeq_dsp` Band via `SvfDesign::setGainDb` | none | Phase 2 hot path |
| Internal/external key routing, channel mapping | `sdeq_dsp` DynamicEqEngine | Plugin glue only supplies pointers | Same shape as `applyMonitor` so Phase 4 wiring is mechanical |
| DYN-05 final policy, parameter IDs, smoothing, state | Plugin (Phase 4) | engine implements both policies | Scope fence |
| GR/level readout for meters, detector signal for listen | engine accessors | Phase 5/6 consume | Keep BP output and level reachable now to avoid a refactor |

## Standard Stack

| Library | Version | Purpose | Why |
|---------|---------|---------|-----|
| C++20, `sdeq_dsp` (Svf.h/.cpp, EqResponse.h) | in repo | all DSP | Phase 2 deliverable, JUCE-free |
| Catch2 | 3.16.1 `[VERIFIED: tests/CMakeLists.txt:1]` `CPMAddPackage("gh:catchorg/Catch2@3.16.1")` | tests | existing wiring |

No new external packages. Installation: none. Version verification: not applicable.

## Package Legitimacy Audit

No packages are added in this phase (JUCE 9.0.5 and Catch2 3.16.1 are already pinned). Packages removed due to SLOP: none. Flagged SUS: none. The `package-legitimacy` seam was not run because there is nothing to check.

## Verified In-Repo Facts (quote these, do not paraphrase)

| Fact | Evidence (opened this session) |
|------|-------------------------------|
| Filter types | `enum class FilterType { Bell, LowShelf, HighShelf, BandPass };` `[VERIFIED: src/dsp/Svf.h:7]` |
| Band-pass is 0 dB peak | `c.m1 = c.k; // 0 dB peak, like the RBJ band-pass; the paper's m1 = 1 peaks at Q` `[VERIFIED: src/dsp/Svf.cpp:74]` |
| Design API | `void setup (FilterType type, double sampleRate, double freqHz, double q, double gainDb) noexcept;`, `void setGainDb (double db) noexcept;`, `const SvfCoeffs& coeffs() const noexcept` `[VERIFIED: src/dsp/Svf.h:82,86,88]` |
| Per-sample filter | `inline double tick (const SvfCoeffs& c, SvfState& s, double x) noexcept` (non-finite x treated as silence, non-finite state resets) `[VERIFIED: src/dsp/Svf.h:27-42]` |
| Clamps | `frequency [5 Hz, 0.49*sampleRate], Q [0.1, 18], gain +-48 dB` `[VERIFIED: src/dsp/Svf.h:71-72]` |
| Gain early-out | `if (clamped == gainDb_)` then `return;` so an unchanged gain skips `pow` `[VERIFIED: src/dsp/Svf.cpp:145-147]` |
| 0 dB is exact unity | at A = 1, `c.m1 = c.k * (a * a - 1.0)` = 0 and `c.m2 = 0.0`, `c.m0 = 1.0` (Bell) `[VERIFIED: src/dsp/Svf.cpp:46-52]`; `tick` returns `c.m0 * x + c.m1 * v1 + c.m2 * v2` `[VERIFIED: Svf.h:49]` |
| Library target | `add_library(sdeq_dsp STATIC src/dsp/Svf.cpp)` `[VERIFIED: CMakeLists.txt:63]` (every new .cpp must be added here) |
| Test target | `add_executable(sdeq_tests smoke_test.cpp ... svf_modulation_test.cpp)` lines 8-10, `target_link_libraries(sdeq_tests PRIVATE sdeq_dsp Catch2::Catch2WithMain)` line 12, `catch_discover_tests(sdeq_tests DISCOVERY_MODE PRE_TEST)` line 16 `[VERIFIED: tests/CMakeLists.txt]` |
| Reusable test helpers | `cookbookDesign (CookbookType type, double fs, double f0, double q, double gainDb)` with `CookbookType::BandPass0dB` (:21,:26), `cookbookMagnitudeDb` (:65), `sineAmplitude (const std::vector<double>& y, double w, std::size_t start)` (:142), `logCalibration (const char* testName, double worstError, double tolerance)` (:212), `WorstError` (:221), `whiteNoise` (:201) `[VERIFIED: tests/dsp_test_utils.h]` |
| Plugin glue shape | `applyMonitor (MonitorMode mode, float* const* main, int numMain, const float* const* sidechain, int numSidechain, int numSamples) noexcept` `[VERIFIED: src/plugin/MonitorMix.h:14-15]`; `numSidechain` is 0 when the bus is disabled `[VERIFIED: src/plugin/PluginProcessor.cpp:40-43]` |

## Architecture Patterns

### System Architecture (per sample, per band; bands in series)

```
main in (float, 1-2 ch) --+--> x_pre (pre-EQ snapshot; internal key) ---------------+
sidechain (float, 0-2 ch, may be null) ---------------------------------------------+
                                                                                     v
 per band b (skipped entirely if !enabled):                         key = external && key present ? sidechain
                                                                         : external && !key ? policy (UseInternal | NoReduction)
   key[ch] -> tick(BP SvfDesign @ f_det, Q_det = band Q) per key channel            : x_pre
        -> p = mean over key channels of y^2          (mono key == stereo identical)
        -> ms = aMs*ms + (1-aMs)*p ; snap < 1e-30
        -> L = 10*log10(max(2*ms, 1e-12))             (dB, sine-peak referenced)
        -> GainComputer(L; T, ratio, W=6, maxCut) -> target reduction (dB, >= 0)
        -> Ballistics: r = a*r + (1-a)*target, a = (target > r) ? aA : aR ; snap < 1e-6 dB
        -> audio.setGainDb(staticGain - r)            (every sample, shared by both channels)
   x[ch] (double) -> tick(audio coeffs, state[ch], x[ch])   -> next band
 -> float(x[ch]) back into main in place; optional GR trace per band
```

### Recommended Project Structure
```
src/dsp/
  Svf.h/.cpp, EqResponse.h        # Phase 2 (unchanged)
  GainComputer.h                  # header-only, pure function, W/ratio/maxCut
  Ballistics.h                    # header-only, attack/release one-pole in dB, snap
  LevelDetector.h/.cpp            # BP SvfDesign + ms + dB + stereo link; DetectorTuning
  Band.h/.cpp                     # BandParams POD, detector chain + audio SvfDesign
  DynamicEqEngine.h/.cpp          # 4 bands, key routing, process(), policy enum
tests/
  dyn_test_utils.h                # oracle, trace measures, THD, partition runner
  dyn_gain_computer_test.cpp  dyn_ballistics_test.cpp  dyn_detector_test.cpp
  dyn_band_test.cpp  dyn_engine_test.cpp
```
Add every `.cpp` to `add_library(sdeq_dsp STATIC ...)` and every test to `add_executable(sdeq_tests ...)`. Name all test cases `dyn ...` so `ctest -R "^dyn"` selects them.

### Pattern 1: Detector (answers Q1)
- **Filter:** `SvfDesign` with `FilterType::BandPass`, fc = band fc (or the independent detector fc), **Q_det = band Q** (clamped by `SvfDesign`). The BP -3 dB width is fc/Q, which matches a bell's usable width, so "the band listens where it cuts". One `SvfState` per key channel; coefficients shared. Reuse costs nothing and is already oracle-tested in Phase 2.
- **Level measure:** mean-square, not peak and not windowed RMS. Peak detection in dB rectifies the waveform and ripples at the tone frequency; a one-pole on x^2 only ripples at 2f and is attenuated by 1/sqrt(1+(2*w*tau)^2). Calibrate so a sine of amplitude A reads 20*log10(A): `L = 10*log10(max(2*ms, 1e-12))` (floor -120 dB). Sine-peak referencing keeps the threshold scale identical to a peak meter and makes test oracles simple. Phase 6's key meter must read this same value.
- **Integration constant:** tau_ms = max(0.5 / f_det, 0.2 ms) (`DetectorTuning::integrationCycles = 0.5`, `minIntegrationMs = 0.2`).
- **Tap point:** BP applied to the raw key (pre-EQ main or sidechain), never the filtered audio output (Anti-Pattern 4/6 in ARCHITECTURE.md). Detector filter is static (fc, Q only).
- **Stereo/multichannel:** per-channel BP, then `p = (y_L^2 + y_R^2) / numKeyChannels`. Mono key equals a stereo key with identical channels bit-for-bit (`0.5*(a+a) == a`), anti-phase content does not cancel, a hard-panned key reads 3 dB lower than centered (accepted). Gain reduction is **linked**: one `r` per band applied to both audio channels.
- **Shelf bands:** DYN-02 mandates band-pass; shelves use BP at the shelf fc and shelf Q (wide). Document as a v1 limitation (Open Question 1).

### Pattern 2: Gain computer (answers Q3, soft knee)
Cut-only: reduction `r >= 0` dB, `gain_dB = staticGain - r`. With `s = 1 - 1/ratio`, `over = L - T`, knee W = 6 dB fixed (not a parameter; DYN-01 lists none), `maxCut` clamps last:

| Region | r |
|--------|---|
| `2*over <= -W` | 0 |
| `-W < 2*over < W` | `s * (over + W/2)^2 / (2*W)` |
| `2*over >= W` | `s * over` |

then `r = min(r, maxCut)`. This is the Giannoulis/Massberg/Reiss quadratic knee; Faust's `compressors.lib` (which cites the paper) implements it as `((level-thresh+(knee/2)):pow(2)/(2*knee))` with `-strength` `[CITED: sources.debian.org/src/faust/2.30.5~ds0-2/libraries/compressors.lib]`. W = 0 degenerates to a hard knee with no division (the divide sits only in the branch that needs W > 0). Anchors for ratio 4, T = -20, W = 6: L=-23 -> 0, L=-20 -> 0.5625, L=-17 -> 2.25, L=-8 -> 9.0.
Cost: one `log10` plus (while `r` moves) one `pow` in `setGainDb` per band-sample; est. 250-300 cycles, about 2% of one core at 48 kHz x 4 bands `[ASSUMED]`. `SvfDesign::setGainDb` early-outs when the gain is unchanged, so a band at rest skips `pow`. No cheaper alternative is needed; revisit only if Phase 7 (UI-06) measures a problem.

### Pattern 3: Ballistics (answers Q2)
- **Topology:** smooth-branching one-pole **in dB, after the gain computer** (Giannoulis "log-domain return-to-threshold"; the Faust doc comment calls the post-gain-computer smoother a "log domain return-to-threshold detector" `[CITED: Faust compressors.lib]`). `r[n] = a*r[n-1] + (1-a)*target[n]`, `a = aA` if `target > r` else `aR`, `a = exp(-1/(tau*fs))`.
- **Definition the tests measure:** attack time = time constant tau_A, i.e. the time for GR to reach 63.2% of its final value after the key steps on; release time = time for GR to fall to 36.8% of its starting value after the key steps off. The 10-90% rise is `ln(9) * tau = 2.197 tau` (cross-check only). Settings are time constants because that is exactly what a one-pole produces `[ASSUMED: convention]`; no `2.2/(fs*t)` variant.
- **Why not smooth the power/level instead:** analytically (not prototyped) the GR then reaches 63.2% at about 0.45 tau (attack) and falls to 36.8% at about 1.75 tau (release) for a key 12 dB over threshold, because the dB of an exponential is not an exponential, so "set equals measured" cannot hold.
- **Floors (LF safety):** `tau_eff = max(tau_user, 1/f_det)` for both attack and release (`DetectorTuning::minBallisticCycles = 1.0`). Below one detector cycle the gain would follow the 2f ripple. Consequence: at 60 Hz attack is never faster than 16.7 ms (documented, tested).
- **Snap:** `if (!(r >= 1e-6)) r = 0.0;` also maps NaN to 0. After release, exact 0 arrives at 16.3 tau_R from 12 dB (measured: 1.632 s for tau_R = 100 ms).
- **Branching bias:** with attack faster than release the smoother rides the ripple's upper envelope: measured GR_ss 9.189 dB vs the ideal 9.000 for 10/100 ms at 4 kHz; with attack = release it is 8.991 (error 0.009 dB). Static-curve tests must use attack = release.

### Pattern 4: Band and DynamicEqEngine (answers Q6)
- **Series, pre-EQ keys:** band 0..3 in series on the audio path; "internal key" = the engine's own main input **before any band** (matches ARCHITECTURE.md "Detector always reads the pre-EQ key"), so bands never interact through detectors and each band's GR depends only on its key and params.
- **Per-sample loop, no scratch buffer:** read the input frame once (float) as `x_pre`, run all bands on a `double x[2]`, write back once. The audio path stays double between bands.
- **Process signature (mirrors `applyMonitor`):** `void process (float* const* main, int numMain, const float* const* key, int numKey, int numSamples, float* const* grTrace = nullptr) noexcept`. `numMain` 1 or 2 (channels above 2 left untouched); `numKey` 0, 1 or 2. `numSamples <= 0` or `main == nullptr` returns before touching state. `grTrace[b]` (optional, may be null per band) receives GR dB per sample for tests/meters.
- **BandParams POD** (fields Phase 4 maps from APVTS): `enabled, type, freqHz, q, gainDb, thresholdDb, ratio, maxCutDb, attackMs, releaseMs, externalKey, detectorFollowsBand, detectorFreqHz`. DYN-03: when `detectorFollowsBand` the detector fc tracks the band fc; otherwise it uses `detectorFreqHz`. Audio coefficients depend only on `type, freqHz, q, gainDb, r`.
- **Gain application:** `audio.setGainDb (staticGainDb - r)` each sample. `SvfDesign` stores the **total** gain, so after any `setup/setFrequency/setQ/setType` call `setGainDb (staticGainDb - r)` again. Keep static + max cut within 48 dB or `setGainDb` clamps silently.
- **Disabled band (FILT-04):** skip the band completely (no detector, no tick). On the enable edge and on `prepare()` reset all of that band's state (BP states, audio states, `ms`, `r`) so a re-enabled band starts clean. The switch itself is instant; a click-free fade is Phase 4 smoothing (Open Question 4).
- **No-key policy (safe behavior for a null/empty external key):** `enum class NoKeyPolicy { UseInternal, NoReduction }` set via `setNoKeyPolicy`. Default `UseInternal`: it matches the Phase 1 observation that Logic with Side Chain = None feeds the track's own audio (`[CITED: orchestrator brief, 01-03-SUMMARY]`), so behavior is consistent across hosts. Phase 4 makes the DYN-05 call. Both paths must stay finite.
- **Key sanitizing:** every key sample goes through `tick`, which treats non-finite input as silence, so NaN/inf in the sidechain cannot reach the envelope.
- **Source change on a live band:** reset that band's detector BP states (envelope may continue).
- **Parameter setting between blocks:** `setBandParams` with unchanged values must be a no-op that preserves state and arithmetic (compare the POD; recompute floors, alphas and designs only on change).

### Pattern 5: Block-size and sample-rate invariance (answers Q5)
Bit-identity follows from: (1) all state advances inside one per-sample loop and nothing depends on `numSamples` or block position; (2) params change only between blocks via the no-op setter; (3) no `-ffast-math` (flags `[VERIFIED: CMakeLists.txt:66]` contain none), no block-wise reductions, the same inlined code for every block size; (4) the key is partitioned exactly like main. Sample-rate correctness: all times are seconds converted with `exp(-1/(tau*fs))`; `prepare(fs)` recomputes tau_ms, alphas, detector and audio designs and resets state; tests assert times in ms and levels in dB agree across 44.1/48/96 kHz. Phase 4 smoothing must be driven by sample counters, not blocks, or DYN-08 breaks.

### Suggested plan slicing (for the planner)
03-01 `GainComputer` + `Ballistics` + `dyn_test_utils.h` (RED first; G*, B* tests). 03-02 `LevelDetector` (D* tests). 03-03 `Band` + `DynamicEqEngine` (FILT-04, DYN-03/04, routing, policy; E1-E3, E7, E8, S5). 03-04 verification matrix: step response, THD, block-size, sample-rate, at-rest null, robustness, calibration table (S1-S4, E4-E6), runtime gate, `QUAL-01` close-out. Each ends green under `ctest -R "^dyn"`.

### Anti-Patterns to Avoid
- Smoothing the power or level instead of the dB reduction (breaks the attack/release definition).
- Block-wise band processing with an internal copy of the input (extra state, scratch memory, easy to read post-EQ data by mistake).
- Casting to float between bands (compounds rounding; keep double).
- Peak detection in dB on a rectified band-passed tone (ripples at f, forces long release).
- A cheaper "K=16" gain update for shelves (Phase 2 data forbids it).

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Detector filter | a second biquad | `SvfDesign` + `FilterType::BandPass` | already oracle-tested, 0 dB peak |
| Gain-to-coefficient design | direct `pow`/`tan` in Band | `SvfDesign::setGainDb` | cached tan, clamps, early-out |
| Test band-pass oracle | re-derive math | `cookbookDesign(CookbookType::BandPass0dB, ...)` + `cookbookMagnitudeDb` | independent of the filter under test |
| Harmonic amplitudes | hand FFT | `sineAmplitude` at `2*pi*k*f/fs` | least squares, no window leakage |
| Tolerance bookkeeping | ad hoc prints | `logCalibration` + `WorstError` | D-05 evidence |
| RMS window | ring buffer | one-pole mean-square | no allocation, no block dependence |

## Common Pitfalls

1. **Expecting set = measured at low f_det.** The detector adds a fixed delay (~0.6 ms at 4 kHz, ~1.3 ms at 1 kHz, ~14 ms at 60 Hz) and the floor lifts short settings. Time the step tests at f_det >= 2 kHz with attack >= 20 ms; test LF only for the floor and for THD.
2. **Branching bias in static-curve tests** (+0.19 dB at 10/100 ms). Use attack = release there.
3. **Choosing "outside" tones by eye.** With Q = 1 a tone one octave away still gives 5.1 dB GR (measured, det 1 kHz, tone -10 dB, T -22, ratio 4); only 3 octaves out gave 0. Drive DYN-06 from the oracle sweep (S2), not hand-picked tones.
4. **Bit-exactness traps:** compare floats with `==` (a `-0.0f` vs `+0.0f` difference is not a real mismatch; a bit-pattern compare would flag it). Keep the audio path in double between bands. Inputs of NaN to an enabled at-rest band come out as 0 (tick sanitizes), to a disabled band pass through; do not assert transparency on non-finite input.
5. **Stale `SvfDesign` gain:** `setup()` stores the gain passed in; passing the static gain while `r > 0` produces a one-sample glitch. Always re-apply `static - r`.
6. **Silent clamp:** static gain + max cut beyond 48 dB is clamped by `setGainDb`; ranges below keep the sum <= 48.
7. **Denormals:** `ms` and `r` decay forever; snap `ms < 1e-30` and `r < 1e-6 dB` to exact 0 (consistent with D-03). Test with 2^20 zeros after a burst.
8. **Reading the key after writing audio:** the pre-EQ snapshot must be taken before any band mutates the frame.
9. **Channel mismatches:** main mono with stereo key, stereo main with mono key, `numKey = 0` with non-null pointer arrays; index only up to the stated counts.
10. **Test wall time:** THD uses O(N) least squares per harmonic; keep to <= 3 s of audio per case and run the whole `^dyn` group under the Phase 2 gate of 30 s.

## Code Examples

```cpp
// Gain computer (pure, noexcept). Source: Giannoulis/Massberg/Reiss soft knee, as in Faust compressors.lib.
inline double reductionDb (double levelDb, double thrDb, double ratio, double kneeDb, double maxCutDb) noexcept
{
    const double s = 1.0 - 1.0 / std::max (ratio, 1.0);
    const double over = levelDb - thrDb;
    double r = 0.0;
    if (2.0 * over >= kneeDb)       r = s * over;
    else if (2.0 * over > -kneeDb)  { const double x = over + 0.5 * kneeDb; r = s * x * x / (2.0 * kneeDb); }
    return std::min (r, maxCutDb);
}

// Per-sample band step (sketch). keyCh points at the key frame for this band.
double p = 0.0;
for (int c = 0; c < numKey; ++c) { const double y = tick (det.coeffs(), detState[c], keyCh[c]); p += y * y; }
p /= numKey;
ms = aMs * ms + (1.0 - aMs) * p;  if (ms < 1e-30) ms = 0.0;
const double levelDb = 10.0 * std::log10 (std::max (2.0 * ms, 1e-12));
const double r = ballistics.step (reductionDb (levelDb, thr, ratio, 6.0, maxCut));
audio.setGainDb (staticGainDb - r);
for (int c = 0; c < numMain; ++c) x[c] = tick (audio.coeffs(), audioState[c], x[c]);

// Ballistics coefficient and step.
static double coef (double tauSec, double fs) noexcept { return std::exp (-1.0 / std::max (tauSec * fs, 1.0)); }
double step (double target) noexcept
{
    const double a = target > r ? aA : aR;
    r = a * r + (1.0 - a) * target;
    if (! (r >= 1e-6)) r = 0.0;
    return r;
}
// Setup: aA = coef (max (attackSec, 1.0 / fDet), fs); aR = coef (max (releaseSec, 1.0 / fDet), fs);
//        aMs = coef (max (0.5 / fDet, 0.0002), fs);

// Test oracle (independent of the library): expected steady GR for a tone.
const auto bp = sdeq::test::cookbookDesign (sdeq::test::CookbookType::BandPass0dB, fs, fDet, qDet, 0.0);
const double L = 20.0 * std::log10 (amp) + sdeq::test::cookbookMagnitudeDb (bp, fs, fTone);
// expected = min (maxCut, softKnee (L - T)) re-implemented piecewise in dyn_test_utils.h
```

## Recommended Constants and Parameter Ranges (answers Q7; for Phase 4 to freeze)

| Item | Engine constant / clamp | Recommended range | Default |
|------|------------------------|-------------------|---------|
| Knee W | 6 dB fixed | not exposed | 6 |
| `DetectorTuning` | integrationCycles 0.5, minIntegrationMs 0.2, minBallisticCycles 1.0 | injectable for tests (teeth test sets 0, 0.2, 0) | as left |
| Level floor | 1e-12 power (-120 dB) | n/a | n/a |
| Threshold | any finite dB | -80 .. 0 dB (sine-peak dBFS) | -30 |
| Ratio | clamp [1, 100] | 1 .. 20 (1 = no dynamics) | 4 |
| Max cut (range) | clamp [0, 48] | 0 .. 24 dB (0 = no dynamic action) | 6 |
| Attack tau | clamp >= 1 sample, floor 1/f_det | 0.5 .. 250 ms, log skew | 10 |
| Release tau | same | 5 .. 2500 ms, log skew | 150 |
| Static gain | SvfDesign +-48 | +-24 dB (static + max cut <= 48) | 0 |
| Band fc / detector fc | SvfDesign [5 Hz, 0.49 fs] | 20 Hz .. 20 kHz | follow band |
| Bell Q | SvfDesign [0.1, 18] | 0.3 .. 10 | 1.0 |
| **Shelf Q cap** | SvfDesign [0.1, 18] | **0.3 .. 2.0** | 0.707 |

Shelf Q cap rationale: Phase 2 measured sub-block error 0.89x delta_K or less for bells and Q=1 shelves but 2.3-2.4x at Q=8 `[CITED: 02-03-SUMMARY.md]`; per-sample K=1 is clean at all Q (J = 1.007), so the cap is a margin and a tamer response (Q > 0.707 adds a pre-shelf bump). Q = 2 sits between the measured points `[ASSUMED]`; raise to 4 only after a K=1 test at that Q.

## IN-02: link `sdeq_dsp` into the plugin target

**Recommendation: do it in Phase 4, first plan, together with the first real use.** Reasons: `processBlock` currently only calls `applyMonitor` `[VERIFIED: src/plugin/PluginProcessor.cpp:36-47]`, so a link now adds no behavior and no proof (a static library nobody references is dropped by the linker, so even symbol resolution is untested). Phase 3's success criteria are all offline. Cost of doing it now: reconfigure + incremental `cmake --build build --target SidechainEQ_AU` (JUCE flags `juce_recommended_warning_flags`/LTO then apply to the engine headers included in plugin TUs, so new warnings can appear) + `scripts/build-install.sh` and `scripts/verify-au.sh` (exist per `ls scripts`; `auval -v aufx Sdeq Chrl`), est. a few minutes and no Logic check `[ASSUMED]`. Phase 3 keeps the library link-ready instead: no JUCE includes, include guards, `PUBLIC` include dir `src` already present `[VERIFIED: CMakeLists.txt:64]`. Phase 4 line: `target_link_libraries(SidechainEQ PRIVATE sdeq_dsp)`.

## Test Design (answers Q4, Q8; all offline, Catch2)

Common: Release build (-O3), tests link `sdeq_dsp`; every threshold test calls `logCalibration (name, worst, tol)`; margins under 10x are flagged LOW as in Phase 2. Rates {44100, 48000, 96000}; blocks {1, 7, 64, 513, 4096}. Values in "Prototype" columns were measured this session (fs 48k unless noted) and are the starting point, not the final tolerance.

| ID | Case (signals) | Measurement | Tolerance (prototype) |
|----|----------------|-------------|-----------------------|
| G1 | gain computer anchors, ratio 1/4/1000, W 0/6, clamp, NaN/inf level | closed-form values | 1e-12; monotone, continuous at knee edges; non-finite -> 0 |
| B1 | isolated ballistics, target step 0 -> 9 dB, 3 rates | 63.2% crossing (linear interp.) | +-1 sample of tau; release 36.8% likewise |
| B2 | floor: attack 1 ms with f_det 60 Hz | crossing time | >= 16.7 ms, equals floor within 1 sample |
| B3 | snap, NaN target, negative-free | exact 0.0 after 16.3 tau_R + 1; `r >= 0` always | exact |
| D1 | sine -10 dB at f_det, 3 rates | detector level | -10.0 +- 0.05 dB |
| D2 | log-spaced tones 20 Hz-20 kHz (3/oct), Q in {0.7, 1, 4} | level vs `20log10(A) + cookbookMagnitudeDb(BP0dB)` | +-0.15 dB above -60 dB re peak |
| D3 | mono vs stereo-identical, L-only vs R-only, anti-phase | level traces | mono == stereo bit-identical; anti-phase keeps level |
| D4 | NaN/inf in key, then silence, 2^20 zeros | finite level, `ms == 0` after decay | exact |
| S1 | tone at f_det, att = rel = 20 ms; grid T x ratio x maxCut incl. clamp | steady GR (last 100 ms) | +-0.05 dB (prototype 0.009) |
| S2 (DYN-06) | oracle sweep: tones every 1/3 oct, det 1 kHz Q 1 and Q 4, amp -10 dB, T -22 | measured vs expected GR; in-range > 0, far-out == 0 exactly | +-0.1 dB; 3 rates |
| S3 (DYN-07) | f_det 4 kHz, tone -10 dB, T -22, ratio 4 (GR 9 dB), attack {20, 50}, release {100, 300} ms; burst 1.5 s on / 1.5 s off | t63 attack, t37 release (interp.) | +-10% of setting (prototype +4.9% / +0.3%); 3 rates agree within 0.05 ms; LF case: attack 1 ms at 60 Hz measures >= 16 ms |
| S4 (DYN-07) | 60 Hz tone -10 dB into bell fc 60 Q 1, T -16 (6 dB over), ratio 20, maxCut 24; settings (10, 100) and (0.5, 5) and (0.1, 1); 3 s, analyze last 1 s (whole cycles at all 3 rates) | THD = sqrt(sum_{k=2..5} A_k^2)/A_1 via `sineAmplitude`; GR peak-to-peak | **THD <= -40 dB (1%)**; prototype -56 / -47 / -47; pk-pk <= 0.5 dB (prototype 0.04-0.11). Teeth: `DetectorTuning{0,0.2,0}` with 0.1/1 ms must exceed -40 dB (prototype -10.4) |
| S5 (DYN-03) | band fc 1 kHz Q 2, detector 4 kHz unlinked; key tone 4 kHz and 1 kHz; probe tones in main at 1 kHz and 8 kHz | GR from traces; probe gain via `sineAmplitude` ratio; audio `SvfCoeffs` of two engines differing only in detector fc | key 4 kHz reduces, key 1 kHz does not; probe 1 kHz cut = GR +-0.2 dB, 8 kHz unchanged < 0.05 dB; coefficient structs bit-identical |
| E1 (FILT-04) | each band alone and all four disabled with aggressive params and loud key; mono/stereo; blocks | `out == in` for white noise incl. tiny values | exact (0 mismatches) |
| E2 | all enabled, static 0 dB: (a) key below T from the start; (b) burst then key silence 20 tau_R | (a) `out == in`; (b) exact once all `r == 0` (verify GR trace is 0.0), residual before snap <= 1.15e-7 relative (-138 dB) | exact |
| E3 (DYN-04) | internal: main = key tone; external: main quiet probe, key tone; external band with key silent and main loud (no GR); out-of-band key for both; null key under both policies; NaN key | GR traces | as expected; UseInternal equals internal-keyed run bit-for-bit; NoReduction GR == 0; all finite |
| E4 (DYN-08) | 4 bands (int/ext mix, one independent detector, one shelf), 2^15 samples of noise + gated tones on main and key; partitions 1, 7, 64, 513, 4096 + seeded random partition with 0-length blocks; `setBandParams` re-applied before every block | all output samples and GR traces vs single-block reference; assert max GR > 3 dB (not vacuous) | `==` everywhere |
| E5 (DYN-08) | S1/S3 subset at 3 rates | GR within 0.1 dB, times within 0.05 ms across rates | as listed |
| E6 | NaN/inf main and key, `numSamples` 0/negative, null main, `numKey` 0 with non-null array, mono main + stereo key, stereo main + mono key, 2^20 zeros | no NaN/inf, states recover, `r == 0.0` after decay | exact finiteness |
| E7 | mono engine vs left channel of stereo engine with identical channels | outputs and GR | bit-identical |
| E8 | all `maxCutDb = 0`, static gains set | engine == manual cascade of 4 `SvfDesign` ticks | bit-identical |

## Assumptions Log

| # | Claim | Section | Risk if Wrong |
|---|-------|---------|---------------|
| A1 | Pro dynamic EQs use the band's own frequency/Q for detection (basis for Q_det = band Q) | Pattern 1 | Charlie may prefer an independent detector Q; would add a param in Phase 4 |
| A2 | "Time constant" (63.2%) is the right user-facing definition of attack/release | Pattern 3 | If Charlie expects 10-90%, scale tau by 1/2.197 in the setter; tests change in one constant |
| A3 | CPU estimate 250-300 cycles per band-sample (~2% of a core) | Pattern 2 | Could need K=16 for bells later; Phase 7 measures |
| A4 | AU incremental build + auval takes minutes and needs no Logic check | IN-02 | Phase 4 plan budgets time |
| A5 | Shelf Q = 2 is safe for per-sample gain updates | Ranges | Cap lowered to 1 if a K=1 test at Q=2 shows peaking |
| A6 | Faust `tau2pole` is `exp(-1/(tau*fs))` (so time constant = 63.2%) | Pattern 3 | Convention only; no effect on tests |
| A7 | Fixed 6 dB knee is acceptable without a UI control | Pattern 2 | Charlie wants hard knee: set W = 0 in one constant |

## Open Questions

1. **Shelf detector shape.** BP at the shelf fc with a wide Q is a weak "listens above/below" detector. v1 keeps BP (DYN-02); LP/HP detectors would need new `FilterType`s in Phase 2 code. Recommend: ship BP, record in README, revisit post-v1.
2. **Is a 16.7 ms attack floor at 60 Hz acceptable for kick-keyed bass ducking?** Floors protect THD (-47 dB at the worst setting). `minBallisticCycles = 0.5` halves the floor but measured THD at 1/10 ms drops to -42 dB (2 dB margin). Recommend 1.0 and let Charlie judge by ear in Phase 4.
3. **DYN-05 default.** Engine ships `UseInternal`; Phase 4 may flip it.
4. **Enable/disable click.** Phase 3 switches instantly with state reset; fade belongs to Phase 4 smoothing.
5. **Meter/listen taps.** Expose `Band::levelDb()`, `Band::reductionDb()` and the BP output now so Phases 5-6 need no refactor.

## Environment Availability

| Dependency | Required By | Available | Version | Fallback |
|------------|------------|-----------|---------|----------|
| clang++ (Apple CLT) | build, tests | yes (compiled the scratch prototype this session) | Apple clang | none needed |
| cmake/ninja (project `.venv`) | build | yes per STATE.md decision `[CITED: STATE.md:61]`, not re-probed | 4.4.5 / 1.13.2 | none needed |
| Catch2 3.16.1 via CPM | tests | yes (existing wiring) | 3.16.1 | none needed |

No missing dependencies. No DAW, no JUCE needed for any Phase 3 test.

## Validation Architecture

### Test Framework
| Property | Value |
|----------|-------|
| Framework | Catch2 3.16.1 via CPM, discovered by `catch_discover_tests(sdeq_tests DISCOVERY_MODE PRE_TEST)` `[VERIFIED: tests/CMakeLists.txt:16]` |
| Config file | `tests/CMakeLists.txt` (append new test sources to the `add_executable(sdeq_tests ...)` list, lines 8-10; `sdeq_dsp` already linked, line 12) and `CMakeLists.txt:63` (add new `.cpp` to `add_library(sdeq_dsp STATIC ...)`) |
| Quick run command | `cd /Users/cstautberg/ClaudeProjects/sidechain-dynamic-eq && PATH="$PWD/.venv/bin:$PATH" cmake --build build --target sdeq_tests && .venv/bin/ctest --test-dir build --output-on-failure --no-tests=error -R "^dyn"` |
| Full suite command | `cd /Users/cstautberg/ClaudeProjects/sidechain-dynamic-eq && PATH="$PWD/.venv/bin:$PATH" cmake --build build --target sdeq_tests && .venv/bin/ctest --test-dir build --output-on-failure --no-tests=error` |

`--no-tests=error` is required because plain `ctest -R` exits 0 when nothing matches `[CITED: STATE.md:63]`. Build dir is Release (-O3 -DNDEBUG). Expected runtime of `^dyn`: under 10 s (about 0.5 us per stereo 4-band frame; roughly 100 s of audio total) `[ASSUMED]`; gate 30 s as in Phase 2. Name test cases `dyn gain computer ...`, `dyn ballistics ...`, `dyn detector ...`, `dyn band ...`, `dyn engine ...`.

### Phase Requirements -> Test Map
| Req ID | Behavior | Test Type | Automated Command (append to build step) | File Exists? |
|--------|----------|-----------|------------------------------------------|-------------|
| DYN-01 | thr/ratio/maxCut/knee curve; attack/release coefficients | unit | `ctest ... -R "^dyn (gain computer\|ballistics)"` (G1, B1-B3, S1) | Wave 0 |
| DYN-02 | detector passes only its band | unit | `ctest ... -R "^dyn detector"` (D1-D4) | Wave 0 |
| DYN-03 | independent detector freq, cut position unchanged | unit | `ctest ... -R "^dyn band detector freq"` (S5) | Wave 0 |
| DYN-04 | internal/external keying, null-key policy | unit | `ctest ... -R "^dyn engine key"` (E3, E7) | Wave 0 |
| DYN-06 | in-range tone cuts, out-of-range does not, both key sources, 3 rates | unit | `ctest ... -R "^dyn band sweep"` (S2) | Wave 0 |
| DYN-07 | step-response timing, LF floor, 60 Hz THD + ripple + teeth | unit | `ctest ... -R "^dyn band (step\|thd)"` (S3, S4) | Wave 0 |
| DYN-08 | block sizes 1/7/64/513/4096 + random partitions, 3 rates | unit | `ctest ... -R "^dyn engine (block\|rate)"` (E4, E5) | Wave 0 |
| FILT-04 | disabled band bit-transparent; at-rest null | unit | `ctest ... -R "^dyn engine (disabled\|rest)"` (E1, E2, E8) | Wave 0 |
| QUAL-01 | full DSP suite via ctest, no DAW | suite | full suite command; robustness E6 `-R "^dyn engine robust"` | Wave 0 |

### Sampling Rate
- Per task commit: quick run command (`^dyn`, or the narrower regex for the task).
- Per wave merge: full suite command.
- Phase gate: full suite green, `^dyn` under 30 s, calibration table recorded, `grep -rnE 'malloc|operator new|mutex|throw |std::vector|std::string|printf|cout' src/dsp` empty, before `/gsd:verify-work`.

### Wave 0 Gaps
- [ ] `tests/dyn_test_utils.h`: independent soft-knee oracle (piecewise, not calling the library), `expectedGrDb`, tone/burst builders, `crossingTime` with linear interpolation, `thdDb` over `sineAmplitude`, `runPartitioned` (fixed and seeded random partitions incl. 0-length), trace comparators using `==`
- [ ] Oracle sanity tests first (anchors above, THD of a pure sine ~ -300 dB, crossing helper on an exact exponential) so the helpers are trusted before they judge the engine
- [ ] Calibration log: one `logCalibration` line per threshold test; record worst values in the SUMMARY (D-05)
- [ ] CMake wiring for new `.cpp` and test sources
- Framework install: none.

## Security Domain

Applies (not disabled in config). Real-time safety and input hardening are the relevant controls; no network, secrets or persistence in this phase.

| ASVS Category | Applies | Standard Control |
|---------------|---------|-----------------|
| V2 Authentication / V3 Session / V4 Access Control | no | n/a |
| V5 Input Validation | yes | non-finite audio and params sanitized (`tick` guards, clamps, non-finite keeps previous), null/zero-length/negative `numSamples` early return, channel counts bounds-checked |
| V6 Cryptography | no | n/a |
| V14 Config / real-time safety | yes | no heap, locks, logging in `src/dsp` (grep gate), denormal snapping |

| Threat | STRIDE | Mitigation |
|--------|--------|------------|
| NaN/inf host audio latches a band | Denial of service | `tick` sanitizes; `r` snap maps NaN to 0; test E6 |
| Out-of-bounds read on key/main channels | Tampering / DoS | index only to `numKey`/`numMain` (<= 2), pointer null checks; test E6 |
| Denormal CPU spike on decaying tails | DoS | snap `ms`, `r`, SVF states; 2^20-zero test |
| Silent gain clamp (static + cut > 48 dB) | Tampering | recommended ranges keep sum <= 48 |

## Sources

### Primary (HIGH confidence)
- Repo files opened this session: `src/dsp/Svf.h`, `Svf.cpp:20-160`, `EqResponse.h`, `src/plugin/MonitorMix.h`, `PluginProcessor.cpp:36-60`, `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/dsp_test_utils.h`, `.planning/{REQUIREMENTS,STATE}.md`, `research/{ARCHITECTURE,PITFALLS}.md` (targeted ranges), `02-03-SUMMARY.md`, `02-RESEARCH.md` Validation Architecture.
- Scratch prototype (`proto.cpp`, `proto2.cpp`, `proto3.cpp` in the session scratchpad, linked against the real `Svf.cpp`): all "measured" numbers above.

### Secondary (MEDIUM confidence)
- Faust `compressors.lib` (cites Giannoulis/Massberg/Reiss, JAES 60(6), 2012, "Digital Dynamic Range Compressor Design - A Tutorial and Analysis"): soft-knee quadratic, `prePost` log-domain return-to-threshold note. https://sources.debian.org/src/faust/2.30.5~ds0-2/libraries/compressors.lib
- AES e-library entry for the paper (bibliographic confirmation only; the PDF host failed TLS in this session): https://aes2.org/publications/elibrary-page/?id=16354

### Tertiary (LOW confidence)
- Industry detector practice (A1), CPU and build-time estimates (A3, A4): training knowledge, not verified.

## Metadata

**Confidence breakdown:**
- Standard stack: HIGH, nothing new.
- Architecture: HIGH, prototype-validated chain; MEDIUM for shelf detector shape.
- Pitfalls: HIGH, each backed by a measured number or a code citation.
- Ranges: MEDIUM, UX choices for Charlie/Phase 4.

**Research date:** 2026-11-23
**Valid until:** 2026-12-23 (stable DSP topic; re-check only if Phase 2 APIs change)
