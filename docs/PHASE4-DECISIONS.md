# Phase 4 decisions

## Parameter freeze (Charlie, 2026-11-25)

Outcome: **"Fix 0 dB, then freeze"**. The 55-parameter table in `tests/golden/params.golden` is permanent.
Before freezing, the 0.1 dB rows (output gain, band gain, threshold, max cut) got an exact-tenth snap,
because JUCE's float rounding stored 0 dB as 0.00000036 dB and idle bands missed an exact null.
IDs, ranges, curves and choice lists are final. Choice lists are not to be appended to either.

## Sidechain fallback

| # | Default | Reason |
|---|---|---|
| D1 | The no-key policy is `NoKeyPolicy::UseInternal`, and it is **not** a user parameter in v1 | Logic with Side Chain = None already feeds the track's own audio (Phase 1), so hosts that disable the bus sound the same as Logic. One less control to explain. |
| D2 | A key is present only when the sidechain bus is enabled and has more than 0 channels. A silent key gives no reduction. | If the plugin switched to self-keying on silence, a guitar would duck on its own whenever the vocal paused. |
| D3 | No "key identical to main" detection in the DSP. It is diagnostics only (plan 06). | It can't be told apart reliably, and acting on it would change the sound. |
| D4 | No detector reset when key presence flips (IN-03). | Tested in plan 05: a flip steps exactly as much as the same key level change, so no reset was added |

## Parameters

| # | Default | Reason |
|---|---|---|
| P1 | 55 parameters: `bypass`, `output_gain`, `monitor`, plus 13 per band (`tests/golden/params.golden`) | Covers every engine field. No placeholders for Phase 5 features. |
| P2 | All bands off by default. Default frequencies: 100 / 400 / 2500 / 8000 Hz | A fresh instance is transparent; the frequencies spread across the useful range |
| P3 | Ranges sit inside the engine clamps: gain ±24 dB, threshold -80..0 dB, ratio 1..100 (centre 4), max cut 0..24 dB, attack 0..500 ms (centre 20), release 5..5000 ms (centre 150), freq 20..20000 Hz (centre 1000), Q 0.1..18 (centre 1) | These are normal mixing ranges. Plan 03's golden test freezes them. |
| P4 | `monitor` keeps its Phase 1 ID and choices (AU ID 1236319578) | It's useful for checking sidechain routing in Logic |
| P5 | `BandPass` is not exposed as a band type. Type choices are Bell, Low Shelf, High Shelf (indexes match `FilterType` 0-2). | BandPass is used only for the detector |

## Smoothing, bypass and gain

| # | Default | Reason |
|---|---|---|
| S1 | Control rate: band parameters update every 16 samples, on a grid counted from prepareToPlay (not from the host block start) | Keeps output bit-identical at any host buffer size, the Phase 3 property. Phase 2 showed per-step gain changes this small are click-free. |
| S2 | One-pole smoothing with a 20 ms time constant for freq and Q (in the log domain), and for gain, threshold, ratio and max cut (linear). A smoother snaps exactly to its target once within 1e-9 relative. | 20 ms is fast enough to follow automation and slow enough to avoid zipper noise. The snap makes the settled plugin equal the engine exactly. |
| S3 | Attack and release are applied without smoothing. Type, key, detector-follow and on/off switch at the tick. | They change only ballistic coefficients or routing; the reduction state stays continuous |
| S4 | Output gain is smoothed per sample (one-pole, 20 ms, linear gain) | No 16-sample steps on a parameter Charlie will automate a lot |
| S5 | Bypass is a 10 ms per-sample linear crossfade to the dry signal. The engine keeps running while bypassed. When fully bypassed, output is an exact copy of the dry signal. | Seamless un-bypass, no NaN leaking through `0 * NaN`, zero latency |
| S6 | Order: engine -> monitor -> output gain -> bypass crossfade (bypass uses the untouched dry input) | Bypass means "exactly what came in" |

Changed during execution: output gain and bypass also snap at the first control tick (not in
prepareToPlay), so a project restored between prepare and play starts exactly as saved (F4).

## Band on/off fade

| # | Default | Reason |
|---|---|---|
| F1 | Switching a band on or off fades over 5 ms instead of switching hard | A band switched off while it was cutting 12 dB would click. 5 ms is too short to hear as a fade. |
| F2 | The fade is opt-in at the engine level (`setEnableFadeMs`, default 0). The plugin sets 5 ms. | With fade 0 the engine is bit-identical to Phase 3, so all Phase 3 tests and oracles stay valid unchanged |
| F3 | Re-enabling a band during its fade-out does not reset its state; it fades back in from where it is. A full reset happens only when the band was completely off. | Avoids a second click when automation toggles quickly |
| F4 | First-block rule: everything set before playback starts (all parameters, including band on/off) applies fully at the first control tick after prepareToPlay. Only changes during playback are smoothed or faded. | A project opened in Logic starts exactly as saved, with no 5 ms swell on load. This is the single statement of the rule; plan 04's "apply instantly" truth is the same rule. |

## Logic findings

Filled in from Charlie's run of `docs/PHASE4-LOGIC-PROTOCOL.md`.

| Question | Finding |
|---|---|
| Side Chain = None, stereo track (step 5.1) | The key equals the track's own audio (`identicalToMain`, 2026-12-02), as in Phase 1. Charlie did not note which log line was which case, so this is read from the log. |
| The same, mono track (step 5.2) | Not tested: every logged session was stereo (`mainCh=2`) |
| The same, while bouncing (step 5.3) | Not identified in the log |
| Silent sidechain (step 5.4) | `silent`, which gives no reduction (D2) |
| Save and reopen (step 4) | Pass: `state-save` and `state-load` both `c34285fb`, `ok=1` |
| Guitar/vocal, bass/kick, automation (steps 1-3) | Charlie: "Everything else I believe is working", on computer speakers. To be judged again on good headphones. |
| Logic's bypass button (step 6) | Logic stops calling the plugin (gaps of 0.5 to 6.8 s) and calls Reset on both sides of the gap, so the engine restarts from a cleared state. |
| Clicks on Logic's bypass (step 6) | Heard on 0.1.3; not heard on 0.1.5 (2026-12-27). **Unexplained, not fixed**: only logging and the editor changed in between. The plugin's own Bypass was on for about half of the 8 toggles in the clean test, so at least three toggles are real evidence. Reopen if it comes back. |
| Final DYN-05 fallback decision | Keep `UseInternal` (D1). Logic already sends the track's own audio with no source, so both cases sound the same. |

The editor also drew shelf markers at full gain, although a shelf passes through half its gain at the corner. That put
the dot off the curve and was fixed on 2026-12-27.

Shelves at high Q resonate around the corner frequency. This is the filter, not the drawing: a -12 dB low shelf at
Q 6 spans about -25 to +13 dB, and at Q 18 about -35 to +23 dB. Charlie: "no big deal for now". Revisit in Phase 6.
