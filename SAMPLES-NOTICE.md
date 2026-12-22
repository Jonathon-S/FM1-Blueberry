# Blueberry sample notice

The [kit source table](assets/kit-sources.csv) identifies the source of each of the 59 kits’ 11 keys in playing order. The same credits apply to one-shots, HIT swaps and processed versions. The hit table in [breaks_data.h](firmware/src/breaks_data.h) lists the sources in pool order.

## TR-808

The Fischer TR-808 kit and its eleven source hits use Michael Fischer's TR-808 Sound Sample Set. The TidalCycles distribution identifies CC0 1.0. See the [sample licence](assets/fischer808/CC0-1.0.txt) and [upstream recordings](https://github.com/tidalcycles/sounds-tr808-fischer).

## Rhythm 9

The 909 KIT uses ten recordings from the [TR-909 JGB pack](https://freesound.org/people/altemark/packs/1643/), sampled by Janne G:son Berg and edited by altemark on Freesound. These recordings are licensed under [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/). The crash was synthesized separately.

Blueberry uses the Ultimate Synth Rhythm 9 selection. The recordings were trimmed, converted to mono, resampled to 22.05 kHz, faded, level-adjusted and encoded as 4-bit IMA ADPCM. These credits also cover the individual 909 presets and all kits that reuse these hits.

| Key | Sound | Freesound ID |
|---|---|---|
| 1 | Kick | [26487](https://freesound.org/people/altemark/sounds/26487/) |
| 2 | Short kick | [26516](https://freesound.org/people/altemark/sounds/26516/) |
| 3 | Snare | [26676](https://freesound.org/people/altemark/sounds/26676/) |
| 4 | Rim | [26670](https://freesound.org/people/altemark/sounds/26670/) |
| 5 | Clap | [26553](https://freesound.org/people/altemark/sounds/26553/) |
| 6 | Closed hat | [26521](https://freesound.org/people/altemark/sounds/26521/) |
| 7 | Half-open hat | [26656](https://freesound.org/people/altemark/sounds/26656/) |
| 8 | Open hat | [26645](https://freesound.org/people/altemark/sounds/26645/) |
| 9 | Ride | [26658](https://freesound.org/people/altemark/sounds/26658/) |
| 10 | Crash | Synthesized |
| 11 | Tom | [26603](https://freesound.org/people/altemark/sounds/26603/) |

## Acoustic recordings

Drum samples provided by DrumGizmo.org. Keep this credit wherever performance credits are given for music using the DrumGizmo kits. No endorsement is implied.

## Session recordings under Creative Commons Attribution 4.0 International

[CC BY 4.0 licence and terms](https://creativecommons.org/licenses/by/4.0/)

- DRS — DRSKit by Jes Eiler (DRSDrums) and DrumGizmo.org. [SFZ port by kinwie](https://github.com/sfzinstruments/DrumGizmo.DRSKit).
- Muldjord — MuldjordKit by Lars Muldjord, DrumGizmo.org. [SFZ port by kinwie](https://github.com/sfzinstruments/DrumGizmo.MuldjordKit).
- Monster — Aasimonster 2.1 by Deva and Chaot4, [DrumGizmo.org](https://drumgizmo.org/wiki/doku.php?id=kits:the_aasimonster).
- FreePats — MuldjordKit recorded by Lars Muldjord in 2010 for DrumGizmo.org, adapted by Roberto (zenvoid.org) for [FreePats](https://freepats.zenvoid.org/Percussion/acoustic-drum-kit.html), version 2020-10-18.

## Public domain dedications

[CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/)

- Rusty — Karoryfer [Big Rusty Drums](https://github.com/sfzinstruments/karoryfer.big-rusty-drums).
- Swirly — Karoryfer [Swirly Drums](https://github.com/sfzinstruments/karoryfer.swirly-drums).
- Unruly — Karoryfer [Unruly Drums](https://github.com/sfzinstruments/karoryfer.unruly-drums).
- Phu — Karoryfer [Gogodze Phu Vol II](https://github.com/sfzinstruments/karoryfer.gogodze-phu-vol-ii).
- Club — [Virtuosity Drums](https://versilian-studios.com/virtuosity-drums/) by Versilian Studios, performed by Austin McMahon at Virtuosity Musical Instruments, Boston. Version 0.925, mid microphone.
- VCSL — Versilian [Community Sample Library](https://github.com/sgossner/VCSL).
- Franken — the only selected hit is the Unruly tom from that composite kit.

## Original synthesis and processing

Cinder, Lagoon, Knuckles, Vector and Lattice denote original synthesized hits made with oscillators, resonant modes and noise. The same source table identifies any recorded hits used alongside them. The 909 crash is also synthesized.

The acoustic hits were selected from the Ultimate Synth libraries. Changes across the bank include microphone mixing, trimming, mono conversion, retuning, filtering, saturation, fades, level balancing and conversion to 22.05 kHz 4-bit IMA ADPCM. Round, Deep, Tape, Cut, Air, Snap, Dry and Box denote processed variations.

The kit defaults reuse these recordings with pitch changes of up to six semitones. The BRK_KIT_TUNE table in [breaks_data.h](firmware/src/breaks_data.h) gives the offsets in the same order as the kit source table. Some hybrid kits pair a ride and crash from different sources.

### Recordings in version 0.1.5

- HIT 128 and 129 are Aasimonster and Gogodze Phu snares. HIT 130 and 131 are VCSL and Gogodze Phu closed hats. HIT 132 and 133 are Aasimonster and VCSL pedal hats. HIT 134 is an Aasimonster rim and HIT 135 is a VCSL snare ghost note.
- The acoustic rides use Big Rusty Drums, FreePats and Virtuosity Drums. The crashes use MuldjordKit, FreePats and Big Rusty Drums. The acoustic cymbals use longer excerpts with a final fade and no loop.
- The additional acoustic hits were high-pass filtered, converted to mono, cropped, faded, levelled and encoded as above. Some existing hits have quiet ends shortened and faded.
- The 808 and 909 use the same credited sources. The hat and cymbal edits retain more of the original decays with a final fade. The Fischer CY0050 crash uses 1.60 seconds including a 240 ms fade. The synthesized 909 crash has a longer render. The 808 kit plays Fischer’s CY0000 recording in reverse by default. All sampled drums now play once without overlapping slices or loops.
- The ten open hat choices outside the 808 and 909 use two complete recordings from the Muldjord and FreePats sources credited above. We converted the recordings to mono, high-pass filtered, resampled, levelled and ADPCM encoded them. Eight pitch variations reuse the same audio. HIT 30, 62, 81, 99 and 124 use Muldjord. HIT 41, 52, 72, 90 and 123 use FreePats.

Keep this notice, the source table and the licence links with copies. Sample licences apply to the identified recordings. The firmware code has its own [licence](LICENSE).
