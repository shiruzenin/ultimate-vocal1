// ============================================================================
//  Presets.h : factory presets (Uzi-inspired vocal moods + styles) and user
//  presets saved as .uvpreset XML files in Documents/Ultimate Vocal/Presets.
//  Presets never touch Key / Scale / MIDI / Live mode / in-out gain: switching
//  presets keeps the voice in the key of your song and your gain staging.
// ============================================================================
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>

namespace uv
{
struct FactoryPreset
{
    juce::String name, category, description;
    std::map<juce::String, float> values;     // real units, only differences from defaults
};

class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& state);

    static const std::vector<FactoryPreset>& factory();
    static bool isPresetParameter (const juce::String& id);

    int  getNumFactory() const { return (int) factory().size(); }
    void loadFactory (int index);
    bool loadUser (const juce::String& name);
    bool saveUser (const juce::String& name);
    bool deleteUser (const juce::String& name);
    juce::StringArray getUserPresetNames() const;
    juce::File getUserFolder() const;

    /** Writes every factory preset as a .uvpreset file into dir. */
    void exportFactoryTo (const juce::File& dir) const;

    juce::String getCurrentName() const { return currentName; }
    void setCurrentName (const juce::String& n) { currentName = n; }
    int getCurrentFactoryIndex() const { return currentFactory; }
    void setCurrentFactoryIndex (int i) { currentFactory = i; }
    juce::String getCurrentDescription() const;

private:
    void applyValues (const std::map<juce::String, float>& values, bool resetOthersToDefault);
    juce::XmlElement makeXml (const juce::String& name, const std::map<juce::String, float>& values) const;

    juce::AudioProcessorValueTreeState& apvts;
    juce::String currentName { "Uzi Melodic" };
    int currentFactory = 0;
};
} // namespace uv
