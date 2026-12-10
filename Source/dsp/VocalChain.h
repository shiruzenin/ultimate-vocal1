// ============================================================================
//  VocalChain.h : the complete ULTIMATE VOCAL signal chain (JUCE-free).
//
//   IN GAIN -> PITCH -> EQ -> COMPRESSOR -> SATURATION -> DE-ESSER
//           -> STEREO DOUBLER -> DELAY -> REVERB -> OUT GAIN
//
//  Order chosen for melodic rap vocals: tune first (cleanest detection), then
//  shape + glue, add harmonics, THEN de-ess (catches the sibilance the bright
//  EQ and the exciter added), then widen and send into the space effects so
//  echoes and tails are already doubled and wide.
//  Every module has a click-free on/off crossfade. Total latency is constant
//  whatever is switched on, so REAPER's delay compensation never jumps.
// ============================================================================
#pragma once
#include "PitchCorrector.h"
#include "ParametricEQ.h"
#include "Compressor.h"
#include "DeEsser.h"
#include "Saturation.h"
#include "Doubler.h"
#include "Delay.h"
#include "Reverb.h"

namespace uv::dsp
{
struct ChainParams
{
    float inputGainDb = 0.0f, outputGainDb = 0.0f;
    bool pitchOn = true, eqOn = true, compOn = true, deessOn = true,
         satOn = true, dblOn = true, dlyOn = true, revOn = true;
    PitchParams   pitch;
    EqParams      eq;
    CompParams    comp;
    DeEssParams   deess;
    SatParams     sat;
    DoublerParams dbl;
    DelayParams   dly;
    ReverbParams  rev;
};

class VocalChain
{
public:
    enum Module { mPitch, mEq, mComp, mSat, mDeess, mDbl, mDly, mRev, numModules };

    void prepare (double sampleRate, int maximumBlockSize, int numChannels)
    {
        fs = sampleRate;
        channels = std::min (2, std::max (1, numChannels));
        maxBlock = std::max (32, maximumBlockSize);
        for (auto& r : ramps) r.assign ((size_t) maxBlock, 0.0f);
        for (auto& s : scratch) s.assign ((size_t) maxBlock, 0.0f);

        pitch.prepare (fs, 2);  eq.prepare (fs, 2);   comp.prepare (fs, 2);
        sat.prepare (fs, 2);    deess.prepare (fs, 2); dbl.prepare (fs, 2);
        dly.prepare (fs, 2);    rev.prepare (fs, 2);
        for (auto& s : switches) s.prepare (fs, 15.0f);
        inGain.reset (fs, 0.03, dbToGain (params.inputGainDb));
        outGain.reset (fs, 0.03, dbToGain (params.outputGainDb));
        applyParams (true);
    }

    void reset()
    {
        pitch.reset(); eq.reset(); comp.reset(); sat.reset();
        deess.reset(); dbl.reset(); dly.reset(); rev.reset();
    }

    int getLatencySamples() const noexcept { return pitch.getLatencySamples() + Saturation::getLatency(); }

    void setParams (const ChainParams& p) noexcept { params = p; applyParams (false); }
    void setTempo (double bpm) noexcept { dly.setTempo (bpm); }

    /** process numChannels (1 or 2) channels in place, any block size */
    void process (float* const* io, int numChannels, int numSamples) noexcept
    {
        int done = 0;
        while (done < numSamples)
        {
            const int n = std::min (maxBlock, numSamples - done);
            float* ch[2] = { io[0] + done, (numChannels > 1 ? io[1] : io[0]) + done };
            if (numChannels < 2)
            {   // mono host bus: run the chain on a temporary stereo pair
                std::copy (ch[0], ch[0] + n, scratch[2].data());
                ch[1] = scratch[2].data();
            }
            processBlock (ch, n);
            if (numChannels < 2)
                for (int i = 0; i < n; ++i) ch[0][i] = 0.5f * (ch[0][i] + ch[1][i]);
            done += n;
        }
    }

    // ---- meters (written by the audio thread, read by the GUI through atomics)
    float inPeak = 0.0f, outPeakL = 0.0f, outPeakR = 0.0f;
    float getCompGrDb()  const noexcept { return switches[mComp].isSilent() ? 0.0f : comp.getGainReductionDb(); }
    float getDeessGrDb() const noexcept { return switches[mDeess].isSilent() ? 0.0f : deess.getGainReductionDb(); }
    const PitchCorrector& getPitch() const noexcept { return pitch; }
    float getDelayTimeMs() const noexcept { return dly.getCurrentTimeMs(); }

private:
    void applyParams (bool snap) noexcept
    {
        const bool on[numModules] = { params.pitchOn, params.eqOn, params.compOn, params.satOn,
                                      params.deessOn, params.dblOn, params.dlyOn, params.revOn };
        for (int m = 0; m < numModules; ++m)
        {
            if (snap) switches[(size_t) m].snap (on[m]);
            else      switches[(size_t) m].setEnabled (on[m]);
        }
        pitch.setParams (params.pitch); eq.setParams (params.eq);   comp.setParams (params.comp);
        sat.setParams (params.sat);     deess.setParams (params.deess); dbl.setParams (params.dbl);
        dly.setParams (params.dly);     rev.setParams (params.rev);
        inGain.setTarget (dbToGain (params.inputGainDb));
        outGain.setTarget (dbToGain (params.outputGainDb));
    }

    const float* fillRamp (int m, int n) noexcept
    {
        auto& sw = switches[(size_t) m];
        float* r = ramps[(size_t) m].data();
        for (int i = 0; i < n; ++i) r[i] = sw.next();
        return r;
    }

    /** generic crossfade wrapper for modules without an internal dry/wet */
    template <typename Proc>
    void runWithFade (int m, float* const* ch, int n, Proc&& proc) noexcept
    {
        auto& sw = switches[(size_t) m];
        if (sw.isSilent()) return;
        if (sw.justStarted()) resetModule (m);
        const bool full = sw.isFullyOn();
        const float* r = fillRamp (m, n);
        if (full && r[n - 1] >= 1.0f) { proc (ch, n); return; }
        std::copy (ch[0], ch[0] + n, scratch[0].data());
        std::copy (ch[1], ch[1] + n, scratch[1].data());
        proc (ch, n);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                ch[c][i] = scratch[(size_t) c][(size_t) i] + r[i] * (ch[c][i] - scratch[(size_t) c][(size_t) i]);
    }

    void resetModule (int m) noexcept
    {
        switch (m)
        {
            case mEq: eq.reset(); break;      case mComp: comp.reset(); break;
            case mDeess: deess.reset(); break; case mDbl: dbl.reset(); break;
            case mDly: dly.reset(); break;    case mRev: rev.reset(); break;
            default: break;
        }
    }

    void processBlock (float* const* ch, int n) noexcept
    {
        // input gain + input meter
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float g = inGain.next();
            ch[0][i] *= g; ch[1][i] *= g;
            pk = std::max (pk, std::max (std::abs (ch[0][i]), std::abs (ch[1][i])));
        }
        inPeak = pk;

        // PITCH: always runs (constant latency, live pitch meter)
        pitch.process (ch, n, fillRamp (mPitch, n));

        runWithFade (mEq,   ch, n, [this] (float* const* c, int k) { eq.process (c, k); });
        runWithFade (mComp, ch, n, [this] (float* const* c, int k) { comp.process (c, k); });

        // SATURATION: always runs (dry path carries the oversampling latency)
        sat.process (ch, n, fillRamp (mSat, n));

        runWithFade (mDeess, ch, n, [this] (float* const* c, int k) { deess.process (c, k); });

        auto wetModule = [&] (int m, auto& module)
        {
            auto& sw = switches[(size_t) m];
            if (sw.isSilent()) return;
            if (sw.justStarted()) module.reset();
            module.process (ch, n, fillRamp (m, n));
        };
        wetModule (mDbl, dbl);
        wetModule (mDly, dly);
        wetModule (mRev, rev);

        // output gain, safety and meters
        float pl = 0.0f, pr = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float g = outGain.next();
            float l = ch[0][i] * g, r = ch[1][i] * g;
            if (! std::isfinite (l)) l = 0.0f;
            if (! std::isfinite (r)) r = 0.0f;
            ch[0][i] = l; ch[1][i] = r;
            pl = std::max (pl, std::abs (l)); pr = std::max (pr, std::abs (r));
        }
        outPeakL = pl; outPeakR = pr;
    }

    double fs = 44100.0;
    int channels = 2, maxBlock = 512;
    ChainParams params;
    PitchCorrector pitch;
    ParametricEQ   eq;
    Compressor     comp;
    Saturation     sat;
    DeEsser        deess;
    Doubler        dbl;
    Delay          dly;
    Reverb         rev;
    std::array<ModuleSwitch, numModules> switches;
    std::array<std::vector<float>, numModules> ramps;
    std::array<std::vector<float>, 3> scratch;
    LinearSmoother inGain, outGain;
};
} // namespace uv::dsp
