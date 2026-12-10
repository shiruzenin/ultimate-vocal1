// ============================================================================
//  ULTIMATE VOCAL - verification of the COMPILED plugin (runs on Windows CI)
//
//  Loads the built "Ultimate Vocal.vst3" through JUCE's VST3 host (the same
//  kind of loading REAPER does) and checks, with measurements:
//    1. every effect really changes the sound the way it should
//    2. the Uzi presets load their values and each one sounds different
//    3. all parameters are saved and restored (VST3 state)
//    4. latency: Studio vs Live mode, reported AND measured
//    5. tempo sync, MIDI target, editor, CPU
//  It also renders screenshots of the interface and exports the presets.
//  usage: uv_host_test <outputDir> [path/to/Ultimate Vocal.vst3]
// ============================================================================
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "dsp/Svf.h"

using namespace uv;

static int fails = 0, passes = 0;
static juce::String report;
static void out (const juce::String& s) { std::printf ("%s", s.toRawUTF8()); std::fflush (stdout); report << s; }
#define CHECK(c, ...) do { char _b[512]; std::snprintf (_b, sizeof (_b), __VA_ARGS__); const bool _ok = (c); \
    if (_ok) ++passes; else ++fails; out (juce::String (_ok ? "  [ OK ] " : "  [FAIL] ") + juce::String (_b) + "\n"); } while (0)
static void section (const char* s) { out (juce::String ("\n== ") + s + " ==\n"); }

constexpr double FS = 48000.0;
constexpr int BS = 512;
using Sig = std::function<float (int64_t)>;   // mono test signal, sample index -> value

// ---------------------------------------------------------------- signals
static Sig voice (double f0, float level = 0.25f)
{
    auto ph = std::make_shared<double> (0.0);
    return [=] (int64_t) mutable
    {
        *ph += f0 / FS; *ph -= std::floor (*ph);
        double s = 0; for (int k = 1; k * f0 < 16000.0; ++k) s += std::sin (juce::MathConstants<double>::twoPi * k * *ph) / (k * k);
        return (float) (level * s);
    };
}
static Sig sine (double f, float amp)
{
    return [=] (int64_t n) { return amp * (float) std::sin (juce::MathConstants<double>::twoPi * f * (double) n / FS); };
}
static Sig noise (float amp, uint32_t seed = 1)
{
    auto rng = std::make_shared<juce::Random> ((juce::int64) seed);
    return [=] (int64_t) { return amp * (rng->nextFloat() * 2.0f - 1.0f); };
}
static Sig gate (Sig s, double fromSec, double toSec)
{
    return [=] (int64_t n) { const double t = (double) n / FS; const float v = s (n); return (t >= fromSec && t < toSec) ? v : 0.0f; };
}

struct Stereo { std::vector<float> l, r; };

// ---------------------------------------------------------------- analysis
static double rmsDb (const std::vector<float>& x, size_t from, size_t n)
{
    double s = 0; n = std::min (n, x.size() - from);
    for (size_t i = from; i < from + n; ++i) s += (double) x[i] * x[i];
    return 10.0 * std::log10 (s / (double) std::max<size_t> (1, n) + 1e-30);
}
static std::vector<float> filt (const std::vector<float>& x, dsp::Svf::Type t, float f)
{
    dsp::Svf a, b; a.setType (t); b.setType (t); a.setParams (FS, f, 0.7071f); b.setParams (FS, f, 0.7071f);
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); ++i) y[i] = b.process (a.process (x[i]));
    return y;
}
static double yinPitch (const std::vector<float>& x, size_t from, int len)
{
    const int tauMax = len / 2, W = len - tauMax;
    if (from + (size_t) len >= x.size()) return -1;
    std::vector<double> d ((size_t) tauMax + 1), c ((size_t) tauMax + 1, 1.0);
    for (int t = 1; t <= tauMax; ++t) { double s = 0; for (int j = 0; j < W; ++j) { double q = x[from + (size_t) j] - x[from + (size_t) (j + t)]; s += q * q; } d[(size_t) t] = s; }
    double run = 0; for (int t = 1; t <= tauMax; ++t) { run += d[(size_t) t]; c[(size_t) t] = d[(size_t) t] * t / run; }
    for (int t = 30; t < tauMax - 1; ++t) if (c[(size_t) t] < 0.12) { while (t + 1 < tauMax && c[(size_t) t + 1] < c[(size_t) t]) ++t;
        const double a = c[(size_t) t - 1], b = c[(size_t) t], e = c[(size_t) t + 1]; return FS / (t + 0.5 * (a - e) / (a - 2 * b + e)); }
    return -1;
}
static double goertzelDb (const std::vector<float>& x, size_t from, size_t n, double f)
{
    const double w = juce::MathConstants<double>::twoPi * f / FS, cw = 2.0 * std::cos (w);
    double s1 = 0, s2 = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (double) i / (double) (n - 1));
        const double s0 = x[from + i] * win + cw * s1 - s2; s2 = s1; s1 = s0;
    }
    return 10.0 * std::log10 (s1 * s1 + s2 * s2 - cw * s1 * s2 + 1e-30);
}
static double cents (double f, double ref) { return 1200.0 * std::log2 (f / ref); }
static size_t onset (const std::vector<float>& x, size_t from, float thr)
{
    for (size_t i = from; i < x.size(); ++i) if (std::abs (x[i]) > thr) return i;
    return x.size();
}

struct FakePlayHead final : juce::AudioPlayHead
{
    double bpm = 140.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setIsPlaying (playing); return p; }
};

// ============================================================================
//  Host wrapper: drives either the hosted VST3 or the in-process processor
// ============================================================================
struct Host
{
    juce::AudioProcessor& proc;
    UltimateVocalProcessor reference;   // gives ids, ranges and the parameter order
    FakePlayHead playHead;
    juce::MidiBuffer midi;

    explicit Host (juce::AudioProcessor& p) : proc (p)
    {
        proc.setPlayHead (&playHead);
        proc.setPlayConfigDetails (2, 2, FS, BS);
        proc.prepareToPlay (FS, BS);
    }
    int indexOf (const juce::String& id)
    {
        auto& ps = reference.getParameters();
        for (int i = 0; i < ps.size(); ++i)
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (ps[i])) if (rp->getParameterID() == id) return i;
        jassertfalse; return -1;
    }
    juce::AudioProcessorParameter* hosted (const juce::String& id) { return proc.getParameters()[indexOf (id)]; }
    juce::RangedAudioParameter* ref (const juce::String& id) { return dynamic_cast<juce::RangedAudioParameter*> (reference.getParameters()[indexOf (id)]); }
    void set (const juce::String& id, float real)
    {
        auto* p = hosted (id);
        p->beginChangeGesture(); p->setValueNotifyingHost (ref (id)->convertTo0to1 (real)); p->endChangeGesture();
    }
    float get (const juce::String& id) { return ref (id)->convertFrom0to1 (hosted (id)->getValue()); }

    void allOff()
    {
        for (auto id : { "pitch_on", "eq_on", "comp_on", "deess_on", "sat_on", "dbl_on", "dly_on", "rev_on" }) set (id, 0.0f);
    }
    Stereo render (Sig sig, double seconds, bool stereoInput = false, Sig sigR = nullptr)
    {
        juce::AudioBuffer<float> buf (2, BS);
        Stereo o;
        const int64_t total = (int64_t) (seconds * FS);
        for (int64_t pos = 0; pos < total; pos += BS)
        {
            for (int i = 0; i < BS; ++i)
            {
                const float v = sig (pos + i);
                buf.setSample (0, i, v);
                buf.setSample (1, i, stereoInput && sigR ? sigR (pos + i) : v);
            }
            proc.processBlock (buf, midi);
            midi.clear();
            for (int i = 0; i < BS; ++i) { o.l.push_back (buf.getSample (0, i)); o.r.push_back (buf.getSample (1, i)); }
        }
        return o;
    }
    void settle() { render ([] (int64_t) { return 0.0f; }, 0.3); juce::MessageManager::getInstance()->runDispatchLoopUntil (50); }
    /** like stopping / restarting playback: clears every tail and internal state */
    void restart() { proc.releaseResources(); proc.prepareToPlay (FS, BS); juce::MessageManager::getInstance()->runDispatchLoopUntil (50); }
};

static bool finiteAndSane (const Stereo& s, float& peak)
{
    peak = 0; bool ok = true;
    for (size_t i = 0; i < s.l.size(); ++i) { ok &= std::isfinite (s.l[i]) && std::isfinite (s.r[i]); peak = std::max (peak, std::max (std::abs (s.l[i]), std::abs (s.r[i]))); }
    return ok;
}

// ============================================================================
static void testEffects (Host& h)
{
    section ("1. EVERY EFFECT REALLY PROCESSES THE SOUND (compiled VST3)");
    const size_t from = (size_t) (1.0 * FS);

    // ---- PITCH
    h.proc.setCurrentProgram (0); h.allOff();
    h.set ("pitch_key", 9); h.set ("pitch_scale", 2); h.set ("pitch_speed", 0); h.set ("pitch_character", 100);
    h.set ("pitch_humanize", 0); h.set ("pitch_formant", 0); h.settle();
    auto off = h.render (voice (452.0), 2.0);
    h.set ("pitch_on", 1); h.settle();
    auto on = h.render (voice (452.0), 2.0);
    const double fOff = yinPitch (off.l, from, 4096), fOn = yinPitch (on.l, from, 4096);
    CHECK (std::abs (cents (fOn, 440.0)) < 3.0 && std::abs (cents (fOff, 452.0)) < 3.0,
           "PITCH      off: %.1f Hz -> on: %.2f Hz (A4 = 440, A minor)", fOff, fOn);

    // ---- EQ (air shelf +12 dB, low cut 300 Hz 48 dB/oct)
    h.allOff();
    for (int b = 0; b < 8; ++b) h.set (bandId (b, "gain"), 0.0f);
    h.set ("eq_b8_freq", 8000.0f); h.set ("eq_b8_gain", 12.0f); h.set ("eq_lowcut", 300.0f); h.set ("eq_lowcut_slope", 2);
    h.settle();
    off = h.render (noise (0.2f), 2.0);
    h.set ("eq_on", 1); h.settle();
    on = h.render (noise (0.2f), 2.0);
    const double hiGain = rmsDb (filt (on.l, dsp::Svf::Type::highPass, 12000), from, 48000) - rmsDb (filt (off.l, dsp::Svf::Type::highPass, 12000), from, 48000);
    const double loGain = rmsDb (filt (on.l, dsp::Svf::Type::lowPass, 80), from, 48000) - rmsDb (filt (off.l, dsp::Svf::Type::lowPass, 80), from, 48000);
    CHECK (hiGain > 9.0 && loGain < -25.0, "EQ         air shelf: %+.1f dB above 12 kHz | low cut: %+.1f dB below 80 Hz", hiGain, loGain);

    // ---- COMPRESSOR
    h.allOff();
    h.set ("comp_thresh", -30); h.set ("comp_ratio", 8); h.set ("comp_attack", 1); h.set ("comp_release", 100); h.set ("comp_makeup", 0);
    h.settle();
    off = h.render (sine (1000, 0.5f), 1.5);
    h.set ("comp_on", 1); h.settle();
    on = h.render (sine (1000, 0.5f), 1.5);
    const double red = rmsDb (on.l, from, 24000) - rmsDb (off.l, from, 24000);
    CHECK (red < -15.0, "COMPRESSOR -6 dBFS sine, threshold -30 dB, 8:1 -> level %+.1f dB", red);

    // ---- DE-ESSER
    h.allOff(); h.set ("deess_freq", 6500); h.set ("deess_amount", 100); h.settle();
    auto ess = [] { auto t = sine (300, 0.3f); auto n = noise (0.15f, 7); dsp::Svf bp; bp.setType (dsp::Svf::Type::bandPass); bp.setParams (FS, 7000.0f, 1.2f);
                    auto bpp = std::make_shared<dsp::Svf> (bp);
                    return Sig ([=] (int64_t i) mutable { const float s = bpp->process (n (i)); return t (i) + (((i / 12000) % 2 == 1) ? s : 0.0f); }); };
    off = h.render (ess(), 2.0);
    h.set ("deess_on", 1); h.settle();
    on = h.render (ess(), 2.0);
    const size_t burst = (size_t) (1.0 * FS) + 12000 + 2000;   // inside a burst
    const double sib = rmsDb (filt (on.l, dsp::Svf::Type::highPass, 5000), burst, 8000) - rmsDb (filt (off.l, dsp::Svf::Type::highPass, 5000), burst, 8000);
    const size_t calm = (size_t) (1.0 * FS) + 2000;          // tone only
    const double body = rmsDb (on.l, calm, 8000) - rmsDb (off.l, calm, 8000);
    CHECK (sib < -6.0 && std::abs (body) < 1.0, "DE-ESSER   sibilance %+.1f dB, voice body %+.2f dB", sib, body);

    // ---- SATURATION
    h.allOff(); h.set ("sat_drive", 18); h.set ("sat_character", 50); h.set ("sat_mix", 100); h.settle();
    off = h.render (sine (220, 0.3f), 1.5);
    h.set ("sat_on", 1); h.settle();
    on = h.render (sine (220, 0.3f), 1.5);
    auto thd = [&] (const Stereo& s) { double hs = 0; for (int k = 2; k <= 7; ++k) hs += std::pow (10.0, goertzelDb (s.l, from, 16384, 220.0 * k) / 10.0);
                                        return 10.0 * std::log10 (hs + 1e-30) - goertzelDb (s.l, from, 16384, 220.0); };
    CHECK (thd (on) > thd (off) + 20.0, "SATURATION harmonics: %.1f dB -> %.1f dB (THD)", thd (off), thd (on));

    // ---- DOUBLER
    h.allOff(); h.set ("dbl_mix", 60); h.set ("dbl_width", 100); h.set ("dbl_detune", 12); h.settle();
    auto sideMid = [&] (const Stereo& s) { double m = 0, d = 0; for (size_t i = from; i < s.l.size(); ++i) { const double a = s.l[i] + s.r[i], b = s.l[i] - s.r[i]; m += a * a; d += b * b; }
                                            return 10.0 * std::log10 (d / (m + 1e-30) + 1e-30); };
    off = h.render (voice (220.0), 2.0);
    h.set ("dbl_on", 1); h.settle();
    on = h.render (voice (220.0), 2.0);
    CHECK (sideMid (on) > -16.0 && sideMid (off) < -100.0, "DOUBLER    mono voice stereo width (side/mid): %.0f dB -> %.1f dB", sideMid (off), sideMid (on));

    // ---- DELAY (synced to the host tempo: 140 BPM, 1/4 note = 428.6 ms)
    h.allOff(); h.set ("dly_sync", 1); h.set ("dly_div", 8); h.set ("dly_feedback", 50); h.set ("dly_mix", 50);
    h.set ("dly_duck", 0); h.set ("dly_mode", 0); h.set ("dly_tone", 100); h.settle();
    const int lat = h.proc.getLatencySamples();
    auto click = gate (noise (0.8f, 3), 0.1, 0.105);
    h.set ("dly_on", 1); h.settle();
    on = h.render (click, 1.6);
    auto peakIn = [] (const std::vector<float>& v, size_t a, size_t b) { size_t p = a; float m = 0; for (size_t i = a; i < std::min (b, v.size()); ++i) if (std::abs (v[i]) > m) { m = std::abs (v[i]); p = i; } return std::make_pair (p, m); };
    const double q = 60.0 / 140.0 * FS, t0 = 0.1 * FS + lat;
    const auto e1 = peakIn (on.l, (size_t) (t0 + 0.5 * q), (size_t) (t0 + 1.5 * q));
    const auto e2 = peakIn (on.r, (size_t) (t0 + 1.5 * q), (size_t) (t0 + 2.5 * q));
    const double ms1 = ((double) e1.first - t0) / FS * 1000.0, ms2 = ((double) e2.first - t0) / FS * 1000.0;
    CHECK (std::abs (ms1 - 428.6) < 8.0 && std::abs (ms2 - 857.1) < 10.0 && e1.second > 0.05f,
           "DELAY      tempo 140 BPM: echo L at %.1f ms, ping-pong R at %.1f ms (expected 428.6 / 857.1)", ms1, ms2);

    // ---- REVERB (tail after a noise burst)
    h.allOff(); h.set ("rev_type", 1); h.set ("rev_decay", 3.0f); h.set ("rev_mix", 50); h.set ("rev_predelay", 10); h.settle();
    auto burstSig = gate (noise (0.5f, 9), 0.1, 0.3);
    off = h.render (burstSig, 1.5);
    h.set ("rev_on", 1); h.settle();
    on = h.render (burstSig, 1.5);
    const size_t tail = (size_t) (0.3 * FS + lat + 0.2 * FS);
    const double tailOn = rmsDb (on.l, tail, 24000), tailOff = rmsDb (off.l, tail, 24000);
    CHECK (tailOn > -40.0 && tailOn > tailOff + 60.0, "REVERB     tail 200-700 ms after the sound: %.0f dB -> %.1f dB", tailOff, tailOn);
    for (auto type : { 0, 2 })
    {
        h.set ("rev_type", (float) type); h.settle();
        on = h.render (burstSig, 1.5);
        CHECK (rmsDb (on.l, tail, 12000) > -45.0, "REVERB     %s algorithm produces a tail (%.1f dB)", type == 0 ? "Room " : "Plate", rmsDb (on.l, tail, 12000));
    }

    // ---- MIDI target through the VST3 note events
    h.proc.setCurrentProgram (0); h.allOff();
    h.set ("pitch_on", 1); h.set ("pitch_speed", 0); h.set ("pitch_character", 100); h.set ("pitch_formant", 0); h.set ("pitch_midi", 1);
    h.settle();
    h.midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0);
    h.midi.addEvent (juce::MidiMessage::noteOn (1, 71, (juce::uint8) 100), 0);
    on = h.render (voice (470.0), 2.0);
    const double fm = yinPitch (on.l, from, 4096);
    CHECK (std::abs (cents (fm, 493.88)) < 6.0, "MIDI       notes E4 + B4 sent to the plugin: 470 Hz voice -> %.1f Hz (B4)", fm);
    h.midi.addEvent (juce::MidiMessage::allNotesOff (1), 0); h.render (voice (470.0), 0.1);
    h.set ("pitch_midi", 0);
}

// ============================================================================
static void testPresets (Host& h)
{
    section ("2. UZI PRESETS (loaded through the host's program list)");
    h.set ("pitch_key", 1); h.set ("pitch_scale", 2);    // C# minor
    const auto& fp = PresetManager::factory();
    std::vector<std::vector<float>> renders;
    for (int i = 0; i < (int) fp.size(); ++i)
    {
        h.proc.setCurrentProgram (i);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        int wrong = 0;
        for (auto& [id, v] : fp[(size_t) i].values)
            if (std::abs (h.get (id) - v) > 0.02f * std::max (1.0f, std::abs (v))) ++wrong;
        // melodic phrase in C# minor with off-key notes
        Sig phrase = [ph = std::make_shared<double> (0.0)] (int64_t n) mutable
        {
            const double notes[] = { 277.2 * 1.02, 311.1 * 0.98, 329.6 * 1.03, 370.0, 415.3 * 0.97, 370.0 };
            const double t = (double) n / FS;
            const double f = notes[(int) (t * 3.0) % 6] * std::pow (2.0, 0.25 * std::sin (t * 34.0) / 12.0);
            *ph += f / FS; *ph -= std::floor (*ph);
            double s = 0; for (int k = 1; k * f < 16000.0; ++k) s += std::sin (juce::MathConstants<double>::twoPi * k * *ph) / (k * k);
            return (float) (((int) (t * 3.0) % 6 == 5 && std::fmod (t * 3.0, 1.0) > 0.7) ? 0.0 : 0.22 * s);
        };
        auto o = h.render (phrase, 3.0);
        float pk = 0; const bool fin = finiteAndSane (o, pk);
        renders.push_back (std::vector<float> (o.l.begin() + (long) FS, o.l.end()));
        const bool keyKept = juce::roundToInt (h.get ("pitch_key")) == 1 && juce::roundToInt (h.get ("pitch_scale")) == 2;
        CHECK (h.proc.getProgramName (i) == fp[(size_t) i].name && wrong == 0 && fin && pk > 0.05f && pk < 1.5f && keyKept,
               "%-15s %2d values applied, %d wrong | output peak %.2f | key C# minor kept",
               fp[(size_t) i].name.toRawUTF8(), (int) fp[(size_t) i].values.size(), wrong, pk);
    }
    // the Uzi presets must really sound different from each other
    int distinct = 0, pairs = 0;
    for (size_t a = 0; a < 5; ++a)
        for (size_t b = a + 1; b < 5; ++b)
        {
            double d = 0, e = 0;
            for (size_t k = 0; k < renders[a].size(); ++k) { const double x = renders[a][k] - renders[b][k]; d += x * x; e += (double) renders[a][k] * renders[a][k]; }
            ++pairs; if (10.0 * std::log10 (d / (e + 1e-30)) > -10.0) ++distinct;
        }
    CHECK (distinct == pairs, "the 5 Uzi presets produce 5 clearly different sounds (%d / %d pairs differ)", distinct, pairs);
}

// ============================================================================
static void testState (juce::AudioPluginFormatManager& fm, const juce::PluginDescription& d, Host& h)
{
    section ("3. PARAMETERS ARE SAVED AND RESTORED (VST3 project state)");
    juce::Random rng (1234);
    h.proc.setCurrentProgram (3);
    auto& ps = h.proc.getParameters();
    const int n = h.reference.getParameters().size();
    for (int i = 0; i < n; ++i)
        if (rng.nextFloat() < 0.5f) { ps[i]->beginChangeGesture(); ps[i]->setValueNotifyingHost (rng.nextFloat()); ps[i]->endChangeGesture(); }
    h.render (voice (300.0), 0.2);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    juce::MemoryBlock mb; h.proc.getStateInformation (mb);

    juce::String err;
    auto fresh = fm.createPluginInstance (d, FS, BS, err);
    CHECK (fresh != nullptr, "second instance created (as when REAPER reopens the project)");
    if (! fresh) return;
    fresh->setStateInformation (mb.getData(), (int) mb.getSize());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    // compare real values (choices / switches are compared after the plugin's own rounding)
    int diffs = 0;
    for (int i = 0; i < n; ++i)
    {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (h.reference.getParameters()[i]);
        const auto range = r->getNormalisableRange();
        const float va = r->convertFrom0to1 (ps[i]->getValue()), vb = r->convertFrom0to1 (fresh->getParameters()[i]->getValue());
        if (std::abs (va - vb) > 1e-4f * (range.end - range.start))
        {
            ++diffs;
            out ("     differs: " + ps[i]->getName (40) + " " + juce::String (va) + " / " + juce::String (vb) + "\n");
        }
    }
    CHECK (diffs == 0, "%d parameters randomised, state %d bytes, restored in a new instance: %d differences", n, (int) mb.getSize(), diffs);
    // pluginval-style: change ONE parameter to a random value, restore the state on
    // the same instance, the parameter must come back (switches included)
    {
        h.playHead.playing = false;                 // transport stopped, like pluginval / editing a project
        h.render (voice (300.0), 0.05);
        juce::MemoryBlock snap; h.proc.getStateInformation (snap);
        int bad = 0;
        for (int i = 0; i < n; ++i)
        {
            const float original = ps[i]->getValue();
            ps[i]->setValue (rng.nextFloat());
            h.proc.setStateInformation (snap.getData(), (int) snap.getSize());
            if (std::abs (ps[i]->getValue() - original) > 0.1f)
            {
                ++bad;
                out ("     not restored: " + ps[i]->getName (40) + " " + juce::String (ps[i]->getValue()) + " instead of " + juce::String (original) + "\n");
            }
        }
        CHECK (bad == 0, "each of the %d parameters changed then restored on the same instance: %d not restored", n, bad);
        h.playHead.playing = true;
    }
    // the restored instance must also SOUND the same
    Host h2 (*fresh);
    h.restart(); h2.restart();     // both start playback from the beginning, as after reopening a project
    auto a = h.render (voice (330.0), 1.5), b = h2.render (voice (330.0), 1.5);
    double dd = 0, e = 0;
    for (size_t i = (size_t) FS; i < a.l.size(); ++i) { dd += (a.l[i] - b.l[i]) * (a.l[i] - b.l[i]); e += a.l[i] * a.l[i]; }
    CHECK (10.0 * std::log10 (dd / (e + 1e-30) + 1e-30) < -30.0 || e < 1e-9, "restored instance sounds identical (difference %.1f dB)", 10.0 * std::log10 (dd / (e + 1e-30) + 1e-30));
    fresh->releaseResources();
}

// ============================================================================
static void testLatency (Host& h)
{
    section ("4. LATENCY (Studio for mixing, Live for recording)");
    h.proc.setCurrentProgram (0);
    h.set ("pitch_live", 0); h.settle();
    const int studio = h.proc.getLatencySamples();
    h.set ("pitch_live", 1);
    h.render (voice (300.0), 0.1);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);   // host receives kLatencyChanged
    const int live = h.proc.getLatencySamples();
    CHECK (studio > live && live > 0, "reported to the host: STUDIO %d samples (%.1f ms)  ->  LIVE %d samples (%.1f ms)",
           studio, studio / FS * 1000.0, live, live / FS * 1000.0);

    // measured: time between singing a note and hearing it, full Uzi chain on
    auto measure = [&] (bool liveMode)
    {
        h.set ("pitch_live", liveMode ? 1.0f : 0.0f); h.settle();
        h.restart();
        auto o = h.render (gate (voice (330.0, 0.3f), 0.5, 2.0), 1.2);
        std::vector<float> in ((size_t) (1.2 * FS)); auto g = gate (voice (330.0, 0.3f), 0.5, 2.0);
        for (size_t i = 0; i < in.size(); ++i) in[i] = g ((int64_t) i);
        return ((double) onset (o.l, (size_t) (0.4 * FS), 0.02f) - (double) onset (in, (size_t) (0.4 * FS), 0.02f)) / FS * 1000.0;
    };
    const double msStudio = measure (false), msLive = measure (true);
    CHECK (msLive >= 0.0 && msLive < 4.0, "measured with the full Uzi Melodic chain: STUDIO %.1f ms, LIVE %.2f ms", msStudio, msLive);
    h.set ("pitch_live", 1); h.settle();
    auto o = h.render (voice (452.0), 2.0);
    const double f = yinPitch (o.l, (size_t) FS, 4096);
    CHECK (std::abs (cents (f, 440.0)) < 6.0, "LIVE mode still tunes: 452 Hz -> %.2f Hz", f);
    h.set ("pitch_live", 0); h.render (voice (300.0), 0.1);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    CHECK (h.proc.getLatencySamples() == studio, "back to STUDIO: host latency updated to %d samples", h.proc.getLatencySamples());
}

// ============================================================================
static void testCpuAndEditor (Host& h, const juce::File& outDir)
{
    section ("5. PERFORMANCE AND INTERFACE");
    h.proc.setCurrentProgram (0); h.settle();
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    h.render (voice (300.0), 10.0);
    const double cpu = (juce::Time::getMillisecondCounterHiRes() - t0) / 10000.0 * 100.0;
    CHECK (cpu < 25.0, "CPU: full Uzi Melodic chain = %.1f %% of one core (48 kHz, 512 samples, test signal included)", cpu);

    std::unique_ptr<juce::AudioProcessorEditor> ed (h.proc.createEditorAndMakeActive());
    CHECK (ed != nullptr, "VST3 editor opens (%dx%d)", ed ? ed->getWidth() : 0, ed ? ed->getHeight() : 0);
    if (ed) { juce::MessageManager::getInstance()->runDispatchLoopUntil (300); ed.reset(); }

    // native rendering of the interface (fonts of this machine) -> PNG
    UltimateVocalProcessor p;
    p.setPlayConfigDetails (2, 2, FS, BS);
    p.prepareToPlay (FS, BS);
    std::unique_ptr<juce::AudioProcessorEditor> e2 (p.createEditorAndMakeActive());
    e2->setVisible (true);
    juce::AudioBuffer<float> buf (2, BS); juce::MidiBuffer m;
    auto v = voice (440.0);
    for (int b = 0; b < (int) (4.0 * FS / BS); ++b)
    {
        for (int i = 0; i < BS; ++i) { const double t = (b * BS + i) / FS; const float s = v (b * BS + i) * (std::fmod (t, 1.0) < 0.85 ? 1.0f : 0.0f); buf.setSample (0, i, s); buf.setSample (1, i, s); }
        p.processBlock (buf, m);
        if (b % 8 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (25);
    }
    for (const auto& shot : { std::make_pair (0, "ui_uzi_melodic.png"), std::make_pair (2, "ui_uzi_hyperpop.png") })
    {
        p.setCurrentProgram (shot.first);
        if (shot.first == 2) p.apvts.getParameter ("pitch_live")->setValueNotifyingHost (1.0f);
        for (int b = 0; b < 60; ++b) { p.processBlock (buf, m); if (b % 4 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (20); }
        auto img = e2->createComponentSnapshot (e2->getLocalBounds(), true, 1.0f);
        auto f = outDir.getChildFile (shot.second);
        f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat png; png.writeImageToStream (img, os);
        out ("     screenshot " + f.getFileName() + "\n");
    }
    e2.reset();
}

// ============================================================================
static void testInProcess()
{
    section ("0. PROCESSOR SELF-CHECK (in-process)");
    UltimateVocalProcessor p;
    p.setPlayConfigDetails (2, 2, FS, BS);
    p.prepareToPlay (FS, BS);
    CHECK (p.getParameters().size() >= 70, "%d automatable parameters, %d factory presets", p.getParameters().size(), p.getNumPrograms());
    // user preset file round trip
    const juce::String uname = "zz_selftest_tmp";
    p.apvts.getParameter ("sat_drive")->setValueNotifyingHost (p.apvts.getParameter ("sat_drive")->convertTo0to1 (13.0f));
    const bool saved = p.presets.saveUser (uname);
    p.apvts.getParameter ("sat_drive")->setValueNotifyingHost (0.0f);
    const bool loaded = p.presets.loadUser (uname);
    const float drive = p.apvts.getParameter ("sat_drive")->convertFrom0to1 (p.apvts.getParameter ("sat_drive")->getValue());
    p.presets.deleteUser (uname);
    CHECK (saved && loaded && std::abs (drive - 13.0f) < 0.01f, "user preset SAVE / load in %s", p.presets.getUserFolder().getFullPathName().toRawUTF8());
    // mono track
    UltimateVocalProcessor m;
    juce::AudioProcessor::BusesLayout lay; lay.inputBuses.add (juce::AudioChannelSet::mono()); lay.outputBuses.add (juce::AudioChannelSet::stereo());
    CHECK (m.setBusesLayout (lay), "mono track input -> stereo output supported");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1]))
                                      : juce::File::getCurrentWorkingDirectory());
    outDir.createDirectory();
#ifdef UV_VST3_PATH
    juce::String vst3 = UV_VST3_PATH;
#else
    juce::String vst3;
#endif
    if (argc > 2) vst3 = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[2])).getFullPathName();

    out ("ULTIMATE VOCAL - Melodic Edition : verification report\n");
    out ("System : " + juce::SystemStats::getOperatingSystemName() + " | " + juce::SystemStats::getCpuModel()
         + " | " + juce::String (juce::SystemStats::getNumCpus()) + " cores\n");
    out ("Date   : " + juce::Time::getCurrentTime().toString (true, true) + "\n");
    out ("Plugin : " + vst3 + "\n");

    testInProcess();

    juce::AudioPluginFormatManager fm;
    fm.addFormat (std::make_unique<juce::VST3PluginFormat>());
    juce::OwnedArray<juce::PluginDescription> types;
    for (auto* f : fm.getFormats()) f->findAllTypesForFile (types, vst3);
    section ("LOADING THE COMPILED VST3");
    CHECK (types.size() == 1, "%d plugin found in the bundle: %s by %s (%s)", types.size(),
           types.isEmpty() ? "-" : types[0]->name.toRawUTF8(), types.isEmpty() ? "-" : types[0]->manufacturerName.toRawUTF8(),
           types.isEmpty() ? "-" : types[0]->category.toRawUTF8());
    if (! types.isEmpty())
    {
        juce::String err;
        auto inst = fm.createPluginInstance (*types[0], FS, BS, err);
        CHECK (inst != nullptr, "instance created %s", err.toRawUTF8());
        if (inst)
        {
            {
                Host h (*inst);
                CHECK (inst->getParameters().size() >= h.reference.getParameters().size(), "%d parameters visible to the host, %d programs",
                       inst->getParameters().size(), inst->getNumPrograms());
                bool namesOk = true;
                for (int i = 0; i < h.reference.getParameters().size(); ++i)
                    namesOk &= inst->getParameters()[i]->getName (64) == h.reference.getParameters()[i]->getName (64);
                CHECK (namesOk, "parameter order and names match the source");
                testEffects (h);
                testPresets (h);
                testState (fm, *types[0], h);
                testLatency (h);
                testCpuAndEditor (h, outDir);
            }
            inst->releaseResources();
        }
    }
    UltimateVocalProcessor p;
    p.presets.exportFactoryTo (outDir.getChildFile ("Presets"));
    out ("\nRESULT: " + juce::String (passes) + " passed, " + juce::String (fails) + " failed\n");
    outDir.getChildFile ("TEST_REPORT.txt").replaceWithText (report);
    return fails == 0 ? 0 : 1;
}
