// ============================================================================
//  Compressor.h : feed-forward, stereo-linked vocal compressor.
//  Log-domain gain computer with soft knee + smooth decoupled peak detector
//  (Giannoulis / Massberg / Reiss topology). Tuned for melodic rap: fast
//  attack keeps the voice glued in front, programme-friendly release.
// ============================================================================
#pragma once
#include "DspUtils.h"

namespace uv::dsp
{
struct CompParams
{
    float thresholdDb = -20.0f;
    float ratio       = 4.0f;
    float attackMs    = 5.0f;
    float releaseMs   = 80.0f;
    float makeupDb    = 4.0f;
    float kneeDb      = 6.0f;
};

class Compressor
{
public:
    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = std::min (2, std::max (1, numChannels));
        makeup.reset (fs, 0.03, dbToGain (params.makeupDb));
        reset();
    }
    void reset() noexcept { yL = y1 = 0.0f; grDb = 0.0f; }

    void setParams (const CompParams& p) noexcept
    {
        params = p;
        aA = onePoleCoef (std::max (0.05f, p.attackMs), fs);
        aR = onePoleCoef (std::max (5.0f, p.releaseMs), fs);
        makeup.setTarget (dbToGain (p.makeupDb));
    }

    /** Static curve: output level (dB) for an input level (dB). */
    static float gainComputer (float xDb, float T, float R, float W) noexcept
    {
        const float over = xDb - T;
        if (2.0f * over < -W) return xDb;
        if (2.0f * std::abs (over) <= W && W > 0.0f)
        {
            const float t = over + W * 0.5f;
            return xDb + (1.0f / R - 1.0f) * t * t / (2.0f * W);
        }
        return T + over / R;
    }

    void process (float* const* ch, int numSamples) noexcept
    {
        const float T = params.thresholdDb, R = std::max (1.0f, params.ratio), W = params.kneeDb;
        float maxGr = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            float peak = std::abs (ch[0][i]);
            if (channels > 1) peak = std::max (peak, std::abs (ch[1][i]));
            const float xDb = gainToDb (peak, -120.0f);
            const float xL  = xDb - gainComputer (xDb, T, R, W);     // desired reduction >= 0
            y1 = std::max (xL, aR * y1 + (1.0f - aR) * xL);
            yL = aA * yL + (1.0f - aA) * y1;
            yL = undenormal (yL);
            const float g = dbToGain (-yL) * makeup.next();
            for (int c = 0; c < channels; ++c) ch[c][i] *= g;
            maxGr = std::max (maxGr, yL);
        }
        grDb = maxGr;
    }

    /** Gain reduction of the last block in dB (positive number), for the meter. */
    float getGainReductionDb() const noexcept { return grDb; }

private:
    double fs = 44100.0;
    int channels = 2;
    CompParams params;
    float aA = 0.0f, aR = 0.0f, yL = 0.0f, y1 = 0.0f, grDb = 0.0f;
    LinearSmoother makeup;
};
} // namespace uv::dsp
