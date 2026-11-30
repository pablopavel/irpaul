# IRPaul

A free, open-source speaker-cabinet impulse response (IR) loader for recording guitar direct. Put it after an amp sim or a plain DI and it gives the signal the sound of a mic'd cabinet.

**Status:** early. The audio engine works and is tested; the interface is a plain placeholder until the hardware-style design lands.

## What it does now

- Two IR slots (A and B) with a blend control, polarity flip and pan for each slot
- Loads WAV, AIFF and FLAC IRs at any sample rate, mono or stereo (stereo is summed to mono), up to 2 seconds
- Zero latency, so it's usable while tracking
- Low cut and high cut, plus two bell EQs (Body, 60 to 600 Hz, and Presence, 1 to 8 kHz)
- Dry/wet mix and output level
- Mono in, stereo out. A stereo input is summed to mono first
- Passes the DI through untouched when no IR is loaded
- Remembers which IR files were loaded when you save your session
- **IR library:** add folders once and every IRPaul instance sees them. Search by name and filter by pack. Double-click an IR to load it into A, or Shift-double-click for B. You can also drop a folder onto the window to add it
- **Per-slot readouts:** file length, how much silence comes before the sound, and when the sound dies away. A "dies away" time far past the main hit usually means a room reflection
- **Per-slot Align start** (on by default) trims silence before the sound. Turn it off for IRs captured together to be blended, so their timing stays matched
- **Per-slot Length** cuts the IR's tail with a short fade, to drop a room echo without editing the file

### How folders become packs

A folder with IR files directly inside it is one pack, named after the folder, including any subfolders. A folder that holds only subfolders is a folder of packs, one per subfolder. So you can add `C:\IRs` holding all your packs, or add each pack on its own.

The folder list is saved in `%APPDATA%\IRPaul\IRPaul.settings` on Windows and `~/.config/IRPaul/IRPaul.settings` on Linux.

## Getting a build

Every push to GitHub builds the Windows VST3 and a standalone app.

1. Open the repository's **Actions** tab and pick the latest successful **Build** run.
2. Download **IRPaul-windows-vst3** from the bottom of the page and unzip it. Inside is an `IRPaul.vst3` folder.
3. Close your DAW, then copy that whole `IRPaul.vst3` folder into `C:\Program Files\Common Files\VST3\`, replacing any older copy.
   The result should be `C:\Program Files\Common Files\VST3\IRPaul.vst3\Contents\x86_64-win\IRPaul.vst3`.
4. Open your DAW and rescan plugins.

Builds from before 30 Nov 2026 zipped only the folder's contents, so unzipping gave a `Contents` folder with no `IRPaul.vst3` folder around it.

## Building it yourself

You need CMake 3.22 or newer and a C++17 compiler (Visual Studio 2022 or newer on Windows). JUCE is downloaded automatically.

```
cmake -B build
cmake --build build --config Release --target IRPaul_VST3
```

Run the tests with:

```
cmake --build build --config Release --target IRPaulTests
ctest --test-dir build -C Release --output-on-failure
```

On Linux, install the JUCE dependencies first. The list is in `.github/workflows/build.yml`.

## Where to get IRs

- **Capture your own.** A built-in capture tool is planned.
- **TONE3000.** A free community library of cab IRs. Download the ones you like and load them from disk. In-plugin TONE3000 browsing, signed in with your own TONE3000 account, is planned. IRPaul doesn't bundle TONE3000 content: each IR belongs to its creator, and TONE3000's terms don't allow redistribution.
- **Commercial IR packs** load like any other file.

## Roadmap

1. Response display with draggable EQ points
2. Capture mode: play a sine sweep and record the mic inside your DAW, then deconvolve to an IR
3. Hardware-style interface
4. TONE3000 browsing inside the plugin
5. Linux release builds

## Licence

GPL-3.0. See [LICENSE](LICENSE). Built with [JUCE](https://juce.com), used under its GPL licence.
