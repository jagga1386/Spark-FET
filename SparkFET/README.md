# Spark FET

A FET-style compressor (in the spirit of the classic 1176) with a live peaks display.

Formats: **VST3** (Windows, macOS, Linux), **AU** (macOS), and a standalone app.

## How to use it

Like the hardware, there's no threshold knob. The threshold is fixed, and **Input** drives the signal into it:

1. Turn **Input** up until the red gain-reduction line shows the amount of compression you want.
2. Turn **Output** down to bring the level back.
3. Set **Attack** and **Release**. Fast attack (20–100 µs) grabs transients; slower attack (400–800 µs) lets the punch through.

The release is program-dependent: it slows down when the compressor is working hard, like the original.

## Ratio buttons

- **4 / 8 / 12 / 20** — the knee gets harder as the ratio goes up.
- **ALL** — "all buttons in" mode. It over-compresses (louder input comes out *quieter*), releases faster, and adds more grit. Great on drum rooms, vocals and bass for aggressive character.

## The peaks display

- **Grey** — input peaks over the last 5 seconds.
- **Orange** — output peaks.
- **Red line** (hanging from the top) — gain reduction. Scale: the top half of the graph = 0 to 24 dB.
- **Dashed line** — the threshold, relative to your input. Anything above it is being compressed.
- **IN / GR / OUT meters** — live levels with peak-hold markers and the highest peak written below. Click the meters to reset. OUT turns red if you go over 0 dB.

## Mix

**Mix** blends the dry signal back in for parallel ("New York") compression.

## Building

Same as Depth Panner. You need CMake 3.22+ and a C++17 compiler; JUCE downloads automatically.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The plugin ends up in `build/SparkFET_artefacts/Release/VST3/`.

Or push the folder to GitHub: the included workflow builds Windows, macOS and Linux versions for you (Actions tab → latest run → Artifacts).

### Installing for FL Studio

- **Windows:** copy `Spark FET.vst3` to `C:\Program Files\Common Files\VST3\`.
- **Mac:** copy `Spark FET.vst3` to `~/Library/Audio/Plug-Ins/VST3/`, then run
  `xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Spark FET.vst3"` in Terminal.

Then in FL Studio: **Options → Manage plugins → Find installed plugins**.

## Notes

- Mono or stereo input, stereo output, linked stereo detection. Zero latency.
- The DSP lives in `Source/FetDSP.h` with no JUCE dependency, so the curves and timing are easy to tweak.
