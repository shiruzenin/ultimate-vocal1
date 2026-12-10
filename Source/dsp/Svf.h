// ============================================================================
//  Svf.h : topology-preserving-transform state variable filter (A. Simper).
//  Stable and artefact-free under fast parameter modulation, which is what
//  lets every EQ / filter knob move without clicks or zipper noise.
// ============================================================================
#pragma once
#include "DspUtils.h"

namespace uv::dsp
{
class Svf
{
public:
    enum class Type { lowPass, highPass, bandPass, bell, lowShelf, highShelf };

    void setType (Type t) noexcept { type = t; }
    Type getType() const noexcept { return type; }

    /** Recompute coefficients. freq in Hz, q > 0, gainDb used by bell/shelves. */
    void setParams (double fs, float freq, float q, float gainDb = 0.0f) noexcept
    {
        Coefs c = compute (type, fs, freq, q, gainDb);
        a1 = (float) (1.0 / (1.0 + c.g * (c.g + c.k)));
        a2 = (float) (c.g * a1);
        a3 = (float) (c.g * a2);
        fm0 = (float) c.m0; fm1 = (float) c.m1; fm2 = (float) c.m2;
    }

    void reset() noexcept { ic1 = ic2 = 0.0f; }

    float process (float v0) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = undenormal (2.0f * v1 - ic1);
        ic2 = undenormal (2.0f * v2 - ic2);
        return fm0 * v0 + fm1 * v1 + fm2 * v2;
    }

    /** Exact magnitude response of the digital filter (GUI curve + tests). */
    static double magnitudeDb (Type t, double fs, double freq, double q, double gainDb, double atHz)
    {
        const Coefs c = compute (t, fs, (float) freq, (float) q, (float) gainDb);
        // Bilinear transform maps digital f to analog tan(pi f / fs); the SVF's
        // prototype is H(s) = (m0 (s^2 + k s + 1) + m1 s + m2) / (s^2 + k s + 1)
        // with s normalised by g.
        const double x  = std::tan (kPi * std::min (atHz, fs * 0.4999) / fs) / c.g;
        const double dr = 1.0 - x * x, di = c.k * x;
        const double nr = c.m0 * (1.0 - x * x) + c.m2;
        const double ni = c.m0 * c.k * x + c.m1 * x;
        const double m  = std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
        return 20.0 * std::log10 (std::max (1.0e-9, m));
    }

private:
    struct Coefs { double g, k, m0, m1, m2; };

    static Coefs compute (Type t, double fs, float freq, float q, float gainDb) noexcept
    {
        freq = clampv (freq, 5.0f, (float) (fs * 0.49));
        q    = std::max (0.025f, q);
        const double w = std::tan (kPi * (double) freq / fs);
        const double A = std::pow (10.0, (double) gainDb / 40.0);
        Coefs c { w, 1.0 / q, 0, 0, 1 };
        switch (t)
        {
            case Type::lowPass:   c.m0 = 0; c.m1 = 0;    c.m2 = 1;  break;
            case Type::highPass:  c.m0 = 1; c.m1 = -c.k; c.m2 = -1; break;
            case Type::bandPass:  c.m0 = 0; c.m1 = c.k;  c.m2 = 0;  break;
            case Type::bell:
                c.k  = 1.0 / (q * A);
                c.m0 = 1; c.m1 = c.k * (A * A - 1.0); c.m2 = 0; break;
            case Type::lowShelf:
                c.g  = w / std::sqrt (A);
                c.m0 = 1; c.m1 = c.k * (A - 1.0); c.m2 = A * A - 1.0; break;
            case Type::highShelf:
                c.g  = w * std::sqrt (A);
                c.m0 = A * A; c.m1 = c.k * (1.0 - A) * A; c.m2 = 1.0 - A * A; break;
        }
        return c;
    }

    Type  type = Type::lowPass;
    float a1 = 0, a2 = 0, a3 = 0, fm0 = 0, fm1 = 0, fm2 = 1;
    float ic1 = 0, ic2 = 0;
};
} // namespace uv::dsp
