// ============================================================================
//  PitchViews.h : key selector (piano octave) + live pitch graph.
// ============================================================================
#pragma once
#include "Components.h"
#include "../PluginProcessor.h"

namespace uv
{
inline juce::String midiNoteName (int n)
{
    if (n < 0) return "-";
    return noteNames()[n % 12] + juce::String (n / 12 - 1);
}

// ---------------------------------------------------------------------------
class KeySelector final : public juce::Component, public juce::SettableTooltipClient
{
public:
    bool isMidiMode() const { return midiMode; }
    bool hasMidiNotes() const { return midiMask != 0; }

    KeySelector (UltimateVocalProcessor& p) : proc (p)
    {
        keyAtt = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("pitch_key"),
                                                              [this] (float v) { key = juce::roundToInt (v); repaint(); });
        scaleAtt = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter ("pitch_scale"),
                                                                [this] (float v) { scale = juce::roundToInt (v); repaint(); });
        keyAtt->sendInitialUpdate(); scaleAtt->sendInitialUpdate();
        setTooltip ("Click a key to set the root note of your song. Glowing keys = notes of the scale.");
    }

    void refresh()
    {
        const int mm = proc.meters.midiMask.load();
        const int tn = proc.meters.targetNote.load();
        const bool midiOn = proc.apvts.getRawParameterValue ("pitch_midi")->load() > 0.5f;
        const int t = tn >= 0 && proc.meters.detectedMidi.load() > 0.0f ? tn % 12 : -1;
        if (mm != midiMask || t != target || midiOn != midiMode) { midiMask = mm; target = t; midiMode = midiOn; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const uint16_t scaleMask = (midiMode && midiMask != 0) ? (uint16_t) midiMask : dsp::Scales::pitchClassMask (key, scale);
        auto r = getLocalBounds().toFloat();
        const float ww = r.getWidth() / 7.0f;
        static const int whites[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const int blacks[5] = { 1, 3, 6, 8, 10 };
        static const float blackPos[5] = { 1, 2, 4, 5, 6 };   // boundary index between whites

        for (int i = 0; i < 7; ++i)
        {
            const int pc = whites[i];
            auto k = juce::Rectangle<float> (r.getX() + ww * (float) i, r.getY(), ww, r.getHeight()).reduced (1.5f, 0.0f);
            const bool inScale = scaleMask & (1 << pc);
            juce::Colour top = inScale ? juce::Colour (0xff2a1a4a) : juce::Colour (0xff15101f);
            juce::Colour bot = inScale ? juce::Colour (0xff3d2470) : juce::Colour (0xff100b18);
            if (pc == key && ! midiMode) { top = violet; bot = violetDeep; }
            juce::ColourGradient kg (top, k.getX(), k.getY(), bot, k.getX(), k.getBottom(), false);
            g.setGradientFill (kg);
            g.fillRoundedRectangle (k, 4.0f);
            g.setColour (pc == target ? magenta : border);
            g.drawRoundedRectangle (k, 4.0f, pc == target ? 2.0f : 1.0f);
            drawTracked (g, noteNames()[pc], k.removeFromBottom (16.0f), 10.0f,
                         pc == key ? juce::Colours::white : (inScale ? violetHi : textFaint));
        }
        const float bw = ww * 0.62f, bh = r.getHeight() * 0.58f;
        for (int i = 0; i < 5; ++i)
        {
            const int pc = blacks[i];
            auto k = juce::Rectangle<float> (r.getX() + ww * blackPos[i] - bw * 0.5f, r.getY(), bw, bh);
            const bool inScale = scaleMask & (1 << pc);
            juce::Colour top = inScale ? juce::Colour (0xff4a2a85) : juce::Colour (0xff07050c);
            juce::Colour bot = inScale ? juce::Colour (0xff2b1650) : juce::Colour (0xff030206);
            if (pc == key && ! midiMode) { top = violetHi; bot = violet; }
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.fillRoundedRectangle (k.translated (0, 2.0f), 3.0f);
            juce::ColourGradient kg (top, k.getX(), k.getY(), bot, k.getX(), k.getBottom(), false);
            g.setGradientFill (kg);
            g.fillRoundedRectangle (k, 3.0f);
            g.setColour (pc == target ? magenta : (inScale ? borderHi : juce::Colour (0xff1d1530)));
            g.drawRoundedRectangle (k, 3.0f, pc == target ? 2.0f : 1.0f);
            if (pc == key || inScale)
                drawTracked (g, noteNames()[pc], k.removeFromBottom (14.0f), 8.5f, pc == key ? bg0 : violetHi);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto r = getLocalBounds().toFloat();
        const float ww = r.getWidth() / 7.0f, bw = ww * 0.62f, bh = r.getHeight() * 0.58f;
        static const int whites[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const int blacks[5] = { 1, 3, 6, 8, 10 };
        static const float blackPos[5] = { 1, 2, 4, 5, 6 };
        int pc = -1;
        if (e.position.y < bh)
            for (int i = 0; i < 5; ++i)
                if (std::abs (e.position.x - (r.getX() + ww * blackPos[i])) < bw * 0.5f) pc = blacks[i];
        if (pc < 0) pc = whites[juce::jlimit (0, 6, (int) ((e.position.x - r.getX()) / ww))];
        keyAtt->setValueAsCompleteGesture ((float) pc);
    }

private:
    UltimateVocalProcessor& proc;
    std::unique_ptr<juce::ParameterAttachment> keyAtt, scaleAtt;
    int key = 9, scale = 2, midiMask = 0, target = -1;
    bool midiMode = false;
};

// ---------------------------------------------------------------------------
/** Scrolling pitch graph: detected voice (ice) vs corrected output (violet). */
class PitchHistory final : public juce::Component
{
public:
    explicit PitchHistory (UltimateVocalProcessor& p) : proc (p)
    {
        detected.assign (numPoints, -1.0f); corrected.assign (numPoints, -1.0f);
    }

    void tick()
    {
        const float d = proc.meters.detectedMidi.load();
        const float c = proc.meters.correctionCents.load();
        const int tn = proc.meters.targetNote.load();
        detected[(size_t) pos] = d;
        corrected[(size_t) pos] = d > 0.0f ? d + c * 0.01f : -1.0f;
        pos = (pos + 1) % numPoints;
        if (d > 0.0f)
        {
            centre = centre < 0.0f ? (float) tn : centre + 0.08f * ((float) tn - centre);
            lastTarget = tn; lastCents = (d - (float) tn) * 100.0f; holdFrames = 20;
        }
        else if (--holdFrames < 0) lastTarget = -1;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat();
        g.setColour (bg0);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (border);
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

        auto readout = r.removeFromRight (92.0f);
        auto plot = r.reduced (8.0f, 6.0f);
        const float span = 7.0f;                     // semitones visible
        const float mid = centre < 0.0f ? 69.0f : centre;
        auto yFor = [&] (float m) { return juce::jmap (m, mid + span * 0.5f, mid - span * 0.5f, plot.getY(), plot.getBottom()); };

        const int key = juce::roundToInt (proc.apvts.getRawParameterValue ("pitch_key")->load());
        const int scale = juce::roundToInt (proc.apvts.getRawParameterValue ("pitch_scale")->load());
        const uint16_t mask = dsp::Scales::pitchClassMask (key, scale);
        g.setFont (font (9.5f, true));
        for (int n = (int) std::floor (mid - span * 0.5f); n <= (int) std::ceil (mid + span * 0.5f); ++n)
        {
            const float y = yFor ((float) n);
            if (y < plot.getY() - 1 || y > plot.getBottom() + 1) continue;
            const bool in = mask & (1 << (((n % 12) + 12) % 12));
            g.setColour (in ? borderHi.withAlpha (0.7f) : border.withAlpha (0.35f));
            g.fillRect (plot.getX() + 26.0f, y, plot.getWidth() - 26.0f, in ? 1.0f : 0.6f);
            if (in) { g.setColour (textDim); g.drawText (midiNoteName (n), juce::Rectangle<float> (plot.getX(), y - 6.0f, 26.0f, 12.0f), juce::Justification::centredLeft); }
        }

        auto drawTrace = [&] (const std::vector<float>& v, juce::Colour col, float width, bool glow)
        {
            juce::Path p; bool pen = false;
            const float x0 = plot.getX() + 26.0f, w = plot.getWidth() - 26.0f;
            for (int i = 0; i < numPoints; ++i)
            {
                const float m = v[(size_t) ((pos + i) % numPoints)];
                const float x = x0 + w * (float) i / (float) (numPoints - 1);
                if (m <= 0.0f || std::abs (m - mid) > span) { pen = false; continue; }
                const float y = yFor (m);
                if (! pen) { p.startNewSubPath (x, y); pen = true; } else p.lineTo (x, y);
            }
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (plot.toNearestInt());
            if (glow) theme::glowStroke (g, p, col, width, 1.2f);
            else { g.setColour (col); g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
        };
        drawTrace (detected, ice.withAlpha (0.55f), 1.2f, false);
        drawTrace (corrected, violetHi, 2.0f, true);

        // readout: target note + how far the singer was
        g.setColour (border);
        g.fillRect (readout.getX(), readout.getY() + 8.0f, 1.0f, readout.getHeight() - 16.0f);
        auto ro = readout.reduced (6.0f, 8.0f);
        drawTracked (g, "NOTE", ro.removeFromTop (12.0f), 9.5f, textFaint);
        g.setColour (lastTarget >= 0 ? text : textFaint);
        g.setFont (font (28.0f, true));
        g.drawText (midiNoteName (lastTarget), ro.removeFromTop (34.0f), juce::Justification::centred);
        const float cents = lastTarget >= 0 ? lastCents : 0.0f;
        drawTracked (g, lastTarget >= 0 ? ((cents > 0 ? "+" : "") + juce::String (juce::roundToInt (cents)) + " CT") : "--",
                     ro.removeFromTop (14.0f), 10.5f, std::abs (cents) > 25.0f ? magenta : violetHi);
        // tuning needle
        auto bar = ro.removeFromTop (14.0f).reduced (2.0f, 4.0f);
        g.setColour (trackOff);
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (textFaint);
        g.fillRect (bar.getCentreX() - 0.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f);
        if (lastTarget >= 0)
        {
            const float x = bar.getCentreX() + juce::jlimit (-1.0f, 1.0f, cents / 50.0f) * bar.getWidth() * 0.5f;
            g.setColour (std::abs (cents) > 25.0f ? magenta : violet);
            g.fillRoundedRectangle (juce::Rectangle<float> (4.0f, bar.getHeight() + 6.0f).withCentre ({ x, bar.getCentreY() }), 2.0f);
        }
    }

private:
    static constexpr int numPoints = 150;   // 5 s at 30 Hz
    UltimateVocalProcessor& proc;
    std::vector<float> detected, corrected;
    int pos = 0, lastTarget = -1, holdFrames = 0;
    float centre = -1.0f, lastCents = 0.0f;
};
} // namespace uv
