// ============================================================================
//  Saturation.h : 2x oversampled harmonic saturator / exciter.
//
//  CHARACTER  0%  = "Warm"   : low-mid pre-emphasis + asymmetric curve
//                              (even harmonics, tube-like body)
//             50% = "Neutral": symmetric soft clip
//            100% = "Bright" : high-shelf pre-emphasis / de-emphasis around the
//                              shaper -> harmonics are generated from the top
//                              end only = airy "exciter" sheen (Uzi-style top)
//  The emphasis pair is linear-inverse, so only the harmonics change tone.
//  Oversampling uses linear-phase half-band FIRs; the dry path is delayed by
//  the same amount so Mix never comb-filters. Latency: getLatency() samples.
// ============================================================================
#pragma once
#include "Svf.h"
#include <array>

namespace uv::dsp
{
struct SatParams
{
    float driveDb   = 6.0f;   // 0..24
    float character = 0.7f;   // 0..1
    float mix       = 0.35f;  // 0..1
};

/** Linear-phase 2x half-band up/down sampler (47 taps, Kaiser beta 8). */
class HalfBand2x
{
public:
    static constexpr int numTaps = 47;
    static constexpr int centre  = (numTaps - 1) / 2;       // 23 (odd)
    static constexpr int numEven = (numTaps + 1) / 2;       // 24 even taps
    static constexpr int latencyBase = centre;              // in base-rate samples (up+down)

    HalfBand2x()
    {
        auto bessel0 = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 40; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; }
            return sum;
        };
        const double beta = 8.0;
        double evenSum = 0.0;
        for (int j = 0; j < numEven; ++j)
        {
            const int k = 2 * j;
            const double t = (double) (k - centre);
            const double r = (double) (k - centre) / (double) centre;
            const double w = bessel0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel0 (beta);
            const double s = std::sin (kPi * t * 0.5) / (kPi * t);
            evenTaps[(size_t) j] = s * w;
            evenSum += evenTaps[(size_t) j];
        }
        for (auto& h : evenTaps) h *= 0.5 / evenSum;   // exact unity DC gain on both phases
    }

    void reset()
    {
        upHist.fill (0.0f); dnEven.fill (0.0f); dnOdd.fill (0.0f);
        upPos = dnPos = 0;
    }

    /** base-rate x -> two oversampled outputs (even, odd) */
    inline void upsample (float x, float& yEven, float& yOdd) noexcept
    {
        upPos = (upPos + numEven - 1) % numEven;
        upHist[(size_t) upPos] = x;
        double acc = 0.0;
        for (int j = 0; j < numEven; ++j)
            acc += evenTaps[(size_t) j] * upHist[(size_t) ((upPos + j) % numEven)];
        yEven = (float) (2.0 * acc);
        yOdd  = upHist[(size_t) ((upPos + (centre - 1) / 2) % numEven)];   // 2 * 0.5 * x[n-11]
    }

    /** two oversampled inputs (even, odd) -> one base-rate output */
    inline float downsample (float vEven, float vOdd) noexcept
    {
        dnPos = (dnPos + numEven - 1) % numEven;
        dnEven[(size_t) dnPos] = vEven;
        dnOdd[(size_t) dnPos]  = vOdd;
        double acc = 0.0;
        for (int j = 0; j < numEven; ++j)
            acc += evenTaps[(size_t) j] * dnEven[(size_t) ((dnPos + j) % numEven)];
        acc += 0.5 * dnOdd[(size_t) ((dnPos + (centre + 1) / 2) % numEven)];
        return (float) acc;
    }

private:
    std::array<double, numEven> evenTaps {};
    std::array<float, numEven> upHist {}, dnEven {}, dnOdd {};
    int upPos = 0, dnPos = 0;
};

class Saturation
{
public:
    static constexpr int latencySamples = HalfBand2x::latencyBase;
    static int getLatency() noexcept { return latencySamples; }

    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = std::min (2, std::max (1, numChannels));
        drive.reset (fs, 0.03, dbToGain (params.driveDb));
        bias.reset (fs, 0.03, 0.0f);
        for (int c = 0; c < 2; ++c)
        {
            preLow[c].setType (Svf::Type::lowShelf);   postLow[c].setType (Svf::Type::lowShelf);
            exHp1[c].setType (Svf::Type::highPass);    exHp2[c].setType (Svf::Type::highPass);
            exHp1[c].setParams (fs * 2.0, 2500.0f, 0.7071f);   // these run at the oversampled rate
            exHp2[c].setParams (fs * 2.0, 4000.0f, 0.7071f);
            dcBlock[c].setType (Svf::Type::highPass);
            dryDelay[c].prepare (latencySamples + 4);
        }
        charSm = params.character;
        updateEmphasis();
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            os[c].reset(); preLow[c].reset(); postLow[c].reset();
            exHp1[c].reset(); exHp2[c].reset(); dcBlock[c].reset(); dryDelay[c].clear();
        }
    }

    void setParams (const SatParams& p) noexcept
    {
        params = p;
        drive.setTarget (dbToGain (clampv (p.driveDb, 0.0f, 30.0f)));
        const float warm = clampv ((0.5f - p.character) * 2.0f, 0.0f, 1.0f);
        bias.setTarget (0.35f * warm);
    }

    /** Always call (even when the module is bypassed) to keep dry delay aligned.
        wet = 0..1 is the module on/off crossfade amount for this block.  */
    void process (float* const* ch, int numSamples, const float* wetRamp) noexcept
    {
        float dryG, wetG;
        equalPowerMix (params.mix, dryG, wetG);
        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (32, numSamples - done);
            const float targetChar = clampv (params.character, 0.0f, 1.0f);
            if (std::abs (charSm - targetChar) > 1e-4f)
            {
                charSm = targetChar + 0.8f * (charSm - targetChar);
                updateEmphasis();
            }
            exGain = 0.55f * clampv ((charSm - 0.5f) * 2.0f, 0.0f, 1.0f)
                           * (0.6f + 0.4f * clampv (params.driveDb / 18.0f, 0.0f, 1.0f));
            for (int i = done; i < done + n; ++i)
            {
                const float D = drive.next();
                const float b = bias.next();
                const float tb = std::tanh (b);
                const float norm = (0.3f / std::tanh (D * 0.3f)) / (1.0f - tb * tb);
                const float w = wetRamp ? wetRamp[i] : 1.0f;
                for (int c = 0; c < channels; ++c)
                {
                    const float x = ch[c][i];
                    dryDelay[c].push (x);
                    const float dry = dryDelay[c].read (latencySamples);
                    if (w <= 0.0f) { ch[c][i] = dry; continue; }

                    const float e = preLow[c].process (x);
                    float u[2];
                    os[c].upsample (e, u[0], u[1]);
                    for (float& v : u)
                    {
                        const float main = (std::tanh (D * v + b) - tb) * norm;
                        if (exGain > 0.0f)
                        {   // exciter: full-wave rectified top band = octave-up
                            // (even) harmonics of the highs only, level-independent
                            const float hb = exHp1[c].process (v);
                            v = main + exGain * exHp2[c].process (std::abs (hb));
                        }
                        else v = main;
                    }
                    float s = os[c].downsample (u[0], u[1]);
                    s = postLow[c].process (s);
                    s = dcBlock[c].process (s);
                    const float processed = dryG * dry + wetG * s;
                    ch[c][i] = dry + w * (processed - dry);
                }
            }
            done += n;
        }
    }

private:
    void updateEmphasis() noexcept
    {
        const float warm   = clampv ((0.5f - charSm) * 2.0f, 0.0f, 1.0f);
        const float bright = clampv ((charSm - 0.5f) * 2.0f, 0.0f, 1.0f);
        const float lowDb  = 6.0f * warm;
        exGain = 0.55f * bright * (0.6f + 0.4f * clampv (params.driveDb / 18.0f, 0.0f, 1.0f));
        for (int c = 0; c < 2; ++c)
        {
            preLow[c].setParams  (fs, 350.0f, 0.6f,  lowDb);
            postLow[c].setParams (fs, 350.0f, 0.6f, -lowDb);
            dcBlock[c].setParams (fs, 12.0f, 0.7071f);
        }
    }

    double fs = 44100.0;
    int channels = 2;
    SatParams params;
    LinearSmoother drive, bias;
    float charSm = 0.5f;
    HalfBand2x os[2];
    Svf preLow[2], postLow[2], exHp1[2], exHp2[2], dcBlock[2];
    float exGain = 0.0f;
    DelayLine dryDelay[2];
};
} // namespace uv::dsp
