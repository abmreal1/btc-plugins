#pragma once
#include "Dsp.h"
#include <juce_audio_processors/juce_audio_processors.h>
namespace vyno
{
inline std::unique_ptr<juce::AudioParameterFloat> makeParam (int i)
{
    const auto& r = ranges()[(size_t) i];
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID (r.id, 1), r.name, juce::NormalisableRange<float> (r.lo, r.hi, 0.01f), r.def);
}
inline void setParam (juce::AudioProcessorValueTreeState& s, const juce::String& id, float value)
{
    if (auto* p = s.getParameter (id))
    {
        const float n = p->convertTo0to1 (value);
        if (std::abs (n - p->getValue()) < 1.0e-6f) return;
        p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture();
    }
}
}
