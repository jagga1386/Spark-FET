# Depth Panner

A front-to-back (depth) panner plugin. Drag the dot on the pad: **left/right** is pan, **up/down** moves the sound from in front of you to behind you. Double-click the pad to reset.

Formats: **VST3** (Windows, macOS, Linux), **AU** (macOS), and a standalone app.

## How it creates depth

As the source moves back, the plugin layers the cues your ears use to judge front/back and distance:

| Cue | Front | Back |
|---|---|---|
| Presence band (3.2 kHz) | +2.5 dB (pinna boost) | −6 dB (head shadow) |
| High shelf (6.5 kHz) | 0 dB | −9 dB |
| Air absorption low-pass | 20 kHz | ~7 kHz |
| Low shelf (180 Hz) | 0 dB | −3 dB |
| Level | 0 dB | −10 dB |
| Stereo width | full | narrowed (Narrow knob) |
| Early reflections | little | more (Room knob) |

All amounts are scaled by **Intensity**.

## Controls

- **Pad** — Pan (X) and Depth (Y). Both are automatable parameters.
- **Intensity** — how strong the tonal and level cues are.
- **Room** — early-reflection amount at full depth.
- **Narrow** — how much the stereo image collapses as the sound moves back.
- **Mix** — dry/wet.
- **Output** — output gain.

## Building

You need CMake 3.22+ and a C++17 compiler. JUCE is downloaded automatically.

**Windows** (Visual Studio 2022 with "Desktop development with C++"):
```
cmake -B build
cmake --build build --config Release
```
Copy `build/DepthPanner_artefacts/Release/VST3/Depth Panner.vst3` to `C:\Program Files\Common Files\VST3\`.

**macOS** (Xcode command line tools: `xcode-select --install`):
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
Copy the `.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and the `.component` to `~/Library/Audio/Plug-Ins/Components/`.
If macOS blocks it: `xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Depth Panner.vst3"`.

**Linux**: install `libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig1-dev`, then build as on macOS. Copy the `.vst3` to `~/.vst3/`.

### No compiler? Let GitHub build it

Push this folder to a GitHub repository. The included workflow (`.github/workflows/build.yml`) builds Windows, macOS and Linux versions automatically. Download them from the **Actions** tab → latest run → **Artifacts**.

## Notes

- Mono or stereo input, stereo output. Zero latency.
- The DSP lives in `Source/DepthDSP.h` with no JUCE dependency, so it's easy to tweak the cue amounts.
