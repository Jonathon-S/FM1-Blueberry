# Blueberry Projects

[Open in Chrome or Edge](https://jonathon-s.github.io/FM1-Blueberry/) · [Download for Mac](https://github.com/Jonathon-S/FM1-Blueberry/releases/latest/download/Blueberry-Projects-Mac.zip)

Export your working song and saved projects as project files, stereo mixes, track stems and effects. Audio is processed on your computer.

**Upgrading to 0.1.12?** Export your songs before installing. The new firmware clears songs from older public releases. This exporter reads both formats. Keep a full flash backup for recovery. Individual project files cannot be imported into the firmware.

## Export over USB in your browser

**Blueberry 0.1.11 or later** · No app or M-Flasher needed.

1. Stop playback on the FM-1. Save your work and wait for saving to finish.
2. Connect the FM-1 to your computer with a USB data cable. Leave it in normal playing mode.
3. Open [Blueberry Projects](https://jonathon-s.github.io/FM1-Blueberry/) in **Chrome or Edge** on your computer.
4. Click **Connect FM-1 via USB**. Select **FM1** in the browser window and click **Connect**.
5. Wait for **Safe to disconnect**. You can now unplug the FM-1. Keep the browser tab open.
6. Choose the projects and audio you want. Click **Export ZIP**, then **Download ZIP** when it appears.

Unzip the download. Each project has its own folder. **Sections** contains the audio for each section with events, even if you disabled it in the song. In 0.1.12, section stems use the instruments and presets saved for that section.

The browser reads saved projects without changing the FM-1 or restarting it. For a full device backup, use the Mac app.

## If the FM-1 doesn't connect

- **No FM1 in the list?** Check that the FM-1 is powered on in normal mode. Try a USB data cable. A charging-only cable won't work.
- **No USB button?** Open the page in desktop Chrome or Edge. If you still see only the old MIDI instructions, refresh the page.
- **Transfer interrupted?** Stop playback, wait for any save to finish, then reconnect. Leave the controls alone until you see **Safe to disconnect**.
- **Blueberry 0.1.9 or 0.1.10?** Click **Use MIDI** and allow MIDI access including SysEx. If there's no reply, use the Mac app.
- **Blueberry 0.1.6 through 0.1.8?** Use the Mac app or open a saved backup in the browser.

## Export and back up on Mac

[Download Blueberry Projects for Mac](https://github.com/Jonathon-S/FM1-Blueberry/releases/latest/download/Blueberry-Projects-Mac.zip) · Apple silicon · macOS 14 or later · Blueberry 0.1.6 and later

1. Unzip the download and open **Blueberry Projects**. The app is ad hoc signed and hasn't been notarised by Apple.
2. Stop playback, save your work and wait for saving to finish. Connect one FM-1 by USB.
3. When **FM-1 connected** appears, select your audio. Click **Destination** to change the folder. The default is **Music/Blueberry Projects**.
4. Click **Export projects**. Allow USB access if prompted. Keep the FM-1 connected and powered on while it enters read mode, transfers the backup and restarts.
5. Wait for **FM-1 back online** before unplugging. Finder opens the dated folder when processing finishes.

If the app shows **Backup saved** but the FM-1 stays in USB mode, turn the FM-1 off and on again.

The Mac app verifies the backup before requesting a restart. It uses a temporary loader in memory. It does not install firmware. Entering read mode can save pending edits.

## From a backup

Use **Open backup** on the Mac or open the browser version and choose a full 1 MiB `.bin` backup. For checksum verification, keep the matching `.json` beside it on the Mac or select both files in the browser. A `.fwsc` firmware file contains no saved songs.

In the browser choose all projects or an individual project. Select **Export ZIP**, then **Download ZIP**. A local worker processes files using the Blueberry renderer compiled to WebAssembly. No project data is uploaded. The browser uses memory for each render and limits ZIP exports to 1,500 MiB. For large exports select fewer projects, export fewer stems or use the Mac app.

**Opening a backup includes the full backup in the archive, even when selecting just one project.** Keep it private. To share audio, send just the WAV files. Keep the original backup pair together for [device recovery](https://jvitkauskas.github.io/m-apps/flasher/guide/). Individual project import is not supported.

## Export options

Each project folder contains the original song payload (`.blueberry`), a readable `Project.json` and the selected audio. Each section with events gets its own audio export, including disabled sections. Files are stereo 44.1 kHz, 16-bit WAV with six seconds for effects to decay.

- **Stereo mix** follows the saved order and mutes. The project mix plays enabled sections once. Section mixes play each section on its own.
- **Track stems** ignore mutes and skip silent tracks. **With FX** includes track processing, that track’s contribution to the sends and the master path. **Dry** keeps level and pan without those effects.
- **FX sends** exports reverb, delay and chorus separately, driven by all tracks with mutes lifted. Select **Dry** stems to avoid doubling the returns. Shared effects, mutes and probability can make the sum differ from the mix.
- Turn all audio options off to export project data without WAV files. If you see a verification warning, read `Review.txt` and keep your original files.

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

Both builds use disposable renderer copies under `build/`. The current renderer reads format 36. The build applies `Sources/format35.patch` to a separate copy for older public saves. GitHub Pages serves the static files under `docs/`.

The integration tests require synthetic emulator fixtures in `build/` named `test35-PUYA.bin`, `test35-UCUN.bin`, `test36-PUYA.bin` and `jump8.bin`. They are not bundled. Run `bash Tests/run.sh` after the Mac build, then `bash Tests/midi-export.sh` to generate USB replies from the firmware code. With the local site running, Node.js 22.15+ and Playwright installed, run `node Tests/browser.cjs` and `python3 Tests/compare.py`. The tests use simulated USB and compare browser archives to native exports. Never use personal backups as fixtures.

[GPL-3.0](LICENSE) · [Sample credits](../SAMPLES-NOTICE.md) · [Third-party notices](../THIRD_PARTY.md)
