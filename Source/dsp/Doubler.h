// ============================================================================
//  Doubler.h : artificial double tracking + stereo widening.
//  Two synthetic "takes" are created from the lead: each one has its own
//  slowly wandering timing (random, never periodic) and its own pitch drift
//  (+/- Detune cents), plus a slightly different tone. They are panned left and
//  right by Width while the lead stays centred -> the wide, stacked melodic
//  vocal sound, still mono-compatible because the lead itself is untouched.
// ============================================================================
#pragma once
#include "Svf.h"

namespace uv::dsp
{
struct DoublerParams
{
    float mix      = 0.35f;  // level of the doubles 0..1
    float width    = 0.85f;  // 0..1
    float detune   = 9.0f;   // cents 0..30
    float delayMs  = 18.0f;  // 5..40
};

class Doubler
{
public:
    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = std::min (2, std::max (1, numChannels));
        for (int v = 0; v < 2; ++v)
        {
            line[v].prepare ((int) (0.10 * fs) + 16);
            timeLfo[v].prepare (fs, v == 0 ? 0.37f : 0.29f, v == 0 ? 0xA5A5A5u : 0x5EED123u);
            pitchLfo[v].prepare (fs, v == 0 ? 0.71f : 0.53f, v == 0 ? 0xC0FFEEu : 0xBADF00Du);
            tone[v].setType (v == 0 ? Svf::Type::highShelf : Svf::Type::lowPass);
        }
        tone[0].setParams (fs, 6000.0f, 0.7f, -2.5f);   // take A a bit softer on top
        tone[1].setParams (fs, 11000.0f, 0.6f);        // take B a bit darker
        delaySm = params.delayMs;
        depthSm = 0.0f;
        reset();
    }

    void reset()
    {
        for (int v = 0; v < 2; ++v) { line[v].clear(); tone[v].reset(); pitchPhase[v] = 0.0f; }
    }

    void setParams (const DoublerParams& p) noexcept { params = p; }

    void process (float* const* ch, int numSamples, const float* wetRamp) noexcept
    {
        const float mix   = clampv (params.mix, 0.0f, 1.0f);
        const float width = clampv (params.width, 0.0f, 1.0f);
        // constant-power pan of the two takes: angle 0 (centre) .. pi/4 (hard)
        const float ang = (float) (kPi * 0.25) * width;
        const float gNear = (float) std::cos (kPi * 0.25 - ang) * 1.41421356f * 0.5f;
        const float gFar  = (float) std::sin (kPi * 0.25 - ang) * 1.41421356f * 0.5f;
        const float level = 0.85f * mix;

        // pitch drift: a slow sine on the delay time gives  dPitch = 2*pi*f*A/fs
        const float cents = clampv (params.detune, 0.0f, 50.0f);
        const float ratioDev = std::pow (2.0f, cents / 1200.0f) - 1.0f;
        const float pitchRate = 0.45f;
        const float targetDepth = ratioDev * (float) fs / ((float) kTwoPi * pitchRate);

        for (int i = 0; i < numSamples; ++i)
        {
            delaySm += 0.0005f * (clampv (params.delayMs, 3.0f, 45.0f) - delaySm);
            depthSm += 0.0005f * (targetDepth - depthSm);
            const float xL = ch[0][i];
            const float xR = channels > 1 ? ch[1][i] : xL;
            const float mono = 0.5f * (xL + xR);

            float take[2];
            for (int v = 0; v < 2; ++v)
            {
                line[v].push (mono);
                pitchPhase[v] += pitchRate * (v == 0 ? 1.0f : 1.37f) / (float) fs;
                if (pitchPhase[v] > 1.0f) pitchPhase[v] -= 1.0f;
                const float base = delaySm * (v == 0 ? 1.0f : 1.42f) * 0.001f * (float) fs;
                const float wander = timeLfo[v].next() * 0.0025f * (float) fs;      // +/- 2.5 ms timing
                const float drift = depthSm * (0.6f + 0.4f * pitchLfo[v].next())
                                    * (float) std::sin (kTwoPi * pitchPhase[v]) * (v == 0 ? 1.0f : -1.0f);
                const float d = std::max (2.0f, base + wander + drift + depthSm + 2.0f);
                take[v] = tone[v].process (line[v].readFrac (d));
            }
            // take A leans left, take B leans right
            const float dL = level * (gNear * take[0] + gFar * take[1]);
            const float dR = level * (gFar * take[0] + gNear * take[1]);

            const float w = wetRamp ? wetRamp[i] : 1.0f;
            ch[0][i] = xL + w * dL;
            if (channels > 1) ch[1][i] = xR + w * dR;
        }
    }

private:
    double fs = 44100.0;
    int channels = 2;
    DoublerParams params;
    DelayLine line[2];
    SmoothRandom timeLfo[2], pitchLfo[2];
    Svf tone[2];
    float pitchPhase[2] { 0, 0 };
    float delaySm = 18.0f, depthSm = 0.0f;
};
} // namespace uv::dsp
