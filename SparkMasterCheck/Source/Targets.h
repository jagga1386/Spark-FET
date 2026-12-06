#pragma once

#include <juce_core/juce_core.h>

namespace mc
{
struct DeliveryTarget
{
    const char* button;
    juce::String spec;
    float lufs;          // integrated target (or upper limit)
    float truePeak;      // dBTP limit
    bool upperLimitOnly; // true: "must not exceed"; false: aim for this level
};

// Sources: Apple Video & Audio Asset Guide (immersive / Dolby Atmos: <= -18 LKFS, <= -1 dBTP),
// Spotify for Artists (-14 LUFS, <= -1 dBTP, <= -2 dBTP if louder than -14), Apple Music (-16), YouTube (-14).
constexpr int kNumTargets = 5;
constexpr int kReferenceTarget = 4;

inline DeliveryTarget getTarget (int index, float referenceLufs = -14.0f, const juce::String& referenceName = {})
{
    switch (juce::jlimit (0, kNumTargets - 1, index))
    {
        case 0:  return { "ATMOS",       "Dolby Atmos music spec (Apple): integrated must not exceed -18 LKFS, true peak -1 dBTP", -18.0f, -1.0f, true };
        case 1:  return { "APPLE MUSIC", "Apple Music stereo: plays back at -16 LUFS, true peak -1 dBTP",                           -16.0f, -1.0f, false };
        case 2:  return { "SPOTIFY",     "Spotify: plays back at -14 LUFS, true peak -1 dBTP (-2 dBTP if louder than -14)",         -14.0f, -1.0f, false };
        case 3:  return { "YOUTUBE",     "YouTube: plays back at -14 LUFS, true peak -1 dBTP",                                      -14.0f, -1.0f, false };
        default: return { "REFERENCE",
                          referenceName.isEmpty() ? juce::String ("Reference track: load or drop a WAV / AIFF / FLAC / MP3 file")
                                                  : "Match \"" + referenceName + "\": " + juce::String (referenceLufs, 1)
                                                        + " LUFS and its tonal balance. True peak kept at -1 dBTP for safe delivery",
                          referenceLufs, -1.0f, false };
    }
}

inline const char* targetButtonName (int index) { return getTarget (index).button; }

inline float truePeakLimitFor (int target, float integrated, bool integratedValid)
{
    if (target == 2 && integratedValid && integrated > -14.0f) return -2.0f;   // Spotify rule for loud masters
    return getTarget (target).truePeak;
}

} // namespace mc
