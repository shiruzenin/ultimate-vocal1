// ============================================================================
//  Panels.h : one card per module + the header bar.
// ============================================================================
#pragma once
#include "EqGraph.h"
#include "PitchViews.h"

namespace uv
{
/** Lays knobs out in equal columns inside an area. */
inline void layoutRow (juce::Rectangle<int> area, std::initializer_list<juce::Component*> comps)
{
    const int n = (int) comps.size();
    const int w = area.getWidth() / std::max (1, n);
    for (auto* c : comps) c->setBounds (area.removeFromLeft (w));
}

// ============================================================== PITCH
class PitchPanel final : public ModulePanel
{
public:
    explicit PitchPanel (UltimateVocalProcessor& p)
        : ModulePanel (p.apvts, "PITCH", "AUTO-TUNE / MELODIC CORRECTION", "pitch_on"),
          keys (p), history (p),
          speed (p.apvts, "pitch_speed", "Retune Speed", false, true),
          amount (p.apvts, "pitch_amount", "Amount"), humanize (p.apvts, "pitch_humanize", "Humanize"),
          character (p.apvts, "pitch_character", "Character"), formant (p.apvts, "pitch_formant", "Formant", true),
          transpose (p.apvts, "pitch_transpose", "Transpose", true),
          midi (p.apvts, "pitch_midi", "MIDI", "MIDI target: the notes you hold on the track's MIDI input become the target scale"),
          live (p.apvts, "pitch_live", "LIVE", "LIVE mode for recording: about 3 ms of latency instead of 30 ms. "
                                               "Turn it off (STUDIO) for mixing: best quality, formants preserved.")
    {
        for (int i = 0; i < dsp::Scales::count; ++i) scaleBox.addItem (dsp::Scales::name (i), i + 1);
        scaleAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, "pitch_scale", scaleBox);
        scaleBox.setTooltip ("Scale used for the correction");
        character.setAccent (theme::magenta);
        character.getSlider().setTooltip ("0% natural (keeps vibrato, glides)  ->  100% robotic (flat notes, instant stair-step jumps)");
        speed.getSlider().setTooltip ("Retune speed: 0 ms = instant hard-tune (the melodic trap sound), higher = more natural");
        for (auto* c : std::initializer_list<juce::Component*> { &keys, &history, &speed, &amount, &humanize, &character,
                                                                 &formant, &transpose, &scaleBox, &midi, &live })
            addAndMakeVisible (c);
    }
    void tick()
    {
        const bool wasMidi = keys.isMidiMode(), hadNotes = keys.hasMidiNotes();
        keys.refresh(); history.tick(); refreshActive();
        if (wasMidi != keys.isMidiMode() || hadNotes != keys.hasMidiNotes()) repaint (keyLabelArea);
    }

protected:
    void layout() override
    {
        auto r = getContentArea();
        auto top = r.removeFromTop (26);
        live.setBounds (top.removeFromRight (58));
        top.removeFromRight (6);
        midi.setBounds (top.removeFromRight (58));
        top.removeFromRight (8);
        scaleBox.setBounds (top.removeFromRight (150));
        keyLabelArea = top;
        r.removeFromTop (6);
        keys.setBounds (r.removeFromTop (56));
        r.removeFromTop (8);
        history.setBounds (r.removeFromTop (102));
        r.removeFromTop (4);
        speed.setBounds (r.removeFromLeft (112));
        layoutRow (r, { &amount, &humanize, &character, &formant, &transpose });
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (keys.isMidiMode())
            theme::drawTracked (g, keys.hasMidiNotes() ? "MIDI TARGET NOTES" : "MIDI: HOLD NOTES", keyLabelArea.toFloat(), 10.5f,
                                theme::magenta, juce::Justification::centredLeft);
        else
            theme::drawTracked (g, "KEY / SCALE", keyLabelArea.toFloat(), 10.5f, theme::textDim, juce::Justification::centredLeft);
    }

private:
    KeySelector keys;
    PitchHistory history;
    Knob speed, amount, humanize, character, formant, transpose;
    juce::ComboBox scaleBox;
    std::unique_ptr<APVTS::ComboBoxAttachment> scaleAtt;
    PillToggle midi, live;
    juce::Rectangle<int> keyLabelArea;
};

// ============================================================== EQ
class EqPanel final : public ModulePanel
{
public:
    explicit EqPanel (UltimateVocalProcessor& p)
        : ModulePanel (p.apvts, "EQ", "8-BAND PARAMETRIC + ANALYZER", "eq_on"),
          graph (p),
          bFreq (p.apvts, bandId (3, "freq"), "Freq"), bGain (p.apvts, bandId (3, "gain"), "Gain", true),
          bQ (p.apvts, bandId (3, "q"), "Q"),
          lowCut (p.apvts, "eq_lowcut", "Low Cut"), highCut (p.apvts, "eq_highcut", "High Cut")
    {
        addAndMakeVisible (graph);
        for (int b = 0; b < 8; ++b)
        {
            auto* chip = chips.add (new juce::TextButton (juce::String (b + 1)));
            chip->setClickingTogglesState (false);
            chip->setTooltip (b == 0 ? "Band 1 - low shelf" : (b == 7 ? "Band 8 - high shelf (air)" : "Band " + juce::String (b + 1) + " - bell"));
            chip->onClick = [this, b] { selectBand (b); };
            addAndMakeVisible (chip);
        }
        for (auto* box : { &lowSlope, &highSlope })
        {
            box->addItemList ({ "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 1);
            addAndMakeVisible (box);
        }
        lowSlopeAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, "eq_lowcut_slope", lowSlope);
        highSlopeAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, "eq_highcut_slope", highSlope);
        for (auto* c : std::initializer_list<juce::Component*> { &bFreq, &bGain, &bQ, &lowCut, &highCut }) addAndMakeVisible (c);
        graph.onBandSelected = [this] (int b) { selectBand (b, false); };
        selectBand (3);
    }
    void tick() { graph.tick(); refreshActive(); }

    void selectBand (int b, bool updateGraph = true)
    {
        selected = b;
        bFreq.attach (bandId (b, "freq")); bGain.attach (bandId (b, "gain")); bQ.attach (bandId (b, "q"));
        const juce::String tag = b == 0 ? " (Low Shelf)" : (b == 7 ? " (Air Shelf)" : "");
        bFreq.setLabel ("B" + juce::String (b + 1) + " Freq"); bGain.setLabel ("B" + juce::String (b + 1) + " Gain");
        bQ.setLabel ("B" + juce::String (b + 1) + " Q");
        for (int i = 0; i < chips.size(); ++i) chips[i]->setToggleState (i == b, juce::dontSendNotification);
        if (updateGraph) graph.setSelectedBand (b);
        bandTag = "BAND " + juce::String (b + 1) + tag;
        repaint();
    }

protected:
    void layout() override
    {
        auto r = getContentArea();
        graph.setBounds (r.removeFromTop (r.getHeight() - 92));
        r.removeFromTop (6);
        // band chips (2 x 4)
        auto chipArea = r.removeFromLeft (132).withTrimmedTop (18).withHeight (60);
        for (int i = 0; i < 8; ++i)
            chips[i]->setBounds (chipArea.getX() + (i % 4) * 33, chipArea.getY() + (i / 4) * 31, 30, 27);
        chipLabelArea = r.withX (chipArea.getX()).withWidth (132).withHeight (16);
        r.removeFromLeft (8);
        layoutRow (r.removeFromLeft (234), { &bFreq, &bGain, &bQ });
        r.removeFromLeft (22);
        auto lc = r.removeFromLeft (170);
        lowCut.setBounds (lc.removeFromLeft (76));
        lowSlope.setBounds (lc.reduced (4, 0).withSizeKeepingCentre (lc.getWidth() - 8, 26).translated (0, -8));
        r.removeFromLeft (14);
        auto hc = r.removeFromLeft (170);
        highCut.setBounds (hc.removeFromLeft (76));
        highSlope.setBounds (hc.reduced (4, 0).withSizeKeepingCentre (hc.getWidth() - 8, 26).translated (0, -8));
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        theme::drawTracked (g, bandTag, chipLabelArea.toFloat(), 9.5f, theme::violet, juce::Justification::centredLeft);
    }

private:
    EqGraph graph;
    juce::OwnedArray<juce::TextButton> chips;
    Knob bFreq, bGain, bQ, lowCut, highCut;
    juce::ComboBox lowSlope, highSlope;
    std::unique_ptr<APVTS::ComboBoxAttachment> lowSlopeAtt, highSlopeAtt;
    int selected = 3;
    juce::String bandTag;
    juce::Rectangle<int> chipLabelArea;
};

// ============================================================== COMPRESSOR
class CompPanel final : public ModulePanel
{
public:
    explicit CompPanel (APVTS& s)
        : ModulePanel (s, "COMPRESSOR", "MELODIC GLUE", "comp_on"),
          thr (s, "comp_thresh", "Threshold"), ratio (s, "comp_ratio", "Ratio"), att (s, "comp_attack", "Attack"),
          rel (s, "comp_release", "Release"), makeup (s, "comp_makeup", "Makeup")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &thr, &ratio, &att, &rel, &makeup, &gr }) addAndMakeVisible (c);
    }
    void tick (float grDb) { gr.setValue (grDb); refreshActive(); }
protected:
    void layout() override
    {
        auto r = getContentArea();
        gr.setBounds (r.removeFromRight (16).withTrimmedTop (4));
        r.removeFromRight (6);
        layoutRow (r, { &thr, &ratio, &att, &rel, &makeup });
    }
private:
    Knob thr, ratio, att, rel, makeup;
    GrMeter gr;
};

// ============================================================== DE-ESSER
class DeEssPanel final : public ModulePanel
{
public:
    explicit DeEssPanel (APVTS& s)
        : ModulePanel (s, "DE-ESSER", "", "deess_on"),
          freq (s, "deess_freq", "Frequency"), amount (s, "deess_amount", "Intensity")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &freq, &amount, &gr }) addAndMakeVisible (c);
    }
    void tick (float grDb) { gr.setValue (grDb); refreshActive(); }
protected:
    void layout() override
    {
        auto r = getContentArea();
        gr.setBounds (r.removeFromRight (16).withTrimmedTop (4));
        r.removeFromRight (6);
        layoutRow (r, { &freq, &amount });
    }
private:
    Knob freq, amount;
    GrMeter gr;
};

// ============================================================== SATURATION
/** Mini transfer-curve display of the current drive / character. */
class SatCurve final : public juce::Component
{
public:
    explicit SatCurve (APVTS& s) : state (s) {}
    void tick()
    {
        const float d = state.getRawParameterValue ("sat_drive")->load();
        const float c = state.getRawParameterValue ("sat_character")->load();
        if (std::abs (d - drive) > 1e-4f || std::abs (c - character) > 1e-4f) { drive = d; character = c; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (bg0); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (border); g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.fillRect (r.getCentreX(), r.getY() + 4, 0.6f, r.getHeight() - 8);
        g.fillRect (r.getX() + 4, r.getCentreY(), r.getWidth() - 8, 0.6f);
        const float D = juce::Decibels::decibelsToGain (drive);
        const float warm = juce::jlimit (0.0f, 1.0f, (50.0f - character) / 50.0f);
        const float b = 0.35f * warm, tb = std::tanh (b);
        const float norm = (0.3f / std::tanh (D * 0.3f)) / (1.0f - tb * tb);
        juce::Path p;
        auto in = r.reduced (6.0f);
        for (int i = 0; i <= 60; ++i)
        {
            const float x = -1.0f + 2.0f * (float) i / 60.0f;
            const float y = juce::jlimit (-1.2f, 1.2f, (std::tanh (D * x * 0.6f + b) - tb) * norm / 0.6f * 0.6f);
            const float px = in.getX() + in.getWidth() * (x + 1.0f) * 0.5f;
            const float py = in.getCentreY() - in.getHeight() * 0.5f * y / 1.2f;
            if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        theme::glowStroke (g, p, character > 50.0f ? violetHi : magenta, 1.8f, 1.0f);
        drawTracked (g, character < 40.0f ? "WARM" : (character > 60.0f ? "BRIGHT" : "NEUTRAL"),
                     r.removeFromBottom (14.0f), 8.5f, textDim);
    }
private:
    APVTS& state;
    float drive = -1.0f, character = -1.0f;
};

class SatPanel final : public ModulePanel
{
public:
    explicit SatPanel (APVTS& s)
        : ModulePanel (s, "SATURATION", "HARMONICS", "sat_on"),
          drive (s, "sat_drive", "Drive"), character (s, "sat_character", "Character"), mix (s, "sat_mix", "Mix"), curve (s)
    {
        character.getSlider().setTooltip ("0% warm (even harmonics, body)  ->  100% bright (top-end exciter, air)");
        for (auto* c : std::initializer_list<juce::Component*> { &drive, &character, &mix, &curve }) addAndMakeVisible (c);
    }
    void tick() { curve.tick(); refreshActive(); }
protected:
    void layout() override
    {
        auto r = getContentArea();
        curve.setBounds (r.removeFromRight (78).withSizeKeepingCentre (78, 78).translated (0, -8));
        layoutRow (r, { &drive, &character, &mix });
    }
private:
    Knob drive, character, mix;
    SatCurve curve;
};

// ============================================================== DOUBLER
class DoublerPanel final : public ModulePanel
{
public:
    explicit DoublerPanel (APVTS& s)
        : ModulePanel (s, "STEREO DOUBLER", "", "dbl_on"),
          mix (s, "dbl_mix", "Mix"), width (s, "dbl_width", "Width"), detune (s, "dbl_detune", "Detune"), delay (s, "dbl_delay", "Spread")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &mix, &width, &detune, &delay }) addAndMakeVisible (c);
    }
    void tick() { refreshActive(); }
protected:
    void layout() override { layoutRow (getContentArea(), { &mix, &width, &detune, &delay }); }
private:
    Knob mix, width, detune, delay;
};

// ============================================================== DELAY
class DelayPanel final : public ModulePanel
{
public:
    explicit DelayPanel (UltimateVocalProcessor& p)
        : ModulePanel (p.apvts, "DELAY", "TEMPO-SYNCED STEREO ECHO", "dly_on"), proc (p),
          sync (p.apvts, "dly_sync", "SYNC", "Lock the delay time to REAPER's tempo"),
          division (p.apvts, "dly_div", "Division"), time (p.apvts, "dly_time", "Time"),
          feedback (p.apvts, "dly_feedback", "Feedback"), mix (p.apvts, "dly_mix", "Mix"),
          width (p.apvts, "dly_width", "Width"), tone (p.apvts, "dly_tone", "Tone"), duck (p.apvts, "dly_duck", "Duck"),
          mode (p.apvts, "dly_mode", { "PING-PONG", "STEREO", "MONO" })
    {
        duck.getSlider().setTooltip ("Ducking: echoes dip while you sing and bloom in the gaps");
        tone.getSlider().setTooltip ("Dark (tape-like repeats) -> bright");
        for (auto* c : std::initializer_list<juce::Component*> { &sync, &division, &time, &feedback, &mix, &width, &tone, &duck, &mode })
            addAndMakeVisible (c);
    }
    void tick()
    {
        const bool s = proc.apvts.getRawParameterValue ("dly_sync")->load() > 0.5f;
        division.setVisible (s); time.setVisible (! s);
        const float ms = proc.meters.delayMs.load();
        const auto txt = juce::String (juce::roundToInt (ms)) + " ms";
        if (txt != readout) { readout = txt; repaint (readoutArea); }
        refreshActive();
    }
protected:
    void layout() override
    {
        auto r = getContentArea();
        auto left = r.removeFromLeft (196);
        auto modeRow = left.removeFromTop (28);
        sync.setBounds (modeRow.removeFromLeft (64).reduced (0, 2));
        readoutArea = modeRow.withTrimmedLeft (6);
        left.removeFromTop (8);
        mode.setBounds (left.removeFromTop (28));
        r.removeFromLeft (12);
        auto timeArea = r.removeFromLeft (r.getWidth() / 6);
        division.setBounds (timeArea); time.setBounds (timeArea);
        layoutRow (r, { &feedback, &mix, &width, &tone, &duck });
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        theme::drawTracked (g, readout, readoutArea.toFloat(), 13.0f, theme::violetHi, juce::Justification::centred);
        auto info = getContentArea().removeFromLeft (196).withTrimmedTop (72).toFloat();
        theme::drawTracked (g, "ECHO TIME FOLLOWS", info.removeFromTop (14.0f), 9.0f, theme::textFaint, juce::Justification::centredLeft);
        theme::drawTracked (g, "THE PROJECT TEMPO", info.removeFromTop (14.0f), 9.0f, theme::textFaint, juce::Justification::centredLeft);
    }
private:
    UltimateVocalProcessor& proc;
    PillToggle sync;
    Knob division, time, feedback, mix, width, tone, duck;
    Segmented mode;
    juce::String readout;
    juce::Rectangle<int> readoutArea;
};

// ============================================================== REVERB
class ReverbPanel final : public ModulePanel
{
public:
    explicit ReverbPanel (APVTS& s)
        : ModulePanel (s, "REVERB", "AIR / SPACE", "rev_on"),
          type (s, "rev_type", { "ROOM", "HALL", "PLATE" }),
          decay (s, "rev_decay", "Decay"), pre (s, "rev_predelay", "Pre-Delay"), tone (s, "rev_tone", "Tone"), mix (s, "rev_mix", "Mix")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &type, &decay, &pre, &tone, &mix }) addAndMakeVisible (c);
    }
    void tick() { refreshActive(); }
protected:
    void layout() override
    {
        auto r = getContentArea();
        auto left = r.removeFromLeft (150);
        type.setBounds (left.removeFromTop (28).withTrimmedTop (2));
        typeInfo = left.withTrimmedTop (10);
        r.removeFromLeft (10);
        layoutRow (r, { &decay, &pre, &tone, &mix });
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        auto a = typeInfo.toFloat();
        theme::drawTracked (g, "ROOM  - CLOSE BOOTH", a.removeFromTop (14.0f), 9.0f, theme::textFaint, juce::Justification::centredLeft);
        theme::drawTracked (g, "HALL  - WIDE + AIRY", a.removeFromTop (14.0f), 9.0f, theme::textFaint, juce::Justification::centredLeft);
        theme::drawTracked (g, "PLATE - BRIGHT + SMOOTH", a.removeFromTop (14.0f), 9.0f, theme::textFaint, juce::Justification::centredLeft);
    }
private:
    Segmented type;
    Knob decay, pre, tone, mix;
    juce::Rectangle<int> typeInfo;
};
} // namespace uv
