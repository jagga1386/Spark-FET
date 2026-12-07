# Spark Plugins

Seven audio plugins (VST3 for Windows and Mac, plus AU on Mac), built with JUCE.

| Plugin | What it does |
|---|---|
| **Depth Panner** | Front-to-back panning: drag a sound in front of or behind the listener. |
| **Spark FET** | 1176-style FET compressor with a live input/output peaks display. |
| **Spark Punch EQ** | API-style 3-band EQ with discrete saturation. |
| **Spark Brit EQ** | Neve-style console EQ with transformer weight. |
| **Spark Tube EQ** | Pultec-style program EQ with tube glow. |
| **Spark Master Check** | Loudness + true-peak mastering: Atmos / Apple / Spotify / YouTube targets, reference-track matching (loudness + tonal match EQ) and A/B. |
| **Spark Tune** | Real-time vocal tuner: key/scale snapping, retune speed (natural to hard), humanize, natural vibrato, formant control, two harmony voices, MIDI target notes and key detection. |

Each folder has its own README with details.

## Getting the plugins

Every push builds Windows and Mac versions automatically:
**Actions** tab → latest **Build plugins** run → **Artifacts** → download `Spark-Plugins-Windows` or `Spark-Plugins-macOS`.

### Install for FL Studio

- **Windows:** copy the `.vst3` folders to `C:\Program Files\Common Files\VST3\`.
- **Mac:** copy the `.vst3` folders to `~/Library/Audio/Plug-Ins/VST3/` (and `.component` to `~/Library/Audio/Plug-Ins/Components/`), then run in Terminal:
  `xattr -cr ~/Library/Audio/Plug-Ins/VST3/*.vst3`

Then in FL Studio: **Options → Manage plugins → Find installed plugins**.

## Building yourself

CMake 3.22+ and a C++17 compiler (Visual Studio 2022 on Windows, Xcode command-line tools on Mac):

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
