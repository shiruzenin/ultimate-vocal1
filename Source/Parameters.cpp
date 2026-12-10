#include "Parameters.h"

namespace uv
{
// ----------------------------------------------------------------------------
//  Defaults = "Uzi Melodic": very autotuned but musical, bright, airy, wide.
// ----------------------------------------------------------------------------
const std::vector<FloatSpec>& floatSpecs()
{
    static const std::vector<FloatSpec> s = {
        // global
        { "in_gain",  "Input Gain",  -24.0f, 24.0f, 0.0f, 0.0f, 0.0f, Unit::db },
        { "out_gain", "Output Gain", -24.0f, 12.0f, 0.0f, 0.0f, 0.0f, Unit::db },
        // pitch
        { "pitch_speed",     "Retune Speed", 0.0f, 400.0f, 6.0f,  40.0f, 0.0f, Unit::ms },
        { "pitch_amount",    "Amount",       0.0f, 100.0f, 100.0f, 0.0f, 0.0f, Unit::percent },
        { "pitch_humanize",  "Humanize",     0.0f, 100.0f, 15.0f,  0.0f, 0.0f, Unit::percent },
        { "pitch_character", "Character",    0.0f, 100.0f, 75.0f,  0.0f, 0.0f, Unit::percent },
        { "pitch_formant",   "Formant",      -3.0f, 6.0f,  0.5f,   0.0f, 0.0f, Unit::semis },
        { "pitch_transpose", "Transpose",    -12.0f, 12.0f, 0.0f,  0.0f, 1.0f, Unit::semis },
        // EQ cuts
        { "eq_lowcut",  "Low Cut",  20.0f, 1000.0f, 110.0f, 150.0f, 0.0f, Unit::hz },
        { "eq_highcut", "High Cut", 2000.0f, 20000.0f, 20000.0f, 9000.0f, 0.0f, Unit::hz },
        // EQ bands (freq / gain / q)  -> filled below
        // compressor
        { "comp_thresh",  "Threshold", -60.0f, 0.0f, -22.0f, 0.0f, 0.0f, Unit::db },
        { "comp_ratio",   "Ratio",     1.0f, 20.0f, 4.0f, 4.0f, 0.0f, Unit::ratio },
        { "comp_attack",  "Attack",    0.1f, 100.0f, 5.0f, 10.0f, 0.0f, Unit::ms },
        { "comp_release", "Release",   10.0f, 1000.0f, 90.0f, 150.0f, 0.0f, Unit::ms },
        { "comp_makeup",  "Makeup",    0.0f, 24.0f, 6.0f, 0.0f, 0.0f, Unit::db },
        // de-esser
        { "deess_freq",   "Frequency", 2000.0f, 12000.0f, 6500.0f, 6000.0f, 0.0f, Unit::hz },
        { "deess_amount", "Intensity", 0.0f, 100.0f, 55.0f, 0.0f, 0.0f, Unit::percent },
        // saturation
        { "sat_drive",     "Drive",     0.0f, 24.0f, 5.0f, 0.0f, 0.0f, Unit::db },
        { "sat_character", "Character", 0.0f, 100.0f, 75.0f, 0.0f, 0.0f, Unit::percent },
        { "sat_mix",       "Mix",       0.0f, 100.0f, 35.0f, 0.0f, 0.0f, Unit::percent },
        // doubler
        { "dbl_mix",    "Mix",    0.0f, 100.0f, 30.0f, 0.0f, 0.0f, Unit::percent },
        { "dbl_width",  "Width",  0.0f, 100.0f, 85.0f, 0.0f, 0.0f, Unit::percent },
        { "dbl_detune", "Detune", 0.0f, 30.0f, 8.0f, 0.0f, 0.0f, Unit::cents },
        { "dbl_delay",  "Delay",  5.0f, 40.0f, 18.0f, 0.0f, 0.0f, Unit::ms },
        // delay
        { "dly_time",     "Time",     1.0f, 2000.0f, 375.0f, 300.0f, 0.0f, Unit::ms },
        { "dly_feedback", "Feedback", 0.0f, 95.0f, 32.0f, 0.0f, 0.0f, Unit::percent },
        { "dly_mix",      "Mix",      0.0f, 100.0f, 18.0f, 0.0f, 0.0f, Unit::percent },
        { "dly_width",    "Width",    0.0f, 100.0f, 100.0f, 0.0f, 0.0f, Unit::percent },
        { "dly_tone",     "Tone",     0.0f, 100.0f, 50.0f, 0.0f, 0.0f, Unit::percent },
        { "dly_duck",     "Duck",     0.0f, 100.0f, 55.0f, 0.0f, 0.0f, Unit::percent },
        // reverb
        { "rev_decay",    "Decay",     0.3f, 15.0f, 2.8f, 2.5f, 0.0f, Unit::sec },
        { "rev_predelay", "Pre-Delay", 0.0f, 250.0f, 30.0f, 60.0f, 0.0f, Unit::ms },
        { "rev_tone",     "Tone",      0.0f, 100.0f, 65.0f, 0.0f, 0.0f, Unit::percent },
        { "rev_mix",      "Mix",       0.0f, 100.0f, 20.0f, 0.0f, 0.0f, Unit::percent },
    };
    static const std::vector<FloatSpec> withBands = []
    {
        std::vector<FloatSpec> v = s;
        // Uzi Melodic EQ: clean the low-mids, presence, shimmer, lots of air
        static const float f[8] = { 180.0f, 320.0f, 650.0f, 1800.0f, 3200.0f, 5500.0f, 8500.0f, 11000.0f };
        static const float g[8] = { -1.5f, -3.0f, -1.5f, 0.0f, 2.5f, 1.0f, 1.5f, 5.0f };
        static const float q[8] = { 0.7f, 1.2f, 1.5f, 1.0f, 0.9f, 1.2f, 0.8f, 0.7f };
        static const char* names[8][3] = {
            { "Band 1 Freq", "Band 1 Gain", "Band 1 Q" }, { "Band 2 Freq", "Band 2 Gain", "Band 2 Q" },
            { "Band 3 Freq", "Band 3 Gain", "Band 3 Q" }, { "Band 4 Freq", "Band 4 Gain", "Band 4 Q" },
            { "Band 5 Freq", "Band 5 Gain", "Band 5 Q" }, { "Band 6 Freq", "Band 6 Gain", "Band 6 Q" },
            { "Band 7 Freq", "Band 7 Gain", "Band 7 Q" }, { "Band 8 Freq", "Band 8 Gain", "Band 8 Q" } };
        static std::array<std::string, 24> ids;   // static storage keeps the c-strings alive
        for (int b = 0; b < 8; ++b)
        {
            ids[(size_t) (b * 3 + 0)] = bandId (b, "freq").toStdString(); const char* fid = ids[(size_t) (b * 3 + 0)].c_str();
            ids[(size_t) (b * 3 + 1)] = bandId (b, "gain").toStdString(); const char* gid = ids[(size_t) (b * 3 + 1)].c_str();
            ids[(size_t) (b * 3 + 2)] = bandId (b, "q").toStdString();    const char* qid = ids[(size_t) (b * 3 + 2)].c_str();
            v.push_back ({ fid, names[b][0], 20.0f, 20000.0f, f[b], 1000.0f, 0.0f, Unit::hz });
            v.push_back ({ gid, names[b][1], -18.0f, 18.0f, g[b], 0.0f, 0.0f, Unit::db });
            v.push_back ({ qid, names[b][2], 0.1f, 10.0f, q[b], 1.0f, 0.0f, Unit::plain });
        }
        return v;
    }();
    return withBands;
}

const std::vector<ChoiceSpec>& choiceSpecs()
{
    static const std::vector<ChoiceSpec> c = [] {
        juce::StringArray scales;
        for (int i = 0; i < dsp::Scales::count; ++i) scales.add (dsp::Scales::name (i));
        juce::StringArray divs;
        for (int i = 0; i < dsp::Delay::numDivisions; ++i) divs.add (dsp::Delay::divisionNames()[i]);
        return std::vector<ChoiceSpec> {
            { "pitch_key",      "Key",            noteNames(), 9 },          // A
            { "pitch_scale",    "Scale",          scales, 2 },               // Minor
            { "eq_lowcut_slope",  "Low Cut Slope",  { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 1 },
            { "eq_highcut_slope", "High Cut Slope", { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 0 },
            { "dly_div",        "Division",       divs, 8 },                 // 1/4
            { "dly_mode",       "Delay Mode",     { "Ping-Pong", "Stereo", "Mono" }, 0 },
            { "rev_type",       "Reverb Type",    { "Room", "Hall", "Plate" }, 1 },
        };
    }();
    return c;
}

const std::vector<BoolSpec>& boolSpecs()
{
    static const std::vector<BoolSpec> b = {
        { "pitch_on", "Pitch On", true }, { "pitch_midi", "MIDI Target", false },
        { "pitch_live", "Live Mode (Low Latency)", false },
        { "eq_on", "EQ On", true }, { "comp_on", "Compressor On", true }, { "deess_on", "De-Esser On", true },
        { "sat_on", "Saturation On", true }, { "dbl_on", "Doubler On", true },
        { "dly_on", "Delay On", true }, { "dly_sync", "Delay Sync", true }, { "rev_on", "Reverb On", true },
    };
    return b;
}

float defaultValueFor (const juce::String& id)
{
    for (auto& f : floatSpecs())  if (id == f.id) return f.defV;
    for (auto& c : choiceSpecs()) if (id == c.id) return (float) c.defIndex;
    for (auto& b : boolSpecs())   if (id == b.id) return b.defV ? 1.0f : 0.0f;
    return std::numeric_limits<float>::quiet_NaN();
}

juce::String formatValue (float v, Unit u)
{
    switch (u)
    {
        case Unit::db:      return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB";
        case Unit::hz:      return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " Hz"
                                               : juce::String (v / 1000.0f, v < 10000.0f ? 2 : 1) + " kHz";
        case Unit::ms:      return v < 10.0f ? juce::String (v, 1) + " ms" : juce::String (juce::roundToInt (v)) + " ms";
        case Unit::sec:     return juce::String (v, 1) + " s";
        case Unit::percent: return juce::String (juce::roundToInt (v)) + " %";
        case Unit::semis:   return (v > 0.0f ? "+" : "") + juce::String (v, std::abs (v - std::round (v)) < 0.01f ? 0 : 1) + " st";
        case Unit::cents:   return juce::String (v, 1) + " ct";
        case Unit::ratio:   return juce::String (v, 1) + ":1";
        case Unit::plain:   return juce::String (v, 2);
    }
    return juce::String (v);
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& f : floatSpecs())
    {
        juce::NormalisableRange<float> r (f.minV, f.maxV, f.interval);
        if (f.skewCentre > 0.0f) r.setSkewForCentre (f.skewCentre);
        const Unit u = f.unit;
        auto attrs = juce::AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([u] (float v, int) { return formatValue (v, u); })
                        .withValueFromStringFunction ([] (const juce::String& t) { return t.retainCharacters ("-+.0123456789").getFloatValue()
                                                                                         * (t.containsIgnoreCase ("k") ? 1000.0f : 1.0f); });
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { f.id, 1 }, f.name, r, f.defV, attrs));
    }
    for (auto& c : choiceSpecs())
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { c.id, 1 }, c.name, c.choices, c.defIndex));
    for (auto& b : boolSpecs())
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { b.id, 1 }, b.name, b.defV));
    return layout;
}

// ----------------------------------------------------------------------------
std::atomic<float>* ParameterReader::get (juce::AudioProcessorValueTreeState& s, const juce::String& id)
{
    auto* p = s.getRawParameterValue (id);
    jassert (p != nullptr);
    return p;
}

ParameterReader::ParameterReader (juce::AudioProcessorValueTreeState& s)
{
    inGain = get (s, "in_gain"); outGain = get (s, "out_gain");
    pitchOn = get (s, "pitch_on"); key = get (s, "pitch_key"); scale = get (s, "pitch_scale");
    speed = get (s, "pitch_speed"); amount = get (s, "pitch_amount"); humanize = get (s, "pitch_humanize");
    character = get (s, "pitch_character"); formant = get (s, "pitch_formant"); transpose = get (s, "pitch_transpose");
    midi = get (s, "pitch_midi"); live = get (s, "pitch_live");
    eqOn = get (s, "eq_on"); lowCut = get (s, "eq_lowcut"); lowSlope = get (s, "eq_lowcut_slope");
    highCut = get (s, "eq_highcut"); highSlope = get (s, "eq_highcut_slope");
    for (int b = 0; b < 8; ++b)
    {
        bandF[b] = get (s, bandId (b, "freq")); bandG[b] = get (s, bandId (b, "gain")); bandQ[b] = get (s, bandId (b, "q"));
    }
    compOn = get (s, "comp_on"); thr = get (s, "comp_thresh"); ratio = get (s, "comp_ratio");
    att = get (s, "comp_attack"); rel = get (s, "comp_release"); makeup = get (s, "comp_makeup");
    deOn = get (s, "deess_on"); deFreq = get (s, "deess_freq"); deAmt = get (s, "deess_amount");
    satOn = get (s, "sat_on"); drive = get (s, "sat_drive"); satChar = get (s, "sat_character"); satMix = get (s, "sat_mix");
    dblOn = get (s, "dbl_on"); dblMix = get (s, "dbl_mix"); dblWidth = get (s, "dbl_width");
    dblDetune = get (s, "dbl_detune"); dblDelay = get (s, "dbl_delay");
    dlyOn = get (s, "dly_on"); dlySync = get (s, "dly_sync"); dlyDiv = get (s, "dly_div"); dlyTime = get (s, "dly_time");
    dlyFb = get (s, "dly_feedback"); dlyMix = get (s, "dly_mix"); dlyMode = get (s, "dly_mode");
    dlyWidth = get (s, "dly_width"); dlyTone = get (s, "dly_tone"); dlyDuck = get (s, "dly_duck");
    revOn = get (s, "rev_on"); revType = get (s, "rev_type"); revDecay = get (s, "rev_decay");
    revPre = get (s, "rev_predelay"); revTone = get (s, "rev_tone"); revMix = get (s, "rev_mix");
}

void ParameterReader::read (dsp::ChainParams& p, uint16_t midiMask) const noexcept
{
    auto f  = [] (std::atomic<float>* a) { return a->load (std::memory_order_relaxed); };
    auto on = [&] (std::atomic<float>* a) { return f (a) > 0.5f; };
    auto ix = [&] (std::atomic<float>* a) { return (int) std::lround (f (a)); };

    p.inputGainDb = f (inGain); p.outputGainDb = f (outGain);
    p.pitchOn = on (pitchOn); p.eqOn = on (eqOn); p.compOn = on (compOn); p.deessOn = on (deOn);
    p.satOn = on (satOn); p.dblOn = on (dblOn); p.dlyOn = on (dlyOn); p.revOn = on (revOn);

    p.pitch.key = ix (key); p.pitch.scale = ix (scale); p.pitch.speedMs = f (speed);
    p.pitch.amount = f (amount) * 0.01f; p.pitch.humanize = f (humanize) * 0.01f;
    p.pitch.character = f (character) * 0.01f; p.pitch.formant = f (formant);
    p.pitch.transpose = std::round (f (transpose));
    p.pitch.midiTarget = on (midi); p.pitch.midiMask = midiMask;
    p.pitch.liveMode = on (live);

    for (int b = 0; b < 8; ++b) p.eq.bands[(size_t) b] = { f (bandF[b]), f (bandG[b]), f (bandQ[b]) };
    p.eq.lowCutHz = f (lowCut); p.eq.lowCutSlope = ix (lowSlope);
    p.eq.highCutHz = f (highCut); p.eq.highCutSlope = ix (highSlope);

    p.comp.thresholdDb = f (thr); p.comp.ratio = f (ratio); p.comp.attackMs = f (att);
    p.comp.releaseMs = f (rel); p.comp.makeupDb = f (makeup); p.comp.kneeDb = 6.0f;

    p.deess.freqHz = f (deFreq); p.deess.intensity = f (deAmt) * 0.01f;
    p.sat.driveDb = f (drive); p.sat.character = f (satChar) * 0.01f; p.sat.mix = f (satMix) * 0.01f;
    p.dbl.mix = f (dblMix) * 0.01f; p.dbl.width = f (dblWidth) * 0.01f; p.dbl.detune = f (dblDetune); p.dbl.delayMs = f (dblDelay);

    p.dly.sync = on (dlySync); p.dly.division = ix (dlyDiv); p.dly.timeMs = f (dlyTime);
    p.dly.feedback = f (dlyFb) * 0.01f; p.dly.mix = f (dlyMix) * 0.01f; p.dly.mode = ix (dlyMode);
    p.dly.width = f (dlyWidth) * 0.01f; p.dly.tone = f (dlyTone) * 0.01f; p.dly.duck = f (dlyDuck) * 0.01f;

    p.rev.type = ix (revType); p.rev.decayS = f (revDecay); p.rev.predelayMs = f (revPre);
    p.rev.tone = f (revTone) * 0.01f; p.rev.mix = f (revMix) * 0.01f;
}
} // namespace uv
