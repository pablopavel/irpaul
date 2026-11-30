# IRPaul: notes for Claude

IRPaul is a free, open-source (GPL-3.0) speaker-cabinet impulse response loader for guitar recorded direct (DI). It's a JUCE 8 plugin, C++17, built with CMake. The owner tests it by ear in **Reason** on Windows. Your job is to write and test the code; they judge the sound.

Work happens on the `v1-engine` branch. `main` holds only the initial commit until the owner merges a pull request.

## Decisions already made (don't reopen them without asking)

- **Formats:** Windows VST3 first; Linux later. The code must stay portable. No AAX for now. A standalone app is built too.
- **Audio:** mono in, stereo out. Stereo input is summed to mono. Mono output is also accepted.
- **Licence:** GPL-3.0, which lets us use JUCE free. No JUCE splash screen.
- **TONE3000:** never bundle or redistribute TONE3000 IRs. Their terms (tone3000.com/terms and /api/terms) forbid it without written permission. Two paths are agreed:
  1. Users download IRs themselves and IRPaul's library scans the folder. Done.
  2. Later: in-plugin TONE3000 browsing through their API. Free for independent open-source developers if we show "Powered by TONE3000", follow their design requirements (a partnership splash, then sign-in, then tone lists showing creator and licence), keep creator and licence info, and download only when a user asks. A plugin should use OAuth with PKCE, or the device-authorization flow at `https://www.tone3000.com/api/v1/oauth/device_authorization`. The owner must create a publishable key (`client_id`) in their TONE3000 account settings; it's safe to embed. The secret key must never ship in the plugin.
- **Factory IRs:** none bundled. Only the owner's own captures may ever be bundled.
- **Look:** a hardware-style charcoal faceplate with squared corners, knurled knobs, a speaker graphic with a draggable mic, and an LCD-style response screen with draggable EQ points. The playable mock-up is at https://claude.ai/artifact/99yQUrFgVbyCmNEC9aw1pm (private to the owner). The current editor is a plain placeholder.

## Code map

| File | What it does |
|---|---|
| `src/IREngine.*` | DSP core with no plugin dependencies. Two `juce::dsp::Convolution` slots (NonUniform head 256, zero latency); per-slot blend, polarity and pan (balance law, centre = unity); low cut, two bells and high cut; mix; output gain. If no IR is loaded, the DI passes through. IRs are normalised to unit energy. |
| `src/IRFile.*` | Reads WAV/AIFF/FLAC as mono at the file's own rate, capped at 2 s. |
| `src/IRTools.*` | `analyseIR` (length, onset at −30 dB, tail at −60 dB) and `shapeIR` (Align start keeps 0.1 ms of pre-roll; Length cuts with a 10 ms fade). |
| `src/IRLibrary.*` | Folder scan, search and pack filter. A folder with IR files directly inside is one pack; a folder of only subfolders is one pack per subfolder. |
| `src/LibraryStore.*` | Library shared by every instance (`SharedResourcePointer`). Folders are saved in `%APPDATA%\IRPaul\IRPaul.settings` or `~/.config/IRPaul/IRPaul.settings`. Background scan thread. |
| `src/PluginProcessor.*` | Parameters (APVTS), state (parameters plus slot file paths), raw IRs kept in memory so Align and Length reshape without re-reading the file. |
| `src/PluginEditor.*` | Placeholder UI: library panel on the left, slots and a generic parameter editor on the right. |
| `tests/EngineTests.cpp` | 17 tests, each against a direct calculation. Run on every build. |
| `tests/PluginLoadCheck.cpp` | Loads the built VST3 the way a DAW does: scan, instance, audio, state, editor. |

## Build and test

Windows (Visual Studio 2022 or newer):
```
cmake -B build -A x64
cmake --build build --config Release --target IRPaul_VST3 IRPaulTests IRPaulLoadCheck
ctest --test-dir build -C Release --output-on-failure
```
The VST3 lands in `build\IRPaul_artefacts\Release\VST3\IRPaul.vst3`. To install it, copy that whole folder to `C:\Program Files\Common Files\VST3\` with Reason closed.

Linux: install the packages listed in `.github/workflows/build.yml`, then use `-G Ninja -DCMAKE_BUILD_TYPE=Release`.

GitHub Actions builds and tests Windows and Linux on every push, and uploads `IRPaul-windows-vst3` and `IRPaul-windows-standalone`.

Run the tests and the load check before every push. If you change audio behaviour, add a test that compares against a direct calculation.

## Open problem: Reason doesn't show the latest build

- The first build (`86d6c4f`) loaded and sounded good in the owner's DAW, which is Reason.
- After the library build (`f8ced02`, then `8122a4c`), Reason reported "errors with some plugins" at startup, and IRPaul didn't appear.
- `PluginLoadCheck` passes against the Windows CI build: scan, instance, audio, state and editor are all fine. So JUCE's VST3 host has no problem with it.
- Suspects, most likely first:
  1. **Leftover files.** Older CI zips held only `Contents/`, with no `IRPaul.vst3/` folder around it (fixed in `8122a4c`). A stray `VST3\Contents\...` or a duplicate copy can confuse Reason. Check `C:\Program Files\Common Files\VST3\` and keep only `IRPaul.vst3\Contents\x86_64-win\IRPaul.vst3`.
  2. **Reason has marked the plugin as failed** and skips it. Check Preferences → Plugins for IRPaul's status and error text, then re-enable or rescan it.
  3. **Something Reason-specific in the changes since `86d6c4f`:** 4 new parameters (`alignA/B`, `lengthA/B`); `AsyncUpdater` plus a parameter listener on the processor; the editor now creates `LibraryStore`, which opens a settings file and starts a thread. Reason may scan or validate plugins differently from JUCE's host. To narrow it down, try the `86d6c4f` build again, then bisect.
- Get Reason's exact error text and version (Help → About) before changing code.

## Roadmap

1. Fix the Reason problem above.
2. Response screen with draggable EQ points, as in the mock-up: an IR curve and an EQ'd curve; L and H handles for the cuts, 1 and 2 for the bells; scroll changes Q.
3. Capture mode: the plugin plays a log sine sweep out and records the mic in the same process call, then deconvolves (Farina inverse filter), trims and saves to the library. Also support dragging the sweep onto a DAW track as a fallback. The mock-up's capture section has the step-by-step text and a working deconvolution in JavaScript.
4. Hardware-style interface.
5. TONE3000 browsing (see above).
6. Linux release builds.

## Conventions

- Commit messages: a short summary line, then bullet points. Branch, don't commit to `main`.
- Keep the engine free of plugin and UI code so it stays testable.
- Nothing allocates on the audio thread. IR loading and reshaping happen on the message thread and are handed to `Convolution::loadImpulseResponse`.
- User-facing text: plain words, sentence case.
