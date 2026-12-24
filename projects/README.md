# Blueberry Projects 1.4

[Download for Mac](https://github.com/Jonathon-S/FM1-Blueberry/releases/download/v0.1.10/Blueberry-Projects-Mac.zip) · [Open in a browser](https://jonathon-s.github.io/FM1-Blueberry/)

Blueberry Projects exports saved songs and the working song from Blueberry 0.1.6 through 0.1.11. It also reads section-instrument saves in format 36. The Mac app works with these versions without a firmware update. Direct browser transfers require 0.1.9 or later.

## From an FM-1

1. On an Apple silicon Mac running macOS 14 or later, unzip the download and open Blueberry Projects. The app is ad hoc signed and has not been notarised by Apple.
2. Stop playback, save your work and wait for the save to finish. Connect one FM-1 with a USB data cable.
3. When **FM-1 connected** appears, choose the audio you want and click **Destination** to change the folder. The default is **Music/Blueberry Projects**.
4. Click **Export projects**. Allow USB access if prompted. The FM-1 enters read mode, transfers its backup and restarts. Keep it connected and powered on.
5. **FM-1 back online** means you can disconnect or turn it off. The Mac finishes processing audio and opens the dated archive in Finder. If you see **Backup saved** and the FM-1 stays in USB mode, turn it off and on again.

The reader verifies its copy before requesting a restart. It uses a temporary loader in RAM and does not install firmware. Entering read mode can save pending edits on the device.

## USB in the browser

The WebUSB reader requires the 0.1.11 test firmware. It has passed emulator tests and still needs verification on a physical FM-1. The public site uses MIDI.

1. Stop playback and wait for saving to finish. Connect one FM-1 in normal mode.
2. On a Mac, double-click **Open Blueberry Projects.command**. Leave its Terminal window open. In desktop Chrome or Edge, click **Connect FM-1 via USB** and select **FM1**. For 0.1.9 or 0.1.10, choose **Use MIDI** and allow SysEx access. Leave the controls alone while it reads.
3. Once you see **Safe to disconnect**, the projects are in browser memory. Choose the projects and audio, then click **Export ZIP** and **Download ZIP** before closing the tab.

Both browser methods read only the save area. WebUSB uses device-level control reads and leaves the audio and MIDI interfaces alone. Each block has a checksum. A save during transfer invalidates the read. The device does not reboot. Only allow MIDI access for sites you trust, as software with SysEx access can read saved projects.

The ZIP contains the project list, selected project data and requested audio. For a full device recovery image use the Mac app. With older firmware use the Mac app or open a saved backup below.

If the FM-1 is detected but does not reply, check that it is in normal mode and running Blueberry 0.1.9 or later. A timeout can also occur on current firmware. Reconnect the cable or use the Mac app.

## From a backup

Use **Open backup** on the Mac or open the browser version and choose a full 1 MiB `.bin` backup. For checksum verification, keep the matching `.json` beside it on the Mac or select both files in the browser. A `.fwsc` firmware file contains no saved songs.

In the browser choose all projects or an individual project. Select **Export ZIP**, then **Download ZIP**. A local worker processes files using the Blueberry renderer compiled to WebAssembly. No project data is uploaded. The browser uses memory for each render and limits ZIP exports to 1,500 MiB. For large exports select fewer projects, export fewer stems or use the Mac app.

**Opening a backup includes the full backup in the archive, even when selecting just one project.** Keep it private. To share audio, send just the WAV files. Keep the original backup pair together for [device recovery](https://jvitkauskas.github.io/m-apps/flasher/guide/). Individual project import is not supported.

## Export options

Each project folder contains the original song payload (`.blueberry`), a readable `Project.json` and the selected audio. Each section with events gets its own audio export, including disabled sections. Files are stereo 44.1 kHz, 16-bit WAV with six seconds for effects to decay.

- **Stereo mix** follows the saved order and mutes. The project mix plays enabled sections once. Section mixes play each section on its own.
- **Track stems** ignore mutes and skip silent tracks. **With FX** includes track processing, that track’s contribution to the sends and the master path. **Dry** keeps level and pan without those effects.
- **FX sends** exports reverb, delay and chorus separately, driven by all tracks with mutes lifted. Select **Dry** stems to avoid doubling the returns. Shared effects, mutes and probability can make the sum differ from the mix.
- Turn all audio options off to save just the backup and project data. If you see a verification warning, read `Review.txt` and keep your original files.

## Build

Run these commands from `projects/` in a checkout of the repository. Use Python 3 with Pillow, Xcode, Rust and Cargo for the Mac build. The signed executable includes the pinned [M-Flasher](https://github.com/jvitkauskas/m-flasher/tree/7cd66e03895f820e2d777df401c1ff22ff4987d9) reader source with a backup-only entry point. The build uses the locked crates including vendored libusb. Their notices are in the app under `Contents/Resources/USB-Credits`.

```sh
git clone https://github.com/jvitkauskas/m-flasher.git build/m-flasher
cargo fetch --locked --manifest-path Reader/Cargo.toml --target aarch64-apple-darwin
bash build.sh
```

For the static site, set `WASI_SDK_PATH` to the [WASI SDK 35](https://github.com/WebAssembly/wasi-sdk/releases/tag/wasi-sdk-35) directory, then run the following and open http://127.0.0.1:8774/ in a browser.

```sh
bash web.sh
python3 -m http.server 8774 --bind 127.0.0.1 --directory ../docs
```

Both builds use disposable renderer copies under `build/`. The format 36 delta and export routing apply to those copies only. GitHub Pages serves the static files under `docs/`.

The integration tests require synthetic emulator fixtures in `build/` named `test35-PUYA.bin`, `test35-UCUN.bin`, `test36-PUYA.bin` and `jump8.bin`. They are not bundled. Run `bash Tests/run.sh` after the Mac build, then `bash Tests/midi-export.sh` to generate USB replies from the firmware code. With the local site running, Node.js 22.15+ and Playwright installed, run `node Tests/browser.cjs` and `python3 Tests/compare.py`. The tests use simulated USB and compare browser archives to native exports. Never use personal backups as fixtures.

[GPL-3.0](LICENSE) · [Sample credits](../SAMPLES-NOTICE.md) · [Third-party notices](../THIRD_PARTY.md)
