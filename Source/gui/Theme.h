// ============================================================================
//  Theme.h : ULTIMATE VOCAL visual identity - black / violet neon studio.
// ============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace uv::theme
{
inline const juce::Colour bg0        { 0xff06040b };   // deepest black-violet
inline const juce::Colour bg1        { 0xff0c0815 };
inline const juce::Colour panel      { 0xff110b1d };
inline const juce::Colour panelHi    { 0xff1a1130 };
inline const juce::Colour border     { 0xff2a1d46 };
inline const juce::Colour borderHi   { 0xff4b2f83 };
inline const juce::Colour violet     { 0xffa855f7 };   // main accent
inline const juce::Colour violetHi   { 0xffd8b4fe };
inline const juce::Colour violetDeep { 0xff6d28d9 };
inline const juce::Colour magenta    { 0xfff056d8 };   // "hard tune" / MIDI accent
inline const juce::Colour ice        { 0xff8be9fd };   // detected-pitch trace
inline const juce::Colour text       { 0xfff1ebff };
inline const juce::Colour textDim    { 0xffa196c2 };
inline const juce::Colour textFaint  { 0xff5d5279 };
inline const juce::Colour trackOff   { 0xff261c3b };

/** Bahnschrift (Windows 10/11) gives the futuristic DIN look; falls back to the system sans. */
inline juce::String typefaceName()
{
    static const juce::String name = []
    {
        const auto all = juce::Font::findAllTypefaceNames();
        for (auto n : { "Bahnschrift", "Segoe UI", "DejaVu Sans" })
            if (all.contains (n)) return juce::String (n);
        return juce::Font::getDefaultSansSerifFontName();
    }();
    return name;
}

inline juce::Font font (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (typefaceName(), height, bold ? juce::Font::bold : juce::Font::plain));
}

/** Small-caps style label text with tracking. */
inline void drawTracked (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float height,
                         juce::Colour c, juce::Justification j = juce::Justification::centred, bool bold = true, float tracking = 0.12f)
{
    juce::GlyphArrangement ga;
    auto f = font (height, bold).withExtraKerningFactor (tracking);
    ga.addFittedText (f, s, r.getX(), r.getY(), r.getWidth(), r.getHeight(), j, 1, 0.5f);
    g.setColour (c);
    ga.draw (g);
}

/** Neon glow stroke: several passes with growing width and fading alpha. */
inline void glowStroke (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, float glow = 1.0f)
{
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (c.withMultipliedAlpha (0.10f * glow));
        g.strokePath (p, juce::PathStrokeType (width + (float) i * 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace uv::theme
