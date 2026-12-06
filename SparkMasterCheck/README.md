# Spark Master Check

A stereo mastering plugin for FL Studio's master bus. It combines a true-peak limiter with ITU-R BS.1770-4 / EBU R128 loudness meters, and checks your master against delivery specs with one click.

Formats: **VST3** (Windows, macOS, Linux), **AU** (macOS), and a standalone app.

## Targets

| Button | Loudness | True peak | Source |
|---|---|---|---|
| **ATMOS** | must not exceed −18 LKFS integrated | ≤ −1 dBTP | Apple Video & Audio Asset Guide (Dolby Atmos music) |
| **APPLE MUSIC** | plays back at −16 LUFS | ≤ −1 dBTP | Apple |
| **SPOTIFY** | plays back at −14 LUFS | ≤ −1 dBTP (≤ −2 dBTP if louder than −14) | Spotify for Artists |
| **YOUTUBE** | plays back at −14 LUFS | ≤ −1 dBTP | commonly published YouTube reference level |

Clicking a target also sets the limiter **CEILING** to that target's true-peak limit.

## How to use it in FL Studio

1. Put **Spark Master Check** in the **last slot of the Master mixer track**, after all your other mastering plugins.
2. Pick a target.
3. Play the song from start to finish. With **AUTO RESET** on, a new measurement starts every time you press play.
4. Read the verdict:
   - **Loudness:** PASS / FAIL for Atmos, or ON TARGET / LOUDER / QUIETER for streaming.
   - **True peak:** PASS / FAIL against the ceiling.
5. If it's off, press **MATCH TARGET**. It changes **INPUT GAIN** by the right amount. Then play the song through again to confirm.

## Matching a reference track

1. Drop a finished song (WAV, AIFF, FLAC, MP3 or OGG) onto the **REFERENCE TRACK** panel, or click **LOAD REFERENCE**. It's analysed in the background: loudness, true peak, loudness range and its long-term tonal balance (1/3-octave).
2. The **REFERENCE** target is selected: your loudness is now judged against the reference's.
3. Play at least 8 seconds of your song (ideally all of it).
4. Press **MATCH TARGET**. It sets INPUT GAIN to match the reference's loudness and learns the **match EQ**: 10 bands (±8 dB max) that move your tonal balance towards the reference. Then play again to confirm.
5. **TONAL BALANCE** graph: purple = reference, teal = your mix, dashed teal = your mix after the EQ, orange = the match EQ curve. Use **AMOUNT** to apply only part of it (50–70% is often the sweet spot), and toggle **MATCH EQ** to compare. **LEARN EQ** re-learns the EQ on its own.
6. **A/B: HEAR REF** plays the reference through the plugin at the same loudness as your master, so you compare tone, not volume.

The reference file path and the learned EQ are saved with your FL Studio project. The true-peak ceiling stays at −1 dBTP even if the reference is louder, so your master stays safe to deliver.

## Meters

- **INTEGRATED** — loudness of the whole song (gated, per BS.1770-4). This is the number the specs refer to.
- **SHORT-TERM / MOMENTARY** — loudness over the last 3 s / 0.4 s.
- **LOUDNESS RANGE (LRA)** — how much the loudness varies through the song (EBU Tech 3342).
- **TRUE PEAK MAX** — highest inter-sample peak (4× oversampled), in dBTP.
- **Graph** — the last 60 seconds: short-term (line), momentary (fill), the target line/zone, limiter gain reduction (orange, from the top) and red ticks wherever true peak went over the limit.
- **TP / GR bars** — live true peak (with ceiling marker and max hold) and limiter gain reduction.
- **PHASE** — stereo correlation. Left of 0 (red) means phase problems that will hurt mono playback.

## Limiter

- Look-ahead (1.5 ms) true-peak brickwall limiter, linked stereo.
- **CEILING** — maximum true peak (−6 to 0 dBTP).
- **RELEASE** — 10–1000 ms. Shorter is louder but can pump or distort on bass.
- **LIMITER** toggle — off turns the plugin into a pure meter (the latency stays the same, so nothing shifts in time).
- Latency is about 1.6 ms and is reported to FL Studio automatically.

## Verified

- EBU Tech 3341 test signals: 1 kHz stereo sine at −23 dBFS reads −23.0 LUFS (±0.03) at 44.1, 48 and 96 kHz; the gating test reads −23.0.
- EBU Tech 3342: loudness range test signals read 10.0 LU and 5.0 LU, as specified.
- Limiter fed +18 dBTP of overs (including near-Nyquist inter-sample peaks): output measured −1.09 dBTP with a −1.0 ceiling.

## About Dolby Atmos

This plugin checks a **stereo** master against the Atmos loudness and true-peak numbers. A real Dolby Atmos release is mixed from stems in an Atmos-capable DAW and rendered to an ADM BWF file through the Dolby Atmos Renderer. Apple doesn't accept Atmos versions made by upmixing a stereo mix. FL Studio can't host Atmos sessions yet, so for an Atmos release, export your stems from FL and use an Atmos DAW or mixing engineer.

"Dolby Atmos" is a trademark of Dolby Laboratories. This plugin isn't affiliated with or endorsed by Dolby, Apple, Spotify or Google.

## Building

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The plugin is in `build/SparkMasterCheck_artefacts/Release/VST3/`. Or push to GitHub and let the included workflow build Windows, macOS and Linux versions.

### Installing for FL Studio

- **Windows:** copy `Spark Master Check.vst3` to `C:\Program Files\Common Files\VST3\`.
- **Mac:** copy it to `~/Library/Audio/Plug-Ins/VST3/`, then run
  `xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Spark Master Check.vst3"`

Then in FL Studio: **Options → Manage plugins → Find installed plugins**.
