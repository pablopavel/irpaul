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

## Getting a build

Every push to GitHub builds the Windows VST3 and a standalone app.

1. Open the repository's **Actions** tab and pick the latest successful **Build** run.
2. Download **IRPaul-windows-vst3** from the bottom of the page and unzip it.
3. Copy `IRPaul.vst3` to `C:\Program Files\Common Files\VST3\`.
4. Rescan plugins in your DAW.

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

1. IR library: scan folders, search, filter by pack
2. Response display with draggable EQ points
3. Capture mode: play a sine sweep and record the mic inside your DAW, then deconvolve to an IR
4. Hardware-style interface
5. TONE3000 browsing inside the plugin
6. Linux release builds

## Licence

GPL-3.0. See [LICENSE](LICENSE). Built with [JUCE](https://juce.com), used under its GPL licence.
