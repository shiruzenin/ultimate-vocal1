// ============================================================================
//  ParametricEQ.h : 8-band parametric EQ + Low Cut + High Cut.
//  Band 1 = low shelf, band 8 = high shelf ("air"), bands 2..7 = bells.
//  All parameters glide in the log domain -> no zipper, no clicks.
// ============================================================================
#pragma once
#include "Svf.h"
#include <array>

namespace uv::dsp
{
struct EqBand   { float freq = 1000.0f, gainDb = 0.0f, q = 0.9f; };
struct EqParams
{
    std::array<EqBand, 8> bands;
    float lowCutHz  = 20.0f;   int lowCutSlope  = 1;   // 0=12 1=24 2=48 dB/oct
    float highCutHz = 20000.0f; int highCutSlope = 0;
};

class ParametricEQ
{
public:
    static constexpr int numBands = 8;
    static constexpr int maxCutStages = 4;

    static Svf::Type bandType (int b) noexcept
    {
        return b == 0 ? Svf::Type::lowShelf : (b == numBands - 1 ? Svf::Type::highShelf : Svf::Type::bell);
    }

    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = std::min (2, std::max (1, numChannels));
        smoothCoef = (float) std::exp (-(double) subBlock / (0.030 * fs));
        for (int c = 0; c < 2; ++c)
        {
            for (int b = 0; b < numBands; ++b) bandF[c][(size_t) b].setType (bandType (b));
            for (int s = 0; s < maxCutStages; ++s)
            {
                lowF[c][(size_t) s].setType (Svf::Type::highPass);
                highF[c][(size_t) s].setType (Svf::Type::lowPass);
            }
        }
        initialised = false;
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            for (auto& f : bandF[c]) f.reset();
            for (auto& f : lowF[c])  f.reset();
            for (auto& f : highF[c]) f.reset();
        }
    }

    void setParams (const EqParams& p) noexcept
    {
        target = p;
        if (! initialised)
        {
            for (int b = 0; b < numBands; ++b)
            {
                cur[b][0] = std::log (p.bands[(size_t) b].freq);
                cur[b][1] = p.bands[(size_t) b].gainDb;
                cur[b][2] = std::log (p.bands[(size_t) b].q);
            }
            for (int s = 0; s < maxCutStages; ++s)
            {
                curLow[s]  = std::log (cutTargetHz (true, s));
                curHigh[s] = std::log (cutTargetHz (false, s));
            }
            initialised = true;
            updateCoefficients (true);
        }
    }

    void process (float* const* ch, int numSamples) noexcept
    {
        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (subBlock, numSamples - done);
            updateCoefficients (false);
            const bool hcWanted = target.highCutHz < 19900.0f;
            if (hcWanted && hcMix <= 0.0f && ! hcRunning)
            {   // engage high cut: start from clean state and fade it in
                for (int c = 0; c < 2; ++c) for (auto& f : highF[c]) f.reset();
                hcRunning = true;
            }
            const float hcStep = 1.0f / (float) std::max (1, (int) (0.02 * fs));
            for (int c = 0; c < channels; ++c)
            {
                float* x = ch[c] + done;
                auto& bf = bandF[c]; auto& lf = lowF[c]; auto& hf = highF[c];
                float mix = hcMix;
                for (int i = 0; i < n; ++i)
                {
                    float v = x[i];
                    for (int s = 0; s < maxCutStages; ++s) v = lf[(size_t) s].process (v);
                    for (int b = 0; b < numBands; ++b)     v = bf[(size_t) b].process (v);
                    if (hcRunning)
                    {
                        float h = v;
                        for (int s = 0; s < maxCutStages; ++s) h = hf[(size_t) s].process (h);
                        mix = hcWanted ? std::min (1.0f, mix + hcStep) : std::max (0.0f, mix - hcStep);
                        v += mix * (h - v);
                    }
                    x[i] = v;
                }
                if (c == channels - 1) hcMix = mix;
            }
            if (! hcWanted && hcMix <= 0.0f) hcRunning = false;
            done += n;
        }
    }

    /** Total magnitude response (dB) of an EQ setting - used by the GUI curve. */
    static double responseDb (const EqParams& p, double fs, double hz)
    {
        double db = 0.0;
        for (int b = 0; b < numBands; ++b)
            db += Svf::magnitudeDb (bandType (b), fs, p.bands[(size_t) b].freq, p.bands[(size_t) b].q,
                                    p.bands[(size_t) b].gainDb, hz);
        const int nl = stagesForSlope (p.lowCutSlope), nh = stagesForSlope (p.highCutSlope);
        for (int s = 0; s < nl; ++s)
            db += Svf::magnitudeDb (Svf::Type::highPass, fs, p.lowCutHz, butterQ (nl, s), 0.0, hz);
        if (p.highCutHz < 19900.0f)
            for (int s = 0; s < nh; ++s)
                db += Svf::magnitudeDb (Svf::Type::lowPass, fs, p.highCutHz, butterQ (nh, s), 0.0, hz);
        return db;
    }

    static int stagesForSlope (int slope) noexcept { return slope <= 0 ? 1 : (slope == 1 ? 2 : 4); }

    static float butterQ (int stages, int idx) noexcept
    {
        static const float q1[] = { 0.70711f };
        static const float q2[] = { 0.54120f, 1.30656f };
        static const float q4[] = { 0.50980f, 0.60134f, 0.89998f, 2.56292f };
        if (stages == 1) return q1[0];
        if (stages == 2) return q2[idx & 1];
        return q4[idx & 3];
    }

private:
    // Cut stages that are not used glide to a transparent position
    // (HP -> 5 Hz, LP -> near Nyquist) instead of switching abruptly.
    float cutTargetHz (bool low, int stage) const noexcept
    {
        if (low)
        {
            const int n = stagesForSlope (target.lowCutSlope);
            return stage < n ? target.lowCutHz : 5.0f;
        }
        const int n = stagesForSlope (target.highCutSlope);
        const float off = (float) (fs * 0.49);
        return stage < n ? std::min (target.highCutHz, off) : off;
    }

    void updateCoefficients (bool force) noexcept
    {
        const float a = force ? 0.0f : smoothCoef;
        bool any = force;
        for (int b = 0; b < numBands; ++b)
        {
            const float t0 = std::log (target.bands[(size_t) b].freq);
            const float t1 = target.bands[(size_t) b].gainDb;
            const float t2 = std::log (std::max (0.05f, target.bands[(size_t) b].q));
            if (force || std::abs (cur[b][0] - t0) > 1e-5f || std::abs (cur[b][1] - t1) > 1e-4f || std::abs (cur[b][2] - t2) > 1e-5f)
            {
                cur[b][0] = t0 + a * (cur[b][0] - t0);
                cur[b][1] = t1 + a * (cur[b][1] - t1);
                cur[b][2] = t2 + a * (cur[b][2] - t2);
                for (int c = 0; c < 2; ++c)
                    bandF[c][(size_t) b].setParams (fs, std::exp (cur[b][0]), std::exp (cur[b][2]), cur[b][1]);
            }
        }
        const int nl = stagesForSlope (target.lowCutSlope), nh = stagesForSlope (target.highCutSlope);
        for (int s = 0; s < maxCutStages; ++s)
        {
            const float tl = std::log (cutTargetHz (true, s));
            const float th = std::log (cutTargetHz (false, s));
            const bool ql = (s < nl) != (lastLowActive[s]);
            const bool qh = (s < nh) != (lastHighActive[s]);
            if (force || ql || std::abs (curLow[s] - tl) > 1e-5f)
            {
                curLow[s] = tl + a * (curLow[s] - tl);
                const float q = s < nl ? butterQ (nl, s) : 0.70711f;
                for (int c = 0; c < 2; ++c) lowF[c][(size_t) s].setParams (fs, std::exp (curLow[s]), q);
                any = true;
            }
            if (force || qh || std::abs (curHigh[s] - th) > 1e-5f)
            {
                curHigh[s] = th + a * (curHigh[s] - th);
                const float q = s < nh ? butterQ (nh, s) : 0.5f;
                for (int c = 0; c < 2; ++c) highF[c][(size_t) s].setParams (fs, std::exp (curHigh[s]), q);
                any = true;
            }
            lastLowActive[s] = s < nl; lastHighActive[s] = s < nh;
        }
        (void) any;
    }

    static constexpr int subBlock = 16;
    double fs = 44100.0;
    int channels = 2;
    float smoothCoef = 0.0f;
    bool initialised = false;
    EqParams target;
    float cur[numBands][3] {};
    float curLow[maxCutStages] {}, curHigh[maxCutStages] {};
    bool  lastLowActive[maxCutStages] {}, lastHighActive[maxCutStages] {};
    float hcMix = 0.0f; bool hcRunning = false;
    std::array<Svf, numBands>     bandF[2];
    std::array<Svf, maxCutStages> lowF[2], highF[2];
};
} // namespace uv::dsp
