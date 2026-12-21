# FM1 Blueberry

Blueberry is a custom firmware for the M-VAVE FM-1.

## Download and install

1. Download `FM1-Blueberry.fwsc` from the assets on the [FM1 Blueberry Releases page](https://github.com/Jonathon-S/FM1-Blueberry/releases).
2. Open [M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/). Follow its [connection and backup guide](https://jvitkauskas.github.io/m-apps/flasher/guide/) to enter download mode and save a full flash backup before installing.
3. In M-Flasher, use **FLASH FIRMWARE** (FIRMWARE mode), choose `FM1-Blueberry.fwsc`, and follow the prompts.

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
- 9 drum kits with 11 sounds each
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
    Adjust the chance of playing a kit hit in reverse.</td>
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

Tap for the sequencer editor. Hold SEQ to open the section overview.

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

Start or stop recording. Recording from a stopped state also starts playback. Set the [count-in under GLO](#glo).

## Shortcuts

### Recording, clearing and undo

Clear shortcuts take effect after about **0.9 seconds** of continuous hold. Release early to cancel. A short tap of **REC** alone toggles recording.

| Shortcut | Action |
| --- | --- |
| Tap **REC** | Start or stop recording. Starting from stopped also starts playback. |
| Hold **REC** | Clear the selected track's notes and track-owned locks, including its recorded repeat-rate locks. Other tracks and shared locks are preserved. |
| Hold one black kit key, then hold **REC** | Clear only that hit's notes, leaving locks intact. Hold exactly one black kit key before pressing REC and keep it held. Use this on a kit track outside the SEQ editor and mixer. |
| Hold **REC + PLAY** | Clear only the selected track's locks, including its repeat-rate locks. Notes and other tracks' locks are preserved. |
| Hold **REC + SEQ** | Clear every track's notes and locks throughout the edited section, or the current playback section if the editor is closed. Includes disabled and hidden bars and ignores any bar loop. |
| Hold **REC + GLO** | Clear all tracks' notes and locks across enabled sections, including hidden and disabled bars, while preserving disabled sections. If a bar loop is set, clear only its inclusive bar range in the current section, including disabled bars inside it. This scope applies even when stopped. |
| Hold **REC + PLAY + GLO** | Clear all parameter locks across the project, including global locks and locks in disabled sections and bars. Notes are preserved. |
| Hold **GLO**, tap **OCT−** or **OCT+** | Undo or redo the most recent supported edit. Release playing keys first. Recording, individual event edits, HALF and the all-locks clear are covered. Other clears, COPY and DOUBLE reset the undo history. |

**REC** alone, kit-hit clearing, and **REC + PLAY** affect only enabled bars in the displayed or edited section. If a bar loop is set, they affect only enabled bars inside that loop in the current playback section, even when stopped.

### Live performance

| Shortcut | Action |
| --- | --- |
| Hold **OCT− + OCT+** | Use Control All. Turn a supported knob to change compatible tracks or a global setting temporarily. Tap **ARP** while holding both to toggle it across applicable tracks. Release either octave button to restore the underlying values. |
| Hold **FX** | Open Punch In FX. Press one or more white keys to apply effects while held. Tap **FX** again to close the overlay. |
| Hold **EDIT** | Randomise the selected sound after about 0.9 seconds. Settings → Controls → Hold Edit Randomises chooses whether to vary the current sound's parameters or also select a different category and preset. |
| Hold **SEL** | Open the eight-channel oscilloscope. |
| Hold **GLO** | Open Settings after about 0.9 seconds. Turn **SELECT** to browse pages. |
| Tap **ARP** | Toggle the selected track's arpeggiator and open its controls. |
| Tap **HOME** again | Alternate between the synth and performance displays. |

### Punch In FX key map

Read each group from top to bottom on the FX screen. The left column maps to white keys 1–8 and the right column to keys 9–16, counted left to right on the keyboard.

| White key | Left screen column | White key | Right screen column |
| --- | --- | --- | --- |
| 1 | Tremolo 1/4 | 9 | Downsample |
| 2 | Tremolo 1/8 | 10 | Octave up |
| 3 | Tremolo 1/16 | 11 | Octave down |
| 4 | Tremolo 1/32 | 12 | Freeze |
| 5 | Low-pass filter | 13 | Reverb |
| 6 | High-pass filter | 14 | Delay |
| 7 | Band-pass filter | 15 | Chorus |
| 8 | Bitcrusher | 16 | Drive |

Enable pressure response under **GLO** (hold) → **Controls** → **Punch FX Pressure**. The octave effects use a fixed shift and cancel each other when held together.

### Mixer and scope controls

| Shortcut | Action |
| --- | --- |
| Tap **SEL** | Open the mixer. Tap again to switch to the master compressor. |
| Mixer **white keys 1–8** | Toggle individual track mutes. Set their scope under Settings → Playback → Mute. |
| Mixer **black keys** | Select a section in SONG or jump to it in PERFORM. |
| Mixer **SELECT**, then **K1–K4** | Select a track and its bank of four. The four knobs adjust the volumes in that bank. |
| Hold **SEL**, then turn **K1** or **K2** | Adjust the oscilloscope's horizontal time scale or vertical trace height. |

### Sections, bars and loops

| Shortcut | Action |
| --- | --- |
| Hold **SEQ** | Show the section controls. Black keys follow the displayed section order. |
| Hold **SEQ** + a **black** or **white** key in SONG | Toggle a section with a black key or a bar with a white key. Turning either off preserves its notes. Keep at least one section and one bar enabled. |
| Hold **SEQ** + a **black** or **white** key in PERFORM | Jump to a section or an existing bar. Press a queued target again to cancel it, or choose another target to replace it. |
| Hold **PLAY** + one or two enabled **white** bar keys | Tap one white key to loop a bar. Tap a second during the same hold to set the opposite end of the range. Do this outside the mixer. |
| Clear a bar loop | In SONG, open the **SEL** mixer and tap the black key for the current enabled section. In PERFORM, hold **SEQ** and tap the current section's black key. Stopping playback normally retains the loop. |

Choose **SONG** or **PERFORM** under **GLO** (hold) → **Playback** → **Play Mode**. SONG follows the section order. PERFORM repeats the current section until you jump. **Section Change** sets jumps to instant (preserving musical position), bar end or section end.

### Sequencer edit commands

| Shortcut | Action |
| --- | --- |
| Tap **SEQ**, turn **K1** | Open the editor and choose Edit, Copy, Section Move or Clear. |
| **Edit** | Turn **K2** to select a section or tap its black key. Turn **K3** to set its length, or tap white keys to toggle individual bars. |
| **Edit + OCT− / OCT+** | HALF keeps the first half of the section. DOUBLE repeats the notes and locks to fill the new half, up to 16 bars. |
| **Copy** | Tap a source and destination of the same key colour. Use black for sections or white for bars in the displayed section. Tap the source again or press **OCT−** to cancel. Copy skips muted tracks. |
| **Section Move** | Select a section with **K2** and move it in the playback order with **K3**. |
| **Clear** | Turn **SELECT** or **K2** for track or ALL, **K3** for section or ALL, and **K4** for bar or ALL. Release REC and any playing keys, then tap **OCT+** to confirm or **OCT−** to cancel. |

### Kit step sequencing

Hold **GLO** and set **Sequencer 2 → Kit Seq** to **Lanes** or **Shared**. The drum grid opens automatically on a kit track. Return to **HOME** to use it without the arranger or mixer taking over the keys.

| Shortcut | Action |
| --- | --- |
| Tap a **black** key | Play a kit hit. In Lanes, it also selects the hit shown on the white steps. |
| Tap a **white** key | In Lanes, toggle the selected hit on that step. In Shared, tapping a lit step without holding a black key clears all hits at that step. |
| Hold a **black** key, then tap a **white** key | Add that hit to the step in Lanes. Toggle that hit on the step in Shared. |
| Hold one or more **white** keys, then tap a **black** key | Place that hit on the held steps in either mode. |
| Tap **OCT− / OCT+** | Browse bars of the current section while using the kit grid. |

### Saving and loading

| Shortcut | Action |
| --- | --- |
| Tap **SAVE** | Open the project and preset menu. Tap again to close it. |
| Turn **SELECT**, tap **OCT+ / OCT−** | Browse menu entries or slots. **OCT+** selects or confirms and **OCT−** goes back. |
| **Save Preset** | Choose a user slot and name, then confirm. To recall one, use **ALGORITHM** to select **USER** and **PRESETS** to browse. |
| Name editor **K1 / K2 / K3** | Move the cursor, change the character, or delete at the cursor. |

### System shortcuts

| Shortcut | Action |
| --- | --- |
| Hold **GLO** | Open Settings. |
| While stopped, hold **OCT− + OCT+**, then add **GLO** for about **5 seconds** | Enter firmware download mode. Release a button before the countdown finishes to cancel. |
| Power on holding **OCT− + OCT+** | Open button and knob calibration. |
| Power on holding physical **OCT−** alone | Open USB Rescue with audio off. |

## Credits and licence

- Sodwave (isod89) — [SLOOP](https://github.com/isod89/sloop-fm1), the basis for Blueberry.
- Leo Kuroshita and Hügelton Instruments — [Felucca](https://github.com/hugelton/Felucca), the basis for SLOOP.
- Kerem Kılıç and Ellic Studio — [Melodee](https://github.com/keremimo/melodee), with contributions retained in Blueberry.
- dmajka — [Elixir](https://github.com/dmajka/elixir), used during development.
- Charles Vestal — [X0X](https://github.com/charlesvestal/fm1-x0x), for hardware support including the FM-1’s second core.

The firmware code is [GPL-3.0-only](LICENSE). See the [sample credits](SAMPLES-NOTICE.md) and [third-party notices](THIRD_PARTY.md).

[Developer build instructions](BUILD.md)
