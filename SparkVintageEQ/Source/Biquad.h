#pragma once
// Biquad with separate coefficients per channel (lets L and R differ slightly,
// like two hardware units with component tolerances). RBJ cookbook designs.

#include <algorithm>
#include <cmath>
#include <complex>

namespace vq
{
constexpr double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0[2] { 1, 1 }, b1[2] {}, b2[2] {}, a1[2] {}, a2[2] {};
    double z1[2] {}, z2[2] {};

    inline float process (float x, int c) noexcept
    {
        const double y = b0[c] * x + z1[c];
        z1[c] = b1[c] * x - a1[c] * y + z2[c];
        z2[c] = b2[c] * x - a2[c] * y;
        return (float) y;
    }

    void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }

    void set (int c, double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept
    {
        b0[c] = nb0 / na0; b1[c] = nb1 / na0; b2[c] = nb2 / na0;
        a1[c] = na1 / na0; a2[c] = na2 / na0;
    }

    void identity (int c) noexcept { set (c, 1, 0, 0, 1, 0, 0); }

    static double clampF (double fs, double f) { return std::clamp (f, 5.0, fs * 0.48); }

    void peak (int c, double fs, double f, double q, double dB) noexcept
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * clampF (fs, f) / fs;
        const double cw = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (c, 1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
    }

    void lowShelf (int c, double fs, double f, double q, double dB) noexcept
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * clampF (fs, f) / fs;
        const double cw = std::cos (w), al = std::sin (w) / (2.0 * q), s = 2.0 * std::sqrt (A) * al;
        set (c, A * ((A + 1) - (A - 1) * cw + s), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - s),
                (A + 1) + (A - 1) * cw + s, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - s);
    }

    void highShelf (int c, double fs, double f, double q, double dB) noexcept
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * clampF (fs, f) / fs;
        const double cw = std::cos (w), al = std::sin (w) / (2.0 * q), s = 2.0 * std::sqrt (A) * al;
        set (c, A * ((A + 1) + (A - 1) * cw + s), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - s),
                (A + 1) - (A - 1) * cw + s, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - s);
    }

    void highPass (int c, double fs, double f, double q) noexcept
    {
        const double w = 2.0 * kPi * clampF (fs, f) / fs, cw = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (c, (1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + al, -2 * cw, 1 - al);
    }

    void lowPass (int c, double fs, double f, double q) noexcept
    {
        const double w = 2.0 * kPi * clampF (fs, f) / fs, cw = std::cos (w), al = std::sin (w) / (2.0 * q);
        set (c, (1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + al, -2 * cw, 1 - al);
    }

    void onePoleHighPass (int c, double fs, double f) noexcept
    {
        const double K = std::tan (kPi * clampF (fs, f) / fs);
        set (c, 1.0, -1.0, 0.0, 1.0 + K, K - 1.0, 0.0);
    }

    // Magnitude of channel 0 at frequency f (for drawing the curve)
    double magnitudeDb (double f, double fs) const noexcept
    {
        using C = std::complex<double>;
        const C z1v = std::polar (1.0, -2.0 * kPi * f / fs), z2v = z1v * z1v;
        const C num = b0[0] + b1[0] * z1v + b2[0] * z2v;
        const C den = 1.0 + a1[0] * z1v + a2[0] * z2v;
        return 20.0 * std::log10 (std::abs (num) / std::abs (den) + 1.0e-12);
    }
};

} // namespace vq
