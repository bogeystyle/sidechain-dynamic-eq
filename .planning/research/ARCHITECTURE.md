# Architecture Research

**Domain:** JUCE AU dynamic EQ with per-band external sidechain keying and spectrum analyzer
**Researched:** 2026-11-17
**Confidence:** MEDIUM-HIGH. Core DSP and threading patterns are well-established (Cytomic SVF paper, JUCE docs/forum conventions, RBJ cookbook), written from established knowledge. No pages were fetched in this run (budget, and context7 MCP needs `/mcp` authorization). Items marked VERIFY should be checked against current JUCE docs in the phase that implements them.

## Standard Architecture

### System Overview

```
┌───────────────────────────────────────────────────────────────────────┐
│ HOST (Logic Pro 11 / auval)                                           │
│   main in (1-2ch)   sidechain in (bus 1, 1-2ch, may be disabled)      │
└──────────┬───────────────────────────┬────────────────────────────────┘
           │ processBlock(AudioBuffer) │
┌──────────▼───────────────────────────▼────────────────────────────────┐
│ PLUGIN WRAPPER (JUCE, plugin/)                                        │
│  ┌──────────────────┐  ┌───────────────────┐  ┌────────────────────┐  │
│  │ PluginProcessor  │  │ APVTS + ParamLayout│  │ State save/restore │  │
│  │ bus layout, glue │  │ stable IDs         │  │ XML + version      │  │
│  └───────┬──────────┘  └─────────┬─────────┘  └────────────────────┘  │
│          │ snapshot (POD)        │ atomics                            │
├──────────▼───────────────────────┼────────────────────────────────────┤
│ DSP CORE (dsp/, std C++ only, offline-testable)                       │
│  ┌──────────────────────────────────────────────────────────────┐     │
│  │ DynamicEqEngine                                              │     │
│  │  ┌─ Band[i] (i = 0..N-1) ────────────────────────────────┐   │     │
│  │  │ key select → DetectorFilter(BP) → LevelDetector(dB)   │   │     │
│  │  │   → GainComputer(thr/ratio/maxcut/knee)               │   │     │
│  │  │   → Ballistics(attack/release) → dynGain_dB           │   │     │
│  │  │ audio path: SVF bell/shelf (gain = static + dynGain)  │   │     │
│  │  └───────────────────────────────────────────────────────┘   │     │
│  └──────────────────────────────────────────────────────────────┘     │
│  EqResponse (magnitude response math, shared with UI)                 │
├───────────────────────────────────────────────────────────────────────┤
│ AUDIO -> UI TRANSPORT (lock-free)                                     │
│  SPSC sample FIFO x3 (main-in/out, sidechain)   atomic<float> GR[band]│
├───────────────────────────────────────────────────────────────────────┤
│ UI (message thread, ui/)                                              │
│  Timer(30-60Hz) → drain FIFO → window+FFT → smooth → paint            │
│  EqCurveView (EqResponse + live GR) | SpectrumView | band controls    │
└───────────────────────────────────────────────────────────────────────┘
```

### Component Responsibilities

| Component | Responsibility | Typical Implementation |
|-----------|----------------|------------------------|
| PluginProcessor | Bus layout, prepare/process glue, state, latency/tail | `juce::AudioProcessor`; owns APVTS, engine, FIFOs |
| ParameterLayout | Declares all params with stable IDs | `createParameterLayout()` free function |
| ParamSnapshot | Plain struct of per-band params, read once per block | POD built from cached `std::atomic<float>*` |
| DynamicEqEngine | Runs N bands over main + key buffers | Pure C++; no JUCE types; takes `float* const*` pointers |
| Band | One detector chain + one audio filter | Struct of the pieces below |
| DetectorFilter | Band-limits the key signal | Cytomic SVF band-pass, fixed gain (not modulated) |
| LevelDetector | Key → level in dB | Peak (abs, with its own release) or RMS (one-pole on x²), then `20*log10` with floor |
| GainComputer | dB level → desired dB change | Threshold/ratio/knee, clamped by max cut |
| Ballistics | Attack/release smoothing in the dB domain | One-pole with two coefficients, `exp(-1/(t*fs))` |
| AudioFilter | Bell / low shelf / high shelf with modulated gain | Cytomic SVF (TPT) with `m0,m1,m2` mix |
| EqResponse | Complex magnitude of bell/shelf for the curve view | Analytic formula, shared by tests and UI |
| SpectrumAnalyzer | FFT, window, averaging, dB mapping | `juce::dsp::FFT` (or kissfft) on the UI thread |
| LockFreeFifo | SPSC audio → UI sample transfer | `juce::AbstractFifo` + preallocated `std::vector<float>` |
| UI views | Curve, spectrum, band controls, meters | `juce::Component` + `juce::Timer` |

## Recommended Project Structure

```
sidechain-dynamic-eq/
├── CMakeLists.txt              # juce_add_plugin(... FORMATS AU), juce via FetchContent/submodule
├── cmake/                      # toolchain helpers (CLT-only vs Xcode generator)
├── dsp/                        # STATIC lib "sdeq_dsp": std C++17 only, NO juce headers
│   ├── Svf.h / Svf.cpp         # Cytomic TPT SVF: bandpass, bell, shelves
│   ├── EqResponse.h            # analytic magnitude (UI + tests)
│   ├── LevelDetector.h
│   ├── GainComputer.h
│   ├── Ballistics.h
│   ├── Band.h                  # detector + gain chain + audio filter
│   ├── DynamicEqEngine.h/.cpp  # N bands, key routing, GR outputs
│   └── Params.h                # BandParams, EngineParams (POD)
├── plugin/                     # JUCE glue (links juce_audio_processors, sdeq_dsp)
│   ├── PluginProcessor.h/.cpp
│   ├── ParameterLayout.h/.cpp  # IDs as constexpr string_view in ParamIds.h
│   ├── ParamIds.h
│   └── AudioToUiBus.h          # FIFOs + atomics (RT-safe)
├── ui/                         # JUCE gui (juce_gui_basics)
│   ├── PluginEditor.h/.cpp
│   ├── EqCurveView.h/.cpp
│   ├── SpectrumView.h/.cpp
│   ├── SpectrumAnalyzer.h/.cpp # FFT; no juce::Graphics dep, testable
│   └── BandControls.h/.cpp
├── tests/                      # Catch2 or doctest; links sdeq_dsp only (no JUCE, no DAW)
│   ├── test_svf.cpp  test_detector.cpp  test_gain_computer.cpp
│   ├── test_engine_sidechain.cpp   # key-driven cut on synthetic signals
│   └── test_param_ids.cpp          # golden list of IDs (guards saved sessions)
├── scripts/                    # build, install to ~/Library/Audio/Plug-Ins/Components, auval
└── .github/workflows/          # macOS runner build + tests + auval
```

### Structure Rationale

- **dsp/ without JUCE:** tests build in seconds, no AU/Xcode needed, and it proves the DSP independently of host problems. This directly supports the "automated offline DSP tests" requirement. Interface is raw `float* const*` + sample count so no `AudioBuffer` leaks in.
- **plugin/ vs ui/ split:** the processor must never include editor headers. The editor reads from `AudioToUiBus` and the APVTS only.
- **Only one-way dependencies:** `ui -> plugin -> dsp`; `dsp` depends on nothing. `EqResponse` lives in dsp so the drawn curve is guaranteed to match the audio filter math.

## Architectural Patterns

### Pattern 1: Bus layout that Logic accepts

**What:** Main in/out are same-width mono or stereo; sidechain is input bus index 1, either disabled, mono, or stereo.
**When to use:** Always (Core Value depends on this).
**Trade-offs:** Rejecting mono->stereo keeps logic simple; Logic still loads it on mono tracks as mono/mono.

```cpp
PluginProcessor::PluginProcessor()
  : AudioProcessor(BusesProperties()
      .withInput ("Input",     juce::AudioChannelSet::stereo(), true)
      .withOutput("Output",    juce::AudioChannelSet::stereo(), true)
      .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)) // MUST be 2nd input
{}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
  const auto mainOut = l.getMainOutputChannelSet();
  const auto mainIn  = l.getMainInputChannelSet();
  if (mainOut != juce::AudioChannelSet::mono() &&
      mainOut != juce::AudioChannelSet::stereo()) return false;
  if (mainIn != mainOut) return false;
  const auto sc = l.getChannelSet(true, 1);            // input bus 1
  return sc.isDisabled() || sc == juce::AudioChannelSet::mono()
                         || sc == juce::AudioChannelSet::stereo();
}
```

In `processBlock`: `auto main = getBusBuffer(buffer, true, 0); auto sc = getBusBuffer(buffer, true, 1);` Check `getBus(true,1)->isEnabled()` (and channel count > 0) on every block; if not enabled, all bands with `source=External` silently fall back to Internal key (or key = silence; recommend fallback to internal, and show "no sidechain" in UI). Mono sidechain: use channel 0 for both detector channels. Do not process the sidechain bus as output; leave its channels untouched. Test sets: stereo+stereo SC, stereo+disabled SC, mono+mono SC, mono+disabled. Note the plugin buffer holds max(in,out)+sidechain channels, so index by bus, not by raw channel number. VERIFY: whether Logic asks for the sidechain enabled by default; declare `true` and confirm in Logic + `auval` (auval does not exercise the sidechain).

### Pattern 2: Per-band chain with dB-domain control and shared gain across channels

**What:** One detector per band, linked across L/R (use max or power-sum of channels), producing one `dynGain_dB` applied identically to both channels' audio filters. Keeps stereo image stable.
**When to use:** Default. Per-channel (unlinked) detection can be an optional later toggle.
**Trade-offs:** Linked detection cannot duck only one side; that is normal for EQ-style dynamics.

```
key(L,R) → BP SVF (fc, Q of band) → |x| or x² → level_dB
   → gain computer: over = level_dB - thr
        ratio mode:  target = -(over)*(1 - 1/ratio) (over>0, soft knee)
        clamp:       target = max(target, -maxCut_dB)
   → ballistics (attack when target falling, release when rising), in dB
   → gain_dB = bandStaticGain_dB + dyn_dB
   → recompute SVF mix coeffs (every K=16..32 samples) → audio SVF(L), SVF(R)
```

Design choice: the user "max cut" parameter doubles as the band's dynamic range. Modelling as "band gain moves from 0 (or static gain) toward static gain minus range" is the most intuitive for a masking tool. Also record `dyn_dB` (smoothed) into the GR atomic for the meter.

### Pattern 3: Filter topology — Cytomic TPT SVF for the audio path

**What:** Use Andrew Simper's trapezoidal-integrated SVF (Cytomic "SvfLinearTrapOptimised2") for the audio-path bell and shelves, not direct-form RBJ biquads.
**Why:** Its state variables (ic1eq, ic2eq) are node voltages, so changing coefficients mid-stream does not inject energy or produce large transients/zipper noise; it stays stable under per-sample modulation of gain, and the response matches the analog prototype (no frequency warping near Nyquist from the bilinear transform beyond prewarp). Direct form I/II biquads can click or go briefly unstable when coefficients change fast (a dynamic EQ changes gain every sample by definition); fixes (transposed DF2, interpolating coefficients) are patchy. Cost: about 2 mults more per sample than a biquad, irrelevant for 2-4 bands.
**When to use:** Audio path always. Detector band-pass can use the same SVF (BP output, `m` mix = band-pass) so one implementation covers both and is tested once. RBJ formulas remain useful as an independent reference in tests (compare magnitude responses at static settings).

Coefficients (A = 10^(gain_dB/40), g = tan(pi*fc/fs), k = 1/Q):

| Type | g | k | m0 | m1 | m2 |
|------|---|---|----|----|----|
| Bell | tan(pi fc/fs) | 1/(Q*A) | 1 | k*(A²-1) | 0 |
| Low shelf | tan(pi fc/fs)/sqrt(A) | 1/Q | 1 | k*(A-1) | A²-1 |
| High shelf | tan(pi fc/fs)*sqrt(A) | 1/Q | A² | k*(1-A)*A | 1-A² |

Shared: `a1 = 1/(1+g(g+k)); a2 = g*a1; a3 = g*a2`. Per sample: `v3=x-ic2eq; v1=a1*ic1eq+a2*v3; v2=ic2eq+a2*ic1eq+a3*v3; ic1eq=2*v1-ic1eq; ic2eq=2*v2-ic2eq; y=m0*x+m1*v1+m2*v2`. (Check against the Cytomic paper `SvfLinearTrapOptimised2.pdf` when implementing; a test comparing to the RBJ magnitude response catches transcription errors.) Static params (fc, Q) only recompute `g,k,a1..a3` on change; gain modulation recomputes only A-dependent terms. `tan` and `pow` are the costly parts: update on sub-blocks of 16-32 samples, with dB-domain ballistics running per-sample (or compute gain per sub-block and let SVF state continuity absorb the steps). Clamp fc to < 0.49*fs and Q to a sane range.

### Pattern 4: Parameters as stable IDs + per-block snapshot

**What:** `AudioProcessorValueTreeState` with a free `createParameterLayout()`. IDs are `juce::ParameterID{ "b1_freq", 1 }` (version hint 1 for AU). Never rename or reuse an ID once a session has been saved; add new params with a higher version hint (`2`) so AU hosts treat them as new.
**Rules:**
- Scheme: `b{n}_{freq|q|gain|type|thr|ratio|maxcut|atk|rel|src|enable}`. Define all in `ParamIds.h`; golden test asserts the list.
- Cache `std::atomic<float>*` from `apvts.getRawParameterValue()` in the constructor; build a `ParamSnapshot` at the top of `processBlock`; hand to `engine.setParams()`. No string lookups on the audio thread.
- Smoothing: freq/Q/static gain use `juce::SmoothedValue` (or a one-pole in the core) so automation does not zipper; threshold/ratio/time constants can change per block (they feed the dB-domain follower, which smooths by nature). Choice parameters (type, source) switch at block boundaries; changing filter type should reset or crossfade nothing for v1 (SVF is robust).
- Log skew for freq (20-20k) and attack/release via `NormalisableRange` with skew/mapping; use `AudioParameterFloatAttributes` with a label and string-from-value for AU display.
- Params are exposed to Logic automation: keep the count modest (~10 per band x 4 = 40) and name them with a band prefix.

### Pattern 5: Audio-thread to UI transport (no locks, no allocation)

**What:** Three kinds of data cross threads, each with its own mechanism.

| Data | Mechanism | Writer | Reader |
|------|-----------|--------|--------|
| Spectrum samples (main pre/post, sidechain) | SPSC FIFO of floats, `juce::AbstractFifo` + preallocated buffer (size >= 4 x FFT size) | `processBlock` pushes mono-summed samples; drop on overflow | UI timer pulls a frame at a time |
| Gain-reduction per band | `std::atomic<float>` per band (relaxed store/load) | audio thread, once per block | UI timer |
| Params for drawing | APVTS (`ParameterAttachment` / listeners) | message thread | message thread |

```cpp
struct SampleFifo {
  juce::AbstractFifo fifo{ 1 << 15 };
  std::vector<float> data = std::vector<float>(1 << 15);   // sized in ctor, never in RT
  void push(const float* x, int n) {            // audio thread
    int s1,n1,s2,n2; fifo.prepareToWrite(n,s1,n1,s2,n2);
    std::copy(x,x+n1,data.begin()+s1); std::copy(x+n1,x+n1+n2,data.begin()+s2);
    fifo.finishedWrite(n1+n2);                  // drops excess silently if full
  }
  int pull(float* dst, int n) { /* prepareToRead/finishedRead on UI thread */ }
};
```

FFT runs on the UI timer callback (30-60 Hz) or a low-priority background thread, never in `processBlock`. Pipeline: pull samples into a ring of FFT size (e.g. 4096), Hann window, `juce::dsp::FFT::performFrequencyOnlyForwardTransform`, convert to dB, apply attack/release smoothing across frames, map to log-frequency path for painting. Use one analyzer instance per source (main, sidechain). Pre-allocate everything in the constructor/`prepareToPlay` (sample rate dependent bin mapping). Use `juce::Timer` for repaint (cheaper than constantly calling `repaint()` from other threads); consider `juce::VBlankAttachment` for smooth paint. Peak GR meters can use a ballistic in the UI (decay) so single-block atomics don't flicker.

Anti-requirement: the editor may not exist while audio runs; FIFOs and atomics live in the processor, and writes continue regardless (cheap).

### Pattern 6: Latency, tail, state

- Latency: `setLatencySamples(0)`; minimum-phase IIR filters have none. Do not add lookahead in v1 (a lookahead would require latency compensation and conflicts with the zero-latency goal).
- Tail: `getTailLengthSeconds()` return 0.0 (IIR ring-out is negligible; optionally the longest release). Make `acceptsMidi() == false`, `producesMidi() == false`, `isMidiEffect() == false`.
- State: `getStateInformation`: `auto state = apvts.copyState(); state.setProperty("stateVersion", 1, nullptr); copyXmlToBinary(*state.createXml(), dest);` `setStateInformation`: `getXmlFromBinary` -> check `hasTagName(apvts.state.getType())` -> `apvts.replaceState(juce::ValueTree::fromXml(*xml))`. Add migration code keyed on `stateVersion` once the first param change happens. Store editor size as a non-parameter property in the same tree.
- Defaults: all bands enabled=false or neutral (0 dB gain, threshold well above signal) so inserting the plugin is transparent. Handle `numSamples == 0`, `prepareToPlay` sample-rate changes (rebuild SVF/ballistic coefficients), and use `juce::ScopedNoDenormals` plus flush-to-zero on SVF state.
- Bypass: expose the standard bypass via `getBypassParameter()` or keep host-managed; verify behavior in Logic.

## Data Flow

### Audio flow (per block)

```
Host buffer ──getBusBuffer(0)──► main[L,R] ───────────────┐
            └─getBusBuffer(1)──► sc[L,R] (maybe disabled)  │
                                                           ▼
 ParamSnapshot ─► DynamicEqEngine.process(main, sc, n)
      for each band b:  key = (src[b]==External && scEnabled) ? sc : main
          detector chain → dyn_dB[b] ──► atomic GR[b]
      audio: main → band0 SVF → band1 SVF → ... (series, in place)
                                                           │
 push mono(main_in) & mono(main_out) & mono(sc) ──► SampleFifo x3 (lock-free)
```

Detector always reads the **pre-EQ** key (main input as received, not the filtered chain output) so bands do not interact through the detector; document this choice.

### UI flow

```
Timer tick ► SampleFifo.pull ► window+FFT ► smooth ► SpectrumView.paint
          ► atomic GR[b] load ► EqCurveView.paint(EqResponse(params) + GR offset)
Param edit (mouse/drag) ► apvts parameter (message thread) ► atomics ► next block snapshot
```

### Key Data Flows

1. **Sidechain keying:** Host sidechain bus -> `getBusBuffer(.,true,1)` -> per-band BP detector -> gain computer -> modulates only that band's audio filter.
2. **Parameters:** UI/host automation -> APVTS -> atomics -> per-block `ParamSnapshot` -> engine (smoothed).
3. **Visualization:** audio thread writes (FIFO, atomics) -> UI thread reads; never the reverse.

## Scaling Considerations

| Scale | Architecture Adjustments |
|-------|--------------------------|
| 2-4 bands, stereo, 44.1-96 kHz | Everything per-sample is fine; no SIMD needed |
| 8+ bands or oversampling | Sub-block coefficient updates (K=32), SIMD across channels, precomputed `pow` tables |
| Large UI | Cache spectrum paths, drop FFT to 30 Hz, avoid per-frame allocations |

### Scaling Priorities

1. **First bottleneck:** `tan`/`pow` per sample from gain modulation. Fix with sub-block updates.
2. **Second bottleneck:** UI repaint cost of the spectrum path. Fix by decimating bins and caching the `juce::Path`.

## Anti-Patterns

### Anti-Pattern 1: RBJ biquad with per-sample gain modulation
**What people do:** recompute RBJ coefficients each sample for a dynamic band.
**Why it's wrong:** DF1/DF2 states are not coefficient-change-safe; produces clicks or instability on fast modulation.
**Do this instead:** Cytomic SVF (Pattern 3). Keep RBJ only as a test oracle.

### Anti-Pattern 2: FFT or allocation in processBlock
**What people do:** run the FFT in the audio callback or `push_back` to a vector.
**Why it's wrong:** unbounded time, glitches in Logic.
**Do this instead:** FIFO out; FFT on the UI thread (Pattern 5).

### Anti-Pattern 3: Editor-owned DSP state
**What people do:** analyzer/meters live in the editor.
**Why it's wrong:** state lost when the editor closes; thread races.
**Do this instead:** processor owns FIFOs/atomics; editor is a pure reader.

### Anti-Pattern 4: Detector fed from the EQ'd signal
**What people do:** key from the post-EQ output.
**Why it's wrong:** feedback-like interactions between bands and hard-to-predict thresholds.
**Do this instead:** key from pre-EQ input or sidechain.

### Anti-Pattern 5: Renaming parameter IDs
**What people do:** tidy up IDs later.
**Why it's wrong:** breaks saved Logic sessions and automation lanes.
**Do this instead:** golden-ID test; version hints for additions; deprecate rather than rename.

### Anti-Pattern 6: Detector depends on audio-path gain
**What people do:** band-pass detector tracks the modulated gain or post-cut level.
**Why it's wrong:** level detection loops on itself and chatters.
**Do this instead:** detector filter is static (fc,Q only), driven by the key only.

## Integration Points

### External Services

| Service | Integration Pattern | Notes |
|---------|---------------------|-------|
| Logic Pro sidechain | Bus 1 input, host-routed via Side Chain menu | Only real test is manual in Logic; `auval` does not drive it. Cache issue: reset in Plug-In Manager or bump version/manufacturer code. |
| auval | `auval -v aufx <subtype> <mfr>` after install | Must pass with sidechain disabled and enabled layouts; need unique 4-char codes (`PLUGIN_CODE`, `PLUGIN_MANUFACTURER_CODE`, uppercase first letter for manufacturer) |
| JUCE build | CMake `juce_add_plugin(FORMATS AU AU_MAIN_TYPE kAudioUnitType_Effect IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE)` | CLT-only (no Xcode) AU build is unproven; Phase 1 spike. VERIFY JUCE 8 AU requirements (needs Xcode frameworks/`AudioUnit` SDK headers). |

### Internal Boundaries

| Boundary | Communication | Notes |
|----------|---------------|-------|
| plugin ↔ dsp | direct calls, POD structs, raw float pointers | No JUCE types in dsp; tests link only dsp |
| audio thread ↔ UI | SPSC FIFO + atomics | One-way (audio writes) |
| UI ↔ parameters | APVTS attachments | Message thread only |
| EqResponse ↔ audio filter | same coefficient formulas | One source of truth, tested against RBJ |

## Suggested Build Order (dependencies)

1. **Build/AU spike (no DSP):** CMake + JUCE, empty AU effect with main stereo + sidechain bus (Pattern 1 layout), install, `auval`, verify the Side Chain menu in Logic, pass-through audio. Depends on nothing; de-risks the biggest unknown. Gate for everything else.
2. **DSP core skeleton + test harness:** `dsp/` lib, Catch2 via CTest, `Svf` (bell/shelf/BP) with response tests vs RBJ. Independent of the plugin; can proceed in parallel with 1 if desired.
3. **Detector + gain computer + ballistics + Band:** unit tests on synthetic signals (steady tone, bursts: threshold, ratio, max-cut, attack/release timing). Depends on 2 (BP detector).
4. **DynamicEqEngine with key routing:** N bands, internal/external source, sidechain-driven cut tests (key tone in band cuts; key tone out of band does not). Depends on 3.
5. **Parameters + processor wiring:** `ParamIds`, layout, snapshot, state save/restore, smoothing, golden-ID test; replace pass-through with engine. Depends on 1 + 4. First audible, Logic-testable dynamic EQ (generic UI via `GenericAudioProcessorEditor` is enough).
6. **Audio→UI bus:** FIFOs + GR atomics (RT-safe, unit tested for wrap-around and overflow). Depends on 5.
7. **UI:** EqCurveView (`EqResponse` + GR overlay), band controls, then SpectrumAnalyzer + SpectrumView (main + sidechain). Depends on 5 and 6; curve first (pure params), spectrum second.
8. **Hardening + portfolio:** `auval` matrix, Logic/GarageBand checks, denormals/edge cases (0-sample blocks, sample-rate change, mono), CI, README/screenshots/audio demo.

Phase split suggestion at natural testing points: [1] / [2-4] / [5] / [6-7] / [8].

## Research Flags

- Step 1 (build spike): needs deeper phase-specific research (CLT-only AU build, signing of unsigned AU on Apple Silicon, JUCE version/AU-sidechain defaults).
- Steps 2-4: standard patterns, low research need; verify SVF coefficient transcription against the Cytomic PDF.
- Step 6-7: standard, but check the current JUCE `AbstractFifo`/`dsp::FFT` APIs and chosen paint approach (`Timer` vs `VBlankAttachment`).

## Sources

- Cytomic (Andrew Simper), "Solving the continuous SVF equations using trapezoidal integration and equivalent currents" and `SvfLinearTrapOptimised2.pdf` (cytomic.com technical papers) - training knowledge, not re-fetched; MEDIUM-HIGH
- Robert Bristow-Johnson, "Audio EQ Cookbook" (reference/oracle for tests) - MEDIUM-HIGH
- JUCE docs: `AudioProcessor::BusesProperties`, `isBusesLayoutSupported`, `AudioProcessorValueTreeState`, `AudioProcessorValueTreeState::ParameterLayout`, `juce::ParameterID`, `AbstractFifo`, `dsp::FFT`, `Timer` - training knowledge; VERIFY against current docs
- PROJECT.md (Logic sidechain facts from JUCE forum research already gathered)

---
*Architecture research for: JUCE AU dynamic EQ with sidechain and spectrum analyzer*
*Researched: 2026-11-17*
