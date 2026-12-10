// ============================================================================
//  ULTIMATE VOCAL - Melodic Edition : editor (resizable, scaled vector UI)
// ============================================================================
#pragma once
#include "PluginProcessor.h"
#include "gui/Panels.h"

namespace uv
{
/** Top bar: logo, preset browser, input / output gain and meters. */
class HeaderBar final : public juce::Component
{
public:
    explicit HeaderBar (UltimateVocalProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();
    void refreshPresetList();

private:
    void step (int delta);
    void savePreset();
    UltimateVocalProcessor& proc;
    juce::ComboBox presetBox;
    juce::TextButton prev { "<" }, next { ">" }, save { "SAVE" };
    Knob inGain, outGain;
    StereoMeter meter;
    juce::String shownName;
    int shownLatency = -1;
    std::unique_ptr<juce::AlertWindow> saveDialog;
};

class UltimateVocalEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit UltimateVocalEditor (UltimateVocalProcessor&);
    ~UltimateVocalEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseW = 1280, baseH = 800;

private:
    void timerCallback() override;

    /** all widgets live in this fixed-size canvas, scaled to the window */
    class Canvas final : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override;
    };

    UVLookAndFeel lnf;
    UltimateVocalProcessor& proc;
    Canvas canvas;
    HeaderBar header;
    PitchPanel pitch;
    EqPanel eq;
    CompPanel comp;
    DeEssPanel deess;
    SatPanel sat;
    DoublerPanel dbl;
    DelayPanel delay;
    ReverbPanel reverb;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UltimateVocalEditor)
};
} // namespace uv
