// ============================================================================
//  ULTIMATE VOCAL - Melodic Edition : audio processor
// ============================================================================
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "Presets.h"
#include "dsp/VocalChain.h"

namespace uv
{
/** Single-producer / single-consumer sample FIFO feeding the spectrum analyser. */
class AnalyzerFifo
{
public:
    void push (const float* l, const float* r, int n) noexcept
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) buffer[(size_t) (s1 + i)] = 0.5f * (l[i] + r[i]);
        for (int i = 0; i < n2; ++i) buffer[(size_t) (s2 + i)] = 0.5f * (l[n1 + i] + r[n1 + i]);
        fifo.finishedWrite (n1 + n2);
    }
    int pull (float* dest, int maxSamples) noexcept
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (maxSamples, s1, n1, s2, n2);
        std::copy (buffer.begin() + s1, buffer.begin() + s1 + n1, dest);
        std::copy (buffer.begin() + s2, buffer.begin() + s2 + n2, dest + n1);
        fifo.finishedRead (n1 + n2);
        return n1 + n2;
    }
private:
    static constexpr int size = 32768;
    juce::AbstractFifo fifo { size };
    std::vector<float> buffer = std::vector<float> ((size_t) size, 0.0f);
};

/** Values the GUI displays, published by the audio thread. */
struct Meters
{
    std::atomic<float> inPeak { 0 }, outL { 0 }, outR { 0 }, compGr { 0 }, deessGr { 0 };
    std::atomic<float> detectedMidi { -1 }, correctionCents { 0 }, delayMs { 0 };
    std::atomic<int>   targetNote { -1 };
    std::atomic<int>   midiMask { 0 };
};

class UltimateVocalProcessor final : public juce::AudioProcessor
{
public:
    UltimateVocalProcessor();
    ~UltimateVocalProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    const juce::String getName() const override { return "Ultimate Vocal"; }
    bool acceptsMidi() const override  { return true; }   // MIDI target notes
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 16.0; }

    // factory presets are exposed as host programs (REAPER preset menu)
    int getNumPrograms() override { return presets.getNumFactory(); }
    int getCurrentProgram() override { return std::max (0, presets.getCurrentFactoryIndex()); }
    void setCurrentProgram (int index) override { presets.loadFactory (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts };
    Meters meters;
    AnalyzerFifo analyzer;
    double getCurrentSampleRate() const noexcept { return currentRate.load(); }

private:
    dsp::VocalChain chain;
    ParameterReader reader { apvts };
    dsp::ChainParams chainParams;
    std::array<uint8_t, 128> heldNotes {};
    std::atomic<double> currentRate { 48000.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UltimateVocalProcessor)
};
} // namespace uv
