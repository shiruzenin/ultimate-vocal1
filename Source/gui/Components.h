// ============================================================================
//  Components.h : reusable widgets bound to plugin parameters.
//    Knob          - neon rotary + name + live value, double-click = default
//    PowerButton   - glowing module on/off switch
//    PillToggle    - text toggle (SYNC, MIDI)
//    Segmented     - one-of-N selector bound to a choice parameter
//    ModulePanel   - card with title bar + power switch, dims when bypassed
//    GrMeter / StereoMeter
// ============================================================================
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "UVLookAndFeel.h"

namespace uv
{
using APVTS = juce::AudioProcessorValueTreeState;

// ---------------------------------------------------------------------------
class Knob final : public juce::Component
{
public:
    Knob (APVTS& s, const juce::String& paramId, const juce::String& label, bool bipolar = false, bool hero = false)
        : state (s), name (label)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        slider.setMouseDragSensitivity (hero ? 260 : 200);
        slider.setVelocityModeParameters (0.6, 1, 0.08, true, juce::ModifierKeys::shiftModifier);
        slider.getProperties().set ("bipolar", bipolar);
        slider.getProperties().set ("hero", hero);
        slider.setPopupDisplayEnabled (false, false, nullptr);
        addAndMakeVisible (slider);
        attach (paramId);
        slider.onValueChange = [this] { repaint(); };
    }

    /** re-bind to another parameter (EQ band selection) */
    void attach (const juce::String& paramId)
    {
        attachment.reset();
        param = state.getParameter (paramId);
        jassert (param != nullptr);
        attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId, slider);
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        slider.setTooltip (param->getName (64) + "  -  double-click to reset, shift-drag for fine");
        repaint();
    }
    void setLabel (const juce::String& l) { name = l; repaint(); }
    void setCompact (bool c) { compact = c; resized(); repaint(); }
    void setAccent (juce::Colour c) { slider.getProperties().set ("accent", (juce::int64) c.getARGB()); slider.repaint(); }
    juce::Slider& getSlider() { return slider; }

    void resized() override
    {
        auto r = getLocalBounds();
        if (compact) { slider.setBounds (r.removeFromLeft (r.getHeight())); return; }
        const int textH = 30;
        auto knobArea = r.removeFromTop (r.getHeight() - textH);
        const int sz = std::min (knobArea.getWidth(), knobArea.getHeight());
        slider.setBounds (knobArea.withSizeKeepingCentre (sz, sz));
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const bool active = isEnabled();
        if (compact)
        {
            auto t = r.withTrimmedLeft (r.getHeight() + 4.0f).reduced (0.0f, r.getHeight() * 0.16f);
            theme::drawTracked (g, name.toUpperCase(), t.removeFromTop (t.getHeight() * 0.5f), 9.5f, theme::textDim,
                                juce::Justification::centredLeft, true, 0.1f);
            g.setColour (theme::text);
            g.setFont (theme::font (12.5f, true));
            g.drawText (param != nullptr ? param->getCurrentValueAsText() : juce::String(), t, juce::Justification::centredLeft);
            return;
        }
        auto txt = r.removeFromBottom (30.0f);
        theme::drawTracked (g, name.toUpperCase(), txt.removeFromTop (14.0f), 10.0f,
                            active ? theme::textDim : theme::textFaint, juce::Justification::centred, true, 0.08f);
        const auto value = param != nullptr ? param->getCurrentValueAsText() : juce::String();
        g.setColour (active ? theme::text : theme::textFaint);
        g.setFont (theme::font (12.5f, true));
        g.drawFittedText (value, txt.toNearestInt(), juce::Justification::centred, 1);
    }

private:
    APVTS& state;
    juce::String name;
    bool compact = false;
    juce::RangedAudioParameter* param = nullptr;
    juce::Slider slider;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// ---------------------------------------------------------------------------
class PowerButton final : public juce::Button
{
public:
    PowerButton (APVTS& s, const juce::String& paramId) : juce::Button ("power")
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramId, *this);
        setTooltip ("Module on / off");
    }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const float d = std::min (r.getWidth(), r.getHeight());
        auto c = r.withSizeKeepingCentre (d, d);
        const bool on = getToggleState();
        if (on)
        {
            g.setColour (violet.withAlpha (0.25f));
            g.fillEllipse (c.expanded (3.0f));
        }
        g.setColour (on ? violet.withAlpha (0.25f) : bg1);
        g.fillEllipse (c);
        g.setColour (on ? violet : (over ? borderHi : border));
        g.drawEllipse (c, 1.2f);
        // power glyph
        const auto cc = c.getCentre();
        const float rr = d * 0.26f;
        juce::Path p;
        p.addCentredArc (cc.x, cc.y, rr, rr, 0.0f, juce::degreesToRadians (35.0f), juce::degreesToRadians (325.0f), true);
        p.startNewSubPath (cc.x, cc.y - rr * 1.25f); p.lineTo (cc.x, cc.y - rr * 0.2f);
        const auto col = on ? violetHi : textFaint;
        if (on) theme::glowStroke (g, p, col, 1.6f, 0.7f);
        else { g.setColour (col); g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
    }
private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// ---------------------------------------------------------------------------
class PillToggle final : public juce::TextButton
{
public:
    PillToggle (APVTS& s, const juce::String& paramId, const juce::String& buttonText, const juce::String& tip)
        : juce::TextButton (buttonText)
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<APVTS::ButtonAttachment> (s, paramId, *this);
        setTooltip (tip);
    }
private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// ---------------------------------------------------------------------------
class Segmented final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Segmented (APVTS& s, const juce::String& paramId, juce::StringArray labels)
        : items (std::move (labels))
    {
        auto* p = s.getParameter (paramId);
        attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { selected = juce::roundToInt (v); repaint(); });
        attachment->sendInitialUpdate();
        setTooltip (p->getName (64));
    }
    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (bg1);
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (border);
        g.drawRoundedRectangle (r, 7.0f, 1.0f);
        const float w = r.getWidth() / (float) items.size();
        for (int i = 0; i < items.size(); ++i)
        {
            auto cell = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (2.5f);
            if (i == selected)
            {
                juce::ColourGradient gr (violet, cell.getX(), cell.getY(), violetDeep, cell.getRight(), cell.getBottom(), false);
                g.setGradientFill (gr);
                g.fillRoundedRectangle (cell, 5.0f);
                g.setColour (violet.withAlpha (0.3f));
                g.drawRoundedRectangle (cell.expanded (1.0f), 6.0f, 1.5f);
            }
            else if (i == hover)
            {
                g.setColour (panelHi);
                g.fillRoundedRectangle (cell, 5.0f);
            }
            drawTracked (g, items[i], cell.reduced (2.0f, 0.0f), std::min (11.0f, cell.getHeight() * 0.45f),
                         i == selected ? juce::Colours::white : textDim, juce::Justification::centred, true, 0.06f);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { hover = indexAt (e.x); repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = indexAt (e.x);
        if (i >= 0 && i != selected) attachment->setValueAsCompleteGesture ((float) i);
    }
private:
    int indexAt (int x) const { return juce::jlimit (0, items.size() - 1, x * items.size() / std::max (1, getWidth())); }
    juce::StringArray items;
    int selected = 0, hover = -1;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// ---------------------------------------------------------------------------
class ModulePanel : public juce::Component
{
public:
    ModulePanel (APVTS& s, const juce::String& title, const juce::String& subtitle, const juce::String& powerParamId)
        : titleText (title), subText (subtitle)
    {
        if (powerParamId.isNotEmpty())
        {
            power = std::make_unique<PowerButton> (s, powerParamId);
            addAndMakeVisible (*power);
            powerParam = s.getRawParameterValue (powerParamId);
        }
    }

    /** Area below the title bar where the module's controls go. */
    juce::Rectangle<int> getContentArea() const { return getLocalBounds().reduced (10, 0).withTrimmedTop (titleH + 4).withTrimmedBottom (8); }

    bool isModuleOn() const { return powerParam == nullptr || powerParam->load() > 0.5f; }

    /** call from a timer: dims controls when the module is bypassed */
    void refreshActive()
    {
        const bool on = isModuleOn();
        if (on == lastOn) return;
        lastOn = on;
        for (auto* c : getChildren())
            if (c != power.get()) c->setAlpha (on ? 1.0f : 0.38f);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const bool on = isModuleOn();
        // drop shadow + body
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0, 3.0f), 12.0f);
        juce::ColourGradient body (panelHi.withAlpha (0.96f), r.getX(), r.getY(), panel, r.getX(), r.getBottom(), false);
        g.setGradientFill (body);
        g.fillRoundedRectangle (r, 12.0f);
        // top light line
        juce::ColourGradient line (violet.withAlpha (on ? 0.0f : 0.0f), r.getX(), r.getY(),
                                   violet.withAlpha (on ? 0.55f : 0.12f), r.getCentreX(), r.getY(), false);
        line.addColour (1.0, violet.withAlpha (0.0f));
        g.setGradientFill (line);
        g.fillRect (r.getX() + 12.0f, r.getY(), r.getWidth() - 24.0f, 1.5f);
        g.setColour (on ? border.brighter (0.15f) : border);
        g.drawRoundedRectangle (r, 12.0f, 1.0f);
        // title bar
        auto t = r.removeFromTop ((float) titleH).reduced (14.0f, 0.0f);
        if (power != nullptr) t.removeFromLeft (26.0f);
        auto titleArea = t;
        juce::GlyphArrangement ga;
        const auto tf = font (13.5f, true).withExtraKerningFactor (0.18f);
        ga.addLineOfText (tf, titleText, titleArea.getX(), titleArea.getCentreY() + 5.0f);
        g.setColour (on ? text : textDim);
        ga.draw (g);
        const float tw = ga.getBoundingBox (0, -1, true).getWidth();
        if (subText.isNotEmpty())
            drawTracked (g, subText, titleArea.withTrimmedLeft (tw + 10.0f), 10.0f, on ? violet : textFaint,
                         juce::Justification::centredLeft, true, 0.14f);
    }

    void resized() override
    {
        if (power) power->setBounds (10, (titleH - 22) / 2 + 1, 22, 22);
        layout();
    }

protected:
    virtual void layout() {}
    static constexpr int titleH = 30;

private:
    juce::String titleText, subText;
    std::unique_ptr<PowerButton> power;
    std::atomic<float>* powerParam = nullptr;
    bool lastOn = true;
};

// ---------------------------------------------------------------------------
/** Vertical gain-reduction meter (fills downward). */
class GrMeter final : public juce::Component
{
public:
    void setValue (float grDb) { const float v = juce::jlimit (0.0f, 24.0f, grDb); if (std::abs (v - value) > 0.05f) { value = v; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat();
        auto label = r.removeFromBottom (14.0f);
        drawTracked (g, "GR", label, 9.5f, textFaint);
        g.setColour (bg0);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (border);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        const float frac = value / 24.0f;
        auto bar = r.reduced (2.0f).removeFromTop (r.reduced (2.0f).getHeight() * frac);
        juce::ColourGradient gr (magenta, bar.getX(), bar.getBottom(), violet, bar.getX(), r.getY(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (bar, 2.0f);
        for (float db : { 3.0f, 6.0f, 12.0f, 18.0f })
        {
            const float y = r.getY() + 2.0f + (r.getHeight() - 4.0f) * db / 24.0f;
            g.setColour (textFaint.withAlpha (0.6f));
            g.fillRect (r.getX(), y, 3.0f, 1.0f);
        }
    }
private:
    float value = 0.0f;
};

/** Stereo peak meter with hold. */
class StereoMeter final : public juce::Component
{
public:
    void setLevels (float l, float r)
    {
        auto upd = [] (float& disp, float& hold, int& holdT, float v)
        {
            const float db = juce::Decibels::gainToDecibels (v, -60.0f);
            disp = db > disp ? db : std::max (-60.0f, disp - 1.4f);
            if (db >= hold) { hold = db; holdT = 30; } else if (--holdT < 0) hold = std::max (-60.0f, hold - 0.8f);
        };
        upd (dl, hl, tl, l); upd (dr, hr, tr, r);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat();
        const float w = (r.getWidth() - 3.0f) * 0.5f;
        drawBar (g, r.removeFromLeft (w), dl, hl);
        r.removeFromLeft (3.0f);
        drawBar (g, r, dr, hr);
    }
private:
    static void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float db, float hold)
    {
        using namespace theme;
        g.setColour (bg0);
        g.fillRoundedRectangle (r, 2.0f);
        const float f = juce::jmap (db, -60.0f, 6.0f, 0.0f, 1.0f);
        auto bar = r.withTrimmedTop (r.getHeight() * (1.0f - juce::jlimit (0.0f, 1.0f, f)));
        juce::ColourGradient gr (violetDeep, r.getX(), r.getBottom(), magenta, r.getX(), r.getY(), false);
        gr.addColour (0.82, violetHi);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (bar, 2.0f);
        const float hy = r.getY() + r.getHeight() * (1.0f - juce::jlimit (0.0f, 1.0f, juce::jmap (hold, -60.0f, 6.0f, 0.0f, 1.0f)));
        g.setColour (hold > -0.1f ? juce::Colours::red : text);
        g.fillRect (r.getX(), hy, r.getWidth(), 1.5f);
    }
    float dl = -60, dr = -60, hl = -60, hr = -60; int tl = 0, tr = 0;
};
} // namespace uv
