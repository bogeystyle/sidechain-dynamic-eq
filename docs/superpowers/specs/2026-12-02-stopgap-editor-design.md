# Stopgap editor (before Phase 6)

## Why
Charlie can't realistically mix or test with JUCE's generic editor (55 plain sliders). He wants
a usable editor now. The full custom UI stays Phase 6.

## Approaches
- **A. Usable editor now (chosen by Charlie).** Band strips with knobs plus a static curve, reused
  by Phase 6.
- B. Pull Phases 5 and 6 forward. Rejected for now: days of work, over 1M tokens, Phase 4 left open.

## Goals
- Every one of the 55 parameters can be set from labeled controls, grouped by band, with values
  and units shown.
- A curve of the combined static EQ (all enabled bands, at their set gain, type, freq and Q),
  computed with the same coefficient design the audio uses, redrawn when a parameter changes.
- Band strips are separate components that Phase 6 can keep.

## Non-goals
Dragging points on the curve, live gain reduction, key meters, the spectrum analyzer and visual
polish all stay in Phases 5-7. No new parameters: the table is frozen.

## Anti-goals
Anything on the audio thread, any change to the parameter contract, audible glitches or a CPU
spike with the editor open.

## Design (Claude's calls)
- JUCE's built-in LookAndFeel_V4 (dark). Rotary knobs with text boxes for the continuous values,
  toggle buttons for on/off and detector-follows-band, combo boxes for type, key and monitor.
  Parameter attachments only, so host automation and the editor stay in sync.
- Layout around 960 x 600, not resizable for now. Top row: bypass, output gain, monitor. Then
  the curve (20 Hz to 20 kHz log, -30 to +30 dB, 0 dB line, one coloured marker per enabled band
  at its frequency and gain). Below it, four band strips side by side.
- The curve reads parameter values on the message thread (a 30 Hz timer that only repaints when
  a value changed) and the host sample rate. It shows the static EQ, not ducking, and says so in
  a small caption.
- Detector Freq is disabled (greyed out) while Detector Follows Band is on.

## Tests
- The editor creates and destroys cleanly, and every parameter has exactly one control attached.
- Curve values match an independent EqResponse sum at sample frequencies (0.01 dB).
- The full gate stays green: ctest, auval, pluginval strictness 5 (its editor tests included),
  and zero audio-thread allocations.

## Left to the builder
Exact colours, spacing and fonts; knob drag sensitivity.
