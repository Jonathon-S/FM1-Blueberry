# FM1 Blueberry

Blueberry is a custom firmware for the M-VAVE FM-1.

## Download and install

[![Download the latest FM1 Blueberry firmware](assets/download-firmware.svg)](https://github.com/Jonathon-S/FM1-Blueberry/releases/latest/download/FM1-Blueberry.fwsc)

**Flash chip compatibility:** Blueberry 0.1.4 supports the original Puya chip and the newer UCUN UC25HQ80. UCUN UC25HQ80 support has been tested in emulation only and has not been tested on physical hardware.

1. [Download `FM1-Blueberry.fwsc`](https://github.com/Jonathon-S/FM1-Blueberry/releases/latest/download/FM1-Blueberry.fwsc). See [release notes and previous versions](https://github.com/Jonathon-S/FM1-Blueberry/releases).
2. Open [M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/). Follow its [connection and backup guide](https://jvitkauskas.github.io/m-apps/flasher/guide/) to enter download mode and save a full flash backup before installing.
3. In M-Flasher, use **FLASH FIRMWARE** (FIRMWARE mode), choose `FM1-Blueberry.fwsc`, and follow the prompts.

Keep that backup if switching from another firmware. Blueberry can reclaim space occupied by save data it cannot use.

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
- 59 drum kits with 11 sounds each, drawn from 135 distinct hits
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

### FX

Tap to open the effects pages and tap again to cycle through them. Hold FX for Punch In FX.

<table>
  <tr>
    <td><strong>Track sends</strong><br>
    <img src="assets/screenshots/fx-sends.png" width="160" alt="Track sends firmware screen"><br>
    Send the selected track to reverb, delay, chorus and bit crush.</td>
    <td><strong>Reverb</strong><br>
    <img src="assets/screenshots/reverb.png" width="160" alt="Reverb firmware screen"><br>
    Adjust room size, damping, tone and return level.</td>
  </tr>
  <tr>
    <td><strong>Delay</strong><br>
    <img src="assets/screenshots/delay.png" width="160" alt="Delay firmware screen"><br>
    Set delay time, feedback, colour and mix.</td>
    <td><strong>Chorus</strong><br>
    <img src="assets/screenshots/chorus.png" width="160" alt="Chorus firmware screen"><br>
    Set modulation rate, depth and mix.</td>
  </tr>
  <tr>
    <td><strong>Bit crush</strong><br>
    <img src="assets/screenshots/bit-crush.png" width="160" alt="Bit crush firmware screen"><br>
    Set bit depth, downsampling rate, low-pass filter and mix.</td>
    <td><strong>Punch In FX</strong><br>
    <img src="assets/screenshots/punch-in-fx.png" width="160" alt="Punch In FX firmware screen"><br>
    Play the white keys to apply temporary effects.</td>
  </tr>
</table>

### SEL

Tap for the track mixer, then tap again for the master compressor. Hold SEL for the eight-track oscilloscope.

<table>
  <tr>
    <td><strong>Track mixer</strong><br>
    <img src="assets/screenshots/mixer.png" width="160" alt="Track mixer firmware screen"><br>
    Read track levels and mute tracks.</td>
    <td><strong>Master compressor</strong><br>
    <img src="assets/screenshots/master.png" width="160" alt="Master compressor firmware screen"><br>
    Set threshold, ratio, release and makeup gain.</td>
  </tr>
  <tr>
    <td><strong>Oscilloscopes</strong><br>
    <img src="assets/screenshots/oscilloscopes.png" width="160" alt="Eight distinct live waveforms on the Oscilloscopes screen"><br>
    See the live waveform for each of the eight tracks playing together.</td>
    <td></td>
  </tr>
</table>

### ENV

Tap for the amp envelope, then tap again for the filter envelope.

<table>
  <tr>
    <td><strong>Amp envelope</strong><br>
    <img src="assets/screenshots/amp-envelope.png" width="160" alt="Amp envelope firmware screen"><br>
    Shape the attack, decay, sustain and release.</td>
    <td><strong>Filter envelope</strong><br>
    <img src="assets/screenshots/filter-envelope.png" width="160" alt="Filter envelope firmware screen"><br>
    Shape the cutoff movement over each note.</td>
  </tr>
</table>

### LFO

Tap to reopen the last LFO page, then tap again to switch pages.

<table>
  <tr>
    <td><strong>Tremolo and vibrato</strong><br>
    <img src="assets/screenshots/pitch-lfo.png" width="160" alt="Tremolo and vibrato firmware screen"><br>
    Set separate rates and depths for volume and pitch.</td>
    <td><strong>Filter LFO</strong><br>
    <img src="assets/screenshots/filter-lfo.png" width="160" alt="Filter LFO firmware screen"><br>
    Modulate the filter and adjust ducking.</td>
  </tr>
</table>

### EDIT

Tap for the wavetable editor or the sound controls, depending on the preset. Tap again for Voice where available.

<table>
  <tr>
    <td><strong>Wavetable editor</strong><br>
    <img src="assets/screenshots/wave-edit.png" width="160" alt="Wavetable editor firmware screen"><br>
    Choose two waves and adjust the movement between them.</td>
    <td><strong>Kit sound</strong><br>
    <img src="assets/screenshots/sound.png" width="160" alt="Kit sound firmware screen"><br>
    Set the chance of reverse playback. Fully right is 100% forward, fully left is 100% reverse, and the centre is about 50/50.</td>
  </tr>
  <tr>
    <td><strong>Voice</strong><br>
    <img src="assets/screenshots/voice.png" width="160" alt="Voice firmware screen"><br>
    Choose a voice mode and set glide.</td>
    <td></td>
  </tr>
</table>

### GLO

Tap to cycle through tempo, track performance and count-in. Hold GLO for Settings, then turn SELECT to browse.

<table>
  <tr>
    <td><strong>Tempo and timing</strong><br>
    <img src="assets/screenshots/global-tempo.png" width="160" alt="Tempo and timing firmware screen"><br>
    Set tempo, shuffle, quantise and metronome.</td>
    <td><strong>Track performance</strong><br>
    <img src="assets/screenshots/global-track.png" width="160" alt="Track performance firmware screen"><br>
    Set probability, velocity and note repeat.</td>
  </tr>
  <tr>
    <td><strong>Count-in</strong><br>
    <img src="assets/screenshots/global-record.png" width="160" alt="Count-in firmware screen"><br>
    Set the recording count-in.</td>
    <td><strong>Settings</strong><br>
    <img src="assets/screenshots/settings.png" width="160" alt="Settings firmware screen"><br>
    Adjust control sensitivity, velocity and playing preferences.</td>
  </tr>
</table>

### HOME

Tap to return to the synth display. Tap again for the performance controls.

<table>
  <tr>
    <td><strong>Synth home</strong><br>
    <img src="assets/screenshots/synth.png" width="160" alt="Synth home firmware screen"><br>
    See the live waveform and adjust tone, wave, drive and volume.</td>
    <td><strong>Performance controls</strong><br>
    <img src="assets/screenshots/home-performance.png" width="160" alt="Performance controls firmware screen"><br>
    Adjust pitch, pan, drift and analog variation.</td>
  </tr>
</table>

### SAVE

Background saves wait for live playing and effect tails to finish. After editing or playing by hand, leave a few seconds of silence before switching off. Use SAVE to keep a named copy.

<table>
  <tr>
    <td><strong>Projects and presets</strong><br>
    <img src="assets/screenshots/projects.png" width="160" alt="Projects and presets firmware screen"><br>
    Save or load projects and save individual sounds.</td>
  </tr>
</table>

### ARP

Tap to toggle the arpeggiator and open its controls.

<table>
  <tr>
    <td><strong>Arpeggiator</strong><br>
    <img src="assets/screenshots/arp.png" width="160" alt="Arpeggiator firmware screen"><br>
    Set the rate, octave range, gate and direction.</td>
  </tr>
</table>

### SEQ

Tap for the sequencer editor. In SONG mode, hold SEQ and tap a black key to turn its section on or off.

<table>
  <tr>
    <td><strong>Sequencer</strong><br>
    <img src="assets/screenshots/sequencer.png" width="160" alt="Sequencer firmware screen"><br>
    Edit sections, bars and track timing.</td>
  </tr>
</table>

### PLAY / STOP

Start or stop sequencer playback.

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
| Mixer **black keys** | Select a section in SONG mode or jump to it in PERFORM mode. |

### Sections and bars

| Shortcut | Action |
| --- | --- |
| Hold **SEQ** and press a **black** or **white** key in SONG mode | Toggle a section with a black key or a bar with a white key. Notes stay intact. |
| Hold **SEQ** and press a **black** or **white** key in PERFORM mode | Jump to a section with a black key or an existing bar with a white key. |

#### To choose SONG or PERFORM mode

Hold **GLO**, turn **SELECT** to **Playback**, then turn **K1** to set **Play Mode**.

SONG plays sections in order. PERFORM loops the current section. In PERFORM, set Section Change to jump immediately, at the end of a bar or at the end of a section.

### Sequencer edit shortcuts

| Shortcut | Action |
| --- | --- |
| In **Edit**, tap **OCT−** | Halve the section and keep the first half. |
| In **Edit**, tap **OCT+** | Double the section by repeating its notes and locks, up to 16 bars. |
| In **Copy**, tap two keys of the same colour | Copy from source to destination. Black keys copy sections. White keys copy bars in the displayed section. Copy skips muted tracks. Tap the source again or press **OCT−** to cancel. |

### Drum kits

The [kit list](assets/kit-sources.csv) shows the source of each key, including the 808, 909, acoustic, synthesized and hybrid kits.

Each of the 11 keys has a different combination of source and tuning across the 59 kits. The 808, 909, MULDJORD and FREEPATS keep their original tuning. Neighboring kits in fixed order use different ride and crash recordings. Songs that use kit defaults will pick up the new tunings and cymbal choices.

Select a key and turn **HIT** to assign any of the 135 sounds. Choosing a different hit uses its original tuning. Returning to the default restores the kit tuning. HIT 128–135 add two snares, two closed hats, two pedal hats, a rim and a ghost note. Try CARBON for the Monster snare and pedal hat, COAST for the Phu snare and closed hat, or WHARF for both VCSL hats.

The three acoustic rides and three acoustic crashes play their recorded decay once. At the original pitch the rides run 415–780 ms and the crashes run 590–1,080 ms. MULDJORD pairs the longest ride and crash. HIT 128–129 retain 300 and 260 ms of the two snare recordings. The closed hats on HIT 130–131 last 190 and 175 ms, and the pedal hats on HIT 132–133 last 95 and 135 ms.

The 808 and 909 hats, rides and crashes now play once at their original tuning, including when you assign the same hits to another kit at zero transposition. The 808 crash fades over its final 240 ms and lasts 1.60 seconds. The 909 ride lasts 1.15 seconds and its synthesized crash lasts 1 second. Only the other kits’ short open hat recordings use tempo-dependent overlapping tails. A closed or pedal hat cuts off an open hat on its own track.

Back up songs before updating. Version 0.1.4 preserves the kit order, all 54 individual presets and the HIT numbers from 0.1.3. Songs using kit defaults can sound different because of the new decays, tuning and cymbal choices.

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
