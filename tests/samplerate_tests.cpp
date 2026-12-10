// Sample-rate robustness: pitch accuracy + chain sanity at 44.1 / 48 / 88.2 / 96 / 192 kHz
#include "dsp/VocalChain.h"
#include <cstdio>
using namespace uv::dsp;
static double yin (const float* x, int len, double fs)
{
    const int tauMax = std::min (len / 2, (int) (fs / 60.0)), W = len - tauMax;
    std::vector<double> d ((size_t) tauMax + 1), c ((size_t) tauMax + 1, 1.0);
    for (int t = 1; t <= tauMax; ++t) { double s = 0; for (int j = 0; j < W; ++j) { double q = x[j] - x[j + t]; s += q * q; } d[(size_t) t] = s; }
    double run = 0; for (int t = 1; t <= tauMax; ++t) { run += d[(size_t) t]; c[(size_t) t] = d[(size_t) t] * t / run; }
    for (int t = (int) (fs / 1500); t < tauMax; ++t) if (c[(size_t) t] < 0.12) { while (c[(size_t) t + 1] < c[(size_t) t]) ++t;
        double a = c[(size_t) t - 1], b = c[(size_t) t], e = c[(size_t) t + 1]; return fs / (t + 0.5 * (a - e) / (a - 2 * b + e)); }
    return -1;
}
int main()
{
    int fails = 0;
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        for (int live = 0; live < 2; ++live)
        for (double fin : { 103.0, 452.0, 900.0 })
        {
            PitchCorrector pc; pc.prepare (fs, 2);
            PitchParams p; p.key = 9; p.scale = 2; p.speedMs = 0; p.character = 1; p.humanize = 0; p.liveMode = live == 1; pc.setParams (p);
            const size_t n = (size_t) (fs * 1.5);
            std::vector<float> l (n), r;
            double ph = 0;
            for (size_t i = 0; i < n; ++i) { ph += fin / fs; ph -= std::floor (ph); double s = 0; for (int k = 1; k * fin < 0.45 * fs && k < 60; ++k) s += std::sin (kTwoPi * k * ph) / (k * k); l[i] = (float) (0.2 * s); }
            r = l;
            for (size_t i = 0; i < n; i += 256) { float* ch[2] = { l.data() + i, r.data() + i }; pc.process (ch, (int) std::min<size_t> (256, n - i), nullptr); }
            const int win = (int) (fs * 0.06);
            const double fo = yin (l.data() + (size_t) (fs * 1.0), win, fs);
            const double m = 69 + 12 * std::log2 (fo / 440.0), err = (m - std::round (m)) * 100.0;
            const int pcl = ((int) std::lround (m) % 12 + 12) % 12;
            const bool ok = std::abs (err) < 5.0 && (Scales::pitchClassMask (9, 2) & (1 << pcl));
            fails += ok ? 0 : 1;
            std::printf ("  [%s] fs %6.0f  %s  in %5.0f Hz -> out %7.2f Hz (%+.2f c from scale note)  latency %.1f ms\n",
                         ok ? " OK " : "FAIL", fs, live ? "LIVE  " : "STUDIO", fin, fo, err, pc.getLatencySamples() / fs * 1000.0);
        }
        VocalChain chain; chain.prepare (fs, 1024, 2); ChainParams cp; chain.setParams (cp);
        const size_t n = (size_t) (fs * 3); std::vector<float> a (n), b;
        for (size_t i = 0; i < n; ++i) a[i] = 0.2f * (float) std::sin (kTwoPi * 330.0 * (double) i / fs) * (i % (size_t) fs < fs / 2 ? 1.0f : 0.0f);
        b = a; float pk = 0; bool fin = true;
        for (size_t i = 0; i < n; i += 1024) { float* ch[2] = { a.data() + i, b.data() + i }; chain.process (ch, 2, (int) std::min<size_t> (1024, n - i)); }
        for (size_t i = 0; i < n; ++i) { fin &= std::isfinite (a[i]); pk = std::max (pk, std::abs (a[i])); }
        const bool ok = fin && pk < 1.5f && pk > 0.02f; fails += ok ? 0 : 1;
        std::printf ("  [%s] fs %6.0f  full chain renders (peak %.2f)\n", ok ? " OK " : "FAIL", fs, pk);
    }
    std::printf ("RESULT: %d failures\n", fails);
    return fails;
}
