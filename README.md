# FM1 Blueberry

Blueberry is a custom firmware for the M-VAVE FM-1.

## Download and install

1. Download `FM1-Blueberry.fwsc` from the assets on the [FM1 Blueberry Releases page](https://github.com/Jonathon-S/FM1-Blueberry/releases).
2. Open [M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/). Follow its [connection and backup guide](https://jvitkauskas.github.io/m-apps/flasher/guide/) to enter download mode and save a full flash backup before installing.
3. In M-Flasher, use **FLASH FIRMWARE** (FIRMWARE mode), choose `FM1-Blueberry.fwsc`, and follow the prompts.

## Screenshots

<table>
  <tr>
    <td><strong>Synth home</strong><br>
    <img src="assets/screenshots/synth.png" width="160" alt="Synth home firmware screen"><br>
    See the live waveform and adjust tone, wave, drive and volume.</td>
    <td><strong>Sequencer</strong><br>
    <img src="assets/screenshots/sequencer.png" width="160" alt="Sequencer firmware screen"><br>
    Edit sections, bars and track timing.</td>
  </tr>
  <tr>
    <td><strong>Punch In FX</strong><br>
    <img src="assets/screenshots/punch-in-fx.png" width="160" alt="Punch In FX firmware screen"><br>
    Hold FX and play the keys to apply temporary effects.</td>
    <td><strong>Oscilloscopes</strong><br>
    <img src="assets/screenshots/oscilloscopes.png" width="160" alt="Eight distinct live waveforms on the Oscilloscopes screen"><br>
    See the live waveform for each of the eight tracks playing together.</td>
  </tr>
  <tr>
    <td><strong>Track mixer</strong><br>
    <img src="assets/screenshots/mixer.png" width="160" alt="Track mixer firmware screen"><br>
    Read track levels and mute tracks.</td>
    <td><strong>Master compressor</strong><br>
    <img src="assets/screenshots/master.png" width="160" alt="Master compressor firmware screen"><br>
    Set threshold, ratio, release and makeup gain.</td>
  </tr>
  <tr>
    <td><strong>Performance controls</strong><br>
    <img src="assets/screenshots/home-performance.png" width="160" alt="Performance controls firmware screen"><br>
    Adjust pitch, pan, drift and analog variation.</td>
    <td><strong>Arpeggiator</strong><br>
    <img src="assets/screenshots/arp.png" width="160" alt="Arpeggiator firmware screen"><br>
    Set the rate, octave range, gate and direction.</td>
  </tr>
  <tr>
    <td><strong>Wavetable editor</strong><br>
    <img src="assets/screenshots/wave-edit.png" width="160" alt="Wavetable editor firmware screen"><br>
    Choose two waves and adjust the movement between them.</td>
    <td><strong>Voice</strong><br>
    <img src="assets/screenshots/voice.png" width="160" alt="Voice firmware screen"><br>
    Choose a voice mode and set glide.</td>
  </tr>
  <tr>
    <td><strong>Kit sound</strong><br>
    <img src="assets/screenshots/sound.png" width="160" alt="Kit sound firmware screen"><br>
    Adjust the chance of playing a kit hit in reverse.</td>
    <td><strong>Amp envelope</strong><br>
    <img src="assets/screenshots/amp-envelope.png" width="160" alt="Amp envelope firmware screen"><br>
    Shape the attack, decay, sustain and release.</td>
  </tr>
  <tr>
    <td><strong>Filter envelope</strong><br>
    <img src="assets/screenshots/filter-envelope.png" width="160" alt="Filter envelope firmware screen"><br>
    Shape the cutoff movement over each note.</td>
    <td><strong>Tremolo and vibrato</strong><br>
    <img src="assets/screenshots/pitch-lfo.png" width="160" alt="Tremolo and vibrato firmware screen"><br>
    Set separate rates and depths for volume and pitch.</td>
  </tr>
  <tr>
    <td><strong>Filter LFO</strong><br>
    <img src="assets/screenshots/filter-lfo.png" width="160" alt="Filter LFO firmware screen"><br>
    Modulate the filter and adjust ducking.</td>
    <td><strong>Track sends</strong><br>
    <img src="assets/screenshots/fx-sends.png" width="160" alt="Track sends firmware screen"><br>
    Send the selected track to reverb, delay, chorus and bit crush.</td>
  </tr>
  <tr>
    <td><strong>Reverb</strong><br>
    <img src="assets/screenshots/reverb.png" width="160" alt="Reverb firmware screen"><br>
    Adjust room size, damping, tone and return level.</td>
    <td><strong>Delay</strong><br>
    <img src="assets/screenshots/delay.png" width="160" alt="Delay firmware screen"><br>
    Set delay time, feedback, colour and mix.</td>
  </tr>
  <tr>
    <td><strong>Chorus</strong><br>
    <img src="assets/screenshots/chorus.png" width="160" alt="Chorus firmware screen"><br>
    Set modulation rate, depth and mix.</td>
    <td><strong>Bit crush</strong><br>
    <img src="assets/screenshots/bit-crush.png" width="160" alt="Bit crush firmware screen"><br>
    Set bit depth, downsampling rate, low-pass filter and mix.</td>
  </tr>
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
  <tr>
    <td><strong>Projects and presets</strong><br>
    <img src="assets/screenshots/projects.png" width="160" alt="Projects and presets firmware screen"><br>
    Save or load projects and save individual sounds.</td>
    <td></td>
  </tr>
</table>

## Credits and licence

- Sodwave (isod89) — [SLOOP](https://github.com/isod89/sloop-fm1), the basis for Blueberry.
- Leo Kuroshita and Hügelton Instruments — [Felucca](https://github.com/hugelton/Felucca), the basis for SLOOP.
- Kerem Kılıç and Ellic Studio — [Melodee](https://github.com/keremimo/melodee), with contributions retained in Blueberry.
- dmajka — [Elixir](https://github.com/dmajka/elixir), used during development.
- Charles Vestal — [X0X](https://github.com/charlesvestal/fm1-x0x), for hardware support including the FM-1’s second core.

The firmware code is [GPL-3.0-only](LICENSE). See the [sample credits](SAMPLES-NOTICE.md) and [third-party notices](THIRD_PARTY.md).

[Developer build instructions](BUILD.md)
