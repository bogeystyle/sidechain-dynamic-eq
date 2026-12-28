# Design notes

What the plugin does with the signal, why, and the numbers behind it.

## Signal path

Each of the four bands has two halves:

1. **A detector** that listens to the sidechain track (or the band's own input) through a band-pass filter at the band's frequency and Q. A vocal's low end can't trigger a 3 kHz band.
2. **A filter** on the main signal: bell, low shelf or high shelf. Its gain is the band's set gain minus the current reduction.

The bands run in series. After them come the monitor switch, output gain and bypass.

## Decisions

| Decision | Why |
|---|---|
| Dynamic EQ rather than crossover-split compression | Masking needs a narrow, movable band, and there are no crossovers to shift phase |
| Topology-preserving state-variable filters | They stay stable and click-free while their settings change every sample |
| Attack and release act on the reduction in dB, after a fixed 6 dB soft knee | The timing you set is the timing you get: within 6% in the tests |
| Attack can't be faster than the detector's cycle | At 60 Hz the real floor is about 30 ms. Anything faster would follow the waveform and distort |
| No sidechain connected: the band uses its own track | It matches Logic, which sends the track's own audio when Side Chain is set to None |
| A *silent* sidechain means no reduction | Otherwise a guitar would start ducking itself whenever the vocal paused |
| Gain values snap to exact tenths of a dB | Single-precision rounding stored 0 dB as 0.00000036 dB, so idle bands missed a perfect null |

## Parameters

Logic stores automation by parameter ID and position in the range. If either changes, saved projects play back wrong with no error shown. All 55 parameters are therefore locked by [a golden file](../tests/golden/params.golden), and any edit to an existing row fails a test. The editor's knobs have their own logarithmic travel, so their feel can change without touching that contract.

## Real-time safety

- No allocation, locks or logging on the audio thread. A test replaces `operator new` and requires zero calls over 1,000 blocks in each of four channel layouts.
- Parameters update every 16 samples, counted from the start of playback and not from the host's block. Output is bit-identical at every block size tested, from 1 to 4096.
- With frequency and gain moving on every band, it uses about 1.2% of real time on an Apple Silicon Mac.
- Settings changed before playback apply at once. Changes during playback are smoothed over 20 ms. Bypass crossfades in 10 ms, and switching a band fades in 5 ms.

## Testing

- **Oracles:** the filters are checked against the RBJ cookbook formulas, and the plugin's output against the engine run on its own, bit for bit.
- **Tests that can fail:** key tests were checked by breaking the code on purpose. That exposed several that always passed. One tested for a click exactly where the tone crossed zero, so a hard switch looked smooth.
- **Validators:** Apple's `auval`, and pluginval at strictness 5.

## What Logic does

Seen in Logic Pro 11.0.1:

- Logic runs the plugin in a separate process.
- Its own bypass button stops calling the plugin and resets it on the way out and back in. The plugin's own Bypass parameter crossfades instead.
- Logic loads the plugin with ad-hoc signing on the Mac that built it.
