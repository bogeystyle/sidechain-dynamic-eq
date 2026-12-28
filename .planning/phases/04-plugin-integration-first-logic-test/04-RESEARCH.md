# Phase 4: Plugin Integration & First Logic Test - Research

**Researched:** 2026-11-24
**Domain:** JUCE 9.0.5 AUv2 wrapper behavior, APVTS parameters/state, pluginval/auval, offline AudioProcessor tests, Logic Pro 11 manual protocol
**Confidence:** MEDIUM-HIGH (JUCE/AU behavior read from the pinned source; Logic's bypass behavior is only forum-evidence)

<user_constraints>
## User Constraints (from CONTEXT.md)

No CONTEXT.md exists: Charlie chose to plan without discuss-phase. The planner picks defaults and lists them for Charlie's review (see "Defaults to list for Charlie" in Summary). Project rules from `.claude/CLAUDE.md` apply as locked: TDD for DSP, no allocation/locks/logging on the audio thread, one phase at a time, AUv2 via JUCE 9.0.5, CMake + Ninja, Catch2.

### Deferred Ideas (OUT OF SCOPE)
MON-01/02 (Phase 5), MON-03/04 and meters (Phase 6), UI-* (Phase 7). Phase 4 uses JUCE's `GenericAudioProcessorEditor`.
</user_constraints>

<phase_requirements>
## Phase Requirements

| ID | Description | Research Support |
|----|-------------|------------------|
| HOST-07 | Zero latency, zero tail | AU wrapper reads `getTailLengthSeconds()` / `getLatencySamples()` directly (AU_1.mm:1206-1231); processor already returns 0.0 tail; add a test + auval check |
| DYN-05 | External band with no sidechain: no NaN/garbage | Wrapper zero-fills an unconnected bus (AU_1.mm:1532-1535); engine already null-safe; decisions D1-D4 below |
| CTRL-01 | Automatable, stable IDs | AU param ID = hash of string ID (AU_1.mm:2448-2460); golden test locks IDs, hashes, ranges, choices |
| CTRL-02 | State save/restore | APVTS XML + version attribute; `replaceState` semantics read from source |
| CTRL-03 | Global bypass + output gain | `getBypassParameter()` path (AU_1.mm:2192-2207, `else if (bypassParam == nullptr && isBypassed) { juceFilter->processBlockBypassed (...) }`); crossfade bypass, zero latency |
| CTRL-04 | Smoothed params, RT-safe | Control-rate grid anchored to a global sample counter keeps block-size invariance |
| QUAL-02 | Offline processBlock tests for 4 layouts | Link `sdeq_tests` against the `SidechainEQ` shared-code target |
| QUAL-03 | pluginval strictness >= 5 | v1.0.4 release binary; needs Charlie's approval to download |
</phase_requirements>

## Project Constraints (from CLAUDE.md)

- Real-time safety: no allocation, locks or logging on the audio thread. `os_log` stays out of `processBlock`.
- TDD for DSP code; each phase ends in something testable; one phase at a time; subagent spend well under 1M tokens.
- Use `ctest --no-tests=error` whenever a `-R` filter must match something (STATE.md Phase 1 decision).
- Phase work goes through a draft GitHub PR; merging needs Charlie's OK (STATE.md).

## Summary

The engine from Phase 3 is the finished DSP; Phase 4 is a thin, RT-safe shell around it plus the evidence work (pluginval, golden test, Logic protocol). The decisive source-level facts: (1) the JUCE AU wrapper never hands the plugin a "missing" sidechain. If the host does not connect the bus, the wrapper zero-fills it (AU_1.mm:1532-1535, `audioBuffer.clearInputBus (busIdx, (int) nFrames);`), so the key is silence, and a "disabled" bus only occurs when a host (pluginval, tests) calls `setBusesLayout` with `AudioChannelSet::disabled()`. (2) Logic with Side Chain = None feeds the track's own audio (Phase 1, verified by ear), so an external band is self-keyed there for free. Therefore `NoKeyPolicy::UseInternal` (the existing default) makes "no key" sound identical in Logic and in hosts that disable the bus. Do not auto-switch to internal when the key is merely silent: that would make a band duck on its own track whenever the vocal pauses.

(3) AU parameter IDs are `String::hashCode()` of the string ID (not the index), so IDs are stable as long as the strings never change. Continuous params are reported to the host normalized 0..1, so changing a range later silently re-interprets saved automation; the golden test must lock ranges, skews, step counts and choice lists, not only IDs. (4) With `getBypassParameter()` implemented, the wrapper always calls `processBlock` and forwards the host's bypass property to the parameter; it never calls `processBlockBypassed` (AU_1.mm:2196-2205). Forum reports say Logic ignores the AU bypass property and simply stops processing (2019, old Logic X), so the plugin's own `bypass` parameter is the CTRL-03 deliverable and Logic's own bypass button must be recorded, not relied on.

**Primary recommendation:** Build `SidechainEQAudioProcessor` as: APVTS (55 params, IDs below) -> control-rate (16-sample) smoothing grid anchored to a global sample counter -> `DynamicEqEngine::process` in 16-sample chunks with fixed-size scratch -> per-sample output-gain and bypass crossfade. Link the same `SidechainEQ` shared-code target into `sdeq_tests` for offline tests. Get pluginval v1.0.4 behind a human checkpoint.

**Defaults to list for Charlie's review (planner decisions, all `[ASSUMED]` as product choices):**
1. D1 no-key policy `UseInternal`, not a user parameter in v1. 2. D2 key present iff sidechain bus enabled with >0 channels; silent key = no reduction. 3. D3 no "key identical to main" detection in DSP (diagnostic atomics only). 4. D4 IN-03: no detector reset on key-presence flips; tests decide. 5. All four bands off by default, default freqs 100/400/2500/8000 Hz. 6. `monitor` parameter kept (ID frozen). 7. Band enable/disable fades over ~5 ms (small `Band` change). 8. Parameter ranges as in the table below.

## Architectural Responsibility Map

| Capability | Primary tier | Secondary | Rationale |
|------------|-------------|-----------|-----------|
| Bus negotiation, zero-fill of unconnected key, bypass property to param | JUCE AU wrapper | Logic | Source: AU_1.mm; plugin only declares layouts |
| Which key the engine sees (present / silent / absent) | Processor (audio thread) | Engine | Presence rule D2; engine only knows `key==nullptr` vs samples |
| Param to engine mapping, smoothing, bypass crossfade, output gain | Processor (audio thread) | - | Keeps `sdeq_dsp` framework-free |
| EQ + detector + ballistics | `sdeq_dsp` engine | - | Already tested in Phases 2-3 |
| State XML, version, defaults for missing params | Processor (message thread) | APVTS | `setStateInformation` runs off the audio thread |
| Diagnostics log of what Logic sends | Processor atomics + message-thread logger | - | Logging must stay off the audio thread |
| Validation | Catch2 (offline), pluginval, auval, Logic (manual) | - | auval cannot drive a real sidechain |

## Standard Stack

### Core (all already pinned in the repo)
| Library | Version | Purpose | Source |
|---------|---------|---------|--------|
| JUCE | 9.0.5 | AU wrapper, APVTS, `AudioProcessor`, generic editor | `CPMAddPackage(NAME JUCE ... GIT_TAG 9.0.5` [VERIFIED: CMakeLists.txt:20] |
| Catch2 | 3.16.1 | Offline tests | `CPMAddPackage("gh:catchorg/Catch2@3.16.1")` [VERIFIED: tests/CMakeLists.txt:1] |
| `sdeq_dsp` | in repo | Engine static lib | CMakeLists.txt:63 |

### Supporting
| Tool | Version | Purpose | When |
|------|---------|---------|------|
| pluginval | v1.0.4 (2024-12-04) | QUAL-03 | Phase gate; download needs approval |
| auval | system 1.10.0 | AU validation | `scripts/verify-au.sh` after each plugin-affecting plan |
| python3 (stdlib only) | system | Optional test-WAV generator and Goertzel analysis | In-Logic protocol, optional |

**Installation:** none for libraries. `.venv` provides cmake 4.4.5 and ninja.
**Package provenance:** no new registry packages (npm/pip/crates) are introduced.

## Package Legitimacy Audit

| Package | Registry | Verdict | Disposition |
|---------|----------|---------|-------------|
| (none) | - | n/a | No new registry packages. JUCE and Catch2 were approved and pinned in Phase 1. |

**Non-registry artifact needing human approval:** pluginval v1.0.4, official Tracktion GitHub release `pluginval_macOS.zip`, 9,202,795 bytes (about 9.2 MB), URL `https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_macOS.zip` [VERIFIED: api.github.com/repos/Tracktion/pluginval/releases/latest, tag v1.0.4, published 2024-12-04]. Not installed on this machine (checked `command -v pluginval`, `/Applications`, `~/Downloads`). Planner must add a `checkpoint:human-verify` task. What to ask Charlie: "OK to download pluginval_macOS.zip (9.2 MB) from the official Tracktion GitHub release into a fresh directory `tools/pluginval/` (gitignored), record its SHA-256, and run it against the installed .component?" Fallback if declined: build from source (pulls a second JUCE clone, slow; not recommended).

## Architecture Patterns

### System Architecture Diagram

```
Logic Pro (Side Chain menu: track | None)
   | AU render: input elt 0 = main, input elt 1 = sidechain
   v
JUCE AU wrapper (JuceAU::Render)
   pull each input; failed pull -> bus zeroed;  None => Logic itself supplies track's own audio
   host BypassEffect -> bypassParam->setValueNotifyingHost  (processBlockBypassed NOT called)
   v
SidechainEQAudioProcessor::processBlock (audio thread, no alloc/lock/log)
   main  = getBusBuffer(buffer,true,0)
   key   = getBusBuffer(buffer,true,1) ; numKey = bus enabled ? channels : 0
   probe: relaxed atomics {keyState, keyCh, mainCh}   (no logging here)
   for each chunk aligned to a global 16-sample grid:
      control tick -> read APVTS atomics -> one-pole smoothers -> Band params -> engine.setBandParams
      copy dry (fixed array) -> engine.process(main, key, numKey)  [NoKeyPolicy::UseInternal]
      per sample: out = lerp(wet*outGain, dry, bypassMix)   (bypassMix==1 -> exact dry copy)
   monitor override (existing Phase 1 applyMonitor) before output gain
   v
Message thread: KeyProbeLogger (Timer, started only from createPluginFilter) logs on change
```

### Recommended structure
```
src/plugin/ParameterLayout.{h,cpp}   # pure createParameterLayout(), IDs as constexpr string_views
src/plugin/ParamMap.h                # APVTS values -> BandParams (pure, unit-testable)
src/plugin/Smoothing.h               # one-pole control-rate smoother, snap-to-target
src/plugin/PluginState.{h,cpp}       # toXml/fromXml, kStateVersion, missing-param defaults
src/plugin/KeyProbe.{h,cpp}          # atomics + message-thread logger
tests/golden/params.golden           # checked-in dump of IDs, hashes, ranges
tests/plugin_*.cpp                   # see Validation Architecture
```

### Pattern 1: control-rate grid anchored to a global counter (CTRL-04 + block-size invariance)
**What:** smoothers and `setBandParams` run only when `tickPhase_ == 0`, where `tickPhase_` counts samples since prepare, modulo 16, carried across blocks. Chunk length = `min(remaining, 16 - tickPhase_)`.
**Why:** the engine is already bit-identical for any block split (Phase 3). With a grid independent of the host block boundary, the whole plugin is bit-identical for any split, provided parameter targets are constant (or change at the same sample index). Do not use `SmoothedValue::skip(n)` (its closed-form step differs in rounding from n single steps); call per-sample or per-tick consistently.
**Cost (estimated, `[ASSUMED]`, measure in a Wave 0 micro-benchmark):** per tick up to 8 SVF designs (4 bands x audio + detector). At 3000 ticks/s that is a few ms/s of CPU only while a parameter moves; unchanged params make `Band::setParams` a no-op (Band.h:36 comment: "setParams() with unchanged (sanitized) values is a no-op"). Per-sample coefficient updates would be about 16x that and are not needed: smoothing times are >= 5 ms. Phase 2 showed per-sample gain updates are click-free (FILT-03), so a 16-sample step is safe.
**Smoother:** double one-pole per tick, `a = 1 - exp(-16/(fs*tau))`, tau 20 ms for freq (in log domain), Q (log), gain, threshold, ratio, max cut; attack/release applied unsmoothed (they only change ballistic coefficients; the reduction state stays continuous). Snap to target when `|t-y| < 1e-9*max(1,|t|)` so a settled processor equals a directly driven engine bit-for-bit (this is the strongest offline oracle).
**Discrete params:** `type`, `key`, `detfollow` apply at the tick. `on` goes through the enable fade (Pitfall 4).

### Pattern 2: bypass = parameter + crossfade, engine keeps running
`bypass` is an `AudioParameterBool` returned by `getBypassParameter()`. Crossfade wet to dry with a 10 ms per-sample linear ramp; when the ramp value is exactly 1 copy dry (so a NaN in wet cannot leak through `0*NaN`). Keep running the engine while bypassed so filter and detector state stay warm and the un-bypass crossfade is seamless. Zero latency: wet and dry are sample-aligned (engine has no look-ahead).

### Pattern 3: key presence rule (DYN-05)
`numKey = (bus1 != nullptr && bus1->isEnabled()) ? sidechain.getNumChannels() : 0`, pass `key=nullptr` when 0. Engine behavior (read): `if (key != nullptr && numKey > 0) { nk = numKey < kMaxChannels ? numKey : kMaxChannels; for ... if (key[c] == nullptr) { nk = 0; break; } }` then `else if (policy_ == NoKeyPolicy::UseInternal) r = band.updateGain (xPre.data(), nm);` [VERIFIED: src/dsp/DynamicEqEngine.cpp:43-52,80-87]. So disabled bus, null key, or a null key channel all fall back to the pre-EQ main frame.

### Anti-Patterns
- `apvts.getRawParameterValue("id")` inside `processBlock` (string lookup can allocate). Cache `std::atomic<float>*` in the constructor.
- Switching to internal when the key is silent (ducks on pauses; see Summary).
- Registering placeholder parameters for Phase 5 features (shows dead controls in Logic).
- `juce::AudioBuffer::setSize`, `std::vector` growth, `String` building, `ValueTree` access in `processBlock`.

## Don't Hand-Roll

| Problem | Don't build | Use | Why |
|---------|-------------|-----|-----|
| Param <-> state XML | custom serializer | `AudioProcessorValueTreeState` + `copyXmlToBinary/getXmlFromBinary` | Handles unknown/missing children |
| Bypass wiring to host | custom AU property code | `getBypassParameter()` | Wrapper maps the property |
| Param grouping for generic UI | flat list of 55 | `AudioProcessorParameterGroup` per band | Generic editor shows groups; AU reports clumps (AU_1.mm:1087-1093) |
| Log-frequency sliders | custom mapper | `NormalisableRange::setSkewForCentre` | Standard |
| AU ID hashing | own ID scheme | string IDs; AU ID = `String::hashCode()` | Already how JUCE maps them |

## Common Pitfalls

### 1. Changing a range or choice list later corrupts old Logic automation
**Why:** continuous params are exposed to AU as 0..1 and discrete as index 0..N-1 [VERIFIED: AU_1.mm:1043-1052, 1113-1115: `outParameterInfo.minValue = 0.0f; outParameterInfo.maxValue = getMaximumParameterValue (param);` where the max is `juceParam->isDiscrete() ? (float) (juceParam->getNumSteps() - 1) : 1.0f`]. **Avoid:** golden test locks min/max/interval/skew/default and choice strings in order; choices are append-only.

### 2. Param IDs: version hint only orders the list
`versionHint` sorts the AU parameter list (stable, ascending; AU_1.mm:2345-2358); it does not change IDs. Use hint 1 for everything in Phase 4 and 2, 3, ... for later additions so existing params keep their list position. Never set `JUCE_FORCE_USE_LEGACY_PARAM_IDS` (switches to index-based IDs, AU_1.mm:2076, 2458) and never toggle `JUCE_USE_STUDIO_ONE_COMPATIBLE_PARAMETERS` (clears the hash's sign bit, AU_1.mm:2453-2456). Add both as assertions in the golden test (`#if` checks via `static_assert`/`#error`).

### 3. `replaceState` leaves absent params at their current value
`updateParameterConnectionsToChildTrees` resets each adapter tree, applies children present in the loaded state, then for absent params it only creates an empty child and flushes the *current* value to it [VERIFIED: juce_AudioProcessorValueTreeState.cpp:417-440]. Fresh instances are at defaults, so Logic works, but a restore onto a modified instance (preset load, pluginval) keeps stale values. **Avoid:** in `setStateInformation`, after parsing, set every parameter whose ID is missing from the XML to its default before `replaceState`.

### 4. Band enable/disable is a hard switch
A disabled band is skipped entirely and the false-to-true edge resets band state (Band.h:40-41), so toggling a band that is currently cutting is a step (click). **Avoid:** add a per-band `mix_` in `Band` that ramps (about 5 ms, per sample, deterministic) the net gain `staticGainDb - reduction` toward 0 dB when disabling; skip the band only when `mix_ == 0 && !enabled`. Test: toggle with a -12 dB band on a full-scale tone, assert max sample step < a bound. Alternative (cheaper, documented limitation): accept the click in Phase 4. Planner decides; recommended: fix.

### 5. `reset()` from the wrapper at bypass engage
The wrapper calls `Reset(0,0)` when the bypass property changes from not-bypassed (AU_1.mm:783-795). `reset()` should clear engine state only (not parameter smoothers, not APVTS values) or auval's "parameters retain value across reset" check fails (auval.log:93).

### 6. Zero-filled key looks like a silent source
Cannot be told apart from a legitimately silent sidechain track. That is the intended behavior (no reduction). Test it explicitly so nobody "fixes" it.

### 7. Test-binary warnings and macros
`SidechainEQ` exports PUBLIC `juce_recommended_warning_flags`, LTO flags and `JUCE_STANDALONE_APPLICATION=JucePlugin_Build_Standalone` (JUCEUtils.cmake:1625 area; `JucePlugin_*` defs are PUBLIC, `JUCE_SHARED_CODE` PRIVATE). Expect extra warnings in test TUs (no -Werror in these flags). If noisy, give test TUs `-Wno-undef` or isolate JUCE-facing tests in their own executable `sdeq_plugin_tests` (keeps `sdeq_tests` fast and framework-free).

### 8. Missing buffer channels vs garbage
JUCE's buffer has `max(totalIn,totalOut)` channels, main first, sidechain after. With a disabled bus, never index past the main channels. Test with NaN-filled unused channels.

## Code Examples

### Parameter layout (shape; values from the table below)
```cpp
// Source: JUCE AudioProcessorValueTreeState docs pattern; ParameterID{id, versionHint} (JUCE 7+)
using P = juce::ParameterID;
layout.add (std::make_unique<juce::AudioParameterBool> (P { "bypass", 1 }, "Bypass", false));
auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("band1", "Band 1", " | ");
g->addChild (std::make_unique<juce::AudioParameterFloat> (
    P { "b1_freq", 1 }, "Band 1 Freq",
    juce::NormalisableRange<float> (20.0f, 20000.0f, 0.0f, 1.0f).withCentre (1000.0f), 100.0f));
```
(`withCentre`/`setSkewForCentre` equivalent; the planner confirms the exact JUCE 9 spelling in the header before coding. `[ASSUMED]`)

### State save/load skeleton
```cpp
// getStateInformation (message thread)
auto s = apvts.copyState();                 // flushes values to the tree
s.setProperty ("stateVersion", kStateVersion, nullptr);
if (auto xml = s.createXml()) copyXmlToBinary (*xml, dest);
// setStateInformation
if (auto xml = getXmlFromBinary (data, size))
    if (xml->hasTagName (apvts.state.getType())) {
        auto vt = juce::ValueTree::fromXml (*xml);
        migrate (vt, (int) vt.getProperty ("stateVersion", 0));  // pure function, unit tested
        resetAbsentParamsToDefault (vt);                          // Pitfall 3
        apvts.replaceState (vt);
    }
```
Also log a fingerprint line (`SDEQ state-save fp=<crc> n=<paramCount>` / `state-load`) from these message-thread functions so Charlie can compare before/after in Console (objective evidence for criterion 4).

### Offline test: layout matrix (QUAL-02)
```cpp
SidechainEQAudioProcessor p;
auto layout = p.getBusesLayout();
layout.getChannelSet (true, 0)  = juce::AudioChannelSet::mono();
layout.getChannelSet (false, 0) = juce::AudioChannelSet::mono();
layout.getChannelSet (true, 1)  = juce::AudioChannelSet::disabled();
REQUIRE (p.setBusesLayout (layout));
p.setRateAndBufferSizeDetails (48000.0, 512);  p.prepareToPlay (48000.0, 512);
juce::AudioBuffer<float> buf (juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), 512);
// fill main with a 3 kHz tone, key slot with a different tone; process; REQUIRE finite;
// oracle: equals DynamicEqEngine driven directly with the same BandParams (settled smoothers).
```
Matrix: {stereo main + stereo key, stereo + disabled, mono + mono, mono + disabled}. Also mono + stereo key (the wrapper can produce it; `isSupportedLayout` allows it, LayoutRules.h:7-10).

### No-allocation check (test binary only)
Replace global `operator new/new[]/delete` (plus aligned variants) in one test TU with counters guarded by a `thread_local bool counting`; a RAII `NoAllocScope` sets it around `processBlock` calls and the test asserts the count is 0. Limits: JUCE `HeapBlock` uses `malloc` directly, so this misses it. Complement by construction (fixed `std::array` scratch, cached atomics, no `HeapBlock` use in `processBlock`) and add a Wave 0 spike to see whether macOS `malloc_logger` (private libmalloc hook) can count `malloc` too; if not, document the gap. `[ASSUMED]` for the malloc hook. RTSan is not available on Apple clang 15.

## State of the Art

| Old | Current | Impact |
|-----|---------|--------|
| `AudioParameterFloat("id", ...)` string IDs | `juce::ParameterID { id, versionHint }` | AU list ordering and AU ID stability need the hint |
| `processBlockBypassed` | `getBypassParameter()` + own crossfade | Wrapper only calls `processBlockBypassed` when no bypass parameter exists (AU_1.mm:2201) |

## Assumptions Log

| # | Claim | Section | Risk if wrong |
|---|-------|---------|---------------|
| A1 | Current Logic 11.0.1 does not route its bypass button through the AU bypass property; may stop rendering | Summary, Pitfall 5 | Low: plugin works either way; protocol records actual behavior |
| A2 | 16-sample control tick costs a few ms/s of CPU while moving | Pattern 1 | Low: benchmark in Wave 0 |
| A3 | Parameter ranges/defaults in the table are good product choices | Parameters | Medium: golden test freezes them; Charlie to confirm before first Logic project is saved |
| A4 | `monitor` parameter kept permanently | Parameters | Low: it is useful for auditioning the key |
| A5 | pluginval accepts a `.component` path and needs the AU registered/installed | Validation | Low: first run shows; fallback test the installed copy |
| A6 | pluginval flag `--validate-in-process` exists (README does not list it; STACK.md did) | Validation | Low: run `pluginval --help` first and record it |
| A7 | `juce::Timer` may be started from `createPluginFilter()` on the instantiating thread | KeyProbe | Low: fall back to starting it on first `prepareToPlay` |
| A8 | `malloc_logger` hook usable for counting `malloc` in tests | RT test | Low: documented gap otherwise |
| A9 | Zero tail is acceptable although IIR bands ring briefly | HOST-07 | Low: requirement states zero tail |
| A10 | JUCE 9 spelling of centre-skew API (`withCentre` vs `setSkewForCentre`) | Code | Trivial: compile error |

## Open Questions

1. **What does Logic do on its own bypass for this AU?** Known only from 2019 forum posts (A1). Resolve in the in-Logic protocol with the probe counter `blocksWhileBypassParam` and an ear check.
2. **Does Logic ever send a 0-channel or unpulled sidechain (e.g. on freeze/bounce)?** Phase 1 only observed None => own audio. Protocol step records keyState during bounce.
3. **Band-enable fade as an engine change vs documented limitation** (Pitfall 4): planner decides with Charlie.

## Environment Availability

| Dependency | Required by | Available | Version | Fallback |
|------------|-------------|-----------|---------|----------|
| cmake / ninja (.venv) | build | yes | 4.4.5 / 1.13.2 kitware | none needed |
| Apple clang (CLT) | build | yes | 15 | - |
| auval | HOST-07, QUAL | yes | 1.10.0 | - |
| python3 | optional WAV tools, hash check | yes | system 3.x | skip |
| Logic Pro | criteria 3-5 | yes (manual) | 11.0.1 | none |
| pluginval | QUAL-03 | no | - | download v1.0.4 (human checkpoint) |

**Missing with no fallback:** pluginval until Charlie approves the download.

## Validation Architecture

### Test Framework
| Property | Value |
|----------|-------|
| Framework | Catch2 3.16.1 (CPM) + ctest, discovery `PRE_TEST` |
| Config | `tests/CMakeLists.txt` (add plugin test sources; link `SidechainEQ` shared-code target and `sdeq_dsp`) |
| Build | `.venv/bin/cmake --build build --target sdeq_tests` |
| Quick run | `.venv/bin/ctest --test-dir build --no-tests=error -R "plugin_"` |
| Full suite | `.venv/bin/ctest --test-dir build --no-tests=error` then `scripts/verify-au.sh` |

### Phase Requirements to Test Map
| Req | Behavior | Type | Command / test | Exists |
|-----|----------|------|----------------|--------|
| HOST-07 | `getLatencySamples()==0`, `getTailLengthSeconds()==0` | unit | `-R plugin_host_props` | Wave 0 |
| HOST-07 | auval verifies Latency/Tail properties | script | `scripts/verify-au.sh` (auval.log shows VERIFYING PROPERTY: Latency / Tail Time) | exists |
| DYN-05 | 4 layouts, finite, equals direct engine; NaN in unused channels; zero-filled key = no reduction; disabled key = self-keyed | unit | `-R plugin_layout_matrix`, `-R plugin_nokey` | Wave 0 |
| DYN-05/IN-03 | key presence flips at block edges: finite, block-size identical, no spike | unit | `-R dyn_engine_keypresence` | Wave 0 |
| CTRL-01 | golden of IDs, AU hashes (no collisions), versionHints, ranges, skews, defaults, choices; reserved IDs unused | golden | `-R plugin_params_golden` | Wave 0 |
| CTRL-02 | round trip; unknown params ignored; absent params default; old version 0 loads; garbage blob does not crash | unit | `-R plugin_state` | Wave 0 |
| CTRL-02 | Logic save/reopen | manual | protocol step E with state fingerprints | Wave 0 doc |
| CTRL-03 | bypass: settled output == input bit-exact; crossfade max step bound; output gain dB accuracy; no latency (impulse at same index) | unit | `-R plugin_bypass_gain` | Wave 0 |
| CTRL-04 | param jump yields bounded step (no zipper); block-size invariance (1, 7, 16, 64, 480, 4096); no alloc; no `os_log`/lock calls in `processBlock` (review + grep) | unit | `-R plugin_smoothing`, `-R plugin_rt_safety` | Wave 0 |
| QUAL-02 | as DYN-05 matrix | unit | `-R plugin_layout_matrix` | Wave 0 |
| QUAL-03 | pluginval strictness 5 passes | script | `scripts/validate-pluginval.sh` (exit 0) | Wave 0 |
| IN-01/02/04 | tidy `sampleRate_`; `static_assert` of channel constants; API doc | compile/review | build + grep | Wave 0 |

### Sampling Rate
- Per task: build `sdeq_tests`, run the `-R` filter for that task.
- Per wave: full ctest, then `scripts/verify-au.sh`.
- Phase gate: full ctest + auval + pluginval strictness 5 + Logic protocol signed by Charlie.

### Wave 0 Gaps
- [ ] Link `sdeq_tests` (or new `sdeq_plugin_tests`) to `SidechainEQ`; one construct-and-process smoke test proves the wiring.
- [ ] `tests/alloc_counter.cpp`, golden file + dump helper, `scripts/validate-pluginval.sh`, `docs/PHASE4-LOGIC-PROTOCOL.md`, micro-benchmark for tick cost.
- [ ] pluginval download checkpoint.

### pluginval run (QUAL-03)
```bash
# after approval, in a fresh directory tools/pluginval/ (untrusted download):
curl -L -o pluginval_macOS.zip https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_macOS.zip
shasum -a 256 pluginval_macOS.zip ; unzip pluginval_macOS.zip ; codesign -dv pluginval.app 2>&1 | head
pluginval.app/Contents/MacOS/pluginval --help          # record real flag list first (A6)
pluginval.app/Contents/MacOS/pluginval --strictness-level 5 --output-dir build/pluginval \
   "$HOME/Library/Audio/Plug-Ins/Components/SidechainDynamicEQ.component"   # exit 0 = pass, 1 = fail [CITED: README]
```
The CI doc form is `pluginval.app/Contents/MacOS/pluginval validate --output-dir "./bin" "<path>"` [CITED: docs/Adding pluginval to CI.md]; use whichever `--help` shows. Add `--skip-gui-tests` only for headless CI. Optional extra run at strictness 10 (report only). Bundle path comes from `build/au-bundle-path.txt`; installed path from `scripts/build-install.sh`. Pitfalls: pluginval exercises many bus layouts, sample rates and block sizes; the default layout must satisfy `isBusesLayoutSupported`, and every supported layout must survive `prepareToPlay` + processing (the Phase 1 predicate `isSupportedLayout` already accepts sidechain 0/1/2 and main 1/2).

## In-Logic Protocol (criteria 3-5; manual)

Material: Charlie's own vocal + guitar bus + kick + bass tracks for the ear test (real masking). Optional deterministic stimulus generated by a stdlib-only Python script (key = 3 kHz noise bursts 0.5 s on/off; main = broadband guitar-like noise; kick = 80 Hz decaying sine every 0.5 s; bass = sustained 40-200 Hz) plus a Goertzel script comparing band energy of a bounced file with plugin on/off during key-on vs key-off windows. `[ASSUMED]` value; optional.
1. Install: `scripts/build-install.sh` with `--bump-patch`, `scripts/reset-au.sh --light` (a full reset rescans every AU; see 01-03-SUMMARY observation).
2. Guitar-vs-vocal: Band 3 on, Bell 3 kHz, Q 1.5, threshold -35 dB, ratio 4, max cut 9 dB, attack 5 ms, release 120 ms, key External; Side Chain = vocal track. Use `monitor = Sidechain` to confirm routing (hear the vocal), then back to Main. PASS: guitar 2-4 kHz dips only while the vocal plays.
3. Bass-vs-kick: Band 1 Bell 90 Hz, Q 1.2, key External, Side Chain = kick. PASS: 60-120 Hz dips on each kick.
4. Automation: write/read automation of one float (threshold), one bool (`b3_on`), one choice (`b3_key`), `output_gain`, `bypass`; PASS: replays audibly and in the generic editor.
5. Save/reopen: set every group non-default, record `state-save fp=` from Console, close/reopen project, record `state-load fp=`; PASS: fingerprints equal and generic editor matches screenshots.
6. No source: Side Chain = None with `monitor = Main + Sidechain`; record the probe line (`bus enabled`, `keyCh`, `keyState`: absent / silent / identicalToMain / distinct) for stereo and mono tracks, during playback, and during bounce. Also point Side Chain at a silent track. Decision text goes into `docs/PHASE4-DECISIONS.md`.
7. Bypass: toggle the plugin's `bypass` and Logic's own bypass; record whether `processBlock` still runs (probe counter) and whether any click is audible.
Read logs with `log stream --predicate 'eventMessage CONTAINS "SDEQ"' --level info` or `log show --last 10m --predicate ...`. `[ASSUMED]` exact predicate syntax; Phase 1 used `os_log(OS_LOG_DEFAULT, "SDEQ ...")` already.

## Parameters (concrete, 55 IDs; planner confirms with Charlie)

Verified engine bounds (quoted): `kMaxRatio = 100.0; kMaxCutLimitDb = 48.0; kMaxTimeMs = 10000.0; kMinThresholdDb = -100.0; kMaxThresholdDb = 24.0` [VERIFIED: GainComputer.h:10-14]; `kMinFreqHz = 5.0; kMaxFreqRatio = 0.49; kMinQ = 0.1; kMaxQ = 18.0; kMaxGainDb = 48.0` [VERIFIED: Svf.cpp:12-16]; `enum class FilterType { Bell, LowShelf, HighShelf, BandPass };` [VERIFIED: Svf.h:7]; `BandParams` defaults `enabled false, Bell, freqHz 1000.0, q 1.0, gainDb 0.0, thresholdDb -30.0, ratio 4.0, maxCutDb 6.0, attackMs 10.0, releaseMs 150.0, externalKey false, detectorFollowsBand true, detectorFreqHz 1000.0` [VERIFIED: Band.h:17-29]. All ranges below sit inside the engine clamps. `BandPass` is not exposed (detector-only).

Existing Phase 1 parameter, keep exactly: `{ "monitor", 1 }, "Monitor", juce::StringArray { "Main", "Sidechain", "Main + Sidechain" }, 0` [VERIFIED: PluginProcessor.cpp:15-17]; its AU ID is 1236319578 [VERIFIED: build/auval.log:81, reproduced by `h=31*h+c` over the ID chars, uint32].

| ID | Name | Kind | Range / choices | Default |
|----|------|------|-----------------|---------|
| `bypass` | Bypass | Bool (`getBypassParameter`) | - | off |
| `output_gain` | Output Gain | dB | -24..+24, step 0.1 | 0 |
| `monitor` | Monitor | Choice | Main, Sidechain, Main + Sidechain | Main |
| `bN_on` | Band N On | Bool | - | off |
| `bN_type` | Band N Type | Choice | Bell, Low Shelf, High Shelf (indexes = FilterType 0-2) | Bell |
| `bN_freq` | Band N Freq | Hz | 20..20000, centre 1000 | N=1..4: 100, 400, 2500, 8000 |
| `bN_q` | Band N Q | float | 0.1..18, centre 1 | 1.0 |
| `bN_gain` | Band N Gain | dB | -24..+24, step 0.1 | 0 |
| `bN_thresh` | Band N Threshold | dB | -80..0, step 0.1 | -30 |
| `bN_ratio` | Band N Ratio | :1 | 1..100, centre 4 | 4 |
| `bN_maxcut` | Band N Max Cut | dB | 0..24, step 0.1 | 6 |
| `bN_attack` | Band N Attack | ms | 0..500, centre 20 | 10 |
| `bN_release` | Band N Release | ms | 5..5000, centre 150 | 150 |
| `bN_key` | Band N Key | Choice | Internal, External | Internal |
| `bN_detfollow` | Band N Detector Follows Band | Bool | - | on |
| `bN_detfreq` | Band N Detector Freq | Hz | 20..20000, centre 1000 | 1000 |

Group per band (`band1`..`band4`) for the generic editor and AU clumps. All `versionHint` 1. Hashes: no collisions among these 55 IDs (checked locally, e.g. `bypass`=2920836328, `output_gain`=3470156797, `b1_freq`=2569729192).
**Future IDs (do not register now):** Phase 5 adds `delta_listen` (Bool) and a detector-listen selector (Choice Off, Band 1..4) with versionHint 2; list them as `reserved` in the golden file so the IDs cannot be reused with other meaning. Appending a choice to `monitor` is safe (AU sees indexes); reordering is not. Independent detector freq (DYN-03) is already in the table, so Phase 5-7 need no new ID for it.

## Other items
- **HOST-07:** `GetTailTime` returns `getTailLengthSeconds()`; `GetLatency` returns `getLatencySamples()/rate`, and `SupportsTail()` is true (AU_1.mm:1206-1231). Never call `setLatencySamples`. Processor already has `double getTailLengthSeconds() const override { return 0.0; }` [VERIFIED: PluginProcessor.h:23].
- **IN-01:** remove `sampleRate_` from `DynamicEqEngine` (declared at DynamicEqEngine.h:47, `prepare` forwards to bands). **IN-02:** add `target_link_libraries(SidechainEQ PRIVATE sdeq_dsp)` and in the processor `static_assert (DynamicEqEngine::kMaxChannels == 2 && kMaxAudioChannels == DynamicEqEngine::kMaxChannels && kMaxKeyChannels == DynamicEqEngine::kMaxChannels)`; add `#include <cstddef>` (header uses `std::size_t`). Release flags: build type is Release in `scripts/build-install.sh:24`; `sdeq_dsp` has no LTO, which is fine. **IN-04:** document in `DynamicEqEngine.h`: band index clamped to [0,3] (`clampIndex`), `grTrace` is an array of `kNumBands` pointers each null or valid for `numSamples`, a null key channel makes the whole key absent, `numKey` is clamped to `kMaxChannels`, null `main` or `numSamples<=0` does nothing.
- **Key probe design:** per block, relaxed-store `keyState` (absent / silent / identicalToMain / distinct; identical test early-exits at the first mismatch), key and main channel counts, and a block counter while bypassed. Message-thread logger prints only on change. Created from `createPluginFilter()` so offline tests (which construct the processor directly) never need a `MessageManager`.

## Security Domain

| ASVS | Applies | Control |
|------|---------|---------|
| V5 input validation | yes | Project/state blobs are untrusted: check XML tag and integer version, ignore unknown children, apply only finite values (APVTS clamps via range; add `std::isfinite` guard), engine already sanitizes via `keepFinite`/clamps (Band.cpp:17-28) |
| V6 cryptography | no | none |
| V2/V3/V4 | no | local plugin, no auth |
| Supply chain | yes | pluginval: official repo URL, SHA-256 recorded, `codesign -dv`, extract in its own directory, run unprivileged |

Known threats: malformed `setStateInformation` data (Tampering/DoS) -> bounded parse, no allocation-size trust; hostile parameter values from automation -> engine clamps; unsigned downloaded binary -> checkpoint.

## Sources

### Primary (HIGH)
- JUCE 9.0.5 source in `build/_deps/juce-src`: `modules/juce_audio_plugin_client/juce_audio_plugin_client_AU_1.mm` (lines cited above), `modules/juce_audio_processors/utilities/juce_AudioProcessorValueTreeState.cpp:396-440`, `extras/Build/CMake/JUCEUtils.cmake:1585-1626`, `docs/CMake API.md:252`.
- Repo files read this session: CLAUDE.md, STATE.md, REQUIREMENTS.md (Phase 4 rows), 01-03-SUMMARY.md, 03-REVIEW-DISPOSITION.md, DynamicEqEngine.h/.cpp, Band.h/.cpp, Svf.h/.cpp, GainComputer.h, PluginProcessor.h/.cpp, LayoutRules.h, MonitorMix.h, CMakeLists.txt, tests/CMakeLists.txt, build/auval.log.
- `https://api.github.com/repos/Tracktion/pluginval/releases/latest` (v1.0.4, asset sizes).
### Secondary (MEDIUM)
- `https://github.com/Tracktion/pluginval` README (strictness 5 recommended, exit codes); `docs/Adding pluginval to CI.md` (macOS command form, `--skip-gui-tests`).
### Tertiary (LOW)
- JUCE forum, "AudioProcessor::getBypassParameter() experiences" (July 2019): Logic ignores AU bypass property, `processBlockBypassed` never called, Logic stops processing. Old Logic X; current behavior unverified.

## Metadata

**Confidence:** wrapper/APVTS/CMake behavior HIGH (read from pinned source); parameter ranges MEDIUM (product choices); Logic bypass LOW; pluginval CLI MEDIUM (flags to confirm via `--help`).
**Valid until:** 2026-12-24 (JUCE pinned; pluginval release unchanged since 2024-12).
