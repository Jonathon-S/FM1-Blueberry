# FM1 Blueberry

Blueberry is a custom firmware for the M-VAVE FM-1.

## Download and install

**Before installing 0.1.12** — The first startup clears the working song and saved projects from public versions 0.1.6–0.1.11. [Export your projects](#export-projects) and make a full backup before updating. The exported ZIP cannot be imported back into the FM-1.

[New in 0.1.12 · Use different instruments in each section](#instruments-by-section)

[![Download the latest FM1 Blueberry firmware](assets/download-firmware.svg)](https://github.com/Jonathon-S/FM1-Blueberry/releases/latest/download/FM1-Blueberry.fwsc)

<table>
<tr>
<td width="60%" valign="top">

**Original demo · 1:03**<br>
Recording an eight-track loop from scratch.

https://github.com/user-attachments/assets/175aff4d-00f2-447b-ae8d-f65b044b22d6

</td>
<td width="40%" valign="top">

**[▶ Bitshift · 0:30](https://jonathon-s.github.io/FM1-Blueberry/bitshift.mp4)**<br>
Live section jumps, track mutes and Punch In FX.

[![Play Bitshift](assets/bitshift.png)](https://jonathon-s.github.io/FM1-Blueberry/bitshift.mp4)

</td>
</tr>
</table>

Both demos run in the FM-1 emulator. Drum samples provided by DrumGizmo.org. [Sample credits and licences](SAMPLES-NOTICE.md)

**Flash chip compatibility:** Blueberry 0.1.12 supports the original Puya chip and the newer UCUN UC25HQ80. UCUN UC25HQ80 support has been tested in emulation only and has not been tested on physical hardware.

1. [Download `FM1-Blueberry.fwsc`](https://github.com/Jonathon-S/FM1-Blueberry/releases/latest/download/FM1-Blueberry.fwsc). See [release notes and previous versions](https://github.com/Jonathon-S/FM1-Blueberry/releases).
2. Open [M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/). Follow its [connection and backup guide](https://jvitkauskas.github.io/m-apps/flasher/guide/) to enter download mode and save a full flash backup before installing.
3. In M-Flasher, use **FLASH FIRMWARE** (FIRMWARE mode), choose `FM1-Blueberry.fwsc`, and follow the prompts.

Keep that backup if switching from another firmware. Blueberry can reclaim space occupied by save data it cannot use.

## Export projects

### In your browser · Blueberry 0.1.11 or later

1. Stop playback on the FM-1. Save your work and wait for saving to finish.
2. Connect the FM-1 to your computer with a USB data cable. Leave it in normal playing mode.
3. Open [Blueberry Projects](https://jonathon-s.github.io/FM1-Blueberry/) in **Chrome or Edge** on your computer.
4. Click **Connect FM-1 via USB**. Select **FM1** in the browser window and click **Connect**.
5. Wait for **Safe to disconnect**. You can now unplug the FM-1. Keep the browser tab open.
6. Choose the projects and audio you want. Click **Export ZIP**, then **Download ZIP** when it appears.

Unzip the download to find a folder for each project, with the project files and your chosen WAVs. The browser reads saved projects without changing the FM-1. Your music stays on your computer.

- **Stereo mix** keeps your saved mutes.
- **Track stems** exports a WAV for each non-silent track. Choose **With FX** or **Dry**.
- **FX sends** exports reverb, delay and chorus as separate WAVs. Choose **Dry** stems if you plan to mix these in yourself.

### Older firmware or a full backup

On **0.1.9 or 0.1.10**, choose **Use MIDI** instead of **Connect FM-1 via USB** and allow MIDI access. If the FM-1 doesn't reply, use the Mac app.

[![Download Blueberry Projects for Mac](assets/download-projects.svg)](https://github.com/Jonathon-S/FM1-Blueberry/releases/latest/download/Blueberry-Projects-Mac.zip)

The Mac app works with **Blueberry 0.1.6 and later** on Apple silicon Macs running macOS 14 or later. It also saves a full device backup.

1. Unzip and open **Blueberry Projects**. Stop playback, save your work and connect the FM-1 by USB.
2. Choose your audio and destination. Click **Export projects**.
3. Keep the FM-1 connected while it restarts. Wait for **FM-1 back online** before unplugging. Finder opens the folder when the audio is ready.

[Export options, troubleshooting and backup instructions](projects/)

## Features

### Sequencer

- 8 tracks with up to 20 simultaneous voices
- 11 sections (A–K), each up to 16 bars
- 8,000 events per project (notes and parameter locks)
- Parameter locks
- Individual bar and section toggling
- Note repeat and probability
- Undo and redo

### Performance

- Velocity-sensitive keys with adjustable sensitivity
- Performance mode with instant, end-of-bar or end-of-section jumps between sections and bars
- Mixer with individual track mute toggles
- 16 Punch In FX with pressure sensitivity
- Control All for temporary parameter changes across all tracks, restored on release
- Arpeggiator

### Sound

- Morphing between two selectable single-cycle waveforms, with adjustable depth and speed
- 59 drum kits with 11 sounds each, with 136 HIT choices from 128 stored sounds
- 54 individual drum and percussion presets
- Per-track vibrato, tremolo and filter modulation

### Mixing and effects

- Per-track volume and pan
- Reverb, delay, chorus and bitcrusher
- Eight-channel real-time oscilloscope

### Storage

- Project saving and loading
- Custom preset saving and loading

## Screenshots

The buttons are listed left to right across the top row, then the bottom row.

<table>
  <tr>
    <td colspan="2"><h3>FX</h3>Tap to open the effects pages and tap again to cycle through them. Hold FX for Punch In FX.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Track sends</strong></td>
    <td width="50%" valign="top"><strong>Reverb</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/fx-sends.png" width="160" alt="Track sends firmware screen"><br>
    Send the selected track to reverb, delay, chorus and bit crush.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/reverb.png" width="160" alt="Reverb firmware screen"><br>
    Adjust room size, damping, tone and return level.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Delay</strong></td>
    <td width="50%" valign="top"><strong>Chorus</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/delay.png" width="160" alt="Delay firmware screen"><br>
    Set delay time, feedback, colour and mix.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/chorus.png" width="160" alt="Chorus firmware screen"><br>
    Set modulation rate, depth and mix.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Bit crush</strong></td>
    <td width="50%" valign="top"><strong>Punch In FX</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/bit-crush.png" width="160" alt="Bit crush firmware screen"><br>
    Set bit depth, downsampling rate, low-pass filter and mix.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/punch-in-fx.png" width="160" alt="Punch In FX firmware screen"><br>
    Play the white keys to apply temporary effects.</td>
  </tr>
  <tr>
    <td colspan="2"><h3>SEL</h3>Tap for the track mixer, then tap again for the master compressor. Hold SEL for the eight-track oscilloscope.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Track mixer</strong></td>
    <td width="50%" valign="top"><strong>Master compressor</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/mixer.png" width="160" alt="Track mixer firmware screen"><br>
    Read track levels and mute tracks.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/master.png" width="160" alt="Master compressor firmware screen"><br>
    Set threshold, ratio, release and makeup gain.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Oscilloscopes</strong></td>
    <td width="50%" valign="top"></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/oscilloscopes.png" width="160" alt="Eight distinct live waveforms on the Oscilloscopes screen"><br>
    See the live waveform for each of the eight tracks playing together.</td>
    <td width="50%" valign="top"></td>
  </tr>
  <tr>
    <td colspan="2"><h3>ENV</h3>Tap for the amp envelope, then tap again for the filter envelope.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Amp envelope</strong></td>
    <td width="50%" valign="top"><strong>Filter envelope</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/amp-envelope.png" width="160" alt="Amp envelope firmware screen"><br>
    Shape the attack, decay, sustain and release.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/filter-envelope.png" width="160" alt="Filter envelope firmware screen"><br>
    Shape the cutoff movement over each note.</td>
  </tr>
  <tr>
    <td colspan="2"><h3>LFO</h3>Tap to reopen the last LFO page, then tap again to switch pages.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Tremolo and vibrato</strong></td>
    <td width="50%" valign="top"><strong>Filter LFO</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/pitch-lfo.png" width="160" alt="Tremolo and vibrato firmware screen"><br>
    Set separate rates and depths for volume and pitch.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/filter-lfo.png" width="160" alt="Filter LFO firmware screen"><br>
    Modulate the filter and adjust ducking.</td>
  </tr>
  <tr>
    <td colspan="2"><h3>EDIT</h3>Tap for the wavetable editor or the sound controls, depending on the preset. Tap again for Voice where available.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Wavetable editor</strong></td>
    <td width="50%" valign="top"><strong>Kit sound</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/wave-edit.png" width="160" alt="Wavetable editor firmware screen"><br>
    Choose two waves and adjust the movement between them.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/sound.png" width="160" alt="Kit sound firmware screen"><br>
    Set the chance of reverse playback. Fully right is 100% forward, fully left is 100% reverse, and the centre is about 50/50.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Voice</strong></td>
    <td width="50%" valign="top"></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/voice.png" width="160" alt="Voice firmware screen"><br>
    Choose a voice mode and set glide.</td>
    <td width="50%" valign="top"></td>
  </tr>
  <tr>
    <td colspan="2"><h3>GLO</h3>Tap to cycle through tempo, track performance and count-in. Hold GLO for Settings, then turn SELECT to browse.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Tempo and timing</strong></td>
    <td width="50%" valign="top"><strong>Track performance</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/global-tempo.png" width="160" alt="Tempo and timing firmware screen"><br>
    Set tempo, shuffle, quantise and metronome.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/global-track.png" width="160" alt="Track performance firmware screen"><br>
    Set probability, velocity and note repeat.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Count-in</strong></td>
    <td width="50%" valign="top"><strong>Settings</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/global-record.png" width="160" alt="Count-in firmware screen"><br>
    Set the recording count-in.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/settings.png" width="160" alt="Settings firmware screen"><br>
    Adjust control sensitivity, velocity and playing preferences.</td>
  </tr>
  <tr>
    <td colspan="2"><h3>HOME</h3>Tap to return to the synth display. Tap again for the performance controls.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Synth home</strong></td>
    <td width="50%" valign="top"><strong>Performance controls</strong></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/synth.png" width="160" alt="Synth home firmware screen"><br>
    See the live waveform and adjust tone, wave, drive and volume.</td>
    <td width="50%" valign="top"><img src="assets/screenshots/home-performance.png" width="160" alt="Performance controls firmware screen"><br>
    Adjust pitch, pan, drift and analog variation.</td>
  </tr>
  <tr>
    <td colspan="2"><h3>SAVE</h3>Background saves wait for live playing and effect tails to finish. After editing or playing by hand, leave a few seconds of silence before switching off. Use SAVE to keep a named copy.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Projects and presets</strong></td>
    <td width="50%" valign="top"></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/projects.png" width="160" alt="Projects and presets firmware screen"><br>
    Save or load projects and save individual sounds.</td>
    <td width="50%" valign="top"></td>
  </tr>
  <tr>
    <td colspan="2"><h3>ARP</h3>Tap to toggle the arpeggiator and open its controls.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Arpeggiator</strong></td>
    <td width="50%" valign="top"></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/arp.png" width="160" alt="Arpeggiator firmware screen"><br>
    Set the rate, octave range, gate and direction.</td>
    <td width="50%" valign="top"></td>
  </tr>
  <tr>
    <td colspan="2"><h3>SEQ</h3>Tap for the sequencer editor. In SONG mode, hold SEQ and tap a black key to turn its section on or off.</td>
  </tr>
  <tr>
    <td width="50%" valign="top"><strong>Sequencer</strong></td>
    <td width="50%" valign="top"></td>
  </tr>
  <tr>
    <td width="50%" valign="top"><img src="assets/screenshots/sequencer.png" width="160" alt="Sequencer firmware screen"><br>
    Edit sections, bars and track timing.</td>
    <td width="50%" valign="top"></td>
  </tr>
</table>

### PLAY / STOP

Start or stop sequencer playback. After Stop, autosave waits for two seconds of quiet. If sound continues, Puya starts saving after ten seconds. UCUN waits for quiet. If you need to power off sooner, save manually and wait for the save to finish.

### REC

Start or stop recording. Set the [count-in under GLO](#glo).

## Shortcuts

### Recording, clearing and undo

| Shortcut | Action |
| --- | --- |
| Hold **REC** | Clear the selected track’s notes and parameter locks. |
| On a **KIT** track, hold one black key, then hold **REC** | Clear that hit’s notes only. |
| Hold **REC + PLAY** | Clear only the selected track’s parameter locks. |
| Hold **REC + SEQ** | Clear all tracks’ notes and parameter locks in the current section. |
| Hold **REC + GLO** | Clear notes and parameter locks on all tracks in all enabled sections, or in the current loop. |
| Hold **REC + PLAY + GLO** | Clear all project parameter locks. Keep all notes. |
| Hold **GLO** and tap **OCT−** | Undo. |
| Hold **GLO** and tap **OCT+** | Redo. |

### Live performance

| Shortcut | Action |
| --- | --- |
| Hold **OCT− + OCT+** for Control All | Turn knobs to affect all tracks. Release to restore. |
| Hold **FX** | Open Punch In FX. |
| Hold **EDIT** | Randomise the sound of the current track. |
| Hold **SEL** | Open the eight-track oscilloscope. |
| Hold **GLO** | Open Settings. |

### Mixer keys

| Shortcut | Action |
| --- | --- |
| Mixer **white keys 1–8** | Toggle track mutes. |
| Mixer **black keys** | Jump to an enabled section in SONG or any section in PERFORM. The arrangement stays unchanged. |

### Sections and bars

| Shortcut | Action |
| --- | --- |
| Hold **SEQ** and press a **black** or **white** key in SONG mode | Toggle a section with a black key or a bar with a white key. Notes stay intact. |
| Hold **SEQ** and press a **black** or **white** key in PERFORM mode | Jump to a section with a black key or an existing bar with a white key. |

#### To choose SONG or PERFORM mode

Hold **GLO**, turn **SELECT** to **Playback**, then turn **K1** to set **Play Mode**.

SONG plays sections in order. PERFORM loops the current section. In both modes, **K2** sets **Section Change** to **Instant**, **Bar End** or **Sec End**. **K3** sets the mute scope and **K4** controls USB sync. With playback stopped, SEL selects the destination immediately. During playback, press a queued destination again to cancel. In SONG, pressing an inactive section leaves playback and any queued jump unchanged.

In both modes, a solid white box marks the current section. A blinking outline marks a queued jump. On SEQ, an underline appears only when you edit a different section.

#### Instruments by section

Hold **GLO**, turn **SELECT** to **Sequencer 2**, then turn **K3** to set **Instruments**.

- **GLOBAL** shares each track’s sound across the song.
- **SECTION** lets you use a kick on track 1 in A and a bass on track 1 in B. You can also keep the same preset and change its cutoff, envelope or effects sends in B.

The first time you choose **SECTION**, all sections start with the current eight sounds. Each section then remembers its own instruments, sound settings, kit hits and arpeggiator settings. Level, pan, duck and track tone stay with the track. Set mutes separately under **Playback**.

Switching back to **GLOBAL** uses the current section’s sounds. Choose **SECTION** again to recall the sounds you saved for each section.

### Sequencer edit shortcuts

| Shortcut | Action |
| --- | --- |
| In **Edit**, tap **OCT−** | Halve the section and keep the first half. |
| In **Edit**, tap **OCT+** | Double the section by repeating its notes and locks, up to 16 bars. |
| In **Copy**, tap two keys of the same colour | Copy from source to destination. Black keys copy sections. White keys copy bars in the displayed section. Copy skips muted tracks. Tap the source again or press **OCT−** to cancel. |

### Drum kits

The [kit list](assets/kit-sources.csv) shows the source of each key, including the 808, 909, acoustic, synthesized and hybrid kits.

SLATE takes the fourth kit slot. Its kicks, ghost note, closed hat and tom come from Aasimonster. The snare and rim come from VCSL, and the pedal and open hats come from Gogodze Phu. It pairs the FreePats ride with the same crash as MULDJORD. Turn HIT on the crash key to try the darker Unruly crash (HIT 43).

Play a drum key and turn **HIT** (HOME K2). Each click steps through one matching sound, wrapping in both directions. Both kick keys browse all kicks. Snares and ghost notes share a list, as do closed and pedal hats. Rims, claps, open hats, rides, crashes and toms each have their own list. The number shown is the bank’s HIT number, so it can skip numbers.

The key remembers your selection when you switch to another key. Select its original HIT to restore the kit tuning. While recording, a turn writes a step lock for the selected key. Save your song to keep your choices. Recalling a different kit resets the key assignments.

HIT 128–135 add two snares, two closed hats, two pedal hats, a rim and a ghost note. Try CARBON for the Monster snare and pedal hat, COAST for the Phu snare and closed hat, or WHARF for both VCSL hats.

The three acoustic rides and three acoustic crashes play their recorded decay once. At the original pitch the rides run 742–1,003 ms and the crashes run 596–1,231 ms. MULDJORD pairs the longest ride and crash. HIT 128–129 retain 300 and 260 ms of the two snare recordings. The closed hats on HIT 130–131 last 190 and 175 ms, and the pedal hats on HIT 132–133 last 95 and 135 ms.

Each drum hit plays once. No drum tail loops or uses a crossfade. The acoustic open hats use Muldjord (857 ms), Gogodze Phu (644 ms) and Big Rusty (698 ms) with different tunings. A closed or pedal hat still chokes an open hat on the same track.

In the 808 kit, the third black key from the right in Kit Seq plays a 900 ms reverse swell (HIT 136). Play that key and turn **HIT** one click clockwise for the forward 808 ride (HIT 9). One click back restores the swell. Both directions share one recording. REV flips the direction of the selected sound. The next black key plays the 821 ms crash forward.

Version 0.1.12 stores instruments by section in a new project format. To revisit older songs on the FM-1, keep the matching firmware and a full flash backup.

Version 0.1.6 preserves the positions of all 59 kits, 54 individual presets and the existing HIT numbers. Songs using the former FreePats kit or its individual sounds now recall the replacement sounds. Saved HIT 9 locks always play the forward ride at zero REV. The default 808 ride key still plays backwards.


### Kit step sequencing

Set **Kit Seq** under **Settings → Sequencer 2**, then select a kit track.

- **LANES:** White keys show the steps for the selected hit.
- **SHARED:** White keys show steps for all hits.
- In **SHARED**, tap a lit white key on its own to clear all hits on that step.

| Shortcut in LANES mode | Action |
| --- | --- |
| Hold a **black** key, then tap a **white** key | Add that hit to the step. |
| Hold **white** keys, then tap a **black** key | Add that hit to the held steps. |
| Tap **OCT− / OCT+** on the kit grid | Browse bars in the current section. |

### System shortcuts

| Shortcut | Action |
| --- | --- |
| While stopped, hold **OCT− + OCT+**, then add **GLO** for about **5 seconds** | Enter firmware download mode. |
| Power on while holding **OCT− + OCT+** | Teach Blueberry the panel controls. Follow the prompts to press each button and turn each knob clockwise. Blueberry saves the assignments and turn directions. |
| Power on while holding physical **OCT−** alone | Open USB Rescue with audio off. |

## Credits and licence

- Sodwave (isod89) — [SLOOP](https://github.com/isod89/sloop-fm1), the basis for Blueberry.
- Leo Kuroshita and Hügelton Instruments — [Felucca](https://github.com/hugelton/Felucca), the basis for SLOOP.
- Kerem Kılıç and Ellic Studio — [Melodee](https://github.com/keremimo/melodee), with contributions retained in Blueberry.
- dmajka — [Elixir](https://github.com/dmajka/elixir), used during development.
- Charles Vestal — [X0X](https://github.com/charlesvestal/fm1-x0x), for hardware support including the FM-1’s second core.

The firmware code is [GPL-3.0-only](LICENSE). See the [sample credits](SAMPLES-NOTICE.md) and [third-party notices](THIRD_PARTY.md).

[Developer build instructions](BUILD.md)
