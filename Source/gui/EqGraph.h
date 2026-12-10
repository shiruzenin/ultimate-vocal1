// ============================================================================
//  EqGraph.h : real-time spectrum analyser + interactive 8-band EQ curve.
//  Drag a node = frequency/gain, mouse wheel = Q, double-click = reset gain.
//  LC / HC handles move the low / high cut.
// ============================================================================
#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Components.h"
#include "../PluginProcessor.h"

namespace uv
{
class EqGraph final : public juce::Component, public juce::SettableTooltipClient
{
public:
    EqGraph (UltimateVocalProcessor& p);

    std::function<void (int)> onBandSelected;
    void setSelectedBand (int b) { selected = b; repaint(); }
    int  getSelectedBand() const { return selected; }

    /** called by the editor timer (~30 Hz): pulls audio, runs the FFT */
    void tick();

    void paint (juce::Graphics&) override;
    void resized() override { cacheValid = false; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
    static constexpr float minDb = -18.0f, maxDb = 18.0f;

    juce::Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (1.0f).withTrimmedBottom (16.0f).withTrimmedRight (26.0f); }
    float xForFreq (float f) const;
    float freqForX (float x) const;
    float yForDb (float db) const;
    float dbForY (float y) const;
    float ySpectrum (float db) const;

    dsp::EqParams readParams() const;
    juce::Point<float> nodePosition (int index, const dsp::EqParams&) const;
    int hitTest (juce::Point<float>) const;
    void setParam (const juce::String& id, float realValue);
    void beginGesture (int index);
    void endGesture();
    juce::StringArray gestureIds (int index) const;

    UltimateVocalProcessor& proc;
    APVTS& state;
    int selected = 3, hover = -1, dragging = -1;

    // analyser
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::vector<float> ring = std::vector<float> ((size_t) fftSize, 0.0f);
    std::vector<float> fftData = std::vector<float> ((size_t) fftSize * 2, 0.0f);
    std::vector<float> spectrumDb = std::vector<float> ((size_t) fftSize / 2, -120.0f);
    std::vector<float> pullBuf = std::vector<float> (8192, 0.0f);
    int ringPos = 0, newSamples = 0;
    juce::Path specPath;

    // cached EQ curve
    bool cacheValid = false;
    std::vector<float> lastValues;
    juce::Path curvePath, bandPath;
};
} // namespace uv
