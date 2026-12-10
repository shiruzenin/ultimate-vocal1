#include "PluginEditor.h"

namespace uv
{
// =================================================================== header
HeaderBar::HeaderBar (UltimateVocalProcessor& p)
    : proc (p), inGain (p.apvts, "in_gain", "Input", true), outGain (p.apvts, "out_gain", "Output", true)
{
    addAndMakeVisible (presetBox);
    presetBox.setTooltip ("Presets - your Key / Scale stay as they are when you switch");
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id <= 0) return;
        if (id < 1000) proc.presets.loadFactory (id - 1);
        else proc.presets.loadUser (presetBox.getItemText (presetBox.getSelectedItemIndex()));
        shownName = proc.presets.getCurrentName();
        repaint();
    };
    for (auto* b : { &prev, &next, &save }) addAndMakeVisible (b);
    prev.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    save.onClick = [this] { savePreset(); };
    prev.setTooltip ("Previous preset"); next.setTooltip ("Next preset");
    save.setTooltip ("Save the current settings as a user preset (Documents/Ultimate Vocal/Presets)");
    inGain.setCompact (true); outGain.setCompact (true);
    addAndMakeVisible (inGain); addAndMakeVisible (outGain); addAndMakeVisible (meter);
    refreshPresetList();
}

void HeaderBar::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);
    const auto& f = PresetManager::factory();
    juce::String lastCat;
    for (int i = 0; i < (int) f.size(); ++i)
    {
        if (f[(size_t) i].category != lastCat)
        {
            lastCat = f[(size_t) i].category;
            presetBox.addSectionHeading (lastCat == "Uzi" ? "UZI  -  MELODIC VIBES" : "VOCAL STYLES");
        }
        presetBox.addItem (f[(size_t) i].name, i + 1);
    }
    const auto user = proc.presets.getUserPresetNames();
    if (! user.isEmpty())
    {
        presetBox.addSectionHeading ("USER");
        for (int i = 0; i < user.size(); ++i) presetBox.addItem (user[i], 1000 + i);
    }
    shownName = {};
    tick();
}

void HeaderBar::step (int delta)
{
    const int n = presetBox.getNumItems();
    if (n == 0) return;
    int idx = presetBox.getSelectedItemIndex();
    idx = (idx < 0 ? 0 : (idx + delta + n) % n);
    presetBox.setSelectedItemIndex (idx, juce::sendNotificationSync);
}

void HeaderBar::savePreset()
{
    saveDialog = std::make_unique<juce::AlertWindow> ("Save preset", "Name of your preset:", juce::MessageBoxIconType::NoIcon);
    saveDialog->setLookAndFeel (&getLookAndFeel());
    saveDialog->addTextEditor ("name", proc.presets.getCurrentName() + " (mine)");
    saveDialog->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveDialog->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<HeaderBar> safe (this);
    saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int result)
    {
        if (safe == nullptr || safe->saveDialog == nullptr) return;
        if (result == 1)
        {
            const auto name = safe->saveDialog->getTextEditorContents ("name");
            if (safe->proc.presets.saveUser (name)) safe->refreshPresetList();
        }
        safe->saveDialog.reset();
    }), false);
}

void HeaderBar::tick()
{
    meter.setLevels (proc.meters.outL.load(), proc.meters.outR.load());
    if (proc.getLatencySamples() != shownLatency) { shownLatency = proc.getLatencySamples(); repaint(); }
    const auto name = proc.presets.getCurrentName();
    if (name != shownName)
    {
        shownName = name;
        int found = 0;
        for (int i = 0; i < presetBox.getNumItems(); ++i)
            if (presetBox.getItemText (i) == name) { found = presetBox.getItemId (i); break; }
        if (found > 0) presetBox.setSelectedId (found, juce::dontSendNotification);
        else presetBox.setText (name, juce::dontSendNotification);
        repaint();
    }
}

void HeaderBar::resized()
{
    auto r = getLocalBounds();
    auto right = r.removeFromRight (276).withTrimmedRight (16);
    meter.setBounds (right.removeFromRight (14).reduced (0, 12));
    right.removeFromRight (12);
    outGain.setBounds (right.removeFromRight (112).reduced (0, 9));
    right.removeFromRight (4);
    inGain.setBounds (right.removeFromRight (112).reduced (0, 9));

    auto centre = juce::Rectangle<int> (430, 10, 430, 30);
    prev.setBounds (centre.removeFromLeft (30));
    centre.removeFromLeft (6);
    save.setBounds (centre.removeFromRight (64));
    centre.removeFromRight (6);
    next.setBounds (centre.removeFromRight (30));
    centre.removeFromRight (6);
    presetBox.setBounds (centre);
}

void HeaderBar::paint (juce::Graphics& g)
{
    using namespace theme;
    auto r = getLocalBounds().toFloat();
    // logo mark: stylised waveform in a ring
    auto mark = juce::Rectangle<float> (16.0f, 9.0f, 42.0f, 42.0f);
    g.setColour (violet.withAlpha (0.18f));
    g.fillEllipse (mark.expanded (4.0f));
    juce::ColourGradient mg (violet, mark.getX(), mark.getY(), magenta, mark.getRight(), mark.getBottom(), false);
    g.setGradientFill (mg);
    g.drawEllipse (mark, 2.0f);
    juce::Path wave;
    const float bars[] = { 0.25f, 0.55f, 0.9f, 0.55f, 0.75f, 0.35f, 0.2f };
    for (int i = 0; i < 7; ++i)
    {
        const float x = mark.getX() + 9.0f + (float) i * 4.0f, h = bars[i] * 22.0f;
        wave.addRoundedRectangle (x, mark.getCentreY() - h * 0.5f, 2.4f, h, 1.2f);
    }
    g.fillPath (wave);

    juce::GlyphArrangement ga;
    ga.addLineOfText (font (24.0f, true).withExtraKerningFactor (0.16f), "ULTIMATE VOCAL", 70.0f, 31.0f);
    juce::Path titlePath; ga.createPath (titlePath);
    juce::ColourGradient tg (text, 70.0f, 10.0f, violetHi, 330.0f, 40.0f, false);
    g.setGradientFill (tg);
    g.fillPath (titlePath);
    drawTracked (g, "MELODIC EDITION", { 71.0f, 35.0f, 260.0f, 14.0f }, 10.5f, violet, juce::Justification::centredLeft, true, 0.42f);

    // preset description under the browser
    auto desc = juce::Rectangle<float> (430.0f, 42.0f, 430.0f, 14.0f);
    g.setColour (textDim);
    g.setFont (font (11.0f));
    g.drawFittedText (proc.presets.getCurrentDescription(), desc.toNearestInt(), juce::Justification::centred, 1);

    // latency badge
    const double fs = proc.getCurrentSampleRate();
    const bool liveOn = proc.apvts.getRawParameterValue ("pitch_live")->load() > 0.5f;
    const auto lat = juce::String (proc.getLatencySamples() * 1000.0 / std::max (1.0, fs), 1) + " MS LATENCY";
    drawTracked (g, lat, { 878.0f, 17.0f, 130.0f, 14.0f }, 9.0f, liveOn ? magenta : textFaint, juce::Justification::centredLeft);
    drawTracked (g, liveOn ? "LIVE - RECORDING" : "STUDIO - AUTO-COMPENSATED", { 878.0f, 31.0f, 140.0f, 14.0f }, 9.0f,
                 liveOn ? magenta : textFaint, juce::Justification::centredLeft);

    g.setColour (border);
    g.fillRect (r.getX() + 12.0f, r.getBottom() - 1.0f, r.getWidth() - 24.0f, 1.0f);
}

// =================================================================== canvas
void UltimateVocalEditor::Canvas::paint (juce::Graphics& g)
{
    using namespace theme;
    const auto r = getLocalBounds().toFloat();
    g.fillAll (bg0);
    // nebula glows
    juce::ColourGradient glow1 (violetDeep.withAlpha (0.35f), r.getWidth() * 0.22f, r.getHeight() * 0.35f,
                                bg0.withAlpha (0.0f), r.getWidth() * 0.22f + 520.0f, r.getHeight() * 0.35f, true);
    g.setGradientFill (glow1); g.fillRect (r);
    juce::ColourGradient glow2 (magenta.withAlpha (0.10f), r.getWidth() * 0.85f, r.getHeight() * 0.95f,
                                bg0.withAlpha (0.0f), r.getWidth() * 0.85f + 420.0f, r.getHeight() * 0.95f, true);
    g.setGradientFill (glow2); g.fillRect (r);
    // subtle dot grid
    g.setColour (juce::Colours::white.withAlpha (0.025f));
    for (int y = 70; y < (int) r.getHeight(); y += 16)
        for (int x = 8; x < (int) r.getWidth(); x += 16)
            g.fillRect ((float) x, (float) y, 1.0f, 1.0f);
}

// =================================================================== editor
UltimateVocalEditor::UltimateVocalEditor (UltimateVocalProcessor& p)
    : AudioProcessorEditor (&p), proc (p), header (p), pitch (p), eq (p),
      comp (p.apvts), deess (p.apvts), sat (p.apvts), dbl (p.apvts), delay (p), reverb (p.apvts)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (canvas);
    for (auto* c : std::initializer_list<juce::Component*> { &header, &pitch, &eq, &comp, &deess, &sat, &dbl, &delay, &reverb })
        canvas.addAndMakeVisible (c);
    canvas.setBounds (0, 0, baseW, baseH);

    header.setBounds (0, 0, baseW, 60);
    pitch.setBounds (16, 72, 460, 362);
    eq.setBounds (488, 72, 776, 362);
    comp.setBounds (16, 446, 404, 166);
    deess.setBounds (428, 446, 214, 166);
    sat.setBounds (650, 446, 306, 166);
    dbl.setBounds (964, 446, 300, 166);
    delay.setBounds (16, 622, 720, 164);
    reverb.setBounds (744, 622, 520, 164);

    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
        c->setSizeLimits (960, 600, 2400, 1500);
    }
    setSize (baseW, baseH);
    startTimerHz (30);
}

UltimateVocalEditor::~UltimateVocalEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void UltimateVocalEditor::paint (juce::Graphics& g) { g.fillAll (theme::bg0); }

void UltimateVocalEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    canvas.setTransform (juce::AffineTransform::scale (s));
}

void UltimateVocalEditor::timerCallback()
{
    header.tick();
    pitch.tick();
    eq.tick();
    comp.tick (proc.meters.compGr.load());
    deess.tick (proc.meters.deessGr.load());
    sat.tick();
    dbl.tick();
    delay.tick();
    reverb.tick();
}
} // namespace uv
