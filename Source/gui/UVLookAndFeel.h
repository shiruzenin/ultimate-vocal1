// ============================================================================
//  UVLookAndFeel.h : custom neon knobs, pills, combo boxes and menus.
// ============================================================================
#pragma once
#include "Theme.h"

namespace uv
{
class UVLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    UVLookAndFeel()
    {
        using namespace theme;
        setColour (juce::ResizableWindow::backgroundColourId, bg0);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, violetDeep);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::PopupMenu::headerTextColourId, violet);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::backgroundColourId, bg1);
        setColour (juce::ComboBox::outlineColourId, border);
        setColour (juce::ComboBox::arrowColourId, violet);
        setColour (juce::TooltipWindow::backgroundColourId, panelHi);
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, borderHi);
        setColour (juce::TextEditor::backgroundColourId, bg1);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, border);
        setColour (juce::TextEditor::focusedOutlineColourId, violet);
        setColour (juce::AlertWindow::backgroundColourId, panel);
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, borderHi);
        setColour (juce::TextButton::buttonColourId, panelHi);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::Label::textColourId, text);
    }

    // ------------------------------------------------------------------ knobs
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        using namespace theme;
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float size = std::min (bounds.getWidth(), bounds.getHeight());
        const auto c = bounds.getCentre();
        const float r = size * 0.5f - 3.0f;
        const float arcW = juce::jmax (2.5f, size * 0.055f);
        const bool bipolar = s.getProperties().getWithDefault ("bipolar", false);
        const bool hero = s.getProperties().getWithDefault ("hero", false);
        const juce::Colour accent = s.getProperties().contains ("accent")
                                        ? juce::Colour ((juce::uint32) (juce::int64) s.getProperties()["accent"]) : violet;
        const float alpha = s.isEnabled() ? 1.0f : 0.4f;
        const float angle = startAngle + pos * (endAngle - startAngle);

        // soft halo behind the knob
        juce::ColourGradient halo (accent.withAlpha (0.16f * alpha), c.x, c.y, accent.withAlpha (0.0f), c.x, c.y + r * 1.15f, true);
        g.setGradientFill (halo);
        g.fillEllipse (juce::Rectangle<float> (r * 2.3f, r * 2.3f).withCentre (c));

        // track
        juce::Path track;
        track.addCentredArc (c.x, c.y, r - arcW * 0.5f, r - arcW * 0.5f, 0.0f, startAngle, endAngle, true);
        g.setColour (trackOff.withMultipliedAlpha (alpha));
        g.strokePath (track, juce::PathStrokeType (arcW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // tick marks around (hero knob only)
        if (hero)
            for (int i = 0; i <= 20; ++i)
            {
                const float a = startAngle + (float) i / 20.0f * (endAngle - startAngle);
                const float r1 = r + 3.0f, r2 = r + (i % 5 == 0 ? 8.0f : 5.0f);
                g.setColour ((i % 5 == 0 ? textDim : textFaint).withMultipliedAlpha (alpha));
                g.drawLine (c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), c.x + r2 * std::sin (a), c.y - r2 * std::cos (a), 1.2f);
            }

        // value arc with neon glow
        const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
        if (std::abs (angle - from) > 0.001f)
        {
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, r - arcW * 0.5f, r - arcW * 0.5f, 0.0f, std::min (from, angle), std::max (from, angle), true);
            theme::glowStroke (g, arc, accent.withMultipliedAlpha (alpha), arcW, 1.2f);
            g.setColour (accent.brighter (0.6f).withMultipliedAlpha (0.55f * alpha));
            g.strokePath (arc, juce::PathStrokeType (arcW * 0.35f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // body
        const float br = r - arcW - (hero ? 6.0f : 4.0f);
        const auto body = juce::Rectangle<float> (br * 2.0f, br * 2.0f).withCentre (c);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (body.translated (0.0f, 2.5f).expanded (1.0f));
        juce::ColourGradient bodyGrad (juce::Colour (0xff2c2145), c.x, c.y - br, juce::Colour (0xff0d0917), c.x, c.y + br, false);
        g.setGradientFill (bodyGrad);
        g.fillEllipse (body);
        g.setColour (juce::Colour (0xff3d2c62).withMultipliedAlpha (alpha));
        g.drawEllipse (body.reduced (0.5f), 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawEllipse (body.reduced (2.5f), 1.0f);

        // pointer
        const float p1 = br * 0.30f, p2 = br * 0.86f;
        const juce::Point<float> a1 (c.x + p1 * std::sin (angle), c.y - p1 * std::cos (angle));
        const juce::Point<float> a2 (c.x + p2 * std::sin (angle), c.y - p2 * std::cos (angle));
        juce::Path ptr; ptr.startNewSubPath (a1); ptr.lineTo (a2);
        theme::glowStroke (g, ptr, (s.isEnabled() ? text : textDim), hero ? 3.0f : 2.2f, 0.8f);
        g.setColour (accent.withMultipliedAlpha (alpha));
        g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (a2));
    }

    // ------------------------------------------------------------- buttons
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace theme;
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        const float rad = r.getHeight() * 0.5f;
        if (on)
        {
            juce::ColourGradient gr (violet, r.getX(), r.getY(), violetDeep, r.getRight(), r.getBottom(), false);
            g.setGradientFill (gr);
            g.fillRoundedRectangle (r, rad);
            g.setColour (violet.withAlpha (0.35f));
            g.drawRoundedRectangle (r.expanded (1.5f), rad + 1.5f, 2.0f);
        }
        else
        {
            g.setColour (over ? panelHi.brighter (0.08f) : panelHi);
            g.fillRoundedRectangle (r, rad);
            g.setColour (down ? violet : (over ? borderHi : border));
            g.drawRoundedRectangle (r, rad, 1.0f);
        }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        using namespace theme;
        const auto col = b.getToggleState() ? juce::Colours::white : (b.isEnabled() ? text : textFaint);
        drawTracked (g, b.getButtonText(), b.getLocalBounds().toFloat(), std::min (13.0f, b.getHeight() * 0.48f), col);
    }

    // ----------------------------------------------------------- combo box
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace theme;
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (bg1);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (box.hasKeyboardFocus (true) || box.isMouseOver (true) ? borderHi : border);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        juce::Path arrow;
        const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
        arrow.startNewSubPath (ax - 4.0f, ay - 2.0f); arrow.lineTo (ax, ay + 2.5f); arrow.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (violet);
        g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    juce::Font getComboBoxFont (juce::ComboBox& b) override { return theme::font (std::min (15.0f, b.getHeight() * 0.55f), true); }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setJustificationType (juce::Justification::centredLeft);
    }

    juce::Font getPopupMenuFont() override { return theme::font (15.0f); }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (theme::panel);
        g.setColour (theme::borderHi);
        g.drawRect (0, 0, w, h, 1);
    }

    juce::Font getAlertWindowTitleFont() override   { return theme::font (18.0f, true); }
    juce::Font getAlertWindowMessageFont() override { return theme::font (15.0f); }
    juce::Font getAlertWindowFont() override        { return theme::font (14.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return theme::font (std::min (14.0f, h * 0.5f), true); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
};
} // namespace uv
