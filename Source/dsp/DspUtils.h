// ============================================================================
//  ULTIMATE VOCAL - Melodic Edition
//  DspUtils.h : small, allocation-free helpers shared by every DSP module.
//  This DSP core has NO dependency on JUCE so it can be unit-tested headless.
// ============================================================================
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace uv::dsp
{
constexpr double kPi    = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

inline float dbToGain (float db) noexcept           { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g, float floorDb = -120.0f) noexcept
{
    return g > 0.0f ? std::max (floorDb, 20.0f * std::log10 (g)) : floorDb;
}

template <typename T>
inline T clampv (T v, T lo, T hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }

/** Kills denormals in recursive filter states. */
inline float undenormal (float v) noexcept { return std::abs (v) < 1.0e-20f ? 0.0f : v; }

/** Equal-power dry/wet law: keeps perceived loudness steady while mixing. */
inline void equalPowerMix (float mix, float& dryGain, float& wetGain) noexcept
{
    mix = clampv (mix, 0.0f, 1.0f);
    dryGain = (float) std::cos (mix * kPi * 0.5);
    wetGain = (float) std::sin (mix * kPi * 0.5);
}

/** One-pole coefficient for a time constant in milliseconds. */
inline float onePoleCoef (float ms, double fs) noexcept
{
    if (ms <= 0.0f) return 0.0f;
    return (float) std::exp (-1.0 / (0.001 * ms * fs));
}

// ---------------------------------------------------------------------------
//  Linear parameter smoother (click-free parameter changes).
// ---------------------------------------------------------------------------
class LinearSmoother
{
public:
    void reset (double sampleRate, double rampSeconds, float initial)
    {
        rampLen = std::max (1, (int) std::round (sampleRate * rampSeconds));
        current = target = initial;
        steps = 0;
    }
    void setTarget (float t) noexcept
    {
        if (std::abs (t - target) < 1.0e-12f) return;
        target = t;
        steps = rampLen;
        inc = (target - current) / (float) steps;
    }
    void snap (float v) noexcept { current = target = v; steps = 0; }
    float next() noexcept
    {
        if (steps > 0) { current += inc; if (--steps == 0) current = target; }
        return current;
    }
    bool  isSmoothing() const noexcept { return steps > 0; }
    float getCurrent()  const noexcept { return current; }
    float getTarget()   const noexcept { return target; }

private:
    float current = 0.0f, target = 0.0f, inc = 0.0f;
    int   steps = 0, rampLen = 1;
};

// ---------------------------------------------------------------------------
//  Module on/off switch with a short crossfade (no clicks when toggling).
// ---------------------------------------------------------------------------
class ModuleSwitch
{
public:
    void prepare (double sampleRate, float fadeMs = 15.0f)
    {
        fadeLen = std::max (1, (int) (sampleRate * fadeMs * 0.001));
    }
    void setEnabled (bool shouldBeOn) noexcept { on = shouldBeOn; }
    void snap (bool shouldBeOn) noexcept { on = shouldBeOn; pos = on ? fadeLen : 0; }

    /** true if the wet path must be computed in this block */
    bool isActive() const noexcept { return on || pos > 0; }
    /** true when fully off and nothing is fading (module can be skipped) */
    bool isSilent() const noexcept { return ! on && pos == 0; }
    /** true when a full transition from off->on just started (reset states) */
    bool justStarted() const noexcept { return on && pos == 0; }
    bool isFullyOn() const noexcept { return on && pos == fadeLen; }

    /** returns wet amount for the next sample (0..1, smooth S-curve) */
    float next() noexcept
    {
        if (on)  { if (pos < fadeLen) ++pos; }
        else     { if (pos > 0) --pos; }
        const float x = (float) pos / (float) fadeLen;
        return x * x * (3.0f - 2.0f * x);
    }

private:
    bool on = false;
    int  pos = 0, fadeLen = 512;
};

// ---------------------------------------------------------------------------
//  Simple integer delay line (power-of-two ring buffer).
// ---------------------------------------------------------------------------
class DelayLine
{
public:
    void prepare (int maxDelaySamples)
    {
        int size = 1;
        while (size < maxDelaySamples + 4) size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        writePos = 0;
    }
    void clear() { std::fill (buffer.begin(), buffer.end(), 0.0f); }
    void push (float x) noexcept { buffer[(size_t) writePos] = x; writePos = (writePos + 1) & mask; }
    /** read(0) = most recently pushed sample, read(d) = sample pushed d steps earlier */
    float read (int delay) const noexcept { return buffer[(size_t) ((writePos - 1 - delay) & mask)]; }
    /** fractional read (delay >= 0), cubic Hermite interpolation */
    float readFrac (float delay) const noexcept
    {
        const int   d = (int) delay;
        const float f = delay - (float) d;
        const float xm1 = read (d > 0 ? d - 1 : 0);
        const float x0  = read (d);
        const float x1  = read (d + 1);
        const float x2  = read (d + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
    int capacity() const noexcept { return mask + 1; }

private:
    std::vector<float> buffer;
    int mask = 0, writePos = 0;
};

/** Cubic Hermite interpolation helper on 4 consecutive points. */
inline float hermite (float xm1, float x0, float x1, float x2, float t) noexcept
{
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * t + c2) * t + c1) * t + x0;
}

// ---------------------------------------------------------------------------
//  Envelope follower (peak, separate attack / release).
// ---------------------------------------------------------------------------
class EnvelopeFollower
{
public:
    void prepare (double fs, float attackMs, float releaseMs)
    {
        sampleRate = fs; setTimes (attackMs, releaseMs); env = 0.0f;
    }
    void setTimes (float attackMs, float releaseMs)
    {
        att = onePoleCoef (attackMs, sampleRate);
        rel = onePoleCoef (releaseMs, sampleRate);
    }
    float process (float x) noexcept
    {
        const float a = std::abs (x);
        const float c = a > env ? att : rel;
        env = a + c * (env - a);
        return env;
    }
    void  reset() noexcept { env = 0.0f; }
    float get() const noexcept { return env; }

private:
    double sampleRate = 44100.0;
    float att = 0.0f, rel = 0.0f, env = 0.0f;
};

// ---------------------------------------------------------------------------
//  Smooth random LFO (for doubler / reverb modulation): cosine-interpolated
//  random targets. Deterministic (seeded) so renders are reproducible.
// ---------------------------------------------------------------------------
class SmoothRandom
{
public:
    void prepare (double fs, float rateHz, uint32_t seed)
    {
        state = seed ? seed : 0x1234567u;
        period = std::max (1, (int) (fs / std::max (0.01f, rateHz)));
        from = nextRand(); to = nextRand(); phase = 0;
    }
    /** -1..+1 */
    float next() noexcept
    {
        if (++phase >= period) { phase = 0; from = to; to = nextRand(); }
        const float t = (float) phase / (float) period;
        const float s = 0.5f - 0.5f * (float) std::cos (t * kPi);
        return from + (to - from) * s;
    }

private:
    float nextRand() noexcept
    {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return (float) ((double) state / 4294967295.0) * 2.0f - 1.0f;
    }
    uint32_t state = 1;
    int period = 1000, phase = 0;
    float from = 0.0f, to = 0.0f;
};

} // namespace uv::dsp
