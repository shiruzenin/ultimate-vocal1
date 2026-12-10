// ============================================================================
//  DeEsser.h : split-band, level-independent de-esser.
//  The signal is split into a low band and a complementary high band
//  (low + high == input, perfect reconstruction). The ratio between the
//  sibilance-band envelope and the full-band envelope drives the gain of the
//  high band only, so "s" / "sh" / "t" are tamed without dulling the voice -
//  essential once the EQ adds a lot of air.
// ============================================================================
#pragma once
#include "Svf.h"

namespace uv::dsp
{
struct DeEssParams
{
    float freqHz    = 6500.0f;  // split / detection frequency
    float intensity = 0.5f;     // 0..1
};

class DeEsser
{
public:
    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = std::min (2, std::max (1, numChannels));
        envHigh.prepare (fs, 0.4f, 60.0f);
        envFull.prepare (fs, 0.4f, 60.0f);
        gainAtt = onePoleCoef (0.6f, fs);
        gainRel = onePoleCoef (70.0f, fs);
        for (int c = 0; c < 2; ++c) { split[c].setType (Svf::Type::lowPass); det[c].setType (Svf::Type::highPass); }
        freqSm = params.freqHz;
        updateFilters();
        reset();
    }
    void reset() noexcept
    {
        for (int c = 0; c < 2; ++c) { split[c].reset(); det[c].reset(); }
        envHigh.reset(); envFull.reset(); gr = 1.0f; grDbMeter = 0.0f;
    }

    void setParams (const DeEssParams& p) noexcept { params = p; }

    void process (float* const* ch, int numSamples) noexcept
    {
        const float I = clampv (params.intensity, 0.0f, 1.0f);
        // threshold on (high / full) ratio and amount of reduction from intensity
        const float thrDb   = -4.0f - 16.0f * I;     // more intensity -> earlier action
        const float slope   = 0.6f + 1.4f * I;       // dB of cut per dB over threshold
        const float rangeDb = 4.0f + 16.0f * I;      // maximum cut
        float maxCut = 0.0f;

        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (32, numSamples - done);
            // smooth the split frequency (log glide), update every 32 samples
            const float target = clampv (params.freqHz, 1500.0f, (float) (fs * 0.45));
            freqSm = std::exp (std::log (target) + 0.85f * (std::log (freqSm) - std::log (target)));
            updateFilters();
            for (int i = done; i < done + n; ++i)
            {
                float hiDet = 0.0f, full = 0.0f;
                for (int c = 0; c < channels; ++c)
                {
                    hiDet = std::max (hiDet, std::abs (det[c].process (ch[c][i])));
                    full  = std::max (full,  std::abs (ch[c][i]));
                }
                const float eh = envHigh.process (hiDet);
                const float ef = envFull.process (full);
                float cutDb = 0.0f;
                if (eh > 1.0e-4f) // ~ -80 dBFS gate: silence never triggers
                {
                    const float rel = gainToDb (eh) - gainToDb (std::max (ef, 1.0e-6f));
                    cutDb = clampv ((rel - thrDb) * slope, 0.0f, rangeDb);
                }
                const float tg = dbToGain (-cutDb);
                const float a  = tg < gr ? gainAtt : gainRel;
                gr = tg + a * (gr - tg);
                maxCut = std::max (maxCut, -gainToDb (gr));
                for (int c = 0; c < channels; ++c)
                {
                    const float x  = ch[c][i];
                    const float lo = split[c].process (x);
                    const float hi = x - lo;
                    ch[c][i] = lo + hi * gr;
                }
            }
            done += n;
        }
        grDbMeter = maxCut;
    }

    float getGainReductionDb() const noexcept { return grDbMeter; }

private:
    void updateFilters() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            split[c].setParams (fs, freqSm * 0.85f, 0.5f);     // gentle complementary split
            det[c].setParams   (fs, freqSm, 0.9f);              // sibilance detector
        }
    }

    double fs = 44100.0;
    int channels = 2;
    DeEssParams params;
    float freqSm = 6500.0f;
    Svf split[2], det[2];
    EnvelopeFollower envHigh, envFull;
    float gainAtt = 0.0f, gainRel = 0.0f, gr = 1.0f, grDbMeter = 0.0f;
};
} // namespace uv::dsp
