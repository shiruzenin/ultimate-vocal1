// ============================================================================
//  ULTIMATE VOCAL - Melodic Edition
//  Parameters.h : every automatable parameter (IDs, ranges, defaults, text)
//  The defaults ARE the "Uzi Melodic" sound: the plugin opens ready to use.
// ============================================================================
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/VocalChain.h"

namespace uv
{
enum class Unit { db, hz, ms, sec, percent, semis, cents, ratio, plain };

struct FloatSpec
{
    const char* id;
    const char* name;
    float minV, maxV, defV;
    float skewCentre;   // 0 = linear
    float interval;     // 0 = continuous
    Unit  unit;
};

struct ChoiceSpec { const char* id; const char* name; juce::StringArray choices; int defIndex; };
struct BoolSpec   { const char* id; const char* name; bool defV; };

const std::vector<FloatSpec>&  floatSpecs();
const std::vector<ChoiceSpec>& choiceSpecs();
const std::vector<BoolSpec>&   boolSpecs();

/** Default value (real units) of any parameter id; NaN if unknown. */
float defaultValueFor (const juce::String& id);

juce::String formatValue (float v, Unit u);

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

/** Note names used by the key selector and the pitch display. */
inline const juce::StringArray& noteNames()
{
    static const juce::StringArray n { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n;
}

/** EQ band parameter ids: eq_b{1..8}_{freq|gain|q} */
inline juce::String bandId (int band, const char* what) { return "eq_b" + juce::String (band + 1) + "_" + what; }

/** Lock-free reader: atomic loads only, safe to call on the audio thread. */
class ParameterReader
{
public:
    explicit ParameterReader (juce::AudioProcessorValueTreeState& state);
    void read (dsp::ChainParams& p, uint16_t midiMask) const noexcept;

private:
    static std::atomic<float>* get (juce::AudioProcessorValueTreeState& s, const juce::String& id);

    std::atomic<float> *inGain, *outGain;
    std::atomic<float> *pitchOn, *live, *key, *scale, *speed, *amount, *humanize, *character, *formant, *transpose, *midi;
    std::atomic<float> *eqOn, *lowCut, *lowSlope, *highCut, *highSlope;
    std::atomic<float> *bandF[8], *bandG[8], *bandQ[8];
    std::atomic<float> *compOn, *thr, *ratio, *att, *rel, *makeup;
    std::atomic<float> *deOn, *deFreq, *deAmt;
    std::atomic<float> *satOn, *drive, *satChar, *satMix;
    std::atomic<float> *dblOn, *dblMix, *dblWidth, *dblDetune, *dblDelay;
    std::atomic<float> *dlyOn, *dlySync, *dlyDiv, *dlyTime, *dlyFb, *dlyMix, *dlyMode, *dlyWidth, *dlyTone, *dlyDuck;
    std::atomic<float> *revOn, *revType, *revDecay, *revPre, *revTone, *revMix;
};
} // namespace uv
