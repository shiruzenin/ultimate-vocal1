#include "Presets.h"
#include "Parameters.h"

namespace uv
{
// Division index : 0 1/32, 1 1/16T, 2 1/16, 3 1/16D, 4 1/8T, 5 1/8, 6 1/8D,
//                  7 1/4T, 8 1/4, 9 1/4D, 10 1/2T, 11 1/2, 12 1/2D, 13 1/1
// Delay mode     : 0 Ping-Pong, 1 Stereo, 2 Mono       Reverb: 0 Room 1 Hall 2 Plate
const std::vector<FactoryPreset>& PresetManager::factory()
{
    static const std::vector<FactoryPreset> presets = {
        // ------------------------------------------------------------ UZI
        { "Uzi Melodic", "Uzi",
          "The signature: fast, musical hard-tune, bright airy top, wide doubles, ping-pong quarter delay and a soft hall.",
          {} },

        { "Uzi Dreamy", "Uzi",
          "Floating, half-asleep melodies: smoother retune, darker long echoes, big washed hall, very wide doubles.",
          { { "pitch_speed", 22.0f }, { "pitch_humanize", 30.0f }, { "pitch_character", 55.0f }, { "pitch_formant", 0.3f },
            { "eq_b2_gain", -3.5f }, { "eq_b7_gain", 1.0f }, { "eq_b8_gain", 4.0f }, { "eq_highcut", 16000.0f },
            { "comp_thresh", -24.0f }, { "comp_ratio", 3.0f }, { "comp_attack", 10.0f }, { "comp_release", 140.0f },
            { "deess_amount", 50.0f },
            { "sat_drive", 3.0f }, { "sat_character", 60.0f }, { "sat_mix", 25.0f },
            { "dbl_mix", 40.0f }, { "dbl_width", 100.0f }, { "dbl_detune", 12.0f }, { "dbl_delay", 22.0f },
            { "dly_div", 8.0f }, { "dly_feedback", 45.0f }, { "dly_mix", 24.0f }, { "dly_tone", 35.0f }, { "dly_duck", 60.0f },
            { "rev_type", 1.0f }, { "rev_decay", 4.5f }, { "rev_predelay", 45.0f }, { "rev_tone", 55.0f }, { "rev_mix", 32.0f } } },

        { "Uzi Hyperpop", "Uzi",
          "Glossy, pitched-up energy: instant robotic tune, formants up (+2.5 st), aggressive exciter, tight plate.",
          { { "pitch_speed", 0.0f }, { "pitch_humanize", 0.0f }, { "pitch_character", 100.0f }, { "pitch_formant", 2.5f },
            { "eq_lowcut", 160.0f }, { "eq_b2_gain", -4.0f }, { "eq_b5_gain", 3.0f }, { "eq_b5_freq", 3500.0f },
            { "eq_b7_gain", 2.5f }, { "eq_b8_gain", 7.0f }, { "eq_b8_freq", 10000.0f },
            { "comp_thresh", -26.0f }, { "comp_ratio", 8.0f }, { "comp_attack", 2.0f }, { "comp_release", 60.0f }, { "comp_makeup", 9.0f },
            { "deess_amount", 65.0f },
            { "sat_drive", 12.0f }, { "sat_character", 85.0f }, { "sat_mix", 50.0f },
            { "dbl_mix", 35.0f }, { "dbl_width", 90.0f }, { "dbl_detune", 14.0f }, { "dbl_delay", 12.0f },
            { "dly_div", 5.0f }, { "dly_feedback", 30.0f }, { "dly_mix", 20.0f }, { "dly_tone", 70.0f }, { "dly_duck", 40.0f },
            { "rev_type", 2.0f }, { "rev_decay", 1.6f }, { "rev_predelay", 15.0f }, { "rev_tone", 80.0f }, { "rev_mix", 22.0f } } },

        { "Uzi Futuristic", "Uzi",
          "Alien / robotic: 100% character stair-step tune, metallic shine, dotted-eighth ping-pong, bright plate.",
          { { "pitch_speed", 0.0f }, { "pitch_humanize", 0.0f }, { "pitch_character", 100.0f }, { "pitch_formant", 1.0f },
            { "eq_lowcut", 140.0f }, { "eq_b4_gain", -1.0f }, { "eq_b6_gain", 2.0f }, { "eq_b8_gain", 6.0f },
            { "comp_thresh", -24.0f }, { "comp_ratio", 6.0f }, { "comp_attack", 3.0f }, { "comp_release", 70.0f }, { "comp_makeup", 8.0f },
            { "deess_amount", 60.0f },
            { "sat_drive", 8.0f }, { "sat_character", 90.0f }, { "sat_mix", 40.0f },
            { "dbl_mix", 45.0f }, { "dbl_width", 100.0f }, { "dbl_detune", 18.0f }, { "dbl_delay", 15.0f },
            { "dly_div", 6.0f }, { "dly_feedback", 42.0f }, { "dly_mix", 22.0f }, { "dly_tone", 60.0f }, { "dly_duck", 50.0f },
            { "rev_type", 2.0f }, { "rev_decay", 3.2f }, { "rev_predelay", 25.0f }, { "rev_tone", 75.0f }, { "rev_mix", 28.0f } } },

        { "Uzi Ad-Libs", "Uzi",
          "High-pitched ad-lib layer: +1 octave with formants up, thin low end, wide doubles and bouncing echoes.",
          { { "pitch_speed", 0.0f }, { "pitch_humanize", 0.0f }, { "pitch_character", 100.0f },
            { "pitch_transpose", 12.0f }, { "pitch_formant", 4.0f },
            { "eq_lowcut", 250.0f }, { "eq_b2_gain", -4.0f }, { "eq_b8_gain", 5.0f },
            { "comp_thresh", -26.0f }, { "comp_ratio", 6.0f }, { "comp_makeup", 7.0f },
            { "sat_drive", 8.0f }, { "sat_character", 80.0f }, { "sat_mix", 40.0f },
            { "dbl_mix", 50.0f }, { "dbl_width", 100.0f }, { "dbl_detune", 15.0f },
            { "dly_div", 8.0f }, { "dly_feedback", 40.0f }, { "dly_mix", 30.0f }, { "dly_duck", 30.0f },
            { "rev_decay", 3.5f }, { "rev_mix", 30.0f } } },

        // ------------------------------------------------------------ STYLES
        { "Hyperpop", "Styles",
          "Maximal hyperpop: hard tune, chipmunk-leaning formants (+5 st), heavy drive, crushed dynamics, sixteenth echoes.",
          { { "pitch_speed", 0.0f }, { "pitch_humanize", 0.0f }, { "pitch_character", 100.0f }, { "pitch_formant", 5.0f },
            { "eq_lowcut", 200.0f }, { "eq_lowcut_slope", 2.0f }, { "eq_b2_gain", -5.0f }, { "eq_b5_gain", 4.0f },
            { "eq_b8_gain", 8.0f }, { "eq_b8_freq", 9000.0f },
            { "comp_thresh", -30.0f }, { "comp_ratio", 10.0f }, { "comp_attack", 1.0f }, { "comp_release", 50.0f }, { "comp_makeup", 11.0f },
            { "deess_amount", 70.0f },
            { "sat_drive", 16.0f }, { "sat_character", 90.0f }, { "sat_mix", 60.0f },
            { "dbl_mix", 40.0f }, { "dbl_detune", 20.0f }, { "dbl_delay", 10.0f },
            { "dly_div", 2.0f }, { "dly_feedback", 35.0f }, { "dly_mix", 18.0f }, { "dly_tone", 75.0f },
            { "rev_type", 2.0f }, { "rev_decay", 1.2f }, { "rev_predelay", 10.0f }, { "rev_tone", 85.0f }, { "rev_mix", 18.0f } } },

        { "Dreamy Vocals", "Styles",
          "Soft and cinematic: gentle natural tune, smooth top, half-note echoes and a long 6 s hall.",
          { { "pitch_speed", 35.0f }, { "pitch_humanize", 40.0f }, { "pitch_character", 35.0f }, { "pitch_formant", 0.0f },
            { "eq_b5_gain", 1.5f }, { "eq_b8_gain", 4.0f }, { "eq_highcut", 15000.0f },
            { "comp_ratio", 3.0f }, { "comp_makeup", 5.0f }, { "comp_release", 150.0f },
            { "sat_drive", 2.0f }, { "sat_character", 40.0f }, { "sat_mix", 20.0f },
            { "dbl_mix", 45.0f }, { "dbl_width", 100.0f }, { "dbl_detune", 10.0f }, { "dbl_delay", 25.0f },
            { "dly_div", 11.0f }, { "dly_feedback", 50.0f }, { "dly_mix", 28.0f }, { "dly_tone", 30.0f }, { "dly_duck", 65.0f },
            { "rev_type", 1.0f }, { "rev_decay", 6.0f }, { "rev_predelay", 60.0f }, { "rev_tone", 50.0f }, { "rev_mix", 38.0f } } },

        { "Hard Autotune", "Styles",
          "Pure T-Pain style effect: zero retune time, flat notes, instant jumps. Light effects so the tune is the star.",
          { { "pitch_speed", 0.0f }, { "pitch_humanize", 0.0f }, { "pitch_character", 100.0f }, { "pitch_amount", 100.0f },
            { "pitch_formant", 0.0f },
            { "sat_drive", 4.0f }, { "dbl_mix", 20.0f }, { "dly_mix", 12.0f },
            { "rev_type", 2.0f }, { "rev_decay", 1.5f }, { "rev_mix", 15.0f } } },

        { "Space Vocals", "Styles",
          "Outer-space float: dotted-half echoes, 9 s hall with long pre-delay, very wide detuned doubles.",
          { { "pitch_speed", 15.0f }, { "pitch_character", 70.0f },
            { "eq_lowcut", 180.0f }, { "eq_b8_gain", 5.0f },
            { "sat_drive", 4.0f }, { "sat_character", 70.0f }, { "sat_mix", 30.0f },
            { "dbl_mix", 50.0f }, { "dbl_width", 100.0f }, { "dbl_detune", 16.0f }, { "dbl_delay", 30.0f },
            { "dly_div", 12.0f }, { "dly_feedback", 60.0f }, { "dly_mix", 30.0f }, { "dly_tone", 40.0f }, { "dly_duck", 70.0f },
            { "rev_type", 1.0f }, { "rev_decay", 9.0f }, { "rev_predelay", 80.0f }, { "rev_tone", 60.0f }, { "rev_mix", 42.0f } } },

        { "Bright Rap", "Styles",
          "Upfront rap lead: subtle transparent tune, strong presence + air, punchy compression, short room.",
          { { "pitch_speed", 45.0f }, { "pitch_amount", 60.0f }, { "pitch_humanize", 20.0f }, { "pitch_character", 30.0f },
            { "pitch_formant", 0.0f },
            { "eq_lowcut", 120.0f }, { "eq_b2_gain", -3.5f }, { "eq_b5_gain", 3.5f }, { "eq_b8_gain", 5.0f },
            { "comp_thresh", -20.0f }, { "comp_ratio", 5.0f }, { "comp_attack", 3.0f }, { "comp_release", 60.0f }, { "comp_makeup", 7.0f },
            { "deess_amount", 60.0f },
            { "sat_drive", 6.0f }, { "sat_character", 70.0f }, { "sat_mix", 30.0f },
            { "dbl_mix", 15.0f }, { "dbl_width", 70.0f }, { "dbl_detune", 6.0f }, { "dbl_delay", 14.0f },
            { "dly_div", 5.0f }, { "dly_feedback", 18.0f }, { "dly_mix", 10.0f }, { "dly_duck", 70.0f },
            { "rev_type", 0.0f }, { "rev_decay", 0.9f }, { "rev_predelay", 10.0f }, { "rev_tone", 70.0f }, { "rev_mix", 14.0f } } },

        { "Natural Tune", "Styles",
          "Starting point: transparent correction, flat EQ, gentle compression, no colour, no space effects.",
          { { "pitch_speed", 60.0f }, { "pitch_humanize", 50.0f }, { "pitch_character", 0.0f }, { "pitch_formant", 0.0f },
            { "eq_lowcut", 80.0f },
            { "eq_b1_gain", 0.0f }, { "eq_b2_gain", 0.0f }, { "eq_b3_gain", 0.0f }, { "eq_b4_gain", 0.0f },
            { "eq_b5_gain", 0.0f }, { "eq_b6_gain", 0.0f }, { "eq_b7_gain", 0.0f }, { "eq_b8_gain", 0.0f },
            { "comp_thresh", -18.0f }, { "comp_ratio", 2.5f }, { "comp_attack", 10.0f }, { "comp_release", 120.0f }, { "comp_makeup", 3.0f },
            { "deess_amount", 40.0f },
            { "sat_on", 0.0f }, { "dbl_on", 0.0f }, { "dly_on", 0.0f }, { "rev_on", 0.0f } } },
    };
    return presets;
}

bool PresetManager::isPresetParameter (const juce::String& id)
{
    return id != "pitch_key" && id != "pitch_scale" && id != "pitch_midi" && id != "pitch_live"
        && id != "in_gain" && id != "out_gain";
}

PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s) : apvts (s) {}

juce::File PresetManager::getUserFolder() const
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("Ultimate Vocal").getChildFile ("Presets");
    if (! dir.exists()) dir.createDirectory();
    return dir;
}

juce::String PresetManager::getCurrentDescription() const
{
    if (currentFactory >= 0 && currentFactory < getNumFactory())
        return factory()[(size_t) currentFactory].description;
    return "User preset";
}

void PresetManager::applyValues (const std::map<juce::String, float>& values, bool resetOthersToDefault)
{
    for (auto* p : apvts.processor.getParameters())
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (rp == nullptr) continue;
        const auto id = rp->getParameterID();
        if (! isPresetParameter (id)) continue;
        float v;
        if (auto it = values.find (id); it != values.end()) v = it->second;
        else if (resetOthersToDefault) v = defaultValueFor (id);
        else continue;
        if (std::isnan (v)) continue;
        const float norm = rp->convertTo0to1 (v);
        rp->beginChangeGesture();
        rp->setValueNotifyingHost (norm);
        rp->endChangeGesture();
    }
}

void PresetManager::loadFactory (int index)
{
    if (index < 0 || index >= getNumFactory()) return;
    const auto& p = factory()[(size_t) index];
    applyValues (p.values, true);
    currentName = p.name;
    currentFactory = index;
}

juce::XmlElement PresetManager::makeXml (const juce::String& name, const std::map<juce::String, float>& values) const
{
    juce::XmlElement xml ("UltimateVocalPreset");
    xml.setAttribute ("name", name);
    xml.setAttribute ("version", 1);
    for (auto& [id, v] : values)
    {
        auto* e = xml.createNewChildElement ("PARAM");
        e->setAttribute ("id", id);
        e->setAttribute ("value", (double) v);
    }
    return xml;
}

bool PresetManager::saveUser (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return false;
    std::map<juce::String, float> values;
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (isPresetParameter (rp->getParameterID()))
                values[rp->getParameterID()] = rp->convertFrom0to1 (rp->getValue());
    const auto file = getUserFolder().getChildFile (name + ".uvpreset");
    if (! makeXml (name, values).writeTo (file)) return false;
    currentName = name;
    currentFactory = -1;
    return true;
}

bool PresetManager::loadUser (const juce::String& name)
{
    const auto file = getUserFolder().getChildFile (name + ".uvpreset");
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("UltimateVocalPreset")) return false;
    std::map<juce::String, float> values;
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        values[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
    applyValues (values, true);
    currentName = name;
    currentFactory = -1;
    return true;
}

bool PresetManager::deleteUser (const juce::String& name)
{
    return getUserFolder().getChildFile (name + ".uvpreset").deleteFile();
}

juce::StringArray PresetManager::getUserPresetNames() const
{
    juce::StringArray names;
    for (auto& f : getUserFolder().findChildFiles (juce::File::findFiles, false, "*.uvpreset"))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

void PresetManager::exportFactoryTo (const juce::File& dir) const
{
    dir.createDirectory();
    for (auto& p : factory())
    {
        // write complete presets (defaults + differences), readable by loadUser
        std::map<juce::String, float> full;
        for (auto& f : floatSpecs())  if (isPresetParameter (f.id)) full[f.id] = f.defV;
        for (auto& c : choiceSpecs()) if (isPresetParameter (c.id)) full[c.id] = (float) c.defIndex;
        for (auto& b : boolSpecs())   if (isPresetParameter (b.id)) full[b.id] = b.defV ? 1.0f : 0.0f;
        for (auto& [id, v] : p.values) full[id] = v;
        makeXml (p.name, full).writeTo (dir.getChildFile (p.name + ".uvpreset"));
    }
}
} // namespace uv
