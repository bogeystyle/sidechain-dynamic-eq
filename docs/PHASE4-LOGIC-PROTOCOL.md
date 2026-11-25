# Phase 4 Logic checklist

About 20 minutes. You need one project with a vocal, a guitar bus, a kick and a bass.

## Setup

Quit Logic first. In Terminal, from the project folder:

1. Install and refresh (skip if Claude already did it):
   `scripts/reset-au.sh --light`
2. Open a log window and leave it running:
   `/usr/bin/log stream --predicate 'eventMessage CONTAINS "SDEQ"' --level info`
   (`/usr/bin/` matters: plain `log` is a different command in zsh.)
3. Open Logic. The plugin is Audio Units > Charlie > Sidechain Dynamic EQ. It shows plain sliders;
   the real interface comes in a later phase. The program name shows the build number.

Every band is off by default, so a new instance changes nothing.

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
**Pass:** all five play back audibly and the sliders move. No clicks when Band 3 On or Bypass switch.

## Step 4: save and reopen

Set every band to something non-default. Save the project and note the last `state-save fp=` line.
Close and reopen the project and note the `state-load fp=` line.
**Pass:** the two fingerprints match, `ok=1`, and the sliders show your settings.

## Step 5: no sidechain source

Copy the `SDEQ key` line for each case (it appears within a second of pressing play):

1. Side Chain = None, stereo track, playing
2. Side Chain = None, mono track, playing
3. Side Chain = None, stereo track, while bouncing
4. Side Chain = a silent track

Also, with Side Chain = None and Band 3 Key = External: the band should react to its own track.

## Step 6: bypass

While playing, toggle the plugin's own Bypass, then Logic's power button on the plugin slot.
Listen for clicks, and note whether `bypassedBlocks` or `blocks` keeps counting (a line every 10 s).

## Results

| Step | Pass / fail | Log line or note |
|---|---|---|
| 1 guitar / vocal | | |
| 2 bass / kick | | |
| 3 automation | | |
| 4 save / reopen | | |
| 5.1 None, stereo | | |
| 5.2 None, mono | | |
| 5.3 None, bounce | | |
| 5.4 silent track | | |
| 6 plugin Bypass | | |
| 6 Logic bypass | | |

Build tested: ______  Signed off: ______  Date: ______
