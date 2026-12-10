#include "EqGraph.h"

namespace uv
{
EqGraph::EqGraph (UltimateVocalProcessor& p) : proc (p), state (p.apvts)
{
    setTooltip ("Drag a node: frequency & gain  |  wheel: Q  |  double-click: reset gain  |  LC / HC: cuts");
}

// ------------------------------------------------------------------ mapping
float EqGraph::xForFreq (float f) const
{
    const auto r = plotArea();
    return r.getX() + r.getWidth() * (float) (std::log (f / 20.0f) / std::log (1000.0f));
}
float EqGraph::freqForX (float x) const
{
    const auto r = plotArea();
    return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth()));
}
float EqGraph::yForDb (float db) const
{
    const auto r = plotArea().reduced (0.0f, 8.0f);
    return juce::jmap (db, maxDb, minDb, r.getY(), r.getBottom());
}
float EqGraph::dbForY (float y) const
{
    const auto r = plotArea().reduced (0.0f, 8.0f);
    return juce::jmap (y, r.getY(), r.getBottom(), maxDb, minDb);
}
float EqGraph::ySpectrum (float db) const
{
    const auto r = plotArea();
    return juce::jmap (juce::jlimit (-90.0f, 0.0f, db), 0.0f, -90.0f, r.getY() + 6.0f, r.getBottom());
}

dsp::EqParams EqGraph::readParams() const
{
    dsp::EqParams p;
    auto v = [this] (const juce::String& id) { return state.getRawParameterValue (id)->load(); };
    for (int b = 0; b < 8; ++b)
        p.bands[(size_t) b] = { v (bandId (b, "freq")), v (bandId (b, "gain")), v (bandId (b, "q")) };
    p.lowCutHz = v ("eq_lowcut");   p.lowCutSlope  = juce::roundToInt (v ("eq_lowcut_slope"));
    p.highCutHz = v ("eq_highcut"); p.highCutSlope = juce::roundToInt (v ("eq_highcut_slope"));
    return p;
}

juce::Point<float> EqGraph::nodePosition (int i, const dsp::EqParams& p) const
{
    if (i < 8) return { xForFreq (p.bands[(size_t) i].freq), yForDb (juce::jlimit (minDb, maxDb, p.bands[(size_t) i].gainDb)) };
    const float y = plotArea().getBottom() - 14.0f;
    return { xForFreq (i == 8 ? p.lowCutHz : p.highCutHz), y };
}

int EqGraph::hitTest (juce::Point<float> pt) const
{
    const auto p = readParams();
    int best = -1; float bestD = 13.0f;
    for (int i = 0; i < 10; ++i)
    {
        const float d = nodePosition (i, p).getDistanceFrom (pt);
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

// ------------------------------------------------------------------ analyser
void EqGraph::tick()
{
    const int got = proc.analyzer.pull (pullBuf.data(), (int) pullBuf.size());
    for (int i = 0; i < got; ++i)
    {
        ring[(size_t) ringPos] = pullBuf[(size_t) i];
        ringPos = (ringPos + 1) % fftSize;
    }
    newSamples += got;

    if (newSamples >= fftSize / 4)
    {
        newSamples = 0;
        for (int i = 0; i < fftSize; ++i) fftData[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)];
        std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
        window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data(), true);
        const float norm = 4.0f / (float) fftSize;            // Hann: full-scale sine -> 0 dB
        const double fs = proc.getCurrentSampleRate();
        for (int b = 1; b < fftSize / 2; ++b)
        {
            const float f = (float) (b * fs / fftSize);
            const float tilt = 3.0f * std::log2 (std::max (20.0f, f) / 1000.0f);   // +3 dB/oct display slope
            const float db = juce::Decibels::gainToDecibels (fftData[(size_t) b] * norm, -120.0f) + tilt;
            float& s = spectrumDb[(size_t) b];
            s = db > s ? s + 0.6f * (db - s) : std::max (db, s - 1.6f);   // fast attack, smooth fall
        }
    }

    // build the spectrum path (pixel columns, max over covered bins)
    const auto r = plotArea();
    const double fs = proc.getCurrentSampleRate();
    specPath.clear();
    bool started = false;
    float prevY = r.getBottom();
    for (float x = r.getX(); x <= r.getRight(); x += 2.0f)
    {
        const float f0 = freqForX (x), f1 = freqForX (x + 2.0f);
        int b0 = juce::jlimit (1, fftSize / 2 - 1, (int) (f0 * fftSize / fs));
        int b1 = juce::jlimit (b0, fftSize / 2 - 1, (int) (f1 * fftSize / fs));
        float db = -120.0f;
        if (b1 > b0) for (int b = b0; b <= b1; ++b) db = std::max (db, spectrumDb[(size_t) b]);
        else
        {
            const float fb = (float) (f0 * fftSize / fs);
            const int i0 = juce::jlimit (1, fftSize / 2 - 2, (int) fb);
            const float t = fb - (float) i0;
            db = spectrumDb[(size_t) i0] + t * (spectrumDb[(size_t) i0 + 1] - spectrumDb[(size_t) i0]);
        }
        float y = ySpectrum (db);
        y = prevY + 0.65f * (y - prevY);
        prevY = y;
        if (! started) { specPath.startNewSubPath (x, r.getBottom()); specPath.lineTo (x, y); started = true; }
        else specPath.lineTo (x, y);
    }
    specPath.lineTo (r.getRight(), r.getBottom());
    specPath.closeSubPath();

    // EQ curve cache invalidation
    const auto p = readParams();
    std::vector<float> vals;
    for (auto& b : p.bands) { vals.push_back (b.freq); vals.push_back (b.gainDb); vals.push_back (b.q); }
    vals.push_back (p.lowCutHz); vals.push_back ((float) p.lowCutSlope);
    vals.push_back (p.highCutHz); vals.push_back ((float) p.highCutSlope); vals.push_back ((float) selected);
    vals.push_back (state.getRawParameterValue ("eq_on")->load());
    if (vals != lastValues) { lastValues = vals; cacheValid = false; }
    repaint();
}

// ------------------------------------------------------------------ painting
void EqGraph::paint (juce::Graphics& g)
{
    using namespace theme;
    const auto full = getLocalBounds().toFloat();
    const auto r = plotArea();
    const bool eqOn = state.getRawParameterValue ("eq_on")->load() > 0.5f;
    const double fs = proc.getCurrentSampleRate();

    // background
    juce::ColourGradient bg (juce::Colour (0xff0a0613), r.getX(), r.getY(), juce::Colour (0xff05030a), r.getX(), r.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (full, 8.0f);

    // grid
    g.setFont (font (10.0f));
    for (int f : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
    {
        const float x = xForFreq ((float) f);
        g.setColour (border.withAlpha (f == 1000 || f == 100 || f == 10000 ? 0.9f : 0.5f));
        g.fillRect (x, r.getY(), 1.0f, r.getHeight());
        const auto lbl = f >= 1000 ? juce::String (f / 1000) + "k" : juce::String (f);
        g.setColour (textFaint);
        g.drawText (lbl, juce::Rectangle<float> (x - 20.0f, r.getBottom() + 2.0f, 40.0f, 13.0f), juce::Justification::centred);
    }
    for (int dbi : { -12, -6, 0, 6, 12 })
    {
        const float db = (float) dbi;
        const float y = yForDb (db);
        g.setColour (border.withAlpha (dbi == 0 ? 1.0f : 0.45f));
        g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
        g.setColour (textFaint);
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), juce::Rectangle<float> (r.getRight() + 2.0f, y - 7.0f, 24.0f, 14.0f),
                    juce::Justification::centredLeft);
    }

    // spectrum
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.toNearestInt());
        juce::ColourGradient sg (violet.withAlpha (0.38f), r.getX(), r.getY(), violetDeep.withAlpha (0.05f), r.getX(), r.getBottom(), false);
        g.setGradientFill (sg);
        g.fillPath (specPath);
        g.setColour (violetHi.withAlpha (0.45f));
        g.strokePath (specPath, juce::PathStrokeType (1.0f));
    }

    // EQ curve
    const auto p = readParams();
    if (! cacheValid)
    {
        curvePath.clear(); bandPath.clear();
        bool first = true;
        for (float x = r.getX(); x <= r.getRight() + 0.5f; x += 2.0f)
        {
            const float f = freqForX (x);
            const float db = (float) dsp::ParametricEQ::responseDb (p, fs, f);
            const float y = yForDb (juce::jlimit (minDb - 6.0f, maxDb + 6.0f, db));
            if (first) { curvePath.startNewSubPath (x, y); first = false; } else curvePath.lineTo (x, y);
        }
        if (selected >= 0 && selected < 8)
        {
            const auto& b = p.bands[(size_t) selected];
            bandPath.startNewSubPath (r.getX(), yForDb (0.0f));
            for (float x = r.getX(); x <= r.getRight() + 0.5f; x += 2.0f)
            {
                const float db = (float) dsp::Svf::magnitudeDb (dsp::ParametricEQ::bandType (selected), fs, b.freq, b.q, b.gainDb, freqForX (x));
                bandPath.lineTo (x, yForDb (juce::jlimit (minDb, maxDb, db)));
            }
            bandPath.lineTo (r.getRight(), yForDb (0.0f));
            bandPath.closeSubPath();
        }
        cacheValid = true;
    }
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.toNearestInt());
        if (eqOn && ! bandPath.isEmpty())
        {
            g.setColour (magenta.withAlpha (0.13f));
            g.fillPath (bandPath);
        }
        juce::Path fillP (curvePath);
        fillP.lineTo (r.getRight(), yForDb (0.0f));
        fillP.lineTo (r.getX(), yForDb (0.0f));
        fillP.closeSubPath();
        g.setColour (violet.withAlpha (eqOn ? 0.10f : 0.04f));
        g.fillPath (fillP);
        theme::glowStroke (g, curvePath, eqOn ? violetHi : textFaint, 2.0f, eqOn ? 1.3f : 0.3f);
    }

    // nodes
    for (int i = 0; i < 10; ++i)
    {
        const auto pt = nodePosition (i, p);
        const bool sel = i == selected, hov = i == hover || i == dragging;
        if (i >= 8)
        {
            const bool active = i == 8 || p.highCutHz < 19900.0f;
            juce::Path d;
            d.addRoundedRectangle (juce::Rectangle<float> (26.0f, 16.0f).withCentre (pt), 4.0f);
            g.setColour ((hov ? violetDeep : bg1).withAlpha (0.95f));
            g.fillPath (d);
            g.setColour (active ? violet : textFaint);
            g.strokePath (d, juce::PathStrokeType (1.0f));
            theme::drawTracked (g, i == 8 ? "LC" : "HC", juce::Rectangle<float> (26.0f, 16.0f).withCentre (pt), 9.5f, active ? text : textFaint);
            continue;
        }
        const float rad = sel ? 9.0f : 7.5f;
        const auto c = juce::Rectangle<float> (rad * 2, rad * 2).withCentre (pt);
        if (sel || hov)
        {
            g.setColour ((sel ? magenta : violet).withAlpha (0.28f));
            g.fillEllipse (c.expanded (5.0f));
        }
        juce::ColourGradient ng (sel ? magenta : violet, c.getX(), c.getY(), sel ? violetDeep : juce::Colour (0xff3b1a78), c.getRight(), c.getBottom(), false);
        g.setGradientFill (ng);
        g.fillEllipse (c);
        g.setColour (juce::Colours::white.withAlpha (sel ? 0.9f : 0.5f));
        g.drawEllipse (c, 1.0f);
        g.setColour (juce::Colours::white);
        g.setFont (font (10.5f, true));
        g.drawText (juce::String (i + 1), c, juce::Justification::centred);
    }

    // readout for the hovered / selected node
    const int info = dragging >= 0 ? dragging : (hover >= 0 ? hover : -1);
    if (info >= 0)
    {
        juce::String s;
        if (info < 8)
        {
            const auto& b = p.bands[(size_t) info];
            s = "BAND " + juce::String (info + 1) + "   " + formatValue (b.freq, Unit::hz) + "   " + formatValue (b.gainDb, Unit::db)
                + "   Q " + juce::String (b.q, 2);
        }
        else s = (info == 8 ? "LOW CUT  " + formatValue (p.lowCutHz, Unit::hz)
                            : "HIGH CUT  " + (p.highCutHz >= 19900.0f ? juce::String ("OFF") : formatValue (p.highCutHz, Unit::hz)));
        auto box = juce::Rectangle<float> (r.getX() + 10.0f, r.getY() + 8.0f, 300.0f, 22.0f);
        g.setColour (bg0.withAlpha (0.8f));
        g.fillRoundedRectangle (box, 5.0f);
        g.setColour (borderHi);
        g.drawRoundedRectangle (box, 5.0f, 1.0f);
        theme::drawTracked (g, s, box.reduced (8.0f, 0.0f), 11.0f, text, juce::Justification::centredLeft, true, 0.06f);
    }

    g.setColour (border);
    g.drawRoundedRectangle (full.reduced (0.5f), 8.0f, 1.0f);
}

// ------------------------------------------------------------------ mouse
juce::StringArray EqGraph::gestureIds (int i) const
{
    if (i < 8) return { bandId (i, "freq"), bandId (i, "gain") };
    return { i == 8 ? "eq_lowcut" : "eq_highcut" };
}

void EqGraph::beginGesture (int i)
{
    for (auto& id : gestureIds (i)) if (auto* p = state.getParameter (id)) p->beginChangeGesture();
}
void EqGraph::endGesture()
{
    if (dragging < 0) return;
    for (auto& id : gestureIds (dragging)) if (auto* p = state.getParameter (id)) p->endChangeGesture();
}

void EqGraph::setParam (const juce::String& id, float v)
{
    if (auto* p = state.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (v)));
}

void EqGraph::mouseDown (const juce::MouseEvent& e)
{
    const int h = hitTest (e.position);
    if (h < 0) return;
    dragging = h;
    if (h < 8) { selected = h; if (onBandSelected) onBandSelected (h); }
    beginGesture (h);
    cacheValid = false;
    repaint();
}

void EqGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    const float f = juce::jlimit (20.0f, 20000.0f, freqForX (e.position.x));
    if (dragging < 8)
    {
        setParam (bandId (dragging, "freq"), f);
        if (! e.mods.isShiftDown()) setParam (bandId (dragging, "gain"), juce::jlimit (minDb, maxDb, dbForY (e.position.y)));
    }
    else setParam (dragging == 8 ? "eq_lowcut" : "eq_highcut", f);
    cacheValid = false;
    repaint();
}

void EqGraph::mouseUp (const juce::MouseEvent&)
{
    endGesture();
    dragging = -1;
    repaint();
}

void EqGraph::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitTest (e.position);
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void EqGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int h = hitTest (e.position);
    if (h >= 0 && h < 8)
    {
        auto* p = state.getParameter (bandId (h, "gain"));
        p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (0.0f)); p->endChangeGesture();
    }
    else if (h == 9)
    {
        auto* p = state.getParameter ("eq_highcut");
        p->beginChangeGesture(); p->setValueNotifyingHost (1.0f); p->endChangeGesture();
    }
    cacheValid = false;
}

void EqGraph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    int h = hitTest (e.position);
    if (h < 0) h = selected;
    if (h < 0 || h >= 8) return;
    auto* p = state.getParameter (bandId (h, "q"));
    const float q = p->convertFrom0to1 (p->getValue());
    const float nq = juce::jlimit (0.1f, 10.0f, q * std::pow (1.15f, w.deltaY * 6.0f));
    p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (nq)); p->endChangeGesture();
    cacheValid = false;
}
} // namespace uv
