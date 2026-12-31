# Design notes

What the plugin does with the signal, why, and the numbers behind it.

## Signal path

Each of the four bands has two halves:

1. **A detector** that listens to the sidechain track (or the band's own input) through a band-pass filter at the band's frequency and Q. A vocal's low end can't trigger a 3 kHz band.
2. **A filter** on the main signal: bell, low shelf or high shelf. Its gain is the band's set gain minus the current reduction.

The bands run in series. After them come the monitor switch, output gain and bypass.

## Listen

Each band's Listen button plays what that band's detector hears: the key signal after the band-pass filter. It makes finding the right range a matter of ear, and shows why a band does or doesn't react.

- **The real signal, not a copy.** The sound comes from the detector itself, so what you hear is what the band reacts to. It works with the band off, so you can find the range first.
- **No clicks.** Switching fades to silence in 5 ms, swaps the source, then fades back in. The detector keeps running if you turn the band on or change its key while listening.
- **It is temporary.** Listen isn't a parameter and isn't saved, so a reopened project always plays the full track. Closing the plugin window turns it off. Hiding the windows in Logic (V) doesn't, because the window still exists.
- **Turn it off before a real-time bounce.** That kind of bounce records what you hear. Offline renders ignore Listen when the host reports them as offline; automated tests cover that, but it hasn't been tried in Logic.
- **Monitor and Output Gain don't affect it.** Bypass overrides it.

## Delta

Delta plays only what the EQ changes: the input minus the processed signal. If nothing is cut or boosted, it is silent. It answers "is the ducking hitting the right range, and how hard?" by ear.

- **Exact.** A test compares every sample with the input minus a second plugin's output, and requires them to be bit-identical.
- **Taken before Monitor and Output Gain.** Neither changes it. Otherwise 1 dB of output gain would fill Delta with the whole track.
- **A boost plays upside down.** Delta is what was taken away, so what a boost adds has its polarity flipped. It sounds the same on its own.
- **It shares Listen's switch.** Only one of the two plays at a time, with the same fade, and the same rules for saving, closing the window, offline renders and Bypass.

## Meters and the feed to the window

Each band has two live bars. **Key** is the level its detector hears, with a mark at Threshold. **Cut** is how many dB the band is ducking.

The audio thread must never wait for the window, so the two share only atomics and lock-free queues:

- **Meters keep the highest value since the window last looked.** At a 64-sample buffer the window sees one block in about 25, so showing only the latest one would miss short cuts.
- **Cut has no smoothing of its own.** It moves with the band's real attack and release, so a fast release looks fast.
- **Samples for a later spectrum display are dropped, not waited for,** when their queue is full. A gap in a picture is harmless and a late audio block is not. Dropped samples are counted.
- **Nothing is queued without a reader.** No display uses these queues yet, so today they cost one check per block.

Tests run a real reader against a real writer and account for every sample. The same tests ran clean under ThreadSanitizer.

## The curve

The solid line is what the audio gets at this moment. When a band ducks, the line dips, and a dashed line shows the setting it will return to. The numbered points stay at the settings, so they don't move away while you reach for them.

- **It is exact, not an illustration.** A band ducks by lowering the gain of its own filter, so the curve uses the same filter design with the same gain. A test plays tones through the plugin and requires the curve to match the measured gain within 0.2 dB.
- **It uses the Cut bars' numbers,** so the two always agree and settle together when playback stops.
- **Sharp peaks keep their height.** At Q 18 a peak is narrower than a pixel, and evenly spaced points cut its top off by up to 5 dB. Extra points now sit around each filter's poles and zeros, spaced by the filter's bandwidth. The worst error over 216 extreme settings is 0.06 dB.
- **It redraws only when something visibly changed.** With four very sharp bands ducking at once, one frame takes about 3 ms to paint.

## Setting bands on the graph

| Mouse | Result |
|---|---|
| Drag a numbered point | Frequency and gain |
| Scroll on a point | Q (up is narrower) |
| Double-click a point | Band on or off |
| Drag the white mark on a Key bar | Threshold |

- **A click never writes a value.** It only selects the band. Values change from 3 px of movement on, so picking a band can't leave a stray automation point.
- **A drag is one automation move per parameter.** The host is told when it starts and when it ends. Scrolling has no release, so its move ends 0.3 s after the last step. Closing the window in the middle of either one also ends it.
- **The point stays under the pointer.** Drawing and dragging share one mapping between pixels and values. A shelf's point sits at half its gain, where its curve passes the set frequency, so it moves 1 dB for every 2 dB of gain.
- **Overlapping points:** the selected one, drawn on top, is picked first, and otherwise the nearest. Selecting a card brings its point to the front.

## Sidechain status

With Side Chain set to None, Logic doesn't send silence: it sends the track's own audio. A band set to External then ducks to its own track, and nothing on screen says why. So the window compares the two signals and shows the answer.

- **Not connected:** the key matched the track sample for sample for 0.3 seconds, or there is no key at all. One odd block can't flip it.
- **Connected:** the key differs from the track. This shows at once.
- **Silence proves nothing.** The status holds its last answer while both signals are silent, while playback is stopped, and while a connected vocal rests.
- **It warns only when it matters.** The text turns amber when a band is on, set to External, and has no sidechain to hear.
- **It only informs.** It never changes what a band listens to.

The exact match has not been confirmed in Logic yet for mono tracks or behind another effect. The [checklist](LOGIC-TESTING.md) covers both.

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
