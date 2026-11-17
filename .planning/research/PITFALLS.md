# Domain Pitfalls

**Domain:** JUCE AUv2 sidechain dynamic EQ for Logic Pro 11 on Apple Silicon
**Researched:** 2026-11-17
**Overall confidence:** MEDIUM. Section A (Logic/AU) is sourced from JUCE and Apple forum threads, which are anecdotal. Sections C through F (DSP, real-time, testing) come from established DSP and JUCE practice and were not re-verified against pages this session. Treat both as "verify in the spike."

Phase names used: **P1 Toolchain/Logic spike**, **P2 DSP core**, **P3 Plugin integration + Logic test**, **P4 UI/analyzer**, **P5 Release/CI**.

---

## Critical Pitfalls

### 1. Side Chain menu missing because of how the bus is declared
**What goes wrong:** The Logic Side Chain dropdown does not appear, or the plugin fails with "Failed to load Audio Unit".
**Why it happens:**
- Logic builds the menu from the declared AU input buses.
  - A JUCE forum poster removed the sidechain input from the NoiseGate example, rescanned, and the dropdown disappeared.
  - See [Where is my sidechain chooser?](https://forum.juce.com/t/where-is-my-sidechain-chooser/26256) and [Logic requiring a sidechain input?](https://forum.juce.com/t/logic-requiring-a-sidechain-input-failed-to-load-audio-unit/34685).
- An over-strict `isBusesLayoutSupported()` can reject what Logic proposes.
  - In the second thread, a check requiring exactly one input bus produced `ca_require: ValidFormat ... InvalidFormat` and "Failed to load".
  - Removing that check let the plugin load with the sidechain visible.
- Declaring the sidechain bus as enabled by default (`.withInput("Sidechain", stereo(), true)`) was suspected to hide the menu. Declare it with `false` instead.
- Reports of a multichannel main bus plus sidechain giving AU render error -50 ([JUCE forum](https://forum.juce.com/t/render-error-50-when-au-plugin-has-multichannel-main-sidechain-bus/68185)) mean you should keep the main bus mono or stereo.
- A report that AU ignores sidechain channel-config entries while VST3 honors them ([JUCE forum](https://forum.juce.com/t/au-ignores-isbuseslayoutsupported-only-shows-stereo-despite-vst3-working-correctly/68058)). Stick to JUCE's NoiseGate-style rules: sidechain bus second, any layout, main input and output identical.
**Consequences:** Core Value is not met, and the cause is hard to separate from cache problems (pitfall 2).
**Prevention:**
- Copy the structure of JUCE's NoiseGate/sidechain example: main in, sidechain in (second, disabled by default), main out.
- Accept mono-to-mono, stereo-to-stereo, and a sidechain of disabled, mono, or stereo.
- Leave Projucer's "Plugin channel configurations" field empty, or the `isBusesLayoutSupported()` code is ignored.
- In P1, build the stock sidechain example before any DSP and see the menu in Logic.
**Detection:** The Side Chain popup is absent on the plugin header. `auval` output shows `InvalidFormat`.
**Phase:** P1 (prove it), P3 (re-prove with the real plugin).

### 2. Stale Logic/AU cache mistaken for a code bug
**What goes wrong:** You fix the bus layout, but Logic still shows the old behavior.
**Why it happens:**
- Logic and the system cache validation results.
- In the "chooser" thread, a rescan did not help and only renaming the plugin and its identifiers fixed it.
- Cache paths from the [JUCE testing thread](https://forum.juce.com/t/testing-in-logic-pro/63755): `~/Library/Caches/AudioUnitCache` and `~/Library/Caches/com.apple.audiounits.cache`, plus killing `AudioComponentRegistrar`.
- The same thread recommends deleting stray old copies (`.component` or `.appex`, since `auval` scans the whole drive), emptying the Trash, and confirming with `auval -a`.
**Consequences:** Wasted hours chasing the wrong cause.
**Prevention:**
- Write a `scripts/reset-au.sh` that does the following:
  1. Removes the installed component.
  2. Deletes the two caches.
  3. Runs `killall -9 AudioComponentRegistrar`.
  4. Reinstalls.
  5. Runs `auval -a | grep <manuf>`.
- In Logic, use Plug-In Manager "Reset & Rescan Selection".
- Bump the AU version number on every layout change.
- Keep exactly one installed copy.
**Detection:** The plugin behaves like the previous build.
**Phase:** P1 (script it), used in every later phase.

### 3. AU identity codes: type, manufacturer, and subtype
**What goes wrong:**
- The plugin does not show up in the right category.
- The plugin collides with another component.
- The plugin loads but the sidechain does not appear because the AU type is wrong.
**Why it happens:**
- Use `aufx` (effect). `aumf` (MIDI effect) changes input-bus behavior in Logic; see [Input bus layout in aumf AU effects in Logic](https://forum.juce.com/t/input-bus-layout-in-aumf-au-effects-in-logic/59902).
- Manufacturer codes must contain at least one uppercase letter, and Apple reserves all-lowercase codes.
- Subtype codes must be unique per plugin.
- Changing codes later makes Logic treat the plugin as new, so projects lose their plugin instances.
**Prevention:**
- Choose codes once in P1: for example manufacturer `Chrl` and subtype `Sdeq`.
- Keep `IS_SYNTH` and `NEEDS_MIDI_INPUT` off.
- Add an automated check that `auval -v aufx <sub> <manuf>` uses the same codes the CMake config declares.
**Detection:** `auval -a` does not list the plugin.
**Phase:** P1.

### 4. Apple Silicon: signing, `auval`, and the Logic sandbox
**What goes wrong:**
- The component is refused by `auval` or Logic if unsigned.
- Logic reports "crashed validation".
- `auval -comp` fails on arm64.
**Why it happens, from the [JUCE Apple Silicon thread](https://forum.juce.com/t/default-au-from-projucer-fails-auval-on-apple-silicon-big-sur-dtk-solved/42845):**
- An unsigned component was refused by both `auval` and Logic. `codesign -s - X.component` (ad-hoc) let it load. This partly answers the open question in PROJECT.md, but on Big Sur DTK/beta, so re-verify on Sonoma 14.3.1.
- `-comp` uses the Carbon Component Manager, which Apple says not to use on arm64. Run `auval -v aufx <sub> <manuf>` without `-comp`.
- Logic validates with `ARCHPREFERENCE=arm64e,arm64,x86_64`. An old OS failed with `arch: Unknown architecture: arm64e`.
- Logic sandboxes plugins only on Apple Silicon (per the [testing thread](https://forum.juce.com/t/testing-in-logic-pro/63755)). Anything the plugin reads from disk, writes to disk, or logs to a file may be blocked. A message box can also crash the `auval` subprocess ([JUCE forum](https://forum.juce.com/t/au-failed-validation-in-logic-why/23719/3)).
**Prevention:**
- Build arm64 (a universal build adds nothing for local use).
- Ad-hoc sign after every build.
- Do not touch the filesystem, show dialogs, or use the network from the constructor.
- Keep `auval` in the build script, plus an in-Logic check after each phase.
**Detection:** "Crashed validation" in Plug-In Manager. `auval` prints `FATAL ERROR` on open.
**Phase:** P1 (decide ad-hoc signing and whether Xcode is needed), P5 (CI signing).

### 5. Toolchain: CLT-only build, with no Xcode
**What goes wrong:** JUCE AU builds need Xcode-provided pieces such as the AudioUnit SDK headers. Plain CLT plus CMake/Ninja may fail.
**Why it happens:** Not verified. JUCE's CMake AU target is Apple-framework-heavy, so confirm early.
**Prevention:**
- Make "build one AUv2 with CMake and Ninja on CLT only, install, and see it in `auval -a`" the first P1 task.
- Define a go/no-go: if it fails after a time-box, install Xcode rather than hacking around.
**Detection:** Link or header errors on the first build.
**Phase:** P1.

### 6. Sidechain buffer contents are untrustworthy
**What goes wrong:**
- Logic passes the sidechain bus even when no sidechain source is selected.
- The sidechain bus may be disabled, so `getBus(true, 1)->isEnabled()` is false.
- A mono sidechain may arrive on a stereo track.
- The sidechain may contain silence, stale data, or NaN.
**Why it happens:**
- JUCE forum note from the search results: when no sidechain is selected, Logic uses the track the plugin sits on as the sidechain. Verify this in P3; it is a single anecdote.
- Hosts differ in whether a disabled bus buffer is valid.
**Consequences:**
- Bands set to external fire on the wrong signal.
- Garbage and NaN reach the detector.
- Out-of-range channel reads crash the plugin.
**Prevention:**
- Per block: `auto sc = getBusBuffer(buffer, true, 1)`. Use it only if `getBus(true,1)->isEnabled()` and `sc.getNumChannels() > 0`; otherwise fall back to the main input for external bands (or hold the detector idle, decided explicitly).
- Sum a mono sidechain into both channels. For stereo, derive a detector signal as the max or mean of L and R.
- Sanitize with `jassert(std::isfinite)` in debug and flush non-finite values to 0 in release.
- Never assume the sidechain block size or frame count equals the main block, and take sizes from the actual bus buffer.
- Offer a UI indicator for "sidechain active" (see pitfall 14).
**Detection:** The external detector level is non-zero with no sidechain selected. Crash on a mono track.
**Phase:** P2 (detector input abstraction), P3 (host behavior check).

---

## Moderate Pitfalls

### 7. `auval` passes but proves little
**What goes wrong:** Developers read a PASS as proof the plugin works.
**Reality:**
- No source states that `auval` skips sidechain testing; searches found none. This is plausible: `auval` mostly exercises the default format, and the project's own note says it does not exercise the sidechain. Treat it as MEDIUM confidence and assume Logic is the only true sidechain test.
- Typical `auval` failures are parameter range or default mismatches, state save/restore, reported latency and tail time, `TooManyFrames` and bad max frames ([JUCE forum](https://forum.juce.com/t/logic-failed-au-validation-bad-max-frames/30676)), render with silence, and different sample rates.
**Prevention:**
- Run `auval -v aufx <sub> <manuf>` in the build script from P1. No `-comp` on arm64.
- Make `getTailLengthSeconds()` and `getLatencySamples()` return honest values.
- Make parameter defaults sit inside their ranges.
- Make `setStateInformation` safe on empty or old data.
- Treat "auval pass AND Side Chain menu visible in Logic AND audible ducking" as the acceptance gate.
**Phase:** P1 and P3.

### 8. Zipper noise and instability from modulating biquad coefficients
**What goes wrong:** Audible stepping or crackle as gain changes. Direct-form biquads can also blow up when the center frequency is low relative to the sample rate and coefficients change quickly.
**Why it happens:** Coefficients are recomputed once per block and applied as a step. The dynamic gain must change continuously at audio rate (or in small chunks).
**Prevention:**
- Smooth the gain value (dB, or linear) per sample, or update the coefficients every 8 to 32 samples from smoothed gain.
- Prefer topology-preserving transform (TPT/SVF) filters, which are stable under modulation. Only the gain (peak/shelf amount) changes dynamically; frequency and Q change only on parameter edits, smoothed.
- Clamp frequency to below roughly 0.45 times the sample rate and Q to a sane range.
- Keep per-sample cost bounded: 2 to 4 bands means this is cheap.
**Detection:** A click pattern at block rate in a sweep or null test. NaN after extreme automation.
**Phase:** P2.

### 9. Detector pumping or distortion at low frequencies
**What goes wrong:** A 60 Hz band with attack of 1 ms and release of 10 ms tracks the waveform cycle itself (period about 16.7 ms), so the gain modulates at the signal frequency and adds distortion.
**Prevention:**
- Detector is band-filtered, then rectified and smoothed with a level detector (peak or RMS, attack and release in ms).
- Enforce a minimum attack and release that scales with the band frequency, or use a floor of several cycles.
- Detect in the dB domain with a smoothed envelope and a gain computer with a soft knee.
- Offer an RMS or peak-hold option.
- Test with a 60 Hz sine plus kick-like bursts and check THD.
- Use the same detector filter on external and internal sources so they behave consistently.
**Detection:** Added harmonics on a sustained low sine with gain reduction active.
**Phase:** P2.

### 10. Denormals
**What goes wrong:** CPU spikes when the signal decays to silence (filter and envelope feedback states go denormal). Apple Silicon flushes denormals less painfully than Intel, but do not rely on it.
**Prevention:** `juce::ScopedNoDenormals` at the top of `processBlock`. Flush envelope states with a tiny offset or a floor. Add a test that feeds a decaying signal then silence and checks for NaN and denormals.
**Phase:** P2.

### 11. Sample-rate and block-size assumptions in `prepareToPlay`
**What goes wrong:** Filter coefficients, smoothing times, and envelope coefficients are computed once at 44.1k. The user switches the project to 48k or 96k, and the sound changes or breaks. Hosts may also call `processBlock` with a block larger than `maximumExpectedSamplesPerBlock`, or with varying sizes.
**Prevention:**
- Recompute everything in `prepareToPlay(sampleRate, maxBlock)`, and store the sample rate rather than hard-coding.
- Reset smoothers and filter state there.
- Never size buffers from the first `processBlock`. Allocate to `maxBlock` in `prepareToPlay`. Process in sub-blocks if the incoming block is larger.
- Handle zero-length blocks.
**Detection:** Behavior differs when the project rate changes; `auval` TooManyFrames error.
**Phase:** P2 and P3.

### 12. Real-time safety violations
**What goes wrong:** Allocations, locks, or logging in `processBlock` cause dropouts (Logic's "system overload").
**Common causes in this project:**
- Resizing `std::vector` or `AudioBuffer` in `processBlock`.
- A `std::mutex` shared with the GUI for the analyzer or for parameters.
- `DBG` or `std::cout`.
- `getParameter` string lookups per sample.
- `AudioProcessorValueTreeState` access that is not through cached atomic pointers.
**Prevention:**
- Cache `std::atomic<float>*` raw parameter pointers in the constructor.
- Pass analyzer data via a lock-free FIFO (`juce::AbstractFifo`) or a pre-sized ring buffer.
- Do all gain-reduction display values through atomics.
- Add a unit test or debug allocator check (a malloc hook or Instruments) around `processBlock`.
**Phase:** P2 (design), P3 (verify under Logic).

### 13. Analyzer cost: FFT on the audio thread and repaint load
**What goes wrong:** FFT run inside `processBlock` spikes CPU, and a 60 fps repaint of a full spectrum with two overlaid traces slows the UI and the whole app, and can stall the message thread.
**Prevention:**
- The audio thread only pushes samples to a FIFO. The FFT runs on a `juce::Timer` (about 30 Hz) in the editor, or a background thread.
- Pre-allocate the `juce::dsp::FFT` and window.
- Smooth and decimate the display data. Cache the path when unchanged. Use `setBufferedToImage` and repaint only the dirty region.
- Do no analyzer work while the editor is closed.
- Two analyzers (main and sidechain) double the cost, so budget for that.
**Detection:** CPU rises with the editor open. Meter lag.
**Phase:** P4.

### 14. Logic parameter automation, state, and GUI sync
**What goes wrong:** Parameters that are not registered with the host, a changed parameter ID breaking saved projects, and a wrong parameter version hint.
**Prevention:**
- Use `juce::ParameterID{"id", 1}` version hints.
- Freeze parameter IDs once Logic projects exist.
- Test save/load in a Logic project.
- Show the user whether the sidechain is connected.
**Phase:** P3.

---

## Minor Pitfalls

### 15. Test only at 44.1k with a normal block size
**What goes wrong:** Bugs hide at 48k, 96k, and awkward block sizes (1, 7, 64, 513).
**Prevention:**
- Parameterize DSP tests over sample rate `{44100, 48000, 96000}` and block size `{1, 7, 64, 513, 4096}`.
- Add a block-size invariance test: the same input processed with different block splits must give matching output within tolerance.
- Add a null test (all bands at 0 dB gain gives an output identical to the input, or flat within a tolerance).
- Add an impulse and frequency-response test per filter (gain at center frequency matches the setting).
- Add a silence test (no NaN or inf, no denormals).
- Add a detector step-response test (attack and release time to within 10 percent).
**Phase:** P2 from the start (TDD).

### 16. Rosetta or Intel confusion
**What goes wrong:** Logic 11 on Apple Silicon is native, but a stale x86_64-only component can run through the out-of-process AU hosting service, with odd behavior and a different performance profile.
**Prevention:** Build arm64 only. Confirm with `lipo -info` on the binary. Remove old components.
**Phase:** P1.

### 17. Portfolio and CI traps
**What goes wrong:** CI builds break on runner Xcode and JUCE version changes. Binaries are shared with quarantine attributes (Gatekeeper blocks unsigned downloads).
**Prevention:** Pin the JUCE version through `FetchContent` with a tag. Use a macOS arm64 runner. State in the README that downloads need `xattr -dr com.apple.quarantine` and ad-hoc signing. Notarization is out of scope per PROJECT.md.
**Phase:** P5.

---

## Phase-Specific Warnings

| Phase | Likely Pitfall | Mitigation |
|-------|----------------|-----------|
| P1 Toolchain/Logic spike | CLT-only build fails (5); sidechain bus declared wrong (1); stale cache (2); codes (3); signing and `auval` flags (4) | Stock sidechain example, `reset-au.sh`, fixed codes, ad-hoc sign, `auval` without `-comp`, Xcode fallback decision |
| P2 DSP core | Zipper noise (8), LF detector pumping (9), denormals (10), SR and block assumptions (11), allocation (12), test traps (15) | TPT filters, smoothed gain, frequency-aware detector times, matrix tests |
| P3 Integration + Logic test | Sidechain buffer contents (6), `auval` false confidence (7), state and IDs (14) | Explicit fallback paths, manual Logic checklist, frozen parameter IDs |
| P4 UI/analyzer | FFT and repaint load (13) | FIFO to timer-driven FFT, cached paths |
| P5 Release/CI | Quarantine and signing (17), version drift | Pin JUCE, document `xattr`, ad-hoc sign |

## Gaps to Address

- Whether ad-hoc signed AUs validate on Sonoma 14.3.1 with Logic 11.0.1 (only Big Sur-era evidence found). Test in P1.
- Exactly what Logic passes in the sidechain buffer with no source selected. Test in P3.
- Whether CLT-only plus CMake/Ninja can build the JUCE AU target. Test in P1.
- Section C through F items are from general practice and not source-verified this session.

## Sources

- [Where is my sidechain chooser?](https://forum.juce.com/t/where-is-my-sidechain-chooser/26256) (MEDIUM)
- [Logic requiring a sidechain input? "Failed to Load Audio Unit"](https://forum.juce.com/t/logic-requiring-a-sidechain-input-failed-to-load-audio-unit/34685) (MEDIUM)
- [Default AU from Projucer fails auval on Apple Silicon](https://forum.juce.com/t/default-au-from-projucer-fails-auval-on-apple-silicon-big-sur-dtk-solved/42845) (MEDIUM; Big Sur era)
- [Testing in Logic Pro](https://forum.juce.com/t/testing-in-logic-pro/63755) (MEDIUM)
- [Render error -50 with multichannel main + sidechain bus](https://forum.juce.com/t/render-error-50-when-au-plugin-has-multichannel-main-sidechain-bus/68185) (MEDIUM, search snippet only)
- [AU ignores isBusesLayoutSupported](https://forum.juce.com/t/au-ignores-isbuseslayoutsupported-only-shows-stereo-despite-vst3-working-correctly/68058) (LOW to MEDIUM, snippet only)
- [Input bus layout in aumf AU effects in Logic](https://forum.juce.com/t/input-bus-layout-in-aumf-au-effects-in-logic/59902) (LOW, snippet only)
- [Logic Failed AU Validation - Bad Max Frames](https://forum.juce.com/t/logic-failed-au-validation-bad-max-frames/30676) (LOW, snippet only)
- [AU failed validation in Logic, why?](https://forum.juce.com/t/au-failed-validation-in-logic-why/23719/3) (LOW, snippet only)
