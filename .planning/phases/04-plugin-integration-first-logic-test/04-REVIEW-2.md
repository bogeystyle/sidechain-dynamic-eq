---
phase: 04-plugin-integration-first-logic-test
reviewed: 2026-12-27T00:00:00Z
depth: standard
files_reviewed: 14
files_reviewed_list:
  - src/plugin/CurveModel.h
  - src/plugin/KeyProbe.h
  - src/plugin/KeyProbe.cpp
  - src/plugin/PluginProcessor.cpp
  - src/plugin/editor/BandStrip.h
  - src/plugin/editor/BandStrip.cpp
  - src/plugin/editor/CurveView.h
  - src/plugin/editor/CurveView.cpp
  - src/plugin/editor/KnobScale.h
  - src/plugin/editor/PluginEditor.h
  - src/plugin/editor/PluginEditor.cpp
  - src/plugin/editor/SliderText.h
  - src/plugin/editor/ValueFormat.h
  - scripts/validate-pluginval.sh
findings:
  critical: 0
  warning: 3
  info: 3
  total: 6
status: issues_found
---

# Phase 4: Code Review 2

## Narrative Findings (AI reviewer)

No blocker found. In the code read: attachments are destroyed before their controls; opening the editor
writes no parameter (`setLogTravel` only calls `setValue` with `dontSendNotification`); the log-travel
ranges keep double-click reset and drag gestures; the render-gap timing is safe on the audio thread.
`PluginProcessor.cpp` was read only for `processBlock`, `reset` and `createEditor`.

## Warnings

### WR-01: Shelf band dots are drawn off the curve

**File:** `src/plugin/editor/CurveView.cpp:148-151`
**Issue:** Every dot is placed at `(freqHz, gainDb)`. That is on the curve for a Bell. For a Low or High
Shelf (`Svf.cpp:54-59`), the response at the corner frequency is half the gain in dB; the full gain is the
plateau.
**Failure scenario:** Low Shelf, +12 dB, no other bands: the curve passes through +6 dB at the band
frequency and the dot floats at +12 dB. This may be part of the reported "middle of the curve doesn't line
up" (the report named low/high pass, and the only non-bell types here are the shelves).
**Fix:**
```cpp
const double dotDb = bands[b].type == sdeq::dsp::FilterType::Bell ? bands[b].gainDb : 0.5 * bands[b].gainDb;
const double db = std::clamp (dotDb, -kRangeDb, kRangeDb);
```

### WR-02: A thousands separator in a typed value is read as a decimal point

**File:** `src/plugin/editor/ValueFormat.h:70-75`
**Issue:** Every comma in the numeric prefix becomes `.`.
**Failure scenario:** Typing `1,000` into Freq parses as 1.0 Hz and the knob jumps to 20 Hz. `12,000`
gives 20 Hz instead of 12 kHz. `2,000` in Release gives 5 ms instead of 2 s. No error is shown.
**Fix:** For `Unit::Hz` and `Unit::Ms`, when the unit suffix is not `k`/`s`, drop a comma that is followed
by exactly three digits; otherwise keep the decimal-comma behaviour.

### WR-03: The pluginval checksum does not cover the binary that runs

**File:** `scripts/validate-pluginval.sh:21-25`
**Issue:** The hash is checked on `pluginval_macOS.zip`, then the already extracted
`tools/pluginval/pluginval.app` is executed. Nothing ties the app to the zip.
**Failure scenario:** The zip and hash are updated to a new version but the old app is still extracted (or
the app is replaced): the check passes and a different binary produces the PASS.
**Fix:** After the check, extract the verified zip and run that copy:
```bash
EXTRACT="$ROOT/build/pluginval-bin"
rm -rf "$EXTRACT"; mkdir -p "$EXTRACT"
ditto -x -k "$ROOT/tools/pluginval/pluginval_macOS.zip" "$EXTRACT"
PLUGINVAL="$EXTRACT/pluginval.app/Contents/MacOS/pluginval"
```

## Info

### IN-01: The curve does not repaint when the sample rate changes

**File:** `src/plugin/editor/CurveView.cpp:73-83`
**Issue:** The timer compares only the 20 parameter values; `paint` also depends on `sampleRate_()`.
**Failure scenario:** The editor is open while Logic changes the project rate (or first calls
`prepareToPlay`): the high-frequency shape stays as drawn for the old rate until a parameter changes.
**Fix:** Keep `lastSampleRate_` and repaint when it differs.

### IN-02: "sec" is read as milliseconds

**File:** `src/plugin/editor/ValueFormat.h:85`
**Issue:** Only the exact suffix `s` scales by 1000.
**Failure scenario:** `1.5 sec` in Release gives 1.5 ms, clamped to 5 ms.
**Fix:** `if (unit == Unit::Ms && rest.rfind ("s", 0) == 0)`.

### IN-03: A missing build path file exits without a FAIL line

**File:** `scripts/validate-pluginval.sh:16`
**Issue:** With no argument and no `build/au-bundle-path.txt`, `cat` fails and `set -e` ends the script
with only the `cat` error, not the "run scripts/build-install.sh first" message.
**Fix:**
```bash
[ -f "$ROOT/build/au-bundle-path.txt" ] || fail bundle "no build yet (run scripts/build-install.sh first)"
```

---

_Reviewer: Claude (gsd-code-reviewer)_
_Depth: standard_
