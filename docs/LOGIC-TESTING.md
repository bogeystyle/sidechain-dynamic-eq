# Testing in Logic

About 30 minutes. You need one project with a vocal, a guitar bus, a kick and a bass.

## Setup

Quit Logic first. In Terminal, from the project folder:

1. Install and refresh: `scripts/reset-au.sh --light`
2. Open a log window and leave it running:
   `/usr/bin/log stream --predicate 'eventMessage CONTAINS "SDEQ"' --level info`
   (`/usr/bin/` matters: plain `log` is a different command in zsh.)
3. Open Logic. The plugin is Audio Units > Charlie > Sidechain Dynamic EQ. The program name
   shows the build number.

Every band is off by default, so a new instance changes nothing. The tick on a band's card turns it on.
Click a card to show that band's knobs.

## Step 1: guitar ducks for the vocal

Insert on the guitar bus. Side Chain (top right of the plugin window) = the vocal.

| Control | Value |
|---|---|
| Band 3 On | on |
| Band 3 Type / Freq / Q | Bell / 3000 Hz / 1.5 |
| Band 3 Threshold / Ratio / Max Cut | -35 dB / 4 / 9 dB |
| Band 3 Attack / Release | 5 ms / 120 ms |
| Band 3 Key | External |

Set Monitor = Sidechain: you should hear the vocal. Set it back to Main.
**Pass:** the guitar dips around 2-4 kHz only while the vocal plays. Move the threshold if it never
dips (lower) or always dips (higher).

While you listen: does attack/release feel right, and is the dip smooth? Note anything off.

## Step 2: bass ducks for the kick

Insert on the bass. Side Chain = the kick. Band 1 On, Bell, 90 Hz, Q 1.2, Key External; threshold,
ratio and max cut as in step 1, attack 5 ms, release 120 ms.
**Pass:** 60-120 Hz dips on each kick. At low frequencies the attack can't be faster than about 30 ms.

## Step 3: automation

Write, then play back, automation for: Band 3 Threshold, Band 3 On, Band 3 Key, Output Gain, Bypass.
**Pass:** all five play back audibly and the controls move (select Band 3's card to see its knobs). No clicks when Band 3 On or Bypass switch.

## Step 4: save and reopen

Set every band to something non-default. Save the project and note the last `state-save fp=` line.
Close and reopen the project and note the `state-load fp=` line.
**Pass:** the two fingerprints match, `ok=1`, and the controls show your settings on all four bands. Rounding in the last
digit changes the fingerprint in a few percent of saves, so if only the fingerprint differs, save and
reopen once more.

## Step 5: sidechain status

The status is at the top right of the plugin window. Band 3 on, Key = External. Play each case for a few
seconds. If the status is wrong, copy the `SDEQ key` line from the log.

1. Side Chain = the vocal. **Pass:** "Sidechain connected". It stays while the vocal rests and after you stop.
2. Side Chain = None, stereo track. **Pass:** within a second it says "No sidechain connected" in amber,
   Band 3's card says "No sidechain: using own track", and the band reacts to its own track.
3. Side Chain = None, mono track. **Pass:** the same.
4. Side Chain = None, with another effect before the plugin. **Pass:** the same.
5. Side Chain = a track that is silent. Close and reopen the plugin window, then play.
   **Pass:** "Sidechain silent".

## Step 6: bypass

While playing, toggle the plugin's own Bypass, then Logic's power button on the plugin slot.
Listen for clicks, and note whether `bypassedBlocks` or `blocks` keeps counting (a line every 10 s).

## Step 7: Listen

With step 1's setup and the vocal playing:

1. Press Listen on Band 3. You should hear only the vocal's 3 kHz range. Turn Freq: the range moves.
2. Press Listen on another band, then turn Band 3 On off and on while listening to it.
   **Pass:** no clicks.
3. With Listen on, close the plugin window. **Pass:** the normal sound returns, and the log shows
   `listen target=0`.
4. With Listen on, save the project, close it and reopen it. **Pass:** the full track plays.
5. With Listen on, bounce with Mode set to Offline. **Pass:** the bounce has the normal sound, and
   the log shows `offline=1`.

## Step 8: Delta

With step 1's setup and both tracks playing, on good headphones if possible:

1. Press Delta. **Pass:** you hear only a slice of the guitar around 3 kHz, only while the vocal plays.
2. Turn Band 3 off. **Pass:** silence, as long as every other band is off or flat.
3. Turn it back on and switch between Delta and Band 3's Listen. **Pass:** no clicks.
4. With Delta on, close the plugin window. **Pass:** the normal sound returns.
5. Turn Delta on again and switch the window from Editor to Controls view. **Pass:** the normal sound
   returns.
6. Turn Delta on again and hide the plugin windows (press V). **Expected:** Delta keeps playing,
   because hiding doesn't close the window. Turn it off before a real-time bounce.

## Step 9: meters

With step 1's setup, plugin window open:

1. Play. **Pass:** Band 3's Key bar follows the vocal, and Cut moves when Key nears or passes the Threshold mark.
2. Move Threshold. **Pass:** the mark moves with it, and Cut changes to match.
3. Stop playback. **Pass:** both bars empty.
4. Play for a minute with the window open. **Pass:** no dropouts.

## Step 10: the moving curve

With step 1's setup, plugin window open:

1. Play. **Pass:** the curve dips around 3 kHz with the vocal, about as deep as Band 3's Cut value. The
   dashed line and the numbered points stay still.
2. Let the vocal rest, then stop playback. **Pass:** both times the curve returns to its setting and the
   dashed line disappears.
3. Play for a minute with the window open. **Pass:** no dropouts.

## Step 11: dragging on the graph

With step 1's setup, plugin window open:

1. Drag Band 3's point, scroll on it, and double-click it twice. **Pass:** frequency and gain, then Q, then
   on/off change, the knobs follow, and the sound changes without clicks.
2. Drag the white mark on Band 3's Key bar. **Pass:** Threshold follows, and Cut changes to match.
3. Set the track to Touch, play, and drag the point for a few seconds. **Pass:** Logic writes Band 3 Freq
   and Gain while you drag, and stops when you let go.
4. Play it back. **Pass:** the point follows the recorded move.
5. Still in Touch, click a point without moving it. **Pass:** nothing is written.

## Results

| Step | Pass / fail | Log line or note |
|---|---|---|
| 1 guitar / vocal | | |
| 2 bass / kick | | |
| 3 automation | | |
| 4 save / reopen | | |
| 5.1 connected | | |
| 5.2 None, stereo | | |
| 5.3 None, mono | | |
| 5.4 None, after an effect | | |
| 5.5 silent track | | |
| 6 plugin Bypass | | |
| 6 Logic bypass | | |
| 7.1 Listen | | |
| 7.2 no clicks | | |
| 7.3 window closed | | |
| 7.4 reopened | | |
| 7.5 offline bounce | | |
| 8.1 Delta | | |
| 8.2 band off: silence | | |
| 8.3 no clicks | | |
| 8.4 window closed | | |
| 8.5 Controls view | | |
| 8.6 hidden with V | | |
| 9.1 meters follow | | |
| 9.2 threshold mark | | |
| 9.3 empty on stop | | |
| 9.4 no dropouts | | |
| 10.1 curve dips | | |
| 10.2 curve returns | | |
| 10.3 no dropouts | | |
| 11.1 drag, scroll, double-click | | |
| 11.2 threshold mark | | |
| 11.3 automation written | | |
| 11.4 automation played back | | |
| 11.5 click writes nothing | | |

Build tested: ______  Signed off: ______  Date: ______
