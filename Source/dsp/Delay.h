// ============================================================================
//  Delay.h : tempo-synced stereo / ping-pong vocal delay.
//  - Sync to the host tempo (REAPER) with straight / dotted / triplet values
//  - Feedback path with band-limiting (low cut + Tone) and soft saturation:
//    every repeat gets darker and softer, like a tape echo -> melodic, not
//    harsh, and it can never run away.
//  - Ducking: repeats dip while the vocal is singing and bloom in the gaps.
//  - Delay time glides (tape style) when changed -> no clicks.
// ============================================================================
#pragma once
#include "Svf.h"

namespace uv::dsp
{
struct DelayParams
{
    bool  sync      = true;
    int   division  = 8;        // index in divisionBeats()
    float timeMs    = 350.0f;   // used when sync == false
    float feedback  = 0.35f;    // 0..0.95
    float mix       = 0.2f;
    int   mode      = 0;        // 0 ping-pong, 1 stereo (L / R x1.5), 2 mono
    float width     = 1.0f;     // 0..1
    float tone      = 0.55f;    // 0 dark .. 1 bright
    float duck      = 0.5f;     // 0..1
};

class Delay
{
public:
    static constexpr int numDivisions = 14;
    static const char* const* divisionNames()
    {
        static const char* names[numDivisions] = { "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D",
                                                   "1/4T", "1/4", "1/4D", "1/2T", "1/2", "1/2D", "1/1" };
        return names;
    }
    /** length of each division in quarter-note beats */
    static double divisionBeats (int idx)
    {
        static const double beats[numDivisions] = { 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75,
                                                    2.0 / 3.0, 1.0, 1.5, 4.0 / 3.0, 2.0, 3.0, 4.0 };
        return beats[clampv (idx, 0, numDivisions - 1)];
    }

    static constexpr float maxDelaySeconds = 4.0f;

    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = std::min (2, std::max (1, numChannels));
        for (int c = 0; c < 2; ++c)
        {
            line[c].prepare ((int) (maxDelaySeconds * 1.5 * fs) + 16);
            hp[c].setType (Svf::Type::highPass);
            lp[c].setType (Svf::Type::lowPass);
        }
        duckEnv.prepare (fs, 8.0f, 280.0f);
        timeSm[0] = timeSm[1] = computeDelaySamples (0);
        timeCoef = (float) std::exp (-1.0 / (0.08 * fs));
        updateFilters();
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c) { line[c].clear(); hp[c].reset(); lp[c].reset(); }
        duckEnv.reset();
        tempoKnown = false;
        timeSm[0] = computeDelaySamples (0);
        timeSm[1] = computeDelaySamples (1);
    }

    void setTempo (double bpm) noexcept
    {
        if (bpm <= 20.0 || bpm >= 400.0) return;
        tempo = bpm;
        if (! tempoKnown)
        {   // first tempo from the host since prepare: jump straight to it
            tempoKnown = true;
            timeSm[0] = computeDelaySamples (0);
            timeSm[1] = computeDelaySamples (1);
        }
    }
    void setParams (const DelayParams& p) noexcept { params = p; }

    float computeDelaySamples (int channel) const noexcept
    {
        double sec = params.sync ? divisionBeats (params.division) * 60.0 / tempo
                                 : (double) params.timeMs * 0.001;
        if (params.mode == 1 && channel == 1) sec *= 1.5;
        sec = clampv (sec, 0.001, (double) maxDelaySeconds * 1.5);
        return (float) (sec * fs);
    }

    /** Current delay time in ms (left), for the GUI. */
    float getCurrentTimeMs() const noexcept { return timeSm[0] / (float) fs * 1000.0f; }

    void process (float* const* ch, int numSamples, const float* wetRamp) noexcept
    {
        float dryG, wetG;
        equalPowerMix (params.mix, dryG, wetG);
        const float fb    = clampv (params.feedback, 0.0f, 0.95f);
        const float width = clampv (params.width, 0.0f, 1.0f);
        const float duck  = clampv (params.duck, 0.0f, 1.0f);
        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (32, numSamples - done);
            updateFilters();
            const float tL = computeDelaySamples (0), tR = computeDelaySamples (1);
            for (int i = done; i < done + n; ++i)
            {
                timeSm[0] = tL + timeCoef * (timeSm[0] - tL);
                timeSm[1] = tR + timeCoef * (timeSm[1] - tR);
                const float xL = ch[0][i];
                const float xR = channels > 1 ? ch[1][i] : xL;
                const float mono = 0.5f * (xL + xR);

                // read the taps (delay measured before this sample is written)
                float dL = line[0].readFrac (std::max (0.0f, timeSm[0] - 1.0f));
                float dR = line[1].readFrac (std::max (0.0f, timeSm[1] - 1.0f));

                // feedback conditioning: band-limit + gentle saturation
                const float fL = std::tanh (lp[0].process (hp[0].process (dL)) * 1.1f) * (1.0f / 1.1f);
                const float fR = std::tanh (lp[1].process (hp[1].process (dR)) * 1.1f) * (1.0f / 1.1f);

                switch (params.mode)
                {
                    case 0:  // ping-pong: mono input enters left, bounces L <-> R
                        line[0].push (undenormal (mono + fb * fR));
                        line[1].push (undenormal (fb * fL));
                        break;
                    case 1:  // stereo: independent lines, right is 1.5x (dotted feel)
                        line[0].push (undenormal (xL + fb * fL));
                        line[1].push (undenormal (xR + fb * fR));
                        break;
                    default: // mono
                        line[0].push (undenormal (mono + fb * fL));
                        line[1].push (undenormal (mono + fb * fL));
                        dR = dL;
                        break;
                }

                // first repeat is already tone-shaped too: wet = filtered taps
                float wL = lpOut[0].process (dL), wR = lpOut[1].process (dR);
                // stereo width on the wet signal only
                const float mid = 0.5f * (wL + wR), side = 0.5f * (wL - wR) * width;
                wL = mid + side; wR = mid - side;

                // ducking: wet dips while the voice is present
                const float env = duckEnv.process (mono);
                const float envDb = gainToDb (env, -100.0f);
                const float duckDb = -duck * 15.0f * clampv ((envDb + 42.0f) / 30.0f, 0.0f, 1.0f);
                const float dg = dbToGain (duckDb);

                const float w = wetRamp ? wetRamp[i] : 1.0f;
                const float pL = dryG * xL + wetG * wL * dg;
                const float pR = dryG * xR + wetG * wR * dg;
                ch[0][i] = xL + w * (pL - xL);
                if (channels > 1) ch[1][i] = xR + w * (pR - xR);
            }
            done += n;
        }
    }

private:
    void updateFilters() noexcept
    {
        const float t = clampv (params.tone, 0.0f, 1.0f);
        const float lpHz = 1500.0f * std::pow (2.0f, t * 3.4f);      // 1.5k .. 15.8k
        const float hpHz = 320.0f - 200.0f * t;                      // 320 .. 120 Hz
        if (std::abs (lpHz - lastLp) > 0.5f || std::abs (hpHz - lastHp) > 0.5f)
        {
            lastLp = lpHz; lastHp = hpHz;
            for (int c = 0; c < 2; ++c)
            {
                hp[c].setParams (fs, hpHz, 0.6f);
                lp[c].setParams (fs, lpHz, 0.6f);
                lpOut[c].setType (Svf::Type::lowPass);
                lpOut[c].setParams (fs, std::min ((float) (fs * 0.45), lpHz * 1.4f), 0.6f);
            }
        }
    }

    double fs = 44100.0, tempo = 120.0;
    bool tempoKnown = false;
    int channels = 2;
    DelayParams params;
    DelayLine line[2];
    Svf hp[2], lp[2], lpOut[2];
    EnvelopeFollower duckEnv;
    float timeSm[2] { 0, 0 }, timeCoef = 0.999f, lastLp = -1, lastHp = -1;
};
} // namespace uv::dsp
