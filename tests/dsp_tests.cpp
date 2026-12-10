// ============================================================================
//  ULTIMATE VOCAL - DSP test suite (headless, no JUCE needed)
//  Build:  g++ -std=c++17 -O2 -I../Source dsp_tests.cpp -o dsp_tests
//  Every module is measured objectively (pitch in cents, gain in dB, T60,
//  echo timing, click detection, stability, CPU).
// ============================================================================
#include "dsp/VocalChain.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

using namespace uv::dsp;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { if (cond) { ++g_pass; std::printf ("  [ OK ] "); } \
    else { ++g_fail; std::printf ("  [FAIL] "); } std::printf (__VA_ARGS__); std::printf ("\n"); } while (0)

constexpr double FS = 48000.0;

// ---------------------------------------------------------------- signals
struct Stereo { std::vector<float> l, r; explicit Stereo (size_t n = 0) : l (n), r (n) {} size_t size() const { return l.size(); } };

/** band-limited "voice": additive glottal source (-12 dB/oct) + 3 vowel formants */
static std::vector<float> makeVoice (size_t n, std::function<double (double)> f0OfT, float level = 0.25f,
                                     float f1 = 730, float f2 = 1090, float f3 = 2440)
{
    std::vector<float> src (n);
    double ph = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / FS;
        const double f0 = f0OfT (t);
        ph += f0 / FS; ph -= std::floor (ph);
        double s = 0.0;
        for (int k = 1; k * f0 < 0.45 * FS; ++k) s += std::sin (kTwoPi * k * ph) / (double) (k * k) * (k == 1 ? 0.6 : 1.0);
        src[i] = (float) s;
    }
    Svf a, b, c; a.setType (Svf::Type::bandPass); b.setType (Svf::Type::bandPass); c.setType (Svf::Type::bandPass);
    a.setParams (FS, f1, 5.0f); b.setParams (FS, f2, 6.0f); c.setParams (FS, f3, 8.0f);
    std::vector<float> out (n);
    float pk = 1e-9f;
    for (size_t i = 0; i < n; ++i)
    {
        const float x = src[i];
        out[i] = 0.25f * x + a.process (x) + 0.7f * b.process (x) + 0.35f * c.process (x);
        pk = std::max (pk, std::abs (out[i]));
    }
    for (auto& v : out) v *= level / pk;
    return out;
}

static std::vector<float> sine (size_t n, double f, float amp)
{
    std::vector<float> v (n);
    for (size_t i = 0; i < n; ++i) v[i] = amp * (float) std::sin (kTwoPi * f * (double) i / FS);
    return v;
}

// ---------------------------------------------------------------- analysis
/** independent high-resolution pitch estimator (full-rate YIN) */
static double measurePitch (const float* x, int len)
{
    const int tauMax = std::min (len / 2, (int) (FS / 60.0));
    const int W = len - tauMax;
    std::vector<double> d ((size_t) tauMax + 1, 0.0), c ((size_t) tauMax + 1, 1.0);
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        double s = 0; for (int j = 0; j < W; ++j) { const double q = x[j] - x[j + tau]; s += q * q; }
        d[(size_t) tau] = s;
    }
    double run = 0;
    for (int tau = 1; tau <= tauMax; ++tau) { run += d[(size_t) tau]; c[(size_t) tau] = run > 0 ? d[(size_t) tau] * tau / run : 1; }
    int best = -1;
    for (int tau = (int) (FS / 1500); tau < tauMax; ++tau)
        if (c[(size_t) tau] < 0.12) { while (tau + 1 < tauMax && c[(size_t) tau + 1] < c[(size_t) tau]) ++tau; best = tau; break; }
    if (best < 1 || best >= tauMax) return -1;
    const double a = c[(size_t) best - 1], b = c[(size_t) best], e = c[(size_t) best + 1];
    const double off = 0.5 * (a - e) / (a - 2 * b + e);
    return FS / (best + off);
}
static double cents (double f, double ref) { return 1200.0 * std::log2 (f / ref); }
static double midiOf (double f) { return 69.0 + 12.0 * std::log2 (f / 440.0); }

static double rmsDb (const float* x, size_t n)
{
    double s = 0; for (size_t i = 0; i < n; ++i) s += (double) x[i] * x[i];
    return 10.0 * std::log10 (s / (double) n + 1e-30);
}
static double goertzelDb (const float* x, size_t n, double f)
{
    const double w = kTwoPi * f / FS, cw = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (kTwoPi * (double) i / (double) (n - 1));
        const double s0 = x[i] * win + cw * s1 - s2; s2 = s1; s1 = s0;
    }
    const double p = s1 * s1 + s2 * s2 - cw * s1 * s2;
    return 10.0 * std::log10 (p + 1e-30) - 20.0 * std::log10 ((double) n / 4.0);
}

static void runChannels (std::function<void (float* const*, int)> proc, Stereo& s, int block = 256)
{
    for (size_t i = 0; i < s.size(); i += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, s.size() - i);
        float* ch[2] = { s.l.data() + i, s.r.data() + i };
        proc (ch, n);
    }
}

// ============================================================================
static void testEQ()
{
    std::printf ("\n== PARAMETRIC EQ (8 bands + cuts) ==\n");
    EqParams p;
    const float fr[8] = { 180, 320, 800, 2500, 5000, 8000, 12000, 11000 };
    const float gd[8] = { -3, -4, 0, 4, 2, 0, 0, 6 };
    for (int b = 0; b < 8; ++b) p.bands[(size_t) b] = { fr[b], gd[b], 1.0f };
    p.lowCutHz = 100.0f; p.lowCutSlope = 1; p.highCutHz = 20000.0f;
    ParametricEQ eq; eq.prepare (FS, 2); eq.setParams (p);
    const double testF[] = { 60, 100, 320, 1000, 2500, 5000, 15000 };
    double worst = 0;
    for (double f : testF)
    {
        eq.reset();
        Stereo s (24000); s.l = sine (24000, f, 0.1f); s.r = s.l;
        runChannels ([&] (float* const* c, int n) { eq.process (c, n); }, s);
        const double meas = rmsDb (s.l.data() + 12000, 12000) - rmsDb (sine (24000, f, 0.1f).data() + 12000, 12000);
        const double expct = ParametricEQ::responseDb (p, FS, f);
        worst = std::max (worst, std::abs (meas - expct));
        std::printf ("     %6.0f Hz  measured %+6.2f dB  model %+6.2f dB\n", f, meas, expct);
    }
    CHECK (worst < 0.35, "EQ response matches the analytic curve (worst error %.3f dB)", worst);

    // high cut engaged at 6 kHz 48 dB/oct
    p.highCutHz = 6000.0f; p.highCutSlope = 2; eq.setParams (p);
    Stereo s (48000); s.l = sine (48000, 12000, 0.1f); s.r = s.l;
    runChannels ([&] (float* const* c, int n) { eq.process (c, n); }, s);
    const double att = rmsDb (s.l.data() + 24000, 24000) - rmsDb (sine (48000, 12000, 0.1f).data(), 24000);
    CHECK (att < -40.0, "High cut 6 kHz / 48 dB-oct attenuates 12 kHz by %.1f dB", att);
}

static void testCompressor()
{
    std::printf ("\n== COMPRESSOR ==\n");
    Compressor c; c.prepare (FS, 2);
    CompParams p; p.thresholdDb = -20; p.ratio = 4; p.attackMs = 2; p.releaseMs = 400; p.makeupDb = 0; p.kneeDb = 0;
    c.setParams (p);
    Stereo s (48000); s.l = sine (48000, 1000, 0.5f); s.r = s.l;  // peak -6 dBFS
    runChannels ([&] (float* const* ch, int n) { c.process (ch, n); }, s);
    float pk = 0; for (size_t i = 36000; i < 48000; ++i) pk = std::max (pk, std::abs (s.l[i]));
    const double outDb = gainToDb (pk);
    CHECK (std::abs (outDb - (-16.5)) < 0.6, "-6 dBFS in, thr -20, ratio 4:1 -> %.2f dBFS (expected -16.5)", outDb);
    CHECK (std::abs (c.getGainReductionDb() - 10.5f) < 0.7f, "gain-reduction meter reads %.2f dB (expected 10.5)", c.getGainReductionDb());
    p.makeupDb = 6; c.setParams (p);
    runChannels ([&] (float* const* ch, int n) { c.process (ch, n); }, s);
    // below threshold: unity
    Compressor c2; c2.prepare (FS, 2); p.makeupDb = 0; c2.setParams (p);
    Stereo q (24000); q.l = sine (24000, 1000, 0.05f); q.r = q.l;
    runChannels ([&] (float* const* ch, int n) { c2.process (ch, n); }, q);
    float pk2 = 0; for (size_t i = 12000; i < 24000; ++i) pk2 = std::max (pk2, std::abs (q.l[i]));
    CHECK (std::abs (gainToDb (pk2) - gainToDb (0.05f)) < 0.05, "signal under threshold passes untouched (%.3f dB change)", gainToDb (pk2) - gainToDb (0.05f));
}

static void testDeEsser()
{
    std::printf ("\n== DE-ESSER ==\n");
    const size_t n = 96000;
    std::vector<float> tone = sine (n, 300, 0.3f);
    // band-passed noise bursts around 7 kHz = synthetic "sss"
    std::mt19937 rng (7); std::normal_distribution<float> nd (0.0f, 1.0f);
    Svf bp; bp.setType (Svf::Type::bandPass); bp.setParams (FS, 7000.0f, 1.2f);
    std::vector<float> ess (n, 0.0f);
    for (size_t i = 0; i < n; ++i) { const float v = bp.process (nd (rng)); ess[i] = ((i / 12000) % 2 == 1) ? 0.12f * v : 0.0f; }

    auto run = [&] (bool withEss, float intensity, std::vector<float>& outv)
    {
        DeEsser d; d.prepare (FS, 2); d.setParams ({ 6500.0f, intensity });
        Stereo s (n);
        for (size_t i = 0; i < n; ++i) s.l[i] = s.r[i] = tone[i] + (withEss ? ess[i] : 0.0f);
        runChannels ([&] (float* const* ch, int k) { d.process (ch, k); }, s);
        outv = s.l;
    };
    std::vector<float> a, b;
    run (true, 0.0f, a);
    run (true, 0.7f, b);
    // energy above 5 kHz during a burst
    auto hiDb = [&] (const std::vector<float>& v)
    {
        Svf hp; hp.setType (Svf::Type::highPass); hp.setParams (FS, 5000.0f, 0.7f);
        std::vector<float> h (v.size()); for (size_t i = 0; i < v.size(); ++i) h[i] = hp.process (v[i]);
        return rmsDb (h.data() + 14000, 8000);
    };
    const double red = hiDb (b) - hiDb (a);
    CHECK (red < -6.0, "sibilant burst reduced by %.1f dB at intensity 70%%", red);
    std::vector<float> c; run (false, 0.7f, c);
    const double toneChange = rmsDb (c.data() + 24000, 48000) - rmsDb (tone.data() + 24000, 48000);
    CHECK (std::abs (toneChange) < 0.2, "voice without sibilance unchanged (%.3f dB)", toneChange);
}

static void testSaturation()
{
    std::printf ("\n== SATURATION (2x oversampled) ==\n");
    Saturation s; s.prepare (FS, 2); s.setParams ({ 0.0f, 0.5f, 1.0f });
    Stereo imp (2048); imp.l[100] = 0.001f; imp.r = imp.l;
    runChannels ([&] (float* const* ch, int n) { s.process (ch, n, nullptr); }, imp);
    int pkPos = 0; float pk = 0; for (int i = 0; i < 2048; ++i) if (std::abs (imp.l[(size_t) i]) > pk) { pk = std::abs (imp.l[(size_t) i]); pkPos = i; }
    CHECK (pkPos - 100 == Saturation::getLatency(), "wet path latency = %d samples (reported %d)", pkPos - 100, Saturation::getLatency());

    // dry path aligned (mix 0)
    Saturation s0; s0.prepare (FS, 2); s0.setParams ({ 12.0f, 0.5f, 0.0f });
    Stereo d (2048); d.l[100] = 0.5f; d.r = d.l;
    runChannels ([&] (float* const* ch, int n) { s0.process (ch, n, nullptr); }, d);
    CHECK (std::abs (d.l[100 + (size_t) Saturation::getLatency()] - 0.5f) < 1e-6f, "dry path delayed by the same latency (no comb filtering on Mix)");

    auto thd = [&] (float drive, float character, double f0, int maxH)
    {
        Saturation q; q.prepare (FS, 2); q.setParams ({ drive, character, 1.0f });
        Stereo x (48000); x.l = sine (48000, f0, 0.3f); x.r = x.l;
        runChannels ([&] (float* const* ch, int n) { q.process (ch, n, nullptr); }, x);
        const double fund = goertzelDb (x.l.data() + 24000, 16384, f0);
        double hs = 0; for (int h = 2; h <= maxH; ++h) hs += std::pow (10.0, goertzelDb (x.l.data() + 24000, 16384, f0 * h) / 10.0);
        return 10.0 * std::log10 (hs + 1e-30) - fund;
    };
    const double low = thd (2.0f, 0.5f, 220, 8), high = thd (18.0f, 0.5f, 220, 8);
    CHECK (high > low + 15.0, "Drive raises harmonics: THD %.1f dB -> %.1f dB", low, high);
    // character: warm -> even harmonics present, neutral -> almost none
    auto h2 = [&] (float ch)
    {
        Saturation q; q.prepare (FS, 2); q.setParams ({ 12.0f, ch, 1.0f });
        Stereo x (48000); x.l = sine (48000, 220, 0.3f); x.r = x.l;
        runChannels ([&] (float* const* c, int n) { q.process (c, n, nullptr); }, x);
        return goertzelDb (x.l.data() + 24000, 16384, 440) - goertzelDb (x.l.data() + 24000, 16384, 220);
    };
    const double warmH2 = h2 (0.0f), neutralH2 = h2 (0.5f);
    CHECK (warmH2 > neutralH2 + 20.0, "Warm character adds even harmonics (H2 %.1f dB vs %.1f dB neutral)", warmH2, neutralH2);
    // bright: harmonics come from the top end
    const double brightHf = thd (12.0f, 1.0f, 3000, 3), neutralHf = thd (12.0f, 0.5f, 3000, 3);
    CHECK (brightHf > neutralHf + 3.0, "Bright character excites the highs (3 kHz THD %.1f vs %.1f dB)", brightHf, neutralHf);
}

static void testReverb()
{
    std::printf ("\n== REVERB (Room / Hall / Plate) ==\n");
    const char* names[] = { "Room", "Hall", "Plate" };
    for (int type = 0; type < 3; ++type)
    {
        const float target = type == 0 ? 0.8f : (type == 1 ? 2.5f : 1.8f);
        Reverb r; r.prepare (FS, 2); r.setParams ({ type, target, 0.0f, 0.7f, 1.0f });
        const size_t n = (size_t) (FS * (target * 1.6 + 0.5));
        Stereo s (n); s.l[10] = 1.0f; s.r[10] = 1.0f;
        runChannels ([&] (float* const* ch, int k) { r.process (ch, k, nullptr); }, s);
        // Schroeder backward integration
        std::vector<double> e (n); double acc = 0;
        for (size_t i = n; i-- > 0;) { acc += (double) s.l[i] * s.l[i] + (double) s.r[i] * s.r[i]; e[i] = acc; }
        auto tAt = [&] (double db) { for (size_t i = 0; i < n; ++i) if (10.0 * std::log10 (e[i] / e[0]) <= db) return (double) i / FS; return (double) n / FS; };
        const double t60 = (tAt (-25.0) - tAt (-5.0)) * 3.0;
        bool finite = true; for (size_t i = 0; i < n; ++i) finite &= std::isfinite (s.l[i]);
        CHECK (finite && std::abs (t60 - target) / target < 0.35, "%s: decay set %.2f s, measured RT60 %.2f s", names[type], target, t60);
        // stereo decorrelation of the tail
        double lr = 0, ll = 0, rr = 0;
        for (size_t i = 4800; i < n / 2; ++i) { lr += s.l[i] * s.r[i]; ll += s.l[i] * s.l[i]; rr += s.r[i] * s.r[i]; }
        const double corr = lr / std::sqrt (ll * rr + 1e-30);
        CHECK (std::abs (corr) < 0.5, "%s: wide stereo tail (L/R correlation %.2f)", names[type], corr);
    }
    // stability at extreme settings
    Reverb r; r.prepare (FS, 2); r.setParams ({ 1, 15.0f, 250.0f, 1.0f, 1.0f });
    std::mt19937 rng (3); std::uniform_real_distribution<float> u (-0.5f, 0.5f);
    Stereo s ((size_t) (FS * 40));
    for (size_t i = 0; i < s.size(); ++i) { s.l[i] = i < FS * 5 ? u (rng) : 0.0f; s.r[i] = s.l[i]; }
    runChannels ([&] (float* const* ch, int k) { r.process (ch, k, nullptr); }, s);
    float pk = 0; for (auto v : s.l) pk = std::max (pk, std::abs (v));
    CHECK (std::isfinite (pk) && pk < 4.0f, "15 s decay, 40 s render: stable (peak %.2f)", pk);
}

static void testDelay()
{
    std::printf ("\n== DELAY (tempo sync, ping-pong) ==\n");
    Delay d; d.prepare (FS, 2); d.setTempo (140.0);
    DelayParams p; p.sync = true; p.division = 8; p.feedback = 0.5f; p.mix = 1.0f; p.mode = 0; p.duck = 0.0f; p.tone = 1.0f;
    d.setParams (p); d.reset();
    const double expected = 60.0 / 140.0 * FS;          // quarter note @140 BPM
    Stereo s ((size_t) (FS * 2)); s.l[100] = 1.0f; s.r[100] = 1.0f;
    runChannels ([&] (float* const* ch, int n) { d.process (ch, n, nullptr); }, s);
    auto peakPos = [&] (const std::vector<float>& v, size_t from, size_t to)
    { size_t b = from; float m = 0; for (size_t i = from; i < to; ++i) if (std::abs (v[i]) > m) { m = std::abs (v[i]); b = i; } return std::make_pair (b, m); };
    auto e1 = peakPos (s.l, 200, (size_t) (100 + expected * 1.5));
    auto e2 = peakPos (s.r, (size_t) (100 + expected * 1.5), (size_t) (100 + expected * 2.5));
    CHECK (std::abs ((double) e1.first - 100 - expected) < 4, "1/4 @ 140 BPM: 1st echo LEFT at %.1f ms (expected %.1f ms)", (e1.first - 100) / FS * 1000, expected / FS * 1000);
    CHECK (std::abs ((double) e2.first - 100 - 2 * expected) < 6, "ping-pong: 2nd echo RIGHT at %.1f ms", (e2.first - 100) / FS * 1000);
    CHECK (e2.second < e1.second * 0.65f && e2.second > e1.second * 0.2f, "feedback 50%% -> repeat level ratio %.2f", e2.second / e1.second);
    // ducking
    auto duckLevel = [&] (float duck)
    {
        Delay q; q.prepare (FS, 2); q.setTempo (120); DelayParams pp = p; pp.duck = duck; pp.mix = 0.5f; pp.feedback = 0.6f; q.setParams (pp); q.reset();
        Stereo x ((size_t) FS * 3); auto v = sine ((size_t) FS * 3, 400, 0.3f); x.l = v; x.r = v;
        Stereo dry = x;
        runChannels ([&] (float* const* ch, int n) { q.process (ch, n, nullptr); }, x);
        std::vector<float> wet (x.size()); for (size_t i = 0; i < x.size(); ++i) wet[i] = x.l[i] - dry.l[i] * std::cos ((float) kPi * 0.25f);
        return rmsDb (wet.data() + (size_t) FS * 2, (size_t) FS / 2);
    };
    const double noDuck = duckLevel (0.0f), fullDuck = duckLevel (1.0f);
    CHECK (fullDuck < noDuck - 8.0, "ducking lowers echoes under the voice by %.1f dB", noDuck - fullDuck);
}

static void testDoubler()
{
    std::printf ("\n== STEREO DOUBLER ==\n");
    Doubler d; d.prepare (FS, 2); d.setParams ({ 0.6f, 1.0f, 12.0f, 18.0f });
    auto v = makeVoice ((size_t) FS * 2, [] (double) { return 220.0; });
    Stereo s (v.size()); s.l = v; s.r = v;
    runChannels ([&] (float* const* ch, int n) { d.process (ch, n, nullptr); }, s);
    double mid = 0, side = 0;
    for (size_t i = 24000; i < s.size(); ++i) { const double m = s.l[i] + s.r[i], sd = s.l[i] - s.r[i]; mid += m * m; side += sd * sd; }
    const double ratio = 10.0 * std::log10 (side / mid);
    CHECK (ratio > -14.0, "mono voice becomes wide (side/mid = %.1f dB)", ratio);
    Doubler d0; d0.prepare (FS, 2); d0.setParams ({ 0.6f, 0.0f, 12.0f, 18.0f });
    Stereo s0 (v.size()); s0.l = v; s0.r = v;
    runChannels ([&] (float* const* ch, int n) { d0.process (ch, n, nullptr); }, s0);
    double sd0 = 0; for (size_t i = 0; i < s0.size(); ++i) sd0 = std::max (sd0, (double) std::abs (s0.l[i] - s0.r[i]));
    CHECK (sd0 < 1e-4, "Width 0 = mono doubles (max L-R %.2e)", sd0);
}

// ============================================================================
static PitchParams hardTune (int key, int scale)
{
    PitchParams p; p.key = key; p.scale = scale; p.speedMs = 0; p.amount = 1; p.humanize = 0; p.character = 1; return p;
}

static std::vector<float> runPitch (PitchCorrector& pc, const std::vector<float>& in, Stereo* outStereo = nullptr)
{
    Stereo s (in.size()); s.l = in; s.r = in;
    runChannels ([&] (float* const* ch, int n) { pc.process (ch, n, nullptr); }, s);
    if (outStereo) *outStereo = s;
    return s.l;
}

static void testPitch()
{
    std::printf ("\n== PITCH CORRECTION (YIN + PSOLA) ==\n");
    PitchCorrector pc; pc.prepare (FS, 2);
    const int L = pc.getLatencySamples();
    std::printf ("     latency %d samples = %.1f ms @48k\n", L, L / FS * 1000);

    // 1) off-key note snaps to the scale: 452 Hz (A4 +47c) in C major -> 440
    {
        pc.reset(); pc.setParams (hardTune (0, 1));
        auto v = makeVoice ((size_t) FS * 2, [] (double) { return 452.0; });
        auto o = runPitch (pc, v);
        const double fin = measurePitch (v.data() + 48000, 4096), fo = measurePitch (o.data() + 60000, 4096);
        CHECK (std::abs (cents (fo, 440.0)) < 4.0, "452 Hz (A +47c) -> %.2f Hz (%+.1f cents from A4)  [input %.1f Hz]", fo, cents (fo, 440.0), fin);
    }
    // 1b) Uzi Melodic defaults (character 75 %, speed 6 ms, humanize 15 %): note centre still exact
    {
        pc.reset(); PitchParams p; p.key = 0; p.scale = 1; pc.setParams (p);
        auto v = makeVoice ((size_t) FS * 2, [] (double) { return 452.0; });
        auto o = runPitch (pc, v);
        const double fo = measurePitch (o.data() + 60000, 4096);
        CHECK (std::abs (cents (fo, 440.0)) < 2.0, "default Uzi settings: static +47c error fully removed (%+.2f c)", cents (fo, 440.0));
    }
    // 2) note between scale degrees picks the nearest allowed: 455 Hz in A minor pentatonic (A C D E G)
    {
        pc.reset(); pc.setParams (hardTune (9, 5));
        auto v = makeVoice ((size_t) FS * 2, [] (double) { return 480.0; });   // ~A#4 +51c -> nearest A4 or C5? A#=466 -> 480 is +51c over A# ; nearest allowed A4(440)=+150c, C5(523)=-149c
        auto o = runPitch (pc, v);
        const double fo = measurePitch (o.data() + 60000, 4096);
        const double m = midiOf (fo);
        CHECK (std::abs (m - std::round (m)) < 0.05 && (((int) std::round (m)) % 12 == 0 || ((int) std::round (m)) % 12 == 9),
               "480 Hz in A minor pentatonic -> %.1f Hz (MIDI %.2f, a scale note)", fo, m);
    }
    // 3) vibrato is flattened at speed 0 / character 100
    {
        pc.reset(); pc.setParams (hardTune (9, 2));
        auto v = makeVoice ((size_t) FS * 3, [] (double t) { return 440.0 * std::pow (2.0, 0.35 * std::sin (kTwoPi * 5.5 * t) / 12.0); });
        auto o = runPitch (pc, v);
        double sumSq = 0, sumSqIn = 0; int k = 0;
        for (size_t pos = 60000; pos + 2048 < o.size(); pos += 480)
        {
            const double f = measurePitch (o.data() + pos, 2048), fi = measurePitch (v.data() + pos - (size_t) L, 2048);
            if (f > 0 && fi > 0) { sumSq += cents (f, 440) * cents (f, 440); sumSqIn += cents (fi, 440) * cents (fi, 440); ++k; }
        }
        const double rmsOut = std::sqrt (sumSq / std::max (1, k)), rmsIn = std::sqrt (sumSqIn / std::max (1, k));
        CHECK (rmsOut < 6.0, "+/-35c vibrato: input deviation %.1f c RMS -> output %.1f c RMS (hard tune)", rmsIn, rmsOut);
    }
    // 4) natural setting keeps some vibrato (character 0, speed 60 ms)
    {
        pc.reset(); PitchParams p = hardTune (9, 2); p.character = 0; p.speedMs = 60; pc.setParams (p);
        auto v = makeVoice ((size_t) FS * 3, [] (double t) { return 440.0 * std::pow (2.0, 0.35 * std::sin (kTwoPi * 5.5 * t) / 12.0); });
        auto o = runPitch (pc, v);
        double sumSq = 0; int k = 0;
        for (size_t pos = 60000; pos + 2048 < o.size(); pos += 480)
        { const double f = measurePitch (o.data() + pos, 2048); if (f > 0) { sumSq += cents (f, 440) * cents (f, 440); ++k; } }
        const double r = std::sqrt (sumSq / std::max (1, k));
        CHECK (r > 8.0, "natural character keeps vibrato (%.1f c RMS)", r);
    }
    // 5) slow glide 392 -> 523 Hz becomes stair-steps on C major notes (G A B C)
    {
        pc.reset(); pc.setParams (hardTune (0, 1));
        auto v = makeVoice ((size_t) FS * 4, [] (double t) { return 392.0 * std::pow (523.25 / 392.0, std::min (1.0, t / 4.0)); });
        auto o = runPitch (pc, v);
        int on = 0, total = 0;
        for (size_t pos = 40000; pos + 2048 < o.size(); pos += 960)
        {
            const double f = measurePitch (o.data() + pos, 2048); if (f <= 0) continue;
            const double m = midiOf (f); const int nn = (int) std::lround (m); const int pcl = ((nn % 12) + 12) % 12;
            ++total; if (std::abs (m - nn) < 0.12 && (Scales::pitchClassMask (0, 1) & (1 << pcl))) ++on;
        }
        CHECK (total > 0 && on >= total * 0.85, "portamento -> stair-step: %d / %d frames sit on C-major notes", on, total);
    }
    // 6) transpose +12 keeps formants (no chipmunk), formant +6 moves them.
    //    Compare the harmonic amplitudes of the output with the input's spectral
    //    envelope evaluated at the same frequencies (preserved) or at f / 2
    //    (chipmunk / plain resampling).
    {
        auto harmonics = [] (const std::vector<float>& x, size_t from, double f0, double fmax)
        {
            std::vector<std::pair<double, double>> h;
            for (int k = 1; k * f0 < fmax; ++k) h.push_back ({ k * f0, goertzelDb (x.data() + from, 8192, k * f0) });
            return h;
        };
        auto envAt = [] (const std::vector<std::pair<double, double>>& h, double f)
        {
            if (f <= h.front().first) return h.front().second;
            for (size_t i = 1; i < h.size(); ++i)
                if (f <= h[i].first) { const double t = (f - h[i - 1].first) / (h[i].first - h[i - 1].first); return h[i - 1].second + t * (h[i].second - h[i - 1].second); }
            return h.back().second;
        };
        auto fitErr = [&] (const std::vector<std::pair<double, double>>& out, const std::vector<std::pair<double, double>>& envIn, double warp)
        {
            std::vector<double> d; double mean = 0;
            for (auto& p : out) if (p.first > 300 && p.first < 4500) { d.push_back (p.second - envAt (envIn, p.first / warp)); mean += d.back(); }
            mean /= (double) d.size(); double e = 0; for (double v : d) e += (v - mean) * (v - mean);
            return std::sqrt (e / (double) d.size());
        };
        auto v = makeVoice ((size_t) FS * 2, [] (double) { return 196.0; }, 0.25f, 600, 1000, 2400);
        PitchParams p = hardTune (7, 0); p.transpose = 12; pc.reset(); pc.setParams (p);
        auto o = runPitch (pc, v);
        const double fo = measurePitch (o.data() + 60000, 4096);
        CHECK (std::abs (cents (fo, 392.0)) < 6.0, "Transpose +12: 196 Hz -> %.1f Hz (%.1f c from 392)", fo, cents (fo, 392.0));
        const auto envIn = harmonics (v, 48000, 196.0, 6000);
        const auto hOut  = harmonics (o, 60000, fo, 6000);
        const double ePres = fitErr (hOut, envIn, 1.0), eChip = fitErr (hOut, envIn, 2.0);
        CHECK (ePres < eChip * 0.6, "formants preserved on +12 st: envelope error %.1f dB vs %.1f dB for a chipmunk shift", ePres, eChip);
        p.formant = 6; pc.reset(); pc.setParams (p);
        auto o2 = runPitch (pc, v);
        const auto hF = harmonics (o2, 60000, measurePitch (o2.data() + 60000, 4096), 6000);
        const double eShift = fitErr (hF, envIn, std::pow (2.0, 6.0 / 12.0)), eNo = fitErr (hF, envIn, 1.0);
        CHECK (eShift < eNo, "Formant +6 st moves the envelope up x1.41 (error %.1f dB shifted vs %.1f dB unshifted)", eShift, eNo);
    }
    // 7) unvoiced (breath / "sss") passes through unshifted
    {
        pc.reset(); PitchParams p = hardTune (0, 1); p.transpose = 7; pc.setParams (p);
        std::mt19937 rng (11); std::normal_distribution<float> nd (0, 0.1f);
        std::vector<float> nz ((size_t) FS); for (auto& x : nz) x = nd (rng);
        auto o = runPitch (pc, nz);
        double c = 0, a = 0, b = 0;
        for (size_t i = 20000; i < nz.size(); ++i) { c += o[i] * nz[i - (size_t) L]; a += o[i] * o[i]; b += nz[i - (size_t) L] * nz[i - (size_t) L]; }
        CHECK (c / std::sqrt (a * b) > 0.97, "noise passes through intact (correlation %.3f with the delayed input)", c / std::sqrt (a * b));
    }
    // 8) MIDI target: held E + B pitch classes force 452 Hz onto... nearest of E/B: B4=494 / E4=330 -> B4
    {
        pc.reset(); PitchParams p = hardTune (0, 1); p.midiTarget = true; p.midiMask = (1 << 4) | (1 << 11); pc.setParams (p);
        auto v = makeVoice ((size_t) FS * 2, [] (double) { return 470.0; });
        auto o = runPitch (pc, v);
        const double fo = measurePitch (o.data() + 60000, 4096);
        CHECK (std::abs (cents (fo, 493.88)) < 6.0, "MIDI target (E,B held): 470 Hz -> %.1f Hz (B4 = 493.9)", fo);
    }
    // 9) exact latency of the dry path (module bypassed)
    {
        pc.reset(); pc.setParams (hardTune (0, 1));
        Stereo s (8192); s.l[1000] = 1.0f; s.r = s.l;
        std::vector<float> zero (256, 0.0f);
        runChannels ([&] (float* const* ch, int n) { pc.process (ch, n, zero.data()); }, s);
        int pos = 0; for (int i = 0; i < 8192; ++i) if (s.l[(size_t) i] > 0.5f) pos = i;
        CHECK (pos - 1000 == L, "bypassed pitch keeps the reported latency (%d samples)", pos - 1000);
    }
    // 10) corrected voice stays time-aligned with the dry signal (no drift)
    {
        pc.reset(); pc.setParams (hardTune (9, 2));
        auto v = makeVoice ((size_t) FS * 2, [] (double t) { return t < 1.0 ? 440.0 : 330.0; });
        // amplitude gate at 1.0 s gives a timing landmark
        for (size_t i = (size_t) FS; i < (size_t) (FS * 1.3); ++i) v[i] = 0.0f;
        auto o = runPitch (pc, v);
        size_t onset = 0; for (size_t i = (size_t) (FS * 1.25); i < o.size(); ++i) if (std::abs (o[i]) > 0.02f) { onset = i; break; }
        const double err = ((double) onset - (FS * 1.3 + L)) / FS * 1000.0;
        CHECK (std::abs (err) < 8.0, "note onset after a gap arrives %.1f ms from the expected (latency-compensated) time", err);
    }
}

// ============================================================================
static void testLive()
{
    std::printf ("\n== PITCH LIVE MODE (low latency for recording) ==\n");
    PitchCorrector pc; pc.prepare (FS, 2);
    PitchParams p = hardTune (9, 2); p.liveMode = true;
    pc.setParams (p);
    pc.reset();
    const int L = pc.getLatencySamples();
    std::printf ("     live latency %d samples = %.2f ms (studio %.1f ms)\n", L, L / FS * 1000, pc.getStudioLatency() / FS * 1000);
    CHECK (L / FS * 1000 < 3.0, "live mode reports %.2f ms of latency", L / FS * 1000);

    // accuracy
    auto v = makeVoice ((size_t) FS * 2, [] (double) { return 452.0; });
    auto o = runPitch (pc, v);
    const double fo = measurePitch (o.data() + 60000, 4096);
    CHECK (std::abs (cents (fo, 440.0)) < 4.0, "live: 452 Hz -> %.2f Hz (%+.1f c)", fo, cents (fo, 440.0));

    // real acoustic delay of a note onset after silence
    {
        pc.reset(); pc.setParams (p);
        auto w = makeVoice ((size_t) FS * 2, [] (double) { return 330.0; });
        for (size_t i = 0; i < (size_t) (FS * 1.0); ++i) w[i] = 0.0f;
        auto out = runPitch (pc, w);
        size_t onIn = 0, onOut = 0;
        for (size_t i = (size_t) (FS * 0.9); i < w.size(); ++i) if (std::abs (w[i]) > 0.02f) { onIn = i; break; }
        for (size_t i = (size_t) (FS * 0.9); i < out.size(); ++i) if (std::abs (out[i]) > 0.02f) { onOut = i; break; }
        const double ms = ((double) onOut - (double) onIn) / FS * 1000.0;
        CHECK (ms >= 0.0 && ms < 4.0, "live: you hear your note %.2f ms after you sing it", ms);
    }
    // vibrato still corrected (detection lags a little in live mode)
    {
        pc.reset(); pc.setParams (p);
        auto w = makeVoice ((size_t) FS * 3, [] (double t) { return 440.0 * std::pow (2.0, 0.35 * std::sin (kTwoPi * 5.5 * t) / 12.0); });
        auto out = runPitch (pc, w);
        double sq = 0; int k = 0;
        for (size_t pos = 40000; pos + 2048 < out.size(); pos += 480)
        { const double f = measurePitch (out.data() + pos, 2048); if (f > 0) { sq += cents (f, 440) * cents (f, 440); ++k; } }
        const double r = std::sqrt (sq / std::max (1, k));
        CHECK (r < 12.0, "live: +/-35c vibrato flattened to %.1f c RMS", r);
    }
    // transpose
    {
        pc.reset(); PitchParams q = hardTune (7, 0); q.liveMode = true; q.transpose = 7; pc.setParams (q);
        auto w = makeVoice ((size_t) FS * 2, [] (double) { return 220.0; });
        auto out = runPitch (pc, w);
        const double f = measurePitch (out.data() + 60000, 4096);
        CHECK (std::abs (cents (f, 329.63)) < 6.0, "live: transpose +7 st 220 Hz -> %.1f Hz", f);
    }
    // smoothness: period jumps are crossfaded -> no clicks on a sustained note
    {
        pc.reset(); PitchParams q = hardTune (0, 1); q.liveMode = true; pc.setParams (q);
        auto w = makeVoice ((size_t) FS * 3, [] (double) { return 452.0; });
        auto out = runPitch (pc, w);
        double maxIn = 0, maxOut = 0;
        for (size_t i = 20000; i < w.size(); ++i) { maxIn = std::max (maxIn, (double) std::abs (w[i] - w[i - 1])); maxOut = std::max (maxOut, (double) std::abs (out[i] - out[i - 1])); }
        CHECK (maxOut < maxIn * 1.6, "live: largest sample step %.4f vs %.4f in the dry voice (no clicks)", maxOut, maxIn);
    }
    // switching Studio <-> Live while singing
    {
        pc.reset(); PitchParams q = hardTune (9, 2); pc.setParams (q);
        auto w = makeVoice ((size_t) FS * 4, [] (double) { return 445.0; });
        Stereo st (w.size()); st.l = w; st.r = w;
        double maxStep = 0; bool fin = true; float prev = 0;
        for (size_t i = 0; i < st.size(); i += 256)
        {
            if ((i / 256) % 90 == 89) { q.liveMode = ! q.liveMode; pc.setParams (q); }
            float* ch[2] = { st.l.data() + i, st.r.data() + i };
            pc.process (ch, (int) std::min<size_t> (256, st.size() - i), nullptr);
            for (size_t k = i; k < std::min (st.size(), i + 256); ++k) { fin &= std::isfinite (st.l[k]); if (k > 48000) maxStep = std::max (maxStep, (double) std::abs (st.l[k] - prev)); prev = st.l[k]; }
        }
        CHECK (fin && maxStep < 0.2, "8 Studio/Live switches while singing: max step %.3f (crossfaded)", maxStep);
    }
}

// ============================================================================
static ChainParams uziDefaults()
{
    ChainParams c;
    c.pitch = PitchParams {}; c.pitch.key = 9; c.pitch.scale = 2;
    const float fr[8] = { 200, 320, 800, 2800, 5000, 8000, 12000, 10000 };
    const float gd[8] = { -1.5f, -3, -1, 2, 1.5f, 0, 0, 5 };
    for (int b = 0; b < 8; ++b) c.eq.bands[(size_t) b] = { fr[b], gd[b], 1.0f };
    c.eq.lowCutHz = 110; c.comp = { -22, 4, 5, 80, 6, 6 }; c.deess = { 6500, 0.55f };
    c.sat = { 5, 0.75f, 0.35f }; c.dbl = { 0.3f, 0.8f, 8, 18 };
    c.dly.feedback = 0.3f; c.dly.mix = 0.18f; c.rev.mix = 0.2f;
    return c;
}

static void testChain()
{
    std::printf ("\n== FULL CHAIN ==\n");
    VocalChain chain; chain.prepare (FS, 512, 2);
    ChainParams p = uziDefaults(); chain.setParams (p); chain.setTempo (150);
    std::printf ("     total latency %d samples (%.1f ms)\n", chain.getLatencySamples(), chain.getLatencySamples() / FS * 1000);

    // melody in A minor with off-key notes
    const double notes[] = { 440 * 1.02, 523.25 * 0.985, 587.3 * 1.03, 659.3, 587.3 * 0.97, 523.25, 493.9 * 1.04, 440 };
    auto v = makeVoice ((size_t) FS * 8, [&] (double t) { return notes[std::min (7, (int) t)] * std::pow (2.0, 0.2 * std::sin (kTwoPi * 5 * t) / 12.0); });
    Stereo s (v.size()); s.l = v; s.r = v;
    const auto t0 = std::chrono::high_resolution_clock::now();
    for (size_t i = 0; i < s.size(); i += 512)
    {
        float* ch[2] = { s.l.data() + i, s.r.data() + i };
        chain.process (ch, 2, (int) std::min<size_t> (512, s.size() - i));
    }
    const double secs = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
    float pk = 0; bool finite = true;
    for (size_t i = 0; i < s.size(); ++i) { finite &= std::isfinite (s.l[i]) && std::isfinite (s.r[i]); pk = std::max (pk, std::max (std::abs (s.l[i]), std::abs (s.r[i]))); }
    CHECK (finite && pk < 1.2f && pk > 0.05f, "Uzi Melodic chain renders cleanly (peak %.2f)", pk);
    const double cpu = secs / 8.0 * 100.0;
    CHECK (cpu < 15.0, "CPU: all 8 modules on = %.2f %% of one core in real time (48 kHz stereo)", cpu);

    // click test: toggle every module + jump every parameter while a voice plays
    VocalChain c2; c2.prepare (FS, 256, 2); ChainParams q = uziDefaults(); c2.setParams (q);
    auto v2 = makeVoice ((size_t) FS * 12, [] (double) { return 220.0; }, 0.2f);
    Stereo t (v2.size()); t.l = v2; t.r = v2;
    std::mt19937 rng (5); std::uniform_real_distribution<float> u (0, 1);
    double maxJump = 0, typical = 0; size_t cnt = 0;
    float prevL = 0;
    for (size_t i = 0; i < t.size(); i += 256)
    {
        if ((i / 256) % 40 == 39)
        {
            const int m = (int) (u (rng) * 8);
            bool* ons[] = { &q.pitchOn, &q.eqOn, &q.compOn, &q.satOn, &q.deessOn, &q.dblOn, &q.dlyOn, &q.revOn };
            *ons[m] = ! *ons[m];
            q.comp.thresholdDb = -40 + 35 * u (rng); q.comp.makeupDb = 10 * u (rng);
            q.eq.bands[3].gainDb = -12 + 24 * u (rng); q.eq.bands[3].freq = 300 + 6000 * u (rng);
            q.eq.lowCutHz = 20 + 300 * u (rng);
            q.sat.driveDb = 24 * u (rng); q.sat.character = u (rng); q.sat.mix = u (rng);
            q.dly.feedback = 0.9f * u (rng); q.dly.division = (int) (u (rng) * 13);
            q.rev.type = (int) (u (rng) * 3); q.rev.mix = u (rng) * 0.6f; q.rev.decayS = 0.3f + 8 * u (rng);
            q.inputGainDb = -6 + 12 * u (rng); q.outputGainDb = -6 + 6 * u (rng);
            q.pitch.transpose = (float) (int) (-5 + 10 * u (rng)); q.pitch.formant = -3 + 9 * u (rng);
            c2.setParams (q);
        }
        float* ch[2] = { t.l.data() + i, t.r.data() + i };
        const int n = (int) std::min<size_t> (256, t.size() - i);
        c2.process (ch, 2, n);
        for (int k = 0; k < n; ++k)
        {
            const double d = std::abs (ch[0][k] - prevL); prevL = ch[0][k];
            if (i > 48000) { maxJump = std::max (maxJump, d); typical += d; ++cnt; }
        }
    }
    typical /= (double) cnt;
    bool fin = true; for (auto x : t.l) fin &= std::isfinite (x);
    CHECK (fin && maxJump < 0.25, "60 random module toggles + parameter jumps: max sample step %.3f (avg %.4f) -> no clicks", maxJump, typical);

    // constant latency regardless of modules
    VocalChain c3; c3.prepare (FS, 256, 2); ChainParams off; off.pitchOn = off.eqOn = off.compOn = off.deessOn = off.satOn = off.dblOn = off.dlyOn = off.revOn = false;
    c3.setParams (off);
    Stereo im (8192); im.l[500] = 1.0f; im.r = im.l;
    for (size_t i = 0; i < im.size(); i += 256) { float* ch[2] = { im.l.data() + i, im.r.data() + i }; c3.process (ch, 2, 256); }
    int pos = 0; for (int i = 0; i < 8192; ++i) if (im.l[(size_t) i] > 0.5f) pos = i;
    CHECK (pos - 500 == c3.getLatencySamples(), "all modules off: impulse comes out exactly at the reported latency (%d)", pos - 500);

    // fuzz: random parameters every block, noise + tone
    VocalChain c4; c4.prepare (FS, 128, 2);
    std::normal_distribution<float> nd (0, 0.3f);
    bool ok = true; float fpk = 0;
    for (int blk = 0; blk < 20000; ++blk)
    {
        ChainParams r = uziDefaults();
        r.pitch.speedMs = 400 * u (rng); r.pitch.character = u (rng); r.pitch.humanize = u (rng); r.pitch.transpose = -12 + 24 * u (rng);
        r.pitch.formant = -3 + 9 * u (rng); r.pitch.key = (int) (u (rng) * 11.99f); r.pitch.scale = (int) (u (rng) * 9.99f);
        for (auto& b : r.eq.bands) { b.freq = 20 + 19000 * u (rng); b.gainDb = -18 + 36 * u (rng); b.q = 0.1f + 9.9f * u (rng); }
        r.eq.highCutHz = 2000 + 19000 * u (rng); r.eq.highCutSlope = (int) (u (rng) * 2.99f); r.eq.lowCutSlope = (int) (u (rng) * 2.99f);
        r.comp.ratio = 1 + 19 * u (rng); r.comp.attackMs = 0.1f + 100 * u (rng); r.comp.releaseMs = 10 + 990 * u (rng);
        r.deess.freqHz = 2000 + 10000 * u (rng); r.deess.intensity = u (rng);
        r.sat.driveDb = 24 * u (rng); r.dly.feedback = 0.95f * u (rng); r.dly.sync = u (rng) > 0.5f; r.dly.timeMs = 1 + 1999 * u (rng);
        r.dly.mode = (int) (u (rng) * 2.99f); r.rev.decayS = 0.3f + 14.7f * u (rng); r.rev.type = (int) (u (rng) * 2.99f);
        r.dbl.detune = 30 * u (rng); r.dbl.delayMs = 5 + 35 * u (rng);
        if (blk % 50 == 0) c4.setParams (r);
        float l[128], rr[128];
        for (int k = 0; k < 128; ++k) { l[k] = nd (rng) * (blk % 300 < 150 ? 1.0f : 0.0f) + 0.2f * (float) std::sin (k * 0.05); rr[k] = l[k]; }
        float* ch[2] = { l, rr };
        c4.process (ch, 2, 128);
        for (int k = 0; k < 128; ++k) { ok &= std::isfinite (l[k]) && std::isfinite (rr[k]); fpk = std::max (fpk, std::abs (l[k])); }
    }
    CHECK (ok && fpk < 30.0f, "fuzz: 20 000 blocks of random settings, no NaN/Inf (peak %.1f)", fpk);
}

int main()
{
    std::printf ("ULTIMATE VOCAL - Melodic Edition : DSP test suite\n");
    testEQ(); testCompressor(); testDeEsser(); testSaturation(); testReverb();
    testDelay(); testDoubler(); testPitch(); testLive(); testChain();
    std::printf ("\nRESULT: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
