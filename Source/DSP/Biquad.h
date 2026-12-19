#pragma once
#include <cmath>
#include <algorithm>
#include <vector>

namespace london
{
constexpr float kPi = 3.14159265358979323846f;

/** RBJ-cookbook biquad, transposed direct form II. */
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;

    void reset() noexcept { z1 = z2 = 0; }

    inline float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void setNormalised (double B0, double B1, double B2, double A0, double A1, double A2) noexcept
    {
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }

    static double clampFreq (double f, double fs) { return std::clamp (f, 10.0, fs * 0.45); }

    void lowPass (double fs, double f, double q)
    {
        f = clampFreq (f, fs);
        const double w = 2.0 * kPi * f / fs, c = std::cos (w), a = std::sin (w) / (2.0 * q);
        setNormalised ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a);
    }

    /** First-order (6 dB/oct) low-pass, like a single RC. */
    void lowPass1 (double fs, double f)
    {
        const double K = std::tan (kPi * clampFreq (f, fs) / fs);
        setNormalised (K, K, 0, 1 + K, K - 1, 0);
    }

    /** First-order (6 dB/oct) high-pass, like a single RC. */
    void highPass1 (double fs, double f)
    {
        const double K = std::tan (kPi * clampFreq (f, fs) / fs);
        setNormalised (1, -1, 0, 1 + K, K - 1, 0);
    }

    void highPass (double fs, double f, double q)
    {
        f = clampFreq (f, fs);
        const double w = 2.0 * kPi * f / fs, c = std::cos (w), a = std::sin (w) / (2.0 * q);
        setNormalised ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a);
    }

    void peak (double fs, double f, double q, double gainDb)
    {
        f = clampFreq (f, fs);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * f / fs, c = std::cos (w), a = std::sin (w) / (2.0 * q);
        setNormalised (1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A);
    }

    void lowShelf (double fs, double f, double gainDb, double S = 0.8)
    {
        f = clampFreq (f, fs);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
        const double a = s / 2.0 * std::sqrt ((A + 1 / A) * (1 / S - 1) + 2);
        const double sa = 2 * std::sqrt (A) * a;
        setNormalised (A * ((A + 1) - (A - 1) * c + sa),
                       2 * A * ((A - 1) - (A + 1) * c),
                       A * ((A + 1) - (A - 1) * c - sa),
                       (A + 1) + (A - 1) * c + sa,
                       -2 * ((A - 1) + (A + 1) * c),
                       (A + 1) + (A - 1) * c - sa);
    }

    void highShelf (double fs, double f, double gainDb, double S = 0.8)
    {
        f = clampFreq (f, fs);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
        const double a = s / 2.0 * std::sqrt ((A + 1 / A) * (1 / S - 1) + 2);
        const double sa = 2 * std::sqrt (A) * a;
        setNormalised (A * ((A + 1) + (A - 1) * c + sa),
                       -2 * A * ((A - 1) + (A + 1) * c),
                       A * ((A + 1) + (A - 1) * c - sa),
                       (A + 1) - (A - 1) * c + sa,
                       2 * ((A - 1) - (A + 1) * c),
                       (A + 1) - (A - 1) * c - sa);
    }
};

/** One-pole lowpass / smoother. */
struct OnePole
{
    float a = 0, z = 0;
    void setCutoff (double fs, double f) { a = (float) std::exp (-2.0 * kPi * f / fs); }
    void setTime (double fs, double seconds) { a = (float) std::exp (-1.0 / (std::max (1.0e-5, seconds) * fs)); }
    inline float process (float x) noexcept { z = x + a * (z - x); return z; }
    void reset (float v = 0) { z = v; }
};

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

/** Simple fractional delay line (power-of-two ring buffer, cubic interpolation). */
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, w = 0;

    void prepare (int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1; w = 0;
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    inline void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }

    /** Whole-sample read (same delay convention as read()). */
    inline float at (int d) const noexcept { return buf[(size_t) ((w - 1 - d) & mask)]; }

    /** delay in samples (>= 1) measured from the most recently pushed sample. */
    inline float read (float d) const noexcept
    {
        d = std::clamp (d, 1.0f, (float) (mask - 3));
        const float rp = (float) w - 1.0f - d;
        const int i = (int) std::floor (rp);
        const float f = rp - (float) i;
        const float ym1 = buf[(size_t) ((i - 1) & mask)], y0 = buf[(size_t) (i & mask)];
        const float y1 = buf[(size_t) ((i + 1) & mask)], y2 = buf[(size_t) ((i + 2) & mask)];
        const float c1 = 0.5f * (y1 - ym1);
        const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }
};
} // namespace london
