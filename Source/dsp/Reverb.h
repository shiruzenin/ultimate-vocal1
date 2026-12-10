// ============================================================================
//  Reverb.h : 8-line feedback-delay-network reverb with three algorithms.
//    ROOM  : short dense lines, natural booth / small-room ambience
//    HALL  : long modulated lines, wide airy tail (default for melodic vocals)
//    PLATE : heavy input diffusion, bright and smooth - the classic vocal plate
//  Hadamard feedback matrix (lossless) * per-line decay gains -> exact T60,
//  one-pole damping in every loop (Tone), slow chorus-like modulation of the
//  delay taps to avoid metallic ringing, pre-delay and a low cut on the send
//  so the tail stays airy instead of muddy.
// ============================================================================
#pragma once
#include "Svf.h"
#include <array>

namespace uv::dsp
{
struct ReverbParams
{
    int   type       = 1;      // 0 room, 1 hall, 2 plate
    float decayS     = 2.8f;   // RT60 seconds
    float predelayMs = 30.0f;
    float tone       = 0.65f;  // 0 dark .. 1 bright
    float mix        = 0.22f;
};

class Reverb
{
public:
    static constexpr int N = 8;

    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = std::min (2, std::max (1, numChannels));
        for (auto& l : lines) l.prepare ((int) (0.090 * fs) + 64);
        for (int c = 0; c < 2; ++c)
        {
            pre[c].prepare ((int) (0.26 * fs) + 8);
            for (auto& d : diff[c]) d.prepare ((int) (0.012 * fs) + 8);
            sendHp[c].setType (Svf::Type::highPass);
            sendHp[c].setParams (fs, 180.0f, 0.7071f);
        }
        predelaySm = params.predelayMs * 0.001f * (float) fs;
        decaySm = params.decayS;
        toneSm = params.tone;
        fadeLen = std::max (1, (int) (0.025 * fs));
        activeType = params.type;
        configure (activeType);
        typeGain = 1.0f;
        reset();
    }

    void reset()
    {
        for (auto& l : lines) l.clear();
        for (int c = 0; c < 2; ++c)
        {
            pre[c].clear(); sendHp[c].reset();
            for (auto& d : diff[c]) d.clear();
        }
        damp.fill (0.0f);
    }

    void setParams (const ReverbParams& p) noexcept { params = p; }

    void process (float* const* ch, int numSamples, const float* wetRamp) noexcept
    {
        float dryG, wetG;
        equalPowerMix (params.mix, dryG, wetG);
        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (32, numSamples - done);
            updateBlockParams();
            for (int i = done; i < done + n; ++i)
            {
                // ---- algorithm switch: fade the tail out, swap, fade back in
                if (params.type != activeType)
                {
                    typeGain -= 1.0f / (float) fadeLen;
                    if (typeGain <= 0.0f)
                    {
                        typeGain = 0.0f; activeType = params.type;
                        configure (activeType);
                        for (auto& l : lines) l.clear();
                        for (int c = 0; c < 2; ++c) for (auto& d : diff[c]) d.clear();
                        damp.fill (0.0f);
                    }
                }
                else if (typeGain < 1.0f) typeGain = std::min (1.0f, typeGain + 1.0f / (float) fadeLen);

                const float xL = ch[0][i];
                const float xR = channels > 1 ? ch[1][i] : xL;

                // ---- pre-delay (smoothed) + send low cut + input diffusion
                predelaySm += 0.0015f * (params.predelayMs * 0.001f * (float) fs - predelaySm);
                float in[2] = { xL, xR };
                for (int c = 0; c < 2; ++c)
                {
                    pre[c].push (in[c]);
                    float v = sendHp[c].process (pre[c].readFrac (std::max (0.0f, predelaySm)));
                    for (int k = 0; k < numDiff; ++k) v = diff[c][(size_t) k].process (v);
                    in[c] = v;
                }

                // ---- FDN
                std::array<float, N> o;
                for (int k = 0; k < N; ++k)
                {
                    lfoPhase[(size_t) k] += lfoInc[(size_t) k];
                    if (lfoPhase[(size_t) k] > 1.0f) lfoPhase[(size_t) k] -= 1.0f;
                    const float m = modDepth * fastSin (lfoPhase[(size_t) k]);
                    float y = lines[(size_t) k].readFrac (lineLen[(size_t) k] - 1.0f + m);
                    damp[(size_t) k] = undenormal (damp[(size_t) k] + dampA * (y - damp[(size_t) k]));
                    o[(size_t) k] = damp[(size_t) k] * lineGain[(size_t) k];
                }
                float outL = 0.0f, outR = 0.0f;
                for (int k = 0; k < N; ++k)
                {
                    outL += o[(size_t) k] * outSignL[k];
                    outR += o[(size_t) k] * outSignR[k];
                }
                hadamard (o);
                for (int k = 0; k < N; ++k)
                    lines[(size_t) k].push (o[(size_t) k] + in[k & 1] * inSign[k] * inScale);

                const float w  = wetRamp ? wetRamp[i] : 1.0f;
                const float tg = typeGain * outScale;
                const float pL = dryG * xL + wetG * outL * tg;
                const float pR = dryG * xR + wetG * outR * tg;
                ch[0][i] = xL + w * (pL - xL);
                if (channels > 1) ch[1][i] = xR + w * (pR - xR);
            }
            done += n;
        }
    }

private:
    // ---------------------------------------------------------------- helpers
    struct Allpass
    {
        void prepare (int maxLen) { buf.assign ((size_t) std::max (4, maxLen), 0.0f); pos = 0; }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
        void setup (int len, float gain) { length = std::max (1, std::min (len, (int) buf.size())); g = gain; pos = 0; }
        float process (float x) noexcept
        {
            const float d = buf[(size_t) pos];
            const float v = x + g * d;
            buf[(size_t) pos] = undenormal (v);
            if (++pos >= length) pos = 0;
            return d - g * v;
        }
        std::vector<float> buf; int length = 1, pos = 0; float g = 0.6f;
    };

    static float fastSin (float phase01) noexcept
    {   // parabolic sine approximation, plenty for a slow modulation LFO
        const float x = phase01 * 2.0f - 1.0f;                 // -1..1 -> -pi..pi
        return -4.0f * x * (1.0f - std::abs (x));
    }

    static void hadamard (std::array<float, N>& x) noexcept
    {
        for (int h = 1; h < N; h <<= 1)
            for (int i = 0; i < N; i += h << 1)
                for (int j = i; j < i + h; ++j)
                {
                    const float a = x[(size_t) j], b = x[(size_t) (j + h)];
                    x[(size_t) j] = a + b; x[(size_t) (j + h)] = a - b;
                }
        for (auto& v : x) v *= 0.35355339f;
    }

    void configure (int type)
    {
        static const float roomMs[N]  = { 11.3f, 13.7f, 16.1f, 18.9f, 22.3f, 25.1f, 29.3f, 33.7f };
        static const float hallMs[N]  = { 29.7f, 37.1f, 41.9f, 47.3f, 53.9f, 61.1f, 68.3f, 77.9f };
        static const float plateMs[N] = { 13.3f, 17.9f, 21.1f, 24.7f, 28.3f, 31.9f, 36.1f, 41.3f };
        static const float roomDiff[]  = { 1.7f, 2.9f, 4.3f, 6.1f };
        static const float hallDiff[]  = { 3.1f, 4.7f, 7.9f, 11.3f };
        static const float plateDiff[] = { 0.9f, 1.5f, 2.3f, 3.7f, 5.3f, 7.1f };

        const float* ms = type == 0 ? roomMs : (type == 2 ? plateMs : hallMs);
        for (int k = 0; k < N; ++k) lineLen[(size_t) k] = std::round (ms[k] * 0.001f * (float) fs);

        const float* dms = type == 0 ? roomDiff : (type == 2 ? plateDiff : hallDiff);
        numDiff = type == 2 ? 6 : 4;
        const float dg = type == 2 ? 0.72f : (type == 0 ? 0.60f : 0.66f);
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < numDiff; ++k)
            {
                // slightly different lengths per side = natural stereo decorrelation
                const float len = dms[k] * (c == 0 ? 1.0f : 1.093f) * 0.001f * (float) fs;
                diff[c][(size_t) k].setup ((int) std::round (len), dg);
            }

        const float depthMs = type == 1 ? 0.55f : (type == 2 ? 0.30f : 0.22f);
        modDepth = depthMs * 0.001f * (float) fs;
        for (int k = 0; k < N; ++k)
        {
            const float rate = 0.13f + 0.071f * (float) k * (type == 1 ? 1.0f : 1.4f);
            lfoInc[(size_t) k] = rate / (float) fs;
            lfoPhase[(size_t) k] = 0.125f * (float) k;
        }
        brightBoost = type == 2 ? 1.6f : (type == 0 ? 0.85f : 1.0f);
        // keep the perceived wet level similar across algorithms
        outScale = type == 0 ? 0.55f : (type == 2 ? 0.42f : 0.45f);
        updateBlockParams (true);
    }

    void updateBlockParams (bool force = false) noexcept
    {
        decaySm = force ? params.decayS : params.decayS + 0.9f * (decaySm - params.decayS);
        toneSm  = force ? params.tone   : params.tone   + 0.9f * (toneSm - params.tone);
        const float t60 = clampv (decaySm, 0.1f, 30.0f);
        for (int k = 0; k < N; ++k)
            lineGain[(size_t) k] = std::pow (10.0f, -3.0f * (lineLen[(size_t) k] / (float) fs) / t60);
        const float fc = std::min ((float) (fs * 0.45), 1500.0f * std::pow (2.0f, clampv (toneSm, 0.0f, 1.0f) * 3.6f) * brightBoost);
        dampA = 1.0f - std::exp (-(float) kTwoPi * fc / (float) fs);
    }

    static constexpr float outSignL[N] = { 1, -1, 1, -1, 1, -1, 1, -1 };
    static constexpr float outSignR[N] = { 1, 1, -1, -1, 1, 1, -1, -1 };
    static constexpr float inSign[N]   = { 1, 1, -1, 1, 1, -1, -1, 1 };
    static constexpr float inScale = 0.5f;

    double fs = 44100.0;
    int channels = 2;
    ReverbParams params;
    int activeType = 1, numDiff = 4, fadeLen = 1000;
    float typeGain = 1.0f, predelaySm = 0.0f, decaySm = 2.0f, toneSm = 0.6f;
    float modDepth = 10.0f, dampA = 0.5f, brightBoost = 1.0f, outScale = 0.45f;
    std::array<DelayLine, N> lines;
    std::array<float, N> lineLen {}, lineGain {}, lfoInc {}, lfoPhase {}, damp {};
    DelayLine pre[2];
    std::array<Allpass, 6> diff[2];
    Svf sendHp[2];
};
} // namespace uv::dsp
