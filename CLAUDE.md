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
| `src/IREngine.*` | DSP core with no plugin dependencies. Two `juce::dsp::Convolution` slots (NonUniform head 256, zero latency), always fed in pieces of at most 256 samples (`maxChunk`): JUCE sizes its zero-latency FFT by the host's promised block size, and AirDAW promises 8192; per-slot blend, polarity and pan (balance law, centre = unity); low cut, two bells and high cut; mix; output gain. If no IR is loaded, the DI passes through. `loadIR` takes the gain from the caller (see `loudnessGain`). |
| `src/IRFile.*` | Reads WAV/AIFF/FLAC as mono at the file's own rate, capped at 2 s. |
| `src/IRTools.*` | `analyseIR` (length, onset at −30 dB, tail at −60 dB) and `shapeIR` (Align start keeps 0.1 ms of pre-roll; Length cuts with a 10 ms fade). |
| `src/IRLibrary.*` | Folder scan, search, pack filter, `filterFavourites`, and `stepThrough` (previous and next, wrapping). A folder with IR files directly inside is one pack; a folder of only subfolders is one pack per subfolder. |
| `src/LibraryStore.*` | Library shared by every instance (`SharedResourcePointer`). Folders and favourites are saved in `%APPDATA%\IRPaul\IRPaul.settings` or `~/.config/IRPaul/IRPaul.settings`; test tools set `IRPAUL_SETTINGS_FOLDER` to use a temporary one. Background scan thread. |
| `src/PluginProcessor.*` | Parameters (APVTS), raw IRs kept in memory so Align and Length reshape without re-reading the file. Level match: each IR gets `loudnessGain`, or with Keep set balance (`levelMatch`) slot B gets slot A's gain. State saves each slot's path and its IR audio (32-bit float WAV, base64); on load the saved audio wins, so songs sound the same even if files moved or changed, and older songs fall back to the path. Output peak for the meter, and a lock-free FIFO (`pushScope`/`readScope`) feeding the live spectrum while a window is open. |
| `src/ResponseCurve.*` | Maths for the response screen, with no UI code: `irSpectrum` (FFT of an IR times its playing gain, interpolated onto a log grid), `loudnessGain` (pink noise through the IR as loud as through a straight wire, under BS.1770 K-weighting), `eqResponseDb` (uses `makeFilters`, the same coefficients the engine uses) and `blendedIRDb` (blend and polarity as the engine applies them, 1/6-octave smoothing). |
| `src/ResponseScreen.*` | The LCD-style response screen: dashed IR curve, solid curve after EQ, and handles L, H, 1 and 2. Dragging, scrolling and double-clicking go through `ParameterAttachment` gestures, so hosts can record automation. Live output spectrum in green (4096-point Hann FFT at 30 Hz, 1/6-octave bands, +24 dB display offset). |
| `src/IRCapture.*` | Capture maths, with no UI code: exponential sweep (20 Hz to 20 kHz, 20 ms fade in, 5 ms out) with 0.5 s of silence before and 2 s after; Farina inverse filter scaled to 0 dB passband gain so IRs keep their true level; `deconvolve` (double-precision FFT convolution, since float rounding left a false −75 dB floor), with the peak searched in the first second after zero delay so distortion harmonics are skipped, and the noise floor read 0.6 to 1.0 s after the peak; `extractIR` (own peak minus pre-roll, or a fixed start for a set; length, fade, optional −1 dBFS normalise); `writeMonoWav` (24-bit, via a temp file). |
| `src/FaceplateLook.*` | The hardware look: colours from the mock-up, a `LookAndFeel` for knurled knobs with machined caps, raised buttons (cream when on, or with an LED when they carry `ledProperty`), the horizontal slider, combo boxes and text fields, plus painters for the plate, screws, wells, grooves and section titles. Panel lettering is Barlow Condensed (Medium, SemiBold, Bold), bundled as binary data (`IRPaulAssets`, OFL licence in `resources/fonts`), sized by the em with `withPointHeight` so the mock-up's CSS sizes carry over. |
| `src/FaceplateControls.*` | `Knob` (a parameter, with its name and value text underneath), `ParamToggle`, `OutputMeter` (24 segments, fed by the processor's output peak), `SpeakerView` (the mock-up's speaker, with a dimmed mic until capture exists), `SlotCard` (name, facts including level and missing-file notes, the first 10 ms of the waveform, pan, length, phase, align, previous, next, load, clear), `StepButton` and `LibraryRow` (favourite star, A and B buttons). |
| `src/PluginEditor.*` | The faceplate, 1180 x 820 by default and resizable. Header with the LCD line (slots, or a message for a few seconds); top row: response screen, speaker; bottom row: library, slots with the blend slider, tone knobs (low cut, high cut, body and presence gain, mix, output) and the meter. Every parameter has a control on the faceplate. |
| `tests/EngineTests.cpp` | 25 tests, each against a direct calculation. One checks that the response screen's curve matches the engine's real output to within 0.1 dB. The capture tests record a known cab through latency, room noise and soft clipping, and check the level, the tone, the timing and the noise floor reading. Run on every build. |
| `tests/EditorSnapshot.cpp` | Builds the processor and editor directly with a temporary test library, loads IRs, plays noise through it and saves `build/editor-snapshot.png`. Look at it after UI changes. |
| `tests/ProcessorChecks.cpp` | Drives the processor as a host would: level match (dark and bright cabs, and the DI, within 0.5 dB K-weighted), Keep set balance (holds 6 dB within 0.1 dB), a song reopening identically after its IR file is deleted, and an older song naming its missing file. |
| `tests/PluginLoadCheck.cpp` | Loads the built VST3 the way a DAW does: scan, instance, audio, state, editor. |

## Build and test

Windows (Visual Studio 2022 or newer):
```
cmake -B build -A x64
cmake --build build --config Release --target IRPaul_VST3 IRPaulTests IRPaulLoadCheck IRPaulEditorSnapshot IRPaulProcessorChecks
ctest --test-dir build -C Release --output-on-failure
```
The VST3 lands in `build\IRPaul_artefacts\Release\VST3\IRPaul.vst3`. To install it, copy that whole folder to `C:\Program Files\Common Files\VST3\` with Reason closed. On the owner's PC their account can write inside `VST3\IRPaul.vst3`, so copying the folder's contents there needs no admin prompt.

Linux: install the packages listed in `.github/workflows/build.yml`, then use `-G Ninja -DCMAKE_BUILD_TYPE=Release`.

GitHub Actions builds and tests Windows and Linux on every push, and uploads `IRPaul-windows-vst3` and `IRPaul-windows-standalone`.

Run the tests, the load check and the editor snapshot before every push. If you change audio behaviour, add a test that compares against a direct calculation.

## Solved: Reason didn't show the library build

- After `f8ced02`, Reason reported "errors with some plugins" at startup and IRPaul didn't appear.
- Solved on 2026-11-30 with no code change. A local build of `c7a4b88`, copied to `C:\Program Files\Common Files\VST3\IRPaul.vst3\` as one folder, appears in Reason 14.0.2. It loads, sounds right and recalls its settings.
- The likely cause was bad install files from older CI zips, which held only `Contents/` (fixed in `8122a4c`). When installing, copy the whole `IRPaul.vst3` folder and make sure there's no stray `VST3\Contents\`.
- The owner's Reason 14 crash dumps from that day come from other plugins (`Meter.vst3`, Airwindows Consolidated), not IRPaul. Check `%APPDATA%\Propellerhead Software\Reason\Logs\` before blaming IRPaul for a Reason crash.

## Roadmap

1. ~~Fix the Reason problem.~~ Done.
2. Response screen with draggable EQ points and the live spectrum, as in the mock-up. Built; waiting on the owner to try it in Reason.
3. Capture mode: the plugin plays a log sine sweep out and records the mic in the same process call, then deconvolves (Farina inverse filter), trims and saves to the library. Also support dragging the sweep onto a DAW track as a fallback. The mock-up's capture section has the step-by-step text and a working deconvolution in JavaScript.
   - Done: the maths (`src/IRCapture.*`), tested.
   - Next: recording in the processor (while armed, play the sweep take out and record the input into a buffer allocated beforehand, sample-aligned; deconvolve on the message thread), then the capture panel (cab, mic and position naming, 3/6/10 s length, −18/−12/−6 dBFS level, level check, peak and noise-floor readouts, length, fade and pre-roll, own peak or same point for a set, normalise, audition in A or B, save to a "My captures" folder in the library), then the DAW fallback (drag the sweep WAV onto a track, load the recorded take).
   - On hold (2026-11-30): the owner can route a Reason track's mic input through IRPaul to the power amp, but isn't set up to test it yet and wants the IR-playing side finished first.
   - Ask the owner how Reason routes a plugin's output to the power amp and the mic into the plugin's input before building the processor part.
4. Hardware-style interface. Built: faceplate, knobs, slot cards, library rows, meter, and the speaker with its mic not working yet (the owner chose to show it). Barlow Condensed bundled. Waiting on the owner to try it in Reason.
   - Also built: previous and next IR per slot, favourites, Enter to load; loudness level match and Keep set balance; IR audio saved inside songs.
5. TONE3000 browsing (see above).
6. Linux release builds.

## Conventions

- Commit messages: a short summary line, then bullet points. Branch, don't commit to `main`.
- Keep the engine free of plugin and UI code so it stays testable.
- Nothing allocates on the audio thread. IR loading and reshaping happen on the message thread and are handed to `Convolution::loadImpulseResponse`.
- User-facing text: plain words, sentence case.
