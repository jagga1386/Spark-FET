# Spark Vintage Series

Three vintage-style EQs with analog saturation and simple, hardware-like controls. One codebase builds all three.

| Plugin | Inspired by | Character |
|---|---|---|
| **Spark Punch EQ** | API 550-style | Punchy, forward. Proportional Q: small moves are broad and musical, big boosts get tighter. |
| **Spark Brit EQ** | Neve 1073-style | Thick and warm. Fixed console frequencies, resonant low shelf, heavy transformer weight. |
| **Spark Tube EQ** | Pultec EQP-1A-style | Smooth and expensive. Boost and cut the same low frequency for the classic tight-sub trick. |

These are original designs inspired by the sound of classic hardware. They are not affiliated with API, AMS Neve or Pulse Techniques.

## Controls

### Punch EQ
- **LOW / MID / HIGH** — stepped FREQ switch + GAIN (±12 dB).
- **PEAK** (low and high) — switches the band from shelf to bell.
- **FILTER** — band-pass (50 Hz – 15 kHz) to clean up the extremes.

### Brit EQ
- **HPF** — 18 dB/oct high-pass: OFF / 50 / 80 / 160 / 300 Hz.
- **LOW** — shelf at 35 / 60 / 110 / 220 Hz, ±16 dB. It has a little bump-and-dip, like the original.
- **MID** — bell at 360 Hz – 7.2 kHz, ±18 dB.
- **HIGH 12k** — shelf, ±16 dB.

### Tube EQ
- **LOW** — CPS (20/30/60/100 Hz), BOOST and ATTEN (0–10).
  The trick: boost **and** atten together at 30 or 60 Hz gives a big, tight sub with a dip just above it, so it doesn't get muddy.
- **HIGH** — KCS (3–16 kHz), BOOST (0–10), WIDTH (sharp → broad).
- **AIR CUT** — high shelf cut at 5 / 10 / 20 kHz.

### All three: OUTPUT
- **DRIVE** — how hard the analog output stage is pushed. 0 = almost clean, **3 (default) = subtle vibe**, 6+ = audible colour, 10 = driven hard (turn LEVEL down).
- **LEVEL** — output gain, ±12 dB.

## The "vibe"

- **Saturation flavours:** Punch uses an op-amp-style clip (firm, punchy), Brit uses class-A style (strong 2nd harmonic), and Tube uses a soft valve curve (rich even harmonics).
- **Transformer weight:** low frequencies saturate before the highs, the way an iron transformer does, so bass gets thicker as you push Drive.
- **Stepped switches:** frequency knobs click between fixed positions like the hardware.
- **Channel tolerance:** left and right are about 1% different, like two real units, for a slightly wider, less sterile image.
- **2× oversampling** keeps the saturation clean at the top end. Latency is reported to the DAW automatically.

## Building

You need CMake 3.22+ and a C++17 compiler. JUCE downloads automatically.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

You get three plugins in `build/SparkPunchEQ_artefacts`, `build/SparkBritEQ_artefacts` and `build/SparkTubeEQ_artefacts` (`Release/VST3`).

Or push the folder to GitHub: the included workflow builds Windows, macOS and Linux versions (Actions tab → latest run → Artifacts).

### Installing for FL Studio

- **Windows:** copy the `.vst3` files to `C:\Program Files\Common Files\VST3\`.
- **Mac:** copy them to `~/Library/Audio/Plug-Ins/VST3/`, then in Terminal run
  `xattr -cr ~/Library/Audio/Plug-Ins/VST3/Spark*.vst3`

Then in FL Studio: **Options → Manage plugins → Find installed plugins**.

## Adding another model

Each model is a short class in `Source/Models.cpp` (its filters) plus an entry in `makeModelInfo` (its controls, saturation type and colours). Add one with `add_vintage_eq(...)` in `CMakeLists.txt`.
