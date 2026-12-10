// ============================================================================
//  PitchCorrector.h : real-time automatic pitch correction ("auto-tune").
//
//  1. DETECTION  : YIN on a low-passed, decimated mono copy of the voice
//                  (every ~4 ms). Robust to octave errors, voicing gate.
//  2. TARGET     : nearest note of the selected key/scale (or of the notes held
//                  on the MIDI input), with note hysteresis.
//                    - RETUNE SPEED : time constant of the correction (0 = hard)
//                    - HUMANIZE     : relaxes the correction on long sustains
//                    - CHARACTER    : 0 = natural (keeps part of the vibrato and
//                                     glides between notes)
//                                     100 = robotic (flat notes, instant
//                                     stair-step jumps = the melodic-trap sound)
//                    - AMOUNT, TRANSPOSE (hyperpop pitch-ups), FORMANT
//  3. RESYNTHESIS: TD-PSOLA. Pitch-synchronous grains are re-spaced at the
//                  target period. Because grains keep their own waveform the
//                  formants are preserved (no chipmunk) and FORMANT can move
//                  them independently. Unvoiced parts (s, t, breaths) are passed
//                  through untouched for natural consonants.
//
//  STUDIO mode (default): constant latency reported to the host, compensated
//      by REAPER on playback:  L = Pmax * (1 / minFormantRatio + 1) ~ 29 ms.
//  LIVE mode (for recording with monitoring): a pitch-synchronous variable
//      delay line (read pointer runs at the correction ratio and jumps by
//      exactly one pitch period, crossfaded, when it drifts) -> ~2.5 ms.
//      Same detection / key / retune / character logic; formants follow the
//      pitch (fine for corrections, "chipmunk" on big transpositions).
// ============================================================================
#pragma once
#include "Svf.h"
#include <array>
#include <cstring>

namespace uv::dsp
{
struct Scales
{
    static constexpr int count = 10;
    static const char* name (int i)
    {
        static const char* n[count] = { "Chromatic", "Major", "Minor", "Harmonic Minor", "Pentatonic Maj",
                                        "Pentatonic Min", "Dorian", "Phrygian", "Mixolydian", "Blues" };
        return n[clampv (i, 0, count - 1)];
    }
    /** bit k set = degree k semitones above the key is allowed */
    static uint16_t mask (int i)
    {
        auto m = [] (std::initializer_list<int> d) { uint16_t r = 0; for (int x : d) r |= (uint16_t) (1u << x); return r; };
        switch (clampv (i, 0, count - 1))
        {
            case 0: return 0x0FFF;
            case 1: return m ({ 0, 2, 4, 5, 7, 9, 11 });
            case 2: return m ({ 0, 2, 3, 5, 7, 8, 10 });
            case 3: return m ({ 0, 2, 3, 5, 7, 8, 11 });
            case 4: return m ({ 0, 2, 4, 7, 9 });
            case 5: return m ({ 0, 3, 5, 7, 10 });
            case 6: return m ({ 0, 2, 3, 5, 7, 9, 10 });
            case 7: return m ({ 0, 1, 3, 5, 7, 8, 10 });
            case 8: return m ({ 0, 2, 4, 5, 7, 9, 10 });
            default: return m ({ 0, 3, 5, 6, 7, 10 });
        }
    }
    /** absolute pitch-class mask (bit 0 = C) for a key + scale */
    static uint16_t pitchClassMask (int key, int scale)
    {
        const uint16_t rel = mask (scale);
        uint16_t abs = 0;
        for (int k = 0; k < 12; ++k)
            if (rel & (1u << k)) abs |= (uint16_t) (1u << ((k + key) % 12));
        return abs;
    }
};

struct PitchParams
{
    int   key        = 1;       // 0 = C ... 11 = B
    int   scale      = 2;       // Scales index
    float speedMs    = 6.0f;    // retune speed 0..400 ms
    float amount     = 1.0f;    // 0..1
    float humanize   = 0.15f;   // 0..1
    float character  = 0.75f;   // 0..1
    float formant    = 0.0f;    // semitones -3..+6
    float transpose  = 0.0f;    // semitones -12..+12
    bool  midiTarget = false;
    uint16_t midiMask = 0;      // pitch classes held on the MIDI input
    bool  liveMode   = false;   // low-latency engine for tracking
};

class PitchCorrector
{
public:
    static constexpr float minF0 = 75.0f, maxF0 = 1100.0f;
    static constexpr float minFormantSemis = -3.0f, maxFormantSemis = 6.0f;

    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate;
        channels = std::min (2, std::max (1, numChannels));
        D = fs <= 50000.0 ? 2 : (fs <= 100000.0 ? 4 : 8);
        fsd = fs / D;
        tauMax = (int) std::ceil (fsd / minF0) + 2;
        tauMin = std::max (2, (int) std::floor (fsd / maxF0));
        W = tauMax;
        hopD = std::max (16, (int) std::round (0.004 * fsd));
        decSize = 1; while (decSize < 4 * (W + tauMax)) decSize <<= 1;
        decBuf.assign ((size_t) decSize, 0.0f);
        win.assign ((size_t) (W + tauMax + 2), 0.0f);
        diff.assign ((size_t) (tauMax + 2), 0.0f);
        cmnd.assign ((size_t) (tauMax + 2), 0.0f);
        scores.assign ((size_t) (2 * (int) (fs / minF0 / 6.0) + 16), 0.0f);

        // group delay of the 2 x 2nd-order 1.6 kHz low-pass at voice frequencies
        detectorDelay = (int64_t) std::lround (2.0 * 1.41421356 / (kTwoPi * 1600.0) * fs);
        pMax = (float) (fs / minF0);
        const float fMin = std::pow (2.0f, minFormantSemis / 12.0f);
        lhMax = pMax / fMin;
        latency = (int) std::ceil (pMax * (1.0f / fMin + 1.0f)) + 16;
        pUnvoiced = (float) std::round (fs / 220.0);
        liveLatency = std::max (24, (int) std::round (0.0025 * fs));
        liveXfade   = std::max (16, (int) std::round (0.0012 * fs));
        modeFadeStep = 1.0f / (float) std::max (1, (int) std::round (0.02 * fs));

        ringSize = 1; while (ringSize < 2 * (latency + (int) (3.0f * lhMax) + 64)) ringSize <<= 1;
        ringMask = ringSize - 1;
        for (int c = 0; c < 2; ++c)
        {
            inRing[c].assign ((size_t) ringSize, 0.0f);
            outRing[c].assign ((size_t) ringSize, 0.0f);
            detLp[c].setType (Svf::Type::lowPass);
            detLp[c].setParams (fs, 1600.0f, 0.7071f);
        }
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            std::fill (inRing[c].begin(), inRing[c].end(), 0.0f);
            std::fill (outRing[c].begin(), outRing[c].end(), 0.0f);
            detLp[c].reset();
        }
        std::fill (decBuf.begin(), decBuf.end(), 0.0f);
        nIn = 0; decCount = 0; hopCount = 0; decWrite = 0; decTotal = 0;
        hopHead = 0; hopCountTotal = 0;
        markHead = markTail = markSearch = 0;
        nextAnaMark = 0.0; nextSynMark = 0.0; lastMarkPos = -1.0; lastMarkVoiced = false;
        curNote = -1; corrSm = 0.0f; heldMs = 0.0f; unvoicedMs = 1000.0f;
        dispDetected = -1.0f; dispTarget = -1; dispCents = 0.0f;
        liveD = (double) liveLatency; liveOldD = liveD; liveR = 1.0f; liveFade = 0;
        modeMix = params.liveMode ? 1.0f : 0.0f;
    }

    void setParams (const PitchParams& p) noexcept { params = p; }
    /** latency of the engine selected by params.liveMode */
    int  getLatencySamples() const noexcept { return params.liveMode ? liveLatency : latency; }
    int  getStudioLatency() const noexcept { return latency; }
    int  getLiveLatency() const noexcept { return liveLatency; }

    // --- values for the GUI pitch meter (read from the audio thread result)
    float getDetectedMidi() const noexcept { return dispDetected; }   // < 0 = unvoiced
    int   getTargetNote()  const noexcept { return dispTarget; }
    float getCorrectionCents() const noexcept { return dispCents; }

    /** In-place processing. wetRamp (0..1 per sample) crossfades between the
        latency-aligned dry signal and the corrected signal (module on/off). */
    void process (float* const* ch, int numSamples, const float* wetRamp) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float xL = ch[0][i];
            const float xR = channels > 1 ? ch[1][i] : xL;
            const int wpos = (int) (nIn & ringMask);
            inRing[0][(size_t) wpos] = xL;
            inRing[1][(size_t) wpos] = xR;

            // ---- detection path: low-pass, decimate, hop-wise YIN
            const float lp = detLp[1].process (detLp[0].process (0.5f * (xL + xR)));
            if (++decCount >= D)
            {
                decCount = 0;
                decBuf[(size_t) decWrite] = lp;
                decWrite = (decWrite + 1) & (decSize - 1);
                ++decTotal;
                if (++hopCount >= hopD) { hopCount = 0; analyseHop(); }
            }
            ++nIn;

            generateAnalysisMarks();

            // ---- STUDIO engine (PSOLA, formant preserving)
            const int64_t t = nIn - 1 - latency;
            float yL = 0.0f, yR = 0.0f, dL = 0.0f, dR = 0.0f;
            if (t >= 0)
            {
                while (nextSynMark - (double) lhMax <= (double) t)
                    placeGrain (t);
                const size_t tp = (size_t) (t & ringMask);
                yL = outRing[0][tp]; outRing[0][tp] = 0.0f;
                yR = outRing[1][tp]; outRing[1][tp] = 0.0f;
                dL = inRing[0][tp];  dR = inRing[1][tp];
            }
            const float w = wetRamp ? wetRamp[i] : 1.0f;
            float oL = dL + w * (yL - dL);
            float oR = dR + w * (yR - dR);

            // ---- LIVE engine (variable delay, ~2.5 ms) + Studio/Live crossfade
            const float target = params.liveMode ? 1.0f : 0.0f;
            if (std::abs (modeMix - target) > 0.0f)
                modeMix = target > modeMix ? std::min (target, modeMix + modeFadeStep) : std::max (target, modeMix - modeFadeStep);
            if (modeMix > 0.0f)
            {
                float lL, lR;
                processLive (lL, lR);
                const size_t dp = (size_t) ((nIn - 1 - liveLatency) & ringMask);
                const float ldL = inRing[0][dp], ldR = inRing[1][dp];
                lL = ldL + w * (lL - ldL);
                lR = ldR + w * (lR - ldR);
                oL += modeMix * (lL - oL);
                oR += modeMix * (lR - oR);
            }
            ch[0][i] = oL;
            if (channels > 1) ch[1][i] = oR;
        }
    }

private:
    // ======================================================== LIVE engine
    void processLive (float& outL, float& outR) noexcept
    {
        const HopInfo* h = hopHead > 0 ? &hops[(size_t) ((hopHead - 1) & (hopRing - 1))] : nullptr;
        const bool voiced = h != nullptr && h->voiced;
        const float rTarget = voiced ? h->ratio : 1.0f;
        liveR += 0.02f * (rTarget - liveR);                 // ~1 ms glide, no zipper
        const double step = 1.0 - (double) liveR;           // r > 1 -> delay shrinks
        liveD += step;

        if (liveFade <= 0)
        {
            if (voiced)
            {
                const double P = (double) h->period;
                const double low = 3.0 + (double) liveXfade * std::max (0.0, (double) liveR - 1.0);
                const double high = low + P + 2.0 + (double) liveXfade * std::max (0.0, 1.0 - (double) liveR);
                if (liveD < low)
                {
                    liveOldD = liveD; liveFade = liveXfade;
                    liveD += P * std::ceil ((low - liveD) / P);
                }
                else if (liveD > high)
                {
                    liveOldD = liveD; liveFade = liveXfade;
                    liveD -= P * std::floor ((liveD - low) / P);
                }
            }
            else if (std::abs (liveD - (double) liveLatency) > 8.0)
            {   // breath / consonant / silence: re-centre on the reported latency
                liveOldD = liveD; liveFade = liveXfade;
                liveD = (double) liveLatency;
            }
        }
        const double maxD = (double) (ringSize - 8);
        liveD = clampv (liveD, 2.0, maxD);
        const double now = (double) (nIn - 1);
        outL = readIn (0, now - liveD);
        outR = channels > 1 ? readIn (1, now - liveD) : outL;
        if (liveFade > 0)
        {
            liveOldD = clampv (liveOldD + step, 2.0, maxD);
            const float a = (float) liveFade / (float) liveXfade;      // 1 -> 0
            const float wNew = 0.5f - 0.5f * std::cos ((1.0f - a) * (float) kPi);
            const float oL = readIn (0, now - liveOldD);
            const float oR = channels > 1 ? readIn (1, now - liveOldD) : oL;
            outL = oL + wNew * (outL - oL);
            outR = oR + wNew * (outR - oR);
            --liveFade;
        }
    }

    // ======================================================== pitch analysis
    struct HopInfo { int64_t centre = 0; float period = 0.0f; float ratio = 1.0f; float outPeriod = 0.0f; bool voiced = false; };
    static constexpr int hopRing = 256;

    void analyseHop() noexcept
    {
        const int len = W + tauMax;
        if (decTotal < len) return;
        // copy the most recent window, NEWEST FIRST: YIN then compares the latest
        // W samples with their past -> the estimate is as recent as possible
        int rp = (decWrite - 1) & (decSize - 1);
        double energy = 0.0;
        for (int k = 0; k < len; ++k)
        {
            const float v = decBuf[(size_t) rp];
            win[(size_t) k] = v; energy += (double) v * v;
            rp = (rp - 1) & (decSize - 1);
        }
        const float rms = (float) std::sqrt (energy / len);

        bool voiced = false;
        float tauRef = 0.0f;
        if (rms > 0.0012f)   // about -58 dBFS gate
        {
            // YIN difference function
            const float* x = win.data();
            for (int tau = 1; tau <= tauMax; ++tau)
            {
                float s = 0.0f;
                const float* y = x + tau;
                for (int j = 0; j < W; ++j) { const float d = x[j] - y[j]; s += d * d; }
                diff[(size_t) tau] = s;
            }
            // cumulative mean normalised difference
            cmnd[0] = 1.0f;
            double running = 0.0;
            for (int tau = 1; tau <= tauMax; ++tau)
            {
                running += diff[(size_t) tau];
                cmnd[(size_t) tau] = running > 0.0 ? (float) (diff[(size_t) tau] * tau / running) : 1.0f;
            }
            int best = -1;
            for (int tau = tauMin; tau < tauMax; ++tau)
                if (cmnd[(size_t) tau] < 0.15f)
                {
                    while (tau + 1 < tauMax && cmnd[(size_t) (tau + 1)] < cmnd[(size_t) tau]) ++tau;
                    best = tau; break;
                }
            if (best < 0)
            {
                float mn = 1e9f;
                for (int tau = tauMin; tau < tauMax; ++tau)
                    if (cmnd[(size_t) tau] < mn) { mn = cmnd[(size_t) tau]; best = tau; }
                if (mn > 0.3f) best = -1;
            }
            if (best > tauMin && best < tauMax - 1)
            {
                const float a = cmnd[(size_t) (best - 1)], b = cmnd[(size_t) best], c = cmnd[(size_t) (best + 1)];
                const float den = a - 2.0f * b + c;
                const float off = std::abs (den) > 1e-9f ? clampv (0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f;
                tauRef = (float) best + off;
                voiced = true;
            }
        }

        HopInfo h;
        // YIN compares x[j] with x[j+tau], j < W (newest first): the estimate
        // describes the latest W + tau samples; time-stamp the hop at their
        // centre so the correction lands exactly on the grains it was measured on.
        const float span = (float) W + (voiced ? tauRef : (float) tauMax);
        h.centre = nIn - (int64_t) std::lround (0.5f * span * (float) D) - detectorDelay;
        h.voiced = voiced;
        const float hopMs = (float) (hopD * D * 1000.0 / fs);
        if (voiced)
        {
            const float f0 = (float) (fsd / tauRef);
            h.period = (float) (fs / f0);
            h.ratio  = computeRatio (f0, hopMs);
            h.outPeriod = clampv ((float) (fs / (f0 * h.ratio)), 8.0f, 4.0f * pMax);
        }
        else
        {
            h.period = pUnvoiced;
            h.ratio  = 1.0f;
            h.outPeriod = pUnvoiced;
            unvoicedMs += hopMs;
            dispDetected = -1.0f;
        }
        hops[(size_t) (hopHead & (hopRing - 1))] = h;
        ++hopHead; ++hopCountTotal;
    }

    float computeRatio (float f0, float hopMs) noexcept
    {
        const float midi = 69.0f + 12.0f * std::log2 (f0 / 440.0f);
        uint16_t allowed = Scales::pitchClassMask (clampv (params.key, 0, 11), params.scale);
        if (params.midiTarget && params.midiMask != 0) allowed = params.midiMask;
        if (allowed == 0) allowed = 0x0FFF;

        const float character = clampv (params.character, 0.0f, 1.0f);
        const float amount    = clampv (params.amount, 0.0f, 1.0f);

        int cand = nearestAllowed (midi, allowed);
        const bool onset = unvoicedMs > 90.0f || curNote < 0;
        if (! onset && cand != curNote && (allowed & (1u << (((curNote % 12) + 12) % 12))))
        {
            const float margin = 0.06f + 0.30f * character;  // note "stickiness"
            if (std::abs (midi - (float) curNote) < std::abs (midi - (float) cand) + margin)
                cand = curNote;
        }

        // CHARACTER < 100 % keeps part of the natural vibrato: only the DYNAMIC
        // deviation around the note's average pitch is kept, never a static
        // offset, so the note centre always lands exactly on the target.
        const bool changed = ! onset && cand != curNote;
        if (onset || changed) avgMidi = midi;
        else avgMidi += (1.0f - std::exp (-hopMs / 250.0f)) * (midi - avgMidi);
        const float keep = (1.0f - character) * 0.35f;
        const float raw  = ((float) cand - midi + keep * (midi - avgMidi)) * amount;

        if (onset)
        {
            // new phrase: character decides if the first note snaps or scoops in
            corrSm = raw * (0.35f + 0.65f * character);
            heldMs = 0.0f;
        }
        else if (changed)
        {
            // note change: CHARACTER = instantaneous part of the jump
            corrSm += (float) (cand - curNote) * amount * character;
            heldMs = 0.0f;
        }
        curNote = cand;
        unvoicedMs = 0.0f;

        const float sustain = clampv ((heldMs - 120.0f) / 250.0f, 0.0f, 1.0f);
        const float tau = std::max (0.0f, params.speedMs) + clampv (params.humanize, 0.0f, 1.0f) * sustain * 160.0f;
        const float a = tau <= 0.01f ? 0.0f : std::exp (-hopMs / tau);
        corrSm = raw + a * (corrSm - raw);
        heldMs += hopMs;

        dispDetected = midi;
        dispTarget   = cand;
        dispCents    = corrSm * 100.0f;

        const float semis = corrSm + clampv (params.transpose, -24.0f, 24.0f);
        return clampv (std::pow (2.0f, semis / 12.0f), 0.25f, 4.0f);
    }

    static int nearestAllowed (float midi, uint16_t allowed) noexcept
    {
        const int base = (int) std::floor (midi);
        int best = base; float bestD = 1e9f;
        for (int n = base - 12; n <= base + 13; ++n)
        {
            const int pc = ((n % 12) + 12) % 12;
            if (! (allowed & (1u << pc))) continue;
            const float d = std::abs (midi - (float) n);
            if (d < bestD) { bestD = d; best = n; }
        }
        return best;
    }

    const HopInfo* hopAt (double time) const noexcept
    {
        if (hopHead == 0) return nullptr;
        const int64_t avail = std::min<int64_t> (hopHead, hopRing);
        const HopInfo* best = &hops[(size_t) ((hopHead - 1) & (hopRing - 1))];
        double bestD = std::abs ((double) best->centre - time);
        for (int64_t k = 2; k <= avail; ++k)
        {
            const HopInfo* h = &hops[(size_t) ((hopHead - k) & (hopRing - 1))];
            const double d = std::abs ((double) h->centre - time);
            if (d < bestD) { bestD = d; best = h; }
            else if ((double) h->centre < time) break;
        }
        return best;
    }

    // ======================================================== PSOLA marks
    static constexpr int markCap = 2048;
    struct Mark { double pos; float period; bool voiced; };

    void generateAnalysisMarks() noexcept
    {
        for (;;)
        {
            const HopInfo* h = hopAt (nextAnaMark);
            const bool  v = h != nullptr && h->voiced;
            const float P = v ? h->period : pUnvoiced;
            const int search = (v && lastMarkVoiced) ? std::max (1, (int) (P / 6.0f)) : 0;
            if (nextAnaMark + P + (double) search + 3.0 > (double) (nIn - 1)) break;

            double pos = nextAnaMark;
            if (search > 0) pos = refineMark (lastMarkPos, nextAnaMark, P, search);
            const float spacing = (search > 0) ? (float) (pos - lastMarkPos) : P;

            if (markHead - markTail >= markCap) ++markTail;   // should never happen
            marks[(size_t) (markHead & (markCap - 1))] = { pos, clampv (spacing, P * 0.8f, P * 1.25f), v };
            ++markHead;
            lastMarkPos = pos; lastMarkVoiced = v;
            nextAnaMark = pos + (double) P;
        }
        // forget marks that can no longer be selected
        const double oldest = nextSynMark - 4.0 * pMax;
        while (markTail < markHead && marks[(size_t) (markTail & (markCap - 1))].pos < oldest) ++markTail;
        if (markSearch < markTail) markSearch = markTail;
    }

    /** Pitch-synchronous mark tracking: the next mark is the position that
        best matches the waveform around the previous mark (normalised
        cross-correlation), so mark spacing follows the TRUE local period even
        when the pitch moves fast (vibrato, slides). */
    double refineMark (double prev, double cand, float P, int search) noexcept
    {
        const int64_t pi = (int64_t) std::llround (prev);
        const int64_t ci = (int64_t) std::llround (cand);
        const int hw = std::max (4, (int) (P * 0.5f));
        const int stride = D;
        auto mono = [this] (int64_t idx) { const size_t k = (size_t) (idx & ringMask); return inRing[0][k] + inRing[1][k]; };
        double e0 = 0.0;
        for (int j = -hw; j <= hw; j += stride) { const double a = mono (pi + j); e0 += a * a; }
        if (e0 < 1e-12) return cand;
        const int nLags = 2 * search + 1;
        if (nLags > (int) scores.size()) return cand;
        float best = -2.0f; int bestIdx = 0;
        for (int k = 0; k < nLags; ++k)
        {
            const int lag = k - search;
            double c = 0.0, e1 = 0.0;
            for (int j = -hw; j <= hw; j += stride)
            {
                const double b = mono (ci + lag + j);
                c += mono (pi + j) * b; e1 += b * b;
            }
            const float score = e1 > 1e-12 ? (float) (c / std::sqrt (e0 * e1)) : -1.0f;
            scores[(size_t) k] = score;
            if (score > best) { best = score; bestIdx = k; }
        }
        const int bestLag = bestIdx - search;
        double frac = 0.0;
        if (bestIdx > 0 && bestIdx < nLags - 1)
        {
            const float a = scores[(size_t) (bestIdx - 1)], c = scores[(size_t) (bestIdx + 1)];
            const float den = a - 2.0f * best + c;
            if (std::abs (den) > 1e-9f) frac = clampv (0.5f * (a - c) / den, -0.5f, 0.5f);
        }
        if (best < 0.5f) return cand;                       // no reliable match: keep estimate
        return (double) (ci + bestLag) + frac + (prev - (double) pi);
    }

    const Mark* nearestMark (double s) noexcept
    {
        if (markTail >= markHead) return nullptr;
        while (markSearch + 1 < markHead && marks[(size_t) ((markSearch + 1) & (markCap - 1))].pos <= s)
            ++markSearch;
        const Mark* a = &marks[(size_t) (markSearch & (markCap - 1))];
        if (markSearch + 1 < markHead)
        {
            const Mark* b = &marks[(size_t) ((markSearch + 1) & (markCap - 1))];
            if (std::abs (b->pos - s) < std::abs (a->pos - s)) return b;
        }
        return a;
    }

    inline float readIn (int c, double pos) const noexcept
    {
        const double fl = std::floor (pos);
        const int64_t i = (int64_t) fl;
        const float t = (float) (pos - fl);
        const auto& r = inRing[c];
        return hermite (r[(size_t) ((i - 1) & ringMask)], r[(size_t) (i & ringMask)],
                        r[(size_t) ((i + 1) & ringMask)], r[(size_t) ((i + 2) & ringMask)], t);
    }

    void placeGrain (int64_t tEmit) noexcept
    {
        const double s = nextSynMark;
        const HopInfo* h = hopAt (s);
        const Mark* m = nearestMark (s);
        const bool voiced = h != nullptr && h->voiced && m != nullptr && m->voiced;

        if (voiced)
        {
            // grain length follows the true local period of the content (the
            // tracked mark spacing); output spacing follows the target pitch
            const float P    = std::min (m->period, pMax);
            const float f    = std::pow (2.0f, clampv (params.formant, minFormantSemis, maxFormantSemis) / 12.0f);
            const float pOut = h->outPeriod;
            const float lh   = P / f;
            const float g    = pOut / lh;
            const double a   = m->pos;
            const int64_t j0 = std::max (tEmit, (int64_t) std::ceil (s - lh));
            const int64_t j1 = (int64_t) std::floor (s + lh);
            const float invLh = 1.0f / lh;
            for (int64_t j = j0; j <= j1; ++j)
            {
                const float u = (float) ((double) j - s) * invLh;
                const float w = g * (0.5f + 0.5f * std::cos ((float) kPi * u));
                const double src = a + ((double) j - s) * f;
                const size_t o = (size_t) (j & ringMask);
                outRing[0][o] += w * readIn (0, src);
                if (channels > 1) outRing[1][o] += w * readIn (1, src);
            }
            nextSynMark += pOut;
        }
        else
        {
            // unvoiced: plain overlap-add of the input at the same position
            const float P = pUnvoiced;
            const int64_t j0 = std::max (tEmit, (int64_t) std::ceil (s - P));
            const int64_t j1 = (int64_t) std::floor (s + P);
            const float invP = 1.0f / P;
            for (int64_t j = j0; j <= j1; ++j)
            {
                const float u = (float) ((double) j - s) * invP;
                const float w = 0.5f + 0.5f * std::cos ((float) kPi * u);
                const size_t o = (size_t) (j & ringMask);
                const size_t ii = (size_t) (j & ringMask);
                outRing[0][o] += w * inRing[0][ii];
                if (channels > 1) outRing[1][o] += w * inRing[1][ii];
            }
            nextSynMark += P;
        }
    }

    // ======================================================== state
    double fs = 44100.0, fsd = 22050.0;
    int channels = 2, D = 2, W = 300, tauMax = 300, tauMin = 20, hopD = 88;
    int decSize = 2048, decWrite = 0, decCount = 0, hopCount = 0;
    int64_t decTotal = 0, detectorDelay = 0;
    std::vector<float> decBuf, win, diff, cmnd, scores;
    Svf detLp[2];

    PitchParams params;
    float pMax = 600.0f, lhMax = 700.0f, pUnvoiced = 200.0f;
    int latency = 1500, ringSize = 8192;
    int64_t ringMask = 8191;
    std::vector<float> inRing[2], outRing[2];
    int64_t nIn = 0;

    std::array<HopInfo, hopRing> hops {};
    int64_t hopHead = 0, hopCountTotal = 0;

    std::array<Mark, markCap> marks {};
    int64_t markHead = 0, markTail = 0, markSearch = 0;
    double nextAnaMark = 0.0, nextSynMark = 0.0, lastMarkPos = -1.0;
    bool lastMarkVoiced = false;

    int liveLatency = 120, liveXfade = 58, liveFade = 0;
    double liveD = 120.0, liveOldD = 120.0;
    float liveR = 1.0f, modeMix = 0.0f, modeFadeStep = 0.001f;

    int curNote = -1;
    float corrSm = 0.0f, heldMs = 0.0f, unvoicedMs = 1000.0f, avgMidi = 0.0f;
    float dispDetected = -1.0f, dispCents = 0.0f;
    int dispTarget = -1;
};
} // namespace uv::dsp
