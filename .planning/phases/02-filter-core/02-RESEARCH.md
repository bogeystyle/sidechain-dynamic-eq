# Phase 2: Filter Core - Research

**Researched:** 2026-11-19
**Domain:** JUCE-free C++20 DSP: Cytomic TPT state-variable filters (bell, shelves, band-pass), analytic response, offline Catch2 proof
**Confidence:** HIGH on formulas and oracle equivalence; MEDIUM on numeric test thresholds (derived, not calibrated: no code was run this session)

Tag legend: `[VERIFIED: x]` tool-confirmed from an authoritative source or a file Read this session; `[CITED: url]` fetched from official/primary docs; `[DERIVED]` hand algebra done this session (not executed; the Wave-0 oracle test is its executable proof); `[ASSUMED]` unverified.

<user_constraints>
## User Constraints (from CONTEXT.md)

No `02-CONTEXT.md` exists (`.planning/phases/02-filter-core/` is empty), so there are no phase-level locked decisions. Everything below is Claude's discretion. Items marked "needs confirmation" are in the Assumptions Log.

### Locked Decisions
None for this phase. Project-level locks that apply (STATE.md, REQUIREMENTS.md): Dynamic EQ, not crossover; AUv2/JUCE 9.0.5; Catch2 3.16.1 via CPM; use `ctest --no-tests=error` wherever `-R` must match (STATE.md:63).

### Claude's Discretion
All of: library layout, API shape, parameter ranges, tolerances, test grid, denormal strategy.

### Deferred Ideas (OUT OF SCOPE)
REQUIREMENTS.md Out of Scope: crossover multiband, linear-phase/spectral processing, AI unmasking, multiple external sidechains, mid/side/upward expansion/>4 bands, AUv3/AAX/Windows/Linux, preset browser. FILT-04 (4 bands, enable/disable, bit-transparent bypass) is Phase 3, not here.
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|------------------|
| FILT-01 | Bell / low shelf / high shelf with freq (20 Hz-20 kHz), Q/width, static gain | Verified Formulas (design table); Ranges section; anchors tests |
| FILT-02 | Magnitude matches analytic/RBJ within a stated tolerance at 44.1/48/96 kHz | SVF is the exact BLT of the RBJ Q-form prototypes, so RBJ is a tight oracle; IR + Goertzel measurement; tolerances |
| FILT-03 | Per-sample/sub-block gain modulation: no clicks, zipper, instability | Gain-only update path; J smoothness metric; sub-block bound; hard-step convergence; torture test |
</phase_requirements>

## Project Constraints (from CLAUDE.md)
- TDD for DSP code (RED -> GREEN -> REFACTOR); each phase ends in something testable; one phase at a time.
- Real-time safety: no allocation/locks/logging on the audio thread (applies to `tick`/`process`/`setGainDb`; the test harness may allocate).
- C++20, Apple clang 15 CLT, arm64, Logic 11 acceptance later; cost: subagent use well under 1M tokens.
- Link a static DSP library to both the plugin and the test exe; tests run with no GUI/DAW. Write EQ bell/shelves yourself (not `juce::dsp::IIR`) so they are testable.
- Project CLAUDE.md "GSD Workflow Enforcement": file edits go through a GSD command (execution phase does this).

## Summary

Use Andrew Simper's (Cytomic) linear-trapezoidal SVF ("SvfLinearTrapOptimised2") with `double` coefficients/state and `float` I/O. Each type is `y = m0*x + m1*v1 + m2*v2` over the shared SVF core, with `g, k, m0..m2` from the table below. By algebra (Verified Formulas section) the SVF H(s) equals the RBJ cookbook analog prototypes in **Q-form** exactly, and the trapezoidal rule with `g = tan(pi*fc/fs)` is the bilinear transform prewarped at fc. So the digital H(z) is identical to RBJ's biquad (not an approximation): RBJ is a tight, independent oracle, limited only by rounding.

`EqResponse` should evaluate the closed form `|H|^2 = (Nr^2+Ni^2)/(Dr^2+Di^2)` at `x = tan(pi*f/fs)/g` directly from the **same `SvfCoeffs` struct** the filter ticks with: one `tan` per point, no complex type, single source of truth, exactly equal to the digital response. Measure the filter offline by feeding an impulse, sizing the IR from the analytic pole radius, and taking Goertzel magnitudes (no FFT dependency). Gain modulation recomputes only `A`-dependent terms (no `tan`); per-sample updates cost roughly 1% of a core, so per-sample is affordable and avoids block-step zipper.

**Primary recommendation:** `sdeq_dsp` static lib in `src/dsp/` (header-inline `tick`, `makeCoeffs`, `EqResponse`), double internals, snap-to-zero state flush (no FPCR in the lib), RBJ Q-form oracle at 0.01 dB (float path) / 1e-6 dB (double path), IR+Goertzel measurement, J second-difference click metric plus hard-step convergence plus random-modulation torture for FILT-03.

## Architectural Responsibility Map

| Capability | Primary Tier | Secondary Tier | Rationale |
|------------|-------------|----------------|-----------|
| Coefficient design, tick, state | `src/dsp/` (pure C++, no JUCE) | tests | ARCHITECTURE.md: dsp depends on nothing; tests link it directly |
| Analytic magnitude (`EqResponse`) | `src/dsp/` | UI (Phase 4 draws it) | Same `SvfCoeffs` as audio, so drawn curve cannot diverge |
| Parameter smoothing, gain trajectory | caller (Phase 3 plugin/engine) | tests (synthetic trajectories) | Phase 2 proves the filter under modulation; it does not own ballistics |
| FTZ / `ScopedNoDenormals` | plugin `processBlock` (Phase 3) | dsp lib: state snap only | FPCR is global thread state; the lib stays FPCR-agnostic |
| RBJ oracle, IR/Goertzel, click metric | `tests/` helpers only | none | Must not share code with the implementation under test |

## Standard Stack

### Core
| Library | Version | Purpose | Why Standard |
|---------|---------|---------|--------------|
| C++20 stdlib (`<cmath>`, `<numbers>`, `<algorithm>`, `<complex>` in tests) | Apple clang 15.0.0 (clang-1500.3.9.4) `[VERIFIED: clang++ --version]` | All DSP math | No dependency; `std::numbers::pi` avoids `M_PI` (CMAKE_CXX_EXTENSIONS is OFF) |
| Catch2 | 3.16.1 `[VERIFIED: tests/CMakeLists.txt:1 "CPMAddPackage(\"gh:catchorg/Catch2@3.16.1\")"]` | Tests (`WithinAbs`, `TEST_CASE`) | Already wired in Phase 1 |

### Alternatives Considered
| Instead of | Could Use | Tradeoff |
|------------|-----------|----------|
| Hand-written SVF | `juce::dsp::StateVariableTPTFilter` | JUCE-bound, no bell/shelf mixes; CLAUDE.md says write EQ filters yourself |
| Direct-form RBJ biquad (audio path) | none | Kept only as test oracle (ARCHITECTURE.md Anti-Pattern 1) |
| FFT-based measurement | any FFT lib | Needs a dependency; IR+Goertzel gives arbitrary-frequency exactness with none |

**Installation:** none. No new packages.

## Package Legitimacy Audit
No external packages are installed by this phase (Catch2 3.16.1 was approved and pinned in Phase 1). Packages removed: none. Packages flagged: none. The `package-legitimacy` gate was therefore not run.

## Verified Formulas (copy identifiers from here)

**Provenance.** The Cytomic PDF (`cytomic.com/files/dsp/SvfLinearTrapOptimised2.pdf`) was fetched but WebFetch returned compressed binary and `Read(pages)` needs `pdftoppm` (not installed), so the paper text was NOT read verbatim `[ASSUMED]` for "matches the PDF word-for-word". The formulas are instead established three ways: (1) the project's own ARCHITECTURE.md table `[VERIFIED: .planning/research/ARCHITECTURE.md:161-167, read this session]`; (2) a public C++ implementation citing the paper, fetched via WebFetch `[CITED: gist.github.com/hollance/2891d89c57adc71d9560bcf0e1e55c4b]`, whose quoted lines are identical to the table below (including `m1 = k;  // paper says 1, but that is not same as RBJ bandpass`); (3) `[DERIVED]` algebra below showing the SVF equals the RBJ prototypes. All three agree. The Wave-0 RBJ-oracle test closes the loop.

### Design (per band; `t = tan(pi*fc/fs)`, `A = 10^(gainDb/40)`, so `A*A = 10^(gainDb/20)`)
```
Bell:      g = t;            k = 1/(Q*A);  m0 = 1;    m1 = k*(A*A - 1);   m2 = 0
LowShelf:  g = t/sqrt(A);    k = 1/Q;      m0 = 1;    m1 = k*(A - 1);     m2 = A*A - 1
HighShelf: g = t*sqrt(A);    k = 1/Q;      m0 = A*A;  m1 = k*(1 - A)*A;   m2 = 1 - A*A
BandPass:  g = t;            k = 1/Q;      m0 = 0;    m1 = k;             m2 = 0     // 0 dB peak
shared:    a1 = 1/(1 + g*(g + k));  a2 = g*a1;  a3 = g*a2
```
`sqrt(A)` enters `g` only for shelves (divide for low shelf, multiply for high shelf). The bell's `k` carries `A`; shelves use plain `k = 1/Q`. BandPass uses `m1 = k` (unity peak = RBJ "BPF, constant 0 dB peak"); the paper's `m1 = 1` has peak gain Q.

### Tick (per sample, per channel; states `ic1eq, ic2eq`)
```
v3 = x - ic2eq;  v1 = a1*ic1eq + a2*v3;  v2 = ic2eq + a2*ic1eq + a3*v3;
ic1eq = 2*v1 - ic1eq;  ic2eq = 2*v2 - ic2eq;  y = m0*x + m1*v1 + m2*v2
```
`[DERIVED]` check: trapezoid integrators `v1 = ic1eq + g*(x - k*v1 - v2)`, `v2 = ic2eq + g*v1` solve to exactly `a1,a2,a3` above, and `ic_next = 2*v - ic`.

### Response (EqResponse) from the same coefficients `[DERIVED]`
```
H(s') = [m0*(s'^2 + k*s' + 1) + m1*s' + m2] / (s'^2 + k*s' + 1),   s' = j*x,   x = tan(pi*f/fs)/g
Nr = m0*(1 - x*x) + m2;   Ni = x*(m0*k + m1);   Dr = 1 - x*x;   Di = k*x
|H|^2 = (Nr*Nr + Ni*Ni) / (Dr*Dr + Di*Di)        // Dr^2+Di^2 >= k^2 x^2 ... never 0 for k > 0 (at x=1 it is k^2)
dB = 10*log10(|H|^2)
```
Closed-form anchors (use as independent test oracles): DC `|H| = |m0 + m2|`; Nyquist `|H| = |m0|`; Bell at f = fc (`x = 1` because `g = t`): `|H| = A*A` i.e. exactly `gainDb`; Low shelf DC = `gainDb`, Nyquist = 0 dB; High shelf Nyquist = `gainDb`, DC = 0 dB; BandPass at fc (`x = 1`) = 0 dB. Shelf at f = fc = `gainDb/2` for **any** Q. Careful: for shelves f = fc is NOT `x = 1`; it is `x = sqrt(A)` (low shelf, `g = t/sqrt(A)`) or `x = 1/sqrt(A)` (high shelf). Check, low shelf at `x = sqrt(A)`: `Nr = A^2 - A`, `Ni = k*A^1.5`, `Dr = 1 - A`, `Di = k*sqrt(A)` give `|Num|^2 = A^2*((A-1)^2 + k^2*A)` and `|Den|^2 = (A-1)^2 + k^2*A`, so `|H| = A` = `gainDb/2` `[DERIVED]`.

### Equivalence with RBJ (decides the oracle) `[DERIVED]`, prototypes `[CITED: w3.org/TR/audio-eq-cookbook]`
Substitute `s' = j*x` into the SVF form with the table's `m`:
- Bell: `H = (s'^2 + (A/Q)s' + 1)/(s'^2 + s'/(AQ) + 1)` (since `k*A*A = A/Q`) = RBJ peakingEQ analog prototype; `g = t` is the BLT prewarp at fc. Same Q.
- Low shelf: `H = (s'^2 + kA s' + A^2)/(s'^2 + k s' + 1)` with `s' = sqrt(A)*S` (because `g = t/sqrt(A)` and `S = (1/t)(z-1)/(z+1)`) gives `A(S^2 + (sqrt(A)/Q)S + A)/(A S^2 + (sqrt(A)/Q)S + 1)` = RBJ lowShelf prototype.
- High shelf: `H = (A^2 s'^2 + kA s' + 1)/(s'^2 + k s' + 1)` with `s' = S/sqrt(A)` gives `A(A S^2 + (sqrt(A)/Q)S + 1)/(S^2 + (sqrt(A)/Q)S + A)` = RBJ highShelf prototype.
- BandPass: `k s'/(s'^2 + k s' + 1) = (s/Q)/(s^2 + s/Q + 1)` = RBJ BPF constant 0 dB peak.
- I also re-derived RBJ's digital `b0`/`a0` for peakingEQ and lowShelf from the BLT with `t = tan(w0/2)` (using `cos w0 = (1-t^2)/(1+t^2)`, `alpha = t/(Q(1+t^2))`): they match the cookbook exactly.

**Q mapping (all types):** the SVF argument `Q` equals the RBJ **Q-form** (`alpha = sin(w0)/(2Q)`), NOT the bandwidth form and NOT the shelf-slope S form. Shelf relation if ever needed: `1/Q = sqrt((A + 1/A)(1/S - 1) + 2)`; S = 1 is `Q = 1/sqrt(2)`. The oracle must use `alpha = sin(w0)/(2*Q)` verbatim.

### RBJ oracle (tests only; Q-form; `A = 10^(dB/40)`, `w0 = 2*pi*f0/fs`, `alpha = sin(w0)/(2Q)`, `c = cos(w0)`, `sA = sqrt(A)`) `[CITED: w3.org/TR/audio-eq-cookbook]`
```
peaking:   b = {1+alpha*A, -2c, 1-alpha*A};                 a = {1+alpha/A, -2c, 1-alpha/A}
lowShelf:  b0 = A*((A+1)-(A-1)c+2*sA*alpha); b1 = 2A*((A-1)-(A+1)c); b2 = A*((A+1)-(A-1)c-2*sA*alpha)
           a0 = (A+1)+(A-1)c+2*sA*alpha;     a1 = -2*((A-1)+(A+1)c); a2 = (A+1)+(A-1)c-2*sA*alpha
highShelf: b0 = A*((A+1)+(A-1)c+2*sA*alpha); b1 = -2A*((A-1)+(A+1)c); b2 = A*((A+1)+(A-1)c-2*sA*alpha)
           a0 = (A+1)-(A-1)c+2*sA*alpha;     a1 = 2*((A-1)-(A+1)c);  a2 = (A+1)-(A-1)c-2*sA*alpha
bandpass0dB: b = {alpha, 0, -alpha};  a = {1+alpha, -2c, 1-alpha}
|H(w)| = |b0 + b1 z1 + b2 z1^2| / |a0 + a1 z1 + a2 z1^2|, z1 = exp(-j w), w = 2*pi*f/fs   (std::complex<double>)
```

## Architecture Patterns

### Data flow
```
caller params (type, fc, Q, gainDb, fs)
   |  prepare / freq-Q change: t = tan(pi*fc/fs)  [tan only here]
   v
SvfDesign{type, t, q}  --gain-only update: A=pow(10,dB/40) [+sqrt]-->  SvfCoeffs{g,k,a1,a2,a3,m0,m1,m2}
   |                                                              |
   | (shared L/R)                                                 +--> EqResponse::magnitudeDb(coeffs, fs, f)  (UI, tests)
   v
x[n] float -> tick(coeffs, state_ch, double x) -> y double -> float   (state: ic1eq, ic2eq per channel, snap |s|<1e-30)
```

### Recommended project structure
```
src/dsp/Svf.h / Svf.cpp   # FilterType, SvfCoeffs, SvfState, SvfDesign, makeCoeffs, tick, Svf wrapper
src/dsp/EqResponse.h      # magnitudeSquared / magnitudeDb from SvfCoeffs (inline)
tests/dsp_test_utils.h    # RBJ oracle, impulse response, Goertzel, settleLength, J metric (oracle code must not call src/dsp)
tests/svf_design_test.cpp  svf_response_test.cpp  svf_modulation_test.cpp  svf_stability_test.cpp
```
Deviation from ARCHITECTURE.md's tree (`dsp/` at repo root): use `src/dsp/` so it matches the existing include root (`target_include_directories(... src)`, tests include `"plugin/MonitorMix.h"`); includes become `"dsp/Svf.h"`.

### API shape (suggestion; planner may rename)
- Split `SvfCoeffs` (POD, shared by L/R) from `SvfState` (2 doubles per channel). Stereo = two states, one coeff computation per sample.
- `SvfDesign::withGainDb(double) const -> SvfCoeffs` is the hot gain-only path; `SvfDesign::set(type, fs, freq, q)` does the one `tan`. Both clamp inputs (see Ranges).
- `double tick(const SvfCoeffs&, SvfState&, double) noexcept` (header-inline) plus a thin `float process(float*, n)` wrapper. Tests use the double path for 1e-6 dB algorithm checks and the float path for the shipping tolerance.
- Type changes keep state (same node voltages); `reset()` zeroes state; freq/Q/gain changes never reset.

### Gain-only update (Q6) `[DERIVED]`
| Changes | Recompute | Cost |
|---------|-----------|------|
| gain (bell) | `A`, `k = 1/(Q*A)`, `a1,a2,a3`, `m1` (g, m0 constant) | 1 pow, 2 div |
| gain (low/high shelf) | `A`, `sqrt(A)`, `g = t/sqrtA` or `t*sqrtA`, `a1,a2,a3`, `m1`, `m2` (and `m0` for high) | 1 pow, 1 sqrt, 2 div |
| freq | `t = tan(pi*fc/fs)` then as gain | +1 tan |
| Q | `k` (bell: `1/(Q*A)`), then `a1..a3`, `m1` | no tan |

**Recommendation:** update per sample, skipping when gain is unchanged. Estimated ~20-40 ns per band per update, about 1% of one core for 4 bands at 96 kHz `[ASSUMED]`. Sub-block (K=16/32) hold-updates make block-rate steps of size = relative gain change per block (see FILT-03). If Phase 3 later needs K>1, interpolate the coefficients across the block rather than holding. Smoothing/ballistics live in the caller (Phase 3), not in `sdeq_dsp`; Phase 2 tests feed pre-smoothed trajectories.

## Don't Hand-Roll

| Problem | Don't Build | Use Instead | Why |
|---------|-------------|-------------|-----|
| Response curve for UI/tests | A second filter model or sin/cos biquad form | `EqResponse` from `SvfCoeffs` (closed form above) | Single source of truth; exact |
| Spectrum of an IR | FFT dependency | Goertzel recurrence (10 lines) | Exact at any frequency, no leakage, no dep |
| Denormal handling | FPCR writes in the lib | State snap in `tick`; plugin uses `juce::ScopedNoDenormals` | FPCR is global thread state |
| Bell/shelf modulation safety | Per-sample RBJ biquad recompute | SVF with gain-only update | ARCHITECTURE.md Anti-Pattern 1 |

## Parameter Ranges and Edge Cases (Q8) (needs confirmation, A2)

| Item | Recommendation | Reason |
|------|----------------|--------|
| Frequency | clamp to `[5, 0.49*fs]` in the lib; FILT-01/tests cover `[20, 20000]` | `0.49*44100 = 21609 >= 20000`, so 20 kHz is valid at all three rates; `tan(0.49*pi) = 31.8` is finite. Pitfall #8 says < ~0.45 fs; 0.49 is enough because the response stays exact (same warping in oracle) |
| Q | `[0.1, 18]` (lib clamp = tested range) | k = 10 to 0.056 (0.014 at +24 dB bell): numerically fine in double |
| Gain | UI/static +-24 dB (A = 3.98, A*A = 15.85); lib clamp +-48 dB (cut = static + dynamic range, Phase 3) | Test grid +-24 plus +-48 in torture |
| 0 dB gain | exact unity: `A == 1.0` exactly (`pow(10,0)==1`), so `m1 = m2 = 0` and `m0 = 1` for all three types; `y == x` bit-for-bit (compare with `==`; `-0.0f == 0.0f`) | Asserted by test; pair with a nonzero-gain test so a pass-through stub cannot pass |
| NaN/Inf params | treat non-finite as "keep previous" (`std::clamp` lets NaN through) | Recursive state never recovers from NaN |
| Sample-rate change | recompute `t`, `reset()` state (as `prepareToPlay`) | PITFALLS #11 |
| Stereo | one `SvfCoeffs`, per-channel `SvfState`; test L-only input leaves R exactly 0 | Crosstalk/aliasing of state bugs |

## Test Design

### Measuring magnitude (Q4): impulse response + Goertzel
1. Feed `1.0` then zeros through `process()` (float path) or `tick` (double path); store `h[n]`.
2. Size the IR from the analytic pole radius of `(g,k)` `[DERIVED]`: poles `z = ((1-g^2) +- g*sqrt(k^2-4))/(1+g^2+g*k)`. For `k < 2`: `r = sqrt((1+g^2-g*k)/(1+g^2+g*k))`; else `r = max|z|`. `N = ceil(1.25 * ln(1e-9)/ln(r))` (about `20.7/(g*k)` samples for small g). **Assert `N <= cap`; never silently truncate.**
3. Magnitude at `w = 2*pi*f/fs`: Goertzel `s0 = h[n] + 2cos(w)*s1 - s2` over all n, then `|X|^2 = s1^2 + s2^2 - 2cos(w)*s1*s2` (valid for any real w). Compare in dB to the RBJ oracle.
4. Cross-check the method itself with 3 steady-state sine/Goertzel points per SR (guards a self-consistent measurement bug).
5. Time-domain oracle (cheap, also validates phase): for `fc >= 100 Hz`, the first 256 samples of the double-path SVF IR equal the RBJ DF1 biquad IR to 1e-9 (identical H(z)); `h[0] = m0 + m1*a2 + m2*a3 = b0/a0`.

**IR length drives runtime.** Decay is about `g*k` per sample. Worst case: bell, Q=18, +24 dB, fc=20 Hz, 96 kHz: `g = 6.5e-4`, `k = 0.014`, so N about 2.3M (x1.25 safety = 2.8M). That is cheap in Release -O3 (about 10 ms per frequency set) but must not be multiplied over a big grid.

### Grid (target: whole filter suite in a few seconds at Release -O3 `[VERIFIED: build/CMakeCache.txt:228 "CMAKE_CXX_FLAGS_RELEASE:STRING=-O3 -DNDEBUG"; scripts/build-install.sh:24 "-DCMAKE_BUILD_TYPE=Release"]`)
- Main: SR {44100, 48000, 96000} x type {Bell, LowShelf, HighShelf} x fc {50, 250, 1000, 4000, 12000, 20000} x Q {0.3, 0.7071, 2, 8, 18} x gain {-24, -9, +9, +24} = 1080 configs; M = 24 log-spaced probe frequencies 20 Hz..min(20 kHz, 0.49 fs) plus {fc/2, fc, 2fc} (clipped); cap N at `1<<21`. Estimated about 1G Goertzel steps total, a few seconds `[ASSUMED]`.
- Corner (`[slow]` tag, still in full suite): fc = 20 Hz, SR {44100, 96000}, Q {0.7071, 4}, gain {-12, +12}, 3 types, M = 8, cap `1<<22`.
- BandPass: same grid minus gain; compare only where oracle `> -60 dB`; elsewhere assert `measured <= 1.1*oracle + 1e-6`.
- Provide a `[quick]` subset (one SR, ~20 configs) for the RED/GREEN loop.

### Tolerances (FILT-02 stated tolerance)
| Path | vs | Tolerance | Basis |
|------|----|-----------|-------|
| double IR + Goertzel | RBJ complex eval (double) | 1e-6 dB | Expected error about 1e-9 dB (truncation 1e-9, recursion roundoff) `[ASSUMED]` |
| float `process()` IR + Goertzel | RBJ | **0.01 dB** (stated) | Float I/O rounding is about 6e-8 relative per sample, so expected error about 1e-6 dB; 0.01 dB leaves 3+ orders margin yet still catches float-stored coefficients (~0.3-0.7% error in `1-a1` at 20 Hz/96 kHz, about 0.03-0.06 dB) `[DERIVED]` |
| `EqResponse` | RBJ complex eval | 1e-6 dB | Pure double math |
| `EqResponse` | measured IR | 0.01 dB | Criterion 3 |
Calibration: Wave 0 logs the worst observed error per test; keep at least 10x margin, tighten only if observed error is far below.

### FILT-03 click/zipper/instability design
Probe: sine at `f_in = fc` (where `m1*v1` is largest), `fc` in {100, 1000} Hz, SR {48000, 96000}, Q in {1, 8}; types Bell/LowShelf/HighShelf. Trajectories (dB): linear ramp -24 to +24 over 1 s (48 dB/s); 0.5 Hz LFO +-24 dB (peak 75 dB/s). Discard the first `settleLength` samples.

- **T0 constant-gain control:** with constant gain, K in {1,16,32} outputs are bit-identical (`==`). Catches update-mechanism bugs with zero tolerance.
- **T1 smoothness metric J (K=1 per-sample):** `J = max_n |y[n+1] - 2y[n] + y[n-1]| / (Ypk * (2 - 2cos(w_in)))`, `Ypk = max|y|`. A clean sine gives J = 1; amplitude modulation adds at most about `2*mu/w + (mu/w)^2` with `mu = 0.1151 * |dB change per sample|`. For the slews above and 100 Hz at 48 kHz, `mu/w <= 0.014`, so `J <= ~1.03`. **Assert `J <= 1.1`.** Floor: a step of size `s` adds `s/(Ypk*w^2)`; 100 Hz at 48 kHz detects steps down to about -95 dB re peak.
- **T1b metric self-test (teeth):** add a synthetic step of 1e-3*Ypk to a clean output; J must exceed 1.1 (about 5.9). Without this, a threshold typo passes vacuously.
- **T2 sub-block hold (K=16, 32):** deviation from the K=1 reference `E_K = max|y_K - y_1| / Ypk`; assert `E_K <= 1.5 * delta_K` with `delta_K = 10^(slew_dB_per_sample*K/20) - 1`. This documents the cost of holding: 48 dB/s at 48 kHz gives `delta` about 1.8e-3 (-55 dB) at K=16 and 3.7e-3 (-49 dB) at K=32 `[DERIVED]`. Conclusion for Phase 3: prefer K=1, or interpolate coefficients if K>1 is ever needed; held K=32 fails a strict J test by design.
- **T3 hard-step convergence:** jump gain -24 to +24 (and back) at fixed times with noise input; after `settleLength` the output equals a fresh filter (zero state, same input from the step on) within 1e-7. Proves no residual energy injection from history.
- **T4 stability torture:** 2^20 samples, white noise |x| <= 1, gain uniform random in [-48, +48] dB every sample, fc/Q re-randomized every 64 samples; configs fc in {20, 0.49 fs}, Q in {0.1, 18}, SR {44100, 96000}, all 4 types. Assert every `y` is finite and `|y| <= 1e3`. Bound basis: bell `|m1*v1| <= (A^2-1)|x|` at resonance, so outputs are O(A^2 * small factor); blow-ups are exponential, so 1e3 separates the cases `[ASSUMED]` (calibrate in Wave 0).
- Why TPT passes: states are integrator node voltages, so changing `g,k,m` between samples does not change stored state; energy `E = (v1^2+v2^2)/2` of the analog prototype satisfies `dE/dt = wc*(v1*v0 - k*v1^2)` for any time-varying `wc(t), k(t) > 0` `[DERIVED]` (the discrete claim rests on T3/T4 `[ASSUMED]`). A direct-form biquad's states are past inputs/outputs tied to the old coefficients, and pole sensitivity near z = 1 at low fc is extreme.
- Optional negative control (NOT a gate): per-sample RBJ DF1 recompute under T4 at fc = 20-50 Hz, Q = 18, 96 kHz is expected to produce large errors or non-finite values `[ASSUMED]`, not executed here; keep it as a hidden/informational test and do not depend on it.

### Denormals and silence (Q7)
Recommendation: **snap states to exact 0 when `|s| < 1e-30`** after each update (branchless select), in `double`. Why 1e-30: far above double-subnormal (2.2e-308) so no subnormal can arise from products with coefficients >= ~1e-7; far below any audible level; ~8 orders above FLT_MIN so float outputs stay normal. Do not add DC offsets (breaks exact-zero and unity). Do not touch FPCR in the lib; for reference JUCE does it with `asm volatile("mrs %0, fpcr" : "=r"(fpsr));` and `asm volatile("msr fpcr, %0" : : "ri"(fpsr));` `[VERIFIED: build/_deps/juce-src/modules/juce_audio_basics/buffers/juce_FloatVectorOperations.cpp:1451,1479]`, which `ScopedNoDenormals` in Phase 3's `processBlock` already covers (CLAUDE.md).
Tests (Catch2's main does not set FZ, so subnormals are observable on arm64):
- D1: impulse then zeros (bell fc=1 kHz, Q=2, +12 dB, 48 kHz): within 20k samples every output and state is exactly 0; at every sample `y == 0 || fpclassify(y) == FP_NORMAL` and the same for both states.
- D2: LF extreme (fc=20, Q=18, +24, 96 kHz), 12M samples after the impulse (analytic decay to 1e-30 is `ln(1e30)/(g*k)` = about 7.6M samples, so 12M gives 1.5x margin): never `FP_SUBNORMAL`, ends at exactly 0 (about 0.1 s of compute `[ASSUMED]`).
- D3: fresh state, 1M zeros: output exactly 0, no NaN.
- D4: float subnormal inputs (1e-40f): output finite, states snapped.
- B1 block invariance: 100k noise samples chunked {1, 7, 64, 513, 4096} with sample-indexed gain updates give bit-identical outputs.

## CMake Wiring (Q9)
Consistent with the existing files (`CMakeLists.txt:13-15` sets C++20, standard required, extensions off; `CMakeLists.txt:45-46` uses `target_sources(SidechainEQ PRIVATE src/plugin/PluginProcessor.cpp)` and `target_include_directories(SidechainEQ PRIVATE src)`; `CMakeLists.txt:61` `add_subdirectory(tests)`; `tests/CMakeLists.txt:8-10` builds `sdeq_tests` from an explicit source list with `target_include_directories(sdeq_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)`). Explicit source lists, no globs.
```cmake
# CMakeLists.txt, before add_subdirectory(tests); no JUCE link, no JUCE flags
add_library(sdeq_dsp STATIC src/dsp/Svf.cpp)
target_include_directories(sdeq_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(sdeq_dsp PUBLIC cxx_std_20)
target_compile_options(sdeq_dsp PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)

# tests/CMakeLists.txt
add_executable(sdeq_tests smoke_test.cpp layout_rules_test.cpp monitor_mix_test.cpp
               svf_design_test.cpp svf_response_test.cpp svf_modulation_test.cpp svf_stability_test.cpp)
target_link_libraries(sdeq_tests PRIVATE sdeq_dsp Catch2::Catch2WithMain)
# Phase 3: target_link_libraries(SidechainEQ PRIVATE sdeq_dsp)
```
Flags: **never** `-ffast-math`/`-Ofast`/`-ffinite-math-only` (they let the compiler delete `isfinite`/NaN checks, making FILT-03 assertions vacuous, and change denormal semantics). The JUCE `juce_recommended_*` flags are PUBLIC on `SidechainEQ` only and do not reach `sdeq_dsp` or `sdeq_tests`. Release builds add `-DNDEBUG`, so `assert()` is compiled out: tests must use `CHECK/REQUIRE`, not `assert`. clang's default `-ffp-contract=on` may fuse mul-add: never claim cross-platform bit-exactness (only the 0 dB `y == x` and block-invariance properties, which hold regardless).

## Common Pitfalls

1. **Float coefficients/state at low fc.** `1-a1 ~ g*k` is ~1e-5 at 20 Hz/96 kHz, so float `a1` (ulp 6e-8) mis-sets damping by a fraction of a percent. Store coefficients and states in `double`; float only at the I/O boundary.
2. **Vacuous passes.** Empty grid (assert the config count); `NaN` slips through `!(err > tol)` (write `err <= tol` and check `isfinite`); oracle built from the code under test (keep the oracle in `tests/` and independent); 0 dB tests that a pass-through stub satisfies (pair with +-24 dB anchors); `ctest -R` exits 0 on no match (always `--no-tests=error`).
3. **Catch2 `Approx`.** Default is a relative epsilon with zero margin, so comparing a small dB error against 0 misbehaves. Use `Catch::Matchers::WithinAbs(target, tol)` for dB, accumulate worst error in a local, and `CHECK` once per test with `CAPTURE(worstConfig)`. Never put an assertion macro inside a per-sample loop.
4. **Test runtime from IR length.** `N ~ 20.7/(g*k)`; low fc + high Q + high SR explodes. Size N analytically, cap it, and isolate the 20 Hz corners in `[slow]`.
5. **Wrong Q convention.** Using the BW or S form in the oracle gives multi-dB mismatches that look like filter bugs. Q-form only.
6. **BandPass normalization.** Paper's `m1 = 1` has peak gain Q; the Phase 3 detector wants `m1 = k` (0 dB peak). Fix it now and test `|H(fc)| = 1`.
7. **Shelf `g` depends on A.** A gain-only update on a shelf must recompute `g`, `a1..a3`, not just `m`. Bell must recompute `k` too. Test with a modulation run where only gain changes and compare to a from-scratch design at each sample (design-equivalence test).
8. **`M_PI` / strict mode.** `CMAKE_CXX_EXTENSIONS OFF`: use `std::numbers::pi`.
9. **NaN is sticky.** A recursive state never recovers; sanitize parameters in the lib, and let the Phase 3 processor check block outputs and `reset()`.
10. **fc at fs/2.** `tan` blows up; the 0.49 clamp keeps `g <= 31.8` (63 for a +24 dB high shelf), still fine in double.

## Code Examples (sketch; identifiers per Verified Formulas)
```cpp
// src/dsp/Svf.h
namespace sdeq::dsp {
enum class FilterType { Bell, LowShelf, HighShelf, BandPass };
struct SvfCoeffs { double g{}, k{}, a1{}, a2{}, a3{}, m0{1}, m1{}, m2{}; };
struct SvfState  { double ic1eq{}, ic2eq{}; };

inline double tick (const SvfCoeffs& c, SvfState& s, double x) noexcept {
    const double v3 = x - s.ic2eq;
    const double v1 = c.a1 * s.ic1eq + c.a2 * v3;
    const double v2 = s.ic2eq + c.a2 * s.ic1eq + c.a3 * v3;
    s.ic1eq = 2.0 * v1 - s.ic1eq;
    s.ic2eq = 2.0 * v2 - s.ic2eq;
    if (std::abs (s.ic1eq) < 1e-30) s.ic1eq = 0.0;   // snap-to-zero, no FPCR
    if (std::abs (s.ic2eq) < 1e-30) s.ic2eq = 0.0;
    return c.m0 * x + c.m1 * v1 + c.m2 * v2;
}
// EqResponse.h
inline double magnitudeSquared (const SvfCoeffs& c, double fs, double f) noexcept {
    const double x = std::tan (std::numbers::pi * f / fs) / c.g, x2 = x * x;
    const double nr = c.m0 * (1.0 - x2) + c.m2, ni = x * (c.m0 * c.k + c.m1);
    const double dr = 1.0 - x2,                  di = c.k * x;
    return (nr * nr + ni * ni) / (dr * dr + di * di);
}
}
// tests/dsp_test_utils.h
inline double goertzelMagSq (const std::vector<double>& h, double w) {
    const double c2 = 2.0 * std::cos (w); double s1 = 0, s2 = 0;
    for (double v : h) { const double s0 = v + c2 * s1 - s2; s2 = s1; s1 = s0; }
    return s1 * s1 + s2 * s2 - c2 * s1 * s2;
}
```
Test naming (ctest names equal TEST_CASE names via `catch_discover_tests`; existing style is a lowercase prefix, e.g. `[VERIFIED: tests/monitor_mix_test.cpp:19 TEST_CASE ("monitor mix: mode values match parameter indices")]`). Give every new test the shared prefix `svf` plus one sub-prefix, so each requirement maps to ONE `-R` pattern with no regex alternation (a `|` breaks when copied out of a markdown table): `svf design: ...`, `svf response: ...`, `svf eq response: ...`, `svf modulation: ...` (T0-T4 including the torture test), `svf robust: ...` (D1-D4 denormal/silence, B1 block invariance, stereo isolation). `-R "^svf"` runs the whole filter suite.

## State of the Art

| Old Approach | Current Approach | Impact |
|--------------|------------------|--------|
| RBJ DF1/DF2 biquad with recomputed coefficients | Cytomic TPT SVF (state = node voltages) | Safe per-sample modulation; same H(z) when static |
| Per-block coefficient hold | Per-sample gain-only update (cheap), or interpolate | Removes block-rate zipper |
| FTZ via FPCR everywhere | Snap state in lib + FTZ at the plugin boundary | Testable denormal behavior |

## Assumptions Log

| # | Claim | Section | Risk if Wrong |
|---|-------|---------|---------------|
| A1 | Cytomic PDF text not read verbatim (binary); formulas rest on ARCHITECTURE.md + public implementation + algebra | Verified Formulas | Low: Wave-0 RBJ oracle test fails loudly on any transcription error |
| A2 | Ranges: lib clamp fc `[5, 0.49 fs]`, Q `[0.1, 18]`, gain +-48 dB (UI +-24) | Ranges | Needs Charlie/planner confirmation; affects Phase 3 parameter layout |
| A3 | Numeric thresholds (0.01 dB, 1e-6 dB, J <= 1.1, E_K <= 1.5 delta, |y| <= 1e3, runtime "seconds") are derived, not calibrated by running code | Test Design | Mis-set thresholds cause false failures (loosen after measuring) or weak tests (Wave 0 must log margins) |
| A4 | Naive DF biquad failing under modulation (negative control) | FILT-03 | None: it is optional and not a gate |
| A5 | Discrete TPT stability under arbitrary time-varying g,k (analog energy argument only) | FILT-03 | T3/T4 are the real proof |
| A6 | Per-update cost ~20-40 ns, ~1% core at 96 kHz x 4 bands; "few seconds" suite runtime | Gain update, Grid | Perf budget in Phase 3 |
| A7 | Apple Silicon denormal penalty claims (PITFALLS #10) not verified | Denormals | None: we snap regardless |

## Open Questions

1. **Per-sample vs interpolated sub-block in Phase 3.** Known: per-sample is cheap and T2 quantifies hold-steps. Unclear: measured CPU in Logic. Recommendation: Phase 3 starts with K=1.
2. **Parameter ranges (A2).** Recommend the table above; confirm before Phase 3 freezes parameter IDs.
3. **NaN recovery policy.** Recommend lib sanitizes params only; processor-level `isfinite` check plus `reset()` in Phase 3.
4. **BandPass detector normalization.** 0 dB peak chosen here; Phase 3 may want a different detector gain.

## Environment Availability

| Dependency | Required By | Available | Version | Fallback |
|------------|------------|-----------|---------|----------|
| Apple clang | build | yes | 15.0.0 (clang-1500.3.9.4) | none needed |
| cmake / ninja / ctest | build, tests | yes | `.venv/bin/{cmake,ninja,ctest}` present `[VERIFIED: ls]` | none needed |
| Catch2 (CPM cache) | tests | yes | `build/_deps/catch2-src` present | none needed |
| pdftoppm (poppler) | reading the Cytomic PDF | no | none | not needed; formulas derived and cross-checked |

No blocking missing dependencies.

## Validation Architecture

### Test Framework
| Property | Value |
|----------|-------|
| Framework | Catch2 3.16.1 via CPM, discovered by `catch_discover_tests(sdeq_tests DISCOVERY_MODE PRE_TEST)` `[VERIFIED: tests/CMakeLists.txt:14]` |
| Config file | `tests/CMakeLists.txt` (add sources and link `sdeq_dsp`) |
| Quick run command | `cd /Users/cstautberg/ClaudeProjects/sidechain-dynamic-eq && PATH="$PWD/.venv/bin:$PATH" cmake --build build --target sdeq_tests && .venv/bin/ctest --test-dir build --output-on-failure --no-tests=error -R "^svf"` |
| Full suite command | `cd /Users/cstautberg/ClaudeProjects/sidechain-dynamic-eq && PATH="$PWD/.venv/bin:$PATH" cmake --build build --target sdeq_tests && .venv/bin/ctest --test-dir build --output-on-failure --no-tests=error` |

`--no-tests=error` is required: plain `ctest -R` exits 0 when nothing matches `[VERIFIED: STATE.md:63]`. Build dir is configured Release (-O3 -DNDEBUG).

### Phase Requirements -> Test Map
| Req ID | Behavior | Test Type | Automated Command (append to build step above) | File Exists? |
|--------|----------|-----------|-----------------------------------------------|-------------|
| FILT-01 | Coefficient anchors (bell(fc)=gain, shelf(fc)=gain/2, LS DC, HS Nyquist, BP 0 dB), ranges/clamps, NaN params, 0 dB exact unity, stereo isolation, `h[0]=b0/a0` | unit | `.venv/bin/ctest --test-dir build --output-on-failure --no-tests=error -R "^svf design"` | Wave 0 |
| FILT-02 | Measured IR vs RBJ at 44.1/48/96 kHz (float 0.01 dB, double 1e-6 dB); time-domain IR vs RBJ biquad | unit | `... -R "^svf response"` | Wave 0 |
| FILT-02 (crit. 3) | `EqResponse` vs RBJ and vs measured | unit | `... -R "^svf eq response"` | Wave 0 |
| FILT-03 | T0-T4: control, J smoothness (+ metric self-test), K=16/32 bound, hard-step convergence, torture | unit | `... -R "^svf modulation"` | Wave 0 |
| Crit. 4 | Denormal D1-D4, silence, block invariance B1, stereo isolation | unit | `... -R "^svf robust"` | Wave 0 |

### Sampling Rate
- Per task commit: quick run command (`[quick]` subset).
- Per wave merge: full suite command.
- Phase gate: full suite green (including `[slow]` corners) before `/gsd:verify-work`; suite should finish in seconds.

### Wave 0 Gaps
- [ ] `sdeq_dsp` target and `tests/CMakeLists.txt` wiring (source list + link)
- [ ] `tests/dsp_test_utils.h`: RBJ oracle (complex eval + DF1 biquad), IR runner, Goertzel, `settleLength`, J metric, trajectories
- [ ] Metric self-tests (J flags an injected step) and oracle sanity tests (RBJ anchors: peaking at f0 = gain dB, shelf at f0 = gain/2 dB) written first so the oracle is trusted before it judges the filter
- [ ] Calibration log: record worst observed error per test to confirm 10x margin (resolves A3)
- Framework install: none.

## Security Domain

Applicable ASVS categories (no network, auth, or crypto in this phase):

| ASVS Category | Applies | Standard Control |
|---------------|---------|-----------------|
| V5 Input Validation | yes | Clamp and sanitize all host-supplied parameters (NaN/Inf/out of range) in the lib |
| V2/V3/V4/V6 | no | n/a |

| Pattern | STRIDE | Standard Mitigation |
|---------|--------|---------------------|
| NaN/Inf parameter from host automation poisons recursive state | Denial of service (silent audio loss) | Param sanitization; Phase 3 block-level `isfinite` check plus `reset()` |
| Unbounded/denormal CPU spike on silence | Denial of service | State snap (this phase) plus FTZ in plugin (Phase 3) |
| Real-time violation (alloc/lock/log) in `tick`/`process` | Denial of service | Header-inline noexcept code, no containers or logging in `src/dsp` hot path |

## Sources

### Primary (HIGH)
- RBJ Audio EQ Cookbook, formulas and BLT statement: https://www.w3.org/TR/audio-eq-cookbook/ (WebFetch)
- Project files read this session: ARCHITECTURE.md:50-110,140-180,255-270; PITFALLS.md:135-170,215-250; STATE.md:51-76; REQUIREMENTS.md FILT lines and Out of Scope; CMakeLists.txt; tests/CMakeLists.txt; tests/monitor_mix_test.cpp:1-60; scripts/build-install.sh:20-29; juce_FloatVectorOperations.cpp:1444-1485
- Hand derivations in this session (BLT equivalence, response closed form, pole radius, tick solve)

### Secondary (MEDIUM)
- Public C++ implementation citing Cytomic's paper, formulas quoted identically: https://gist.github.com/hollance/2891d89c57adc71d9560bcf0e1e55c4b
- Cytomic paper (could not be text-extracted): https://cytomic.com/files/dsp/SvfLinearTrapOptimised2.pdf

### Tertiary (LOW)
- None used for recommendations.

## Metadata

**Confidence breakdown:**
- Standard stack / formulas / oracle equivalence: HIGH (three-way agreement plus derivation)
- Architecture and API shape: HIGH (matches ARCHITECTURE.md and existing CMake)
- Test thresholds and runtime: MEDIUM (derived, uncalibrated by execution)
- Pitfalls: HIGH for numeric/test traps, MEDIUM for naive-biquad failure claims

**Research date:** 2026-11-19
**Valid until:** 2026-12-19 (stable domain; the only moving part is Catch2/CMake versions, pinned)
