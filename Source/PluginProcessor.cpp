#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace uv
{
UltimateVocalProcessor::UltimateVocalProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ULTIMATE_VOCAL", createParameterLayout())
{
}

bool UltimateVocalProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    if (in  != juce::AudioChannelSet::stereo() && in  != juce::AudioChannelSet::mono()) return false;
    return ! (in == juce::AudioChannelSet::stereo() && out == juce::AudioChannelSet::mono());
}

void UltimateVocalProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentRate = sampleRate;
    reader.read (chainParams, 0);
    chain.setParams (chainParams);
    chain.prepare (sampleRate, std::max (32, samplesPerBlock), 2);
    setLatencySamples (chain.getLatencySamples());
    heldNotes.fill (0);
}

void UltimateVocalProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    if (n <= 0) return;

    // mono in -> stereo out: duplicate the voice on both sides first
    if (numIn == 1 && numOut > 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    // ---- MIDI target notes (pitch classes currently held)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())                            heldNotes[(size_t) m.getNoteNumber()] = 1;
        else if (m.isNoteOff())                      heldNotes[(size_t) m.getNoteNumber()] = 0;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) heldNotes.fill (0);
    }
    uint16_t mask = 0;
    for (int k = 0; k < 128; ++k) if (heldNotes[(size_t) k]) mask |= (uint16_t) (1u << (k % 12));
    meters.midiMask.store (mask);

    // ---- host tempo for the synced delay
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm()) chain.setTempo (*bpm);

    reader.read (chainParams, mask);
    chain.setParams (chainParams);

    // Studio (~30 ms, compensated by REAPER) <-> Live (~3 ms, for recording):
    // the host is told immediately (VST3 restartComponent is asynchronous).
    const int lat = chain.getLatencySamples();
    if (lat != getLatencySamples()) setLatencySamples (lat);

    float* ch[2] = { buffer.getWritePointer (0), buffer.getWritePointer (numOut > 1 ? 1 : 0) };
    chain.process (ch, numOut > 1 ? 2 : 1, n);

    // ---- meters + analyser
    meters.inPeak.store (chain.inPeak);
    meters.outL.store (chain.outPeakL);
    meters.outR.store (chain.outPeakR);
    meters.compGr.store (chain.getCompGrDb());
    meters.deessGr.store (chain.getDeessGrDb());
    meters.detectedMidi.store (chain.getPitch().getDetectedMidi());
    meters.targetNote.store (chain.getPitch().getTargetNote());
    meters.correctionCents.store (chain.getPitch().getCorrectionCents());
    meters.delayMs.store (chain.getDelayTimeMs());
    analyzer.push (ch[0], ch[1], n);
}

const juce::String UltimateVocalProcessor::getProgramName (int index)
{
    if (index >= 0 && index < presets.getNumFactory()) return PresetManager::factory()[(size_t) index].name;
    return {};
}

void UltimateVocalProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", presets.getCurrentName(), nullptr);
    state.setProperty ("presetIndex", presets.getCurrentFactoryIndex(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void UltimateVocalProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            presets.setCurrentName (tree.getProperty ("presetName", "Uzi Melodic").toString());
            presets.setCurrentFactoryIndex ((int) tree.getProperty ("presetIndex", 0));
            apvts.replaceState (tree);

            // Switches keep the raw value a host sent them (e.g. 0.6 = "on"). If the
            // restored state equals the switch's current on/off position nothing
            // re-writes it, and the host would read back 0.6 instead of 1.0: snap
            // every parameter to its exact legal value after a restore.
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    const float v = rp->getValue();
                    const float exact = rp->convertTo0to1 (rp->convertFrom0to1 (v));
                    if (std::abs (v - exact) > 1.0e-6f) rp->setValueNotifyingHost (exact);
                }
        }
}

juce::AudioProcessorEditor* UltimateVocalProcessor::createEditor()
{
    return new UltimateVocalEditor (*this);
}
} // namespace uv

// This creates new instances of the plugin
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new uv::UltimateVocalProcessor();
}
