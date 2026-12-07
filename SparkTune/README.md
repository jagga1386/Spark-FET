# Spark Tune

Real-time vocal pitch correction for FL Studio (VST3 / AU).

- **Key / Scale**: notes snap to the scale (Chromatic, Major, Minor, Harmonic Minor, pentatonics, Blues, Dorian).
- **Retune Speed**: 0 ms = hard, robotic tune; 20-60 ms = natural; slower = gentle.
- **Humanize**: sustained notes get a gentler retune so long notes keep their life.
- **Natural Vibrato**: keeps the singer's own vibrato and drift instead of flattening it.
- **Formant**: moves the vocal's character (throat size) without changing the pitch.
- **Transpose**: shifts the tuned vocal up or down in semitones.
- **Harmony**: two extra voices (3rd, 4th, 5th, 6th, octave up or down) that follow the key.
- **MIDI Notes**: notes held in FL's piano roll become the only targets.
- **Detect Key**: play the vocal, Spark Tune works out the key; press USE KEY to apply it.

## How it works

Pitch is detected with YIN on a decimated copy of the signal. Correction uses TD-PSOLA:
grains one pitch period long are re-spaced to the target pitch, so formants stay natural
and consonants/breaths pass through untouched. Latency is about 50 ms; FL Studio compensates for it.

## MIDI in FL Studio

1. Put Spark Tune on the vocal's mixer track and turn on **MIDI NOTES**.
2. In Spark Tune's plugin window: gear icon → **MIDI input port**, pick a number (e.g. 1).
3. Add a **MIDI Out** channel in the Channel Rack and set its port to the same number.
4. Draw the target notes in the MIDI Out channel's piano roll.
