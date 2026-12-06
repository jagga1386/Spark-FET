#pragma once
// Analog-style output stage. Runs at the oversampled rate.
//
// Each flavour has its own waveshaper plus "transformer" low-frequency emphasis:
// lows are boosted before the shaper and cut back after, so bass saturates first
// (thick, weighty low end) while the clean response stays flat.
//
//   Discrete (API-style)  : op-amp style clip, firmer knee, slight asymmetry -> punch
//   ClassA   (Neve-style) : biased tanh, strong 2nd harmonic, heavy transformer
//   Tube     (Pultec-style): biased arctan, very soft, rich even harmonics

#include "Biquad.h"

namespace vq
{
enum class SatType { Discrete, ClassA, Tube };

class Saturator
{
public:
    void prepare (double fs, SatType t)
    {
        type = t;
        const double emph = t == SatType::ClassA ? 7.0 : (t == SatType::Discrete ? 4.0 : 3.0);
        for (int c = 0; c < 2; ++c)
        {
            pre.lowShelf  (c, fs, 90.0, 0.7,  emph);
            post.lowShelf (c, fs, 90.0, 0.7, -emph);
        }
        dcR = (float) std::exp (-2.0 * kPi * 8.0 / fs);
        reset();
    }

    void reset()
    {
        pre.reset(); post.reset();
        dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0f;
    }

    // g = linear drive into the shaper. Output is normalised so small signals pass at unity.
    inline float process (float x, int c, float g) noexcept
    {
        const float xs = pre.process (x, c);
        float y = shape (xs * g) / g;
        y = post.process (y, c);
        const float out = y - dcX[c] + dcR * dcY[c];   // remove DC from asymmetric shaping
        dcX[c] = y; dcY[c] = out;
        return out;
    }

private:
    inline float shape (float x) const noexcept
    {
        switch (type)
        {
            case SatType::Discrete:
            {
                const float k = x < 0.0f ? 1.15f : 1.0f;        // slight asymmetry
                const float xk = x * k;
                return xk / std::sqrt (1.0f + xk * xk) / k;      // firm algebraic clip
            }
            case SatType::ClassA:
            {
                constexpr float b = 0.15f;
                const float tb = std::tanh (b);
                return (std::tanh (x + b) - tb) / (1.0f - tb * tb);
            }
            case SatType::Tube:
            default:
            {
                constexpr float b = 0.2f;
                return (std::atan (x + b) - std::atan (b)) * (1.0f + b * b);
            }
        }
    }

    SatType type = SatType::Discrete;
    Biquad pre, post;
    float dcR = 0.999f, dcX[2] {}, dcY[2] {};
};

} // namespace vq
