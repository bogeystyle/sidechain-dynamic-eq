# Feature Landscape

**Domain:** Sidechain-keyed dynamic EQ / frequency-specific ducking (AU, Logic Pro 11)
**Researched:** 2026-11-17
**Overall confidence:** MEDIUM. TDR Nova (manual) and Trackspacer/Soothe forum sentiment were verified. Pro-Q, smart:EQ, Neutron Unmask and Multipressor details come from general knowledge. The FabFilter manual URLs returned 404 and were not verified. Re-check them before relying on any specific claim.

## Competitor Survey

| Product | Sidechain assignment | Detector controls | Visualization | Praise / complaints |
|---|---|---|---|---|
| **FabFilter Pro-Q 4** | Per dynamic band, a band can trigger from the external side chain. A forum post from FabFilter staff confirms this. The analyzer also has a "Side Chain" spectrum entry for viewing the key signal. The exact menu path is unverified. | Threshold, Range, attack/release, an auto-threshold option, and a trigger band-filter (believed, unverified). Spectral bands (linear-phase) are a separate feature. | Band node on the curve moves to show live gain change. The analyzer can overlay the sidechain spectrum. | Praised for UI and precision. Complaints are latency (spectral and linear-phase bands add large latency, which Logic users report) and price. [FabFilter forum threads via search] |
| **Wavesfactory Trackspacer** | One external sidechain for the whole plugin. Single purpose, so there is no per-band choice. | Few knobs: amount, 32-band-like spectral shaping, frequency range limits, attack/release, mix, Mode (stereo / mid-side). | Spectrum with live cut shown. | Praised as "simple and works well", zero latency, the benchmark ("still the king" on KVR). Complaints are CPU on old machines and little control. [KVR thread, MEDIUM] |
| **Soothe2 (oeksound)** | Optional sidechain for resonance detection. The key is a different concept from ducking. | Depth, sharpness, selectivity, attack/release, delta. | Spectrum with a GR overlay. | Latency. oeksound lists Logic 10.5 as not compensating sidechain properly and 10.8 as OK. A KVR user reported Soothe2 sidechain going out of sync in Logic. [oeksound support, MEDIUM] |
| **Sonible smart:EQ 4** | Automatic cross-track unmasking via inter-plugin communication, not a host sidechain. | Mostly automatic (adaptive "smart" filters). | Per-track spectrum and masking overlay. | Praised as automatic. Users call it a black box with more latency (anecdotal, LOW). |
| **iZotope Neutron Unmask** | Inter-instance communication (a Visual Mixer or Neutron instance on the other track). No host sidechain. | Unmask band(s) with amount. | Masking overlap highlighted on a spectrum. | Convenient but opaque. It is tied to the iZotope ecosystem (LOW, general knowledge). |
| **TDR Nova (free)** | Toolbar menu: INT SC / EXT SC / INT SC (flat). This is a global choice, not per band. Verified from the manual. | Per band: threshold, ratio, attack, release. SPLIT mode gives independent dynamics per band. Otherwise bands follow the wide-band (W-Band) detector. SC filter on or off. Band solo. | Yellow ring shows GR per band, blue ring shows sidechain level, darkened area on the curve shows GR, a GR-delta listen mode exists, and the analyzer can show the SC source. | Praised as "great free alternative." A Gearspace post says the free version has the same frequency for the host and the trigger (the detector is locked to the band). [HIGH for features, LOW for complaint] |
| **Waves F6** | Per band, internal or external trigger via a sidechain switch. | Threshold, range, attack/release, Q, sidechain listen. | Band GR on the curve. | Mature and workable, dated UI (general knowledge, LOW). |
| **Logic Multipressor / Channel EQ** | Multipressor has a Side Chain menu with an external source and a "Sidechain Filter" option. Channel EQ has no dynamics. | 4 bands, threshold, ratio, attack/release. | Basic GR meters. | No dynamic EQ in Logic. That gap is the project's reason to exist (general knowledge, MEDIUM). |

### Takeaways for this project
1. **A per-band internal/external switch is a real differentiator over Nova (global switch) and Trackspacer (external only).** It matches Pro-Q 4 and F6.
2. **Latency is the leading complaint across the category** (Pro-Q spectral, Soothe, smart:EQ). A zero-latency, minimum-phase design is a feature to advertise. Logic's sidechain delay compensation has been version-dependent, so test in Logic 11.0.1.
3. **A band-filtered detector is the core mechanic.** Nova's free version ties detector frequency to band frequency. That is good enough for v1.
4. **Users like seeing both signals and the cut.** Nova's SC-level ring plus GR ring is the UI model to copy.
5. **Trackspacer's popularity comes from simplicity.** Keep the control surface small.

## Table Stakes

| Feature | Why Expected | Complexity | Dependencies / Notes |
|---|---|---|---|
| 2-4 bands, each with frequency, Q, bell shape, plus low/high shelf | Basic EQ behaviour | Med | Biquad filter core. Test offline first. |
| Per-band threshold | Defines when ducking starts | Low | Detector, gain computer |
| Per-band range / max cut (dB) and ratio | Bounds the cut so it does not wreck tone | Low-Med | Gain computer |
| Per-band attack and release | Expected in every dynamic EQ | Low | Envelope follower |
| Band-filtered detector (detector hears only the band's range) | The project's core value | Med | Bandpass on the detector path, keyed to band freq/Q. Needs the sidechain bus. |
| Per-band detector source: internal or external | Stated requirement | Med | Sidechain bus plumbing, band detector selector. Must fall back to internal if no sidechain is connected. |
| Logic Side Chain menu works (2nd input bus) | Core value | Med-High (risk) | Phase 1 spike. `auval` does not test it. |
| Live GR indication per band | Users need to see what is happening | Med | Atomic GR values from audio thread to UI. |
| EQ curve display with draggable band nodes | Standard EQ UI | Med-High | Custom JUCE UI, response calculation |
| Bypass, output gain, parameter automation and state recall | Host basics | Low | JUCE APVTS |
| Real-time safety (no allocs/locks on the audio thread), glitch-free parameter smoothing | Clicks and zipper noise are unacceptable | Med | Smoothed parameters |
| Passes `auval`, loads in Logic Pro 11 on Apple Silicon | Acceptance | Med | Toolchain / signing |
| Zero or very low latency | The common complaint elsewhere | Low (if minimum-phase) | Constrains the design. Linear-phase is out of scope. |

## Differentiators Worth Doing

| Feature | Value | Complexity | Dependencies / Notes |
|---|---|---|---|
| Spectrum analyzer of main and sidechain signals overlaid, with unmasking visible (in v1 by choice) | Makes masking visible. Strong demo value. Pro-Q and Nova both overlay the SC. | Med-High | Lock-free FIFO to the UI thread, FFT, smoothing, log-frequency mapping. Depends on sidechain bus. Highest UI-risk item. |
| Gain reduction drawn as a shaded area on the curve, with a band-node cut | Matches Nova/Pro-Q conventions and is easy to read | Med | Needs GR atomics and the curve display |
| Detector listen / sidechain solo (hear what the band detector hears) | Helps tuning. Nova has band solo. | Low-Med | Band-filtered detector. Output switch. |
| Delta / GR-only listen | Shows what is being removed | Low-Med | Subtract wet from dry. Needs matching latency (zero with min-phase). |
| Per-band detector sensitivity meter (sidechain level ring or bar) | Shows the key level against threshold, so setup is quick | Low-Med | Detector level atomics |
| Auto-release or program-dependent release | Smoother ducking | Med | Option, defer if schedule slips |
| Automated offline DSP test suite and a CI build | Portfolio value. Already planned. | Med | TDD process |
| Demo audio and screenshots in README | Portfolio value | Low | After UI works |
| Detector frequency independent of band frequency (optional offset) | Fixes Nova-free's limitation | Med | Defer to v1.x unless trivial. |

## Anti-Features

| Anti-Feature | Why Avoid | Instead |
|---|---|---|
| True multiband / crossover compression | Out of scope. Crossover phase issues. | Dynamic EQ bands |
| Linear-phase or spectral (per-bin) processing | High latency, a top complaint on Pro-Q, large effort | Minimum-phase biquads with zero latency |
| Automatic AI unmasking (smart:EQ / Neutron style) | Opaque, needs inter-instance communication, and does not fit a manual workflow | Manual bands plus a visible spectrum |
| Multiple independent external sidechains | Logic gives one sidechain bus per instance | One key, per-band internal/external choice |
| Mid/side, upward expansion, many bands (more than 4) | Extra scope. The project already lists them as out of scope | Revisit after v1 |
| VST3/AAX/Windows builds, installer, licensing, notarization | Out of scope | AU only |
| Preset browser, A/B compare, undo history UI | Logic provides plugin presets and settings | Rely on Logic |
| Oversampling and saturation | Not needed for EQ-style gain changes | None |
| Resonance suppression (Soothe style) | A different product | Not built |

## Feature Dependencies

```
Sidechain bus loads in Logic (spike) → external detector → per-band source switch
Biquad filter core → band-filtered detector → gain computer → dynamic band gain
                                         → detector listen / GR delta
Dynamic band GR atomics → GR meters / shaded curve area
Audio FIFO → FFT analyzer (main + SC overlay) → masking visualization
EQ curve response calc → draggable nodes → GR on curve
Parameter smoothing → anything that modulates gain (avoids clicks)
```

## MVP Recommendation

Prioritize, in order (matches the project's phased testing):
1. Sidechain-capable AU that loads in Logic with `auval` passing (spike, de-risk first).
2. Band filter core, detector (band-filtered, internal or external), gain computer, offline tests.
3. Per-band source switch, threshold, range, attack, release.
4. EQ curve display with GR indication.
5. Spectrum analyzer of main and sidechain signals (a v1 decision by Charlie).
6. Portfolio polish: README, demo audio, CI.

Differentiators to include if cheap: detector listen, sidechain level ring.
Defer: auto-release, independent detector frequency, delta listen. They are cheap to add later and not required for the core demo.

## Sources

- [TDR Nova manual](https://docs.tokyodawn.net/nova-manual/) (HIGH for features, fetched)
- [KVR: Trackspacer, still the king or any alternatives?](https://www.kvraudio.com/forum/viewtopic.php?p=8973319) (MEDIUM, community)
- [oeksound: sidechain latency compensation](https://oeksound.com/support/sidechain-latency-compensation) (MEDIUM, vendor support, via search snippet)
- FabFilter forum threads on Pro-Q 4 latency and external sidechain, via search results (MEDIUM, not fetched directly; manual URLs returned 404)
- Pro-Q, F6, smart:EQ, Neutron Unmask and Multipressor specifics: general knowledge (LOW, verify before citing)
