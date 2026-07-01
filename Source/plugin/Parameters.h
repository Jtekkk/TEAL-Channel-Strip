/*
    ==============================================================================
    TEAL Channel Strip — Parameters.h

    Builds the AudioProcessorValueTreeState layout from the IDs in ParameterIDs.h,
    and provides the choice-string tables shared by the processor and editor.
    ==============================================================================
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ParameterIDs.h"

namespace teal
{

/** Bump when the parameter set changes in a way that needs host remapping. */
inline constexpr int kParameterVersion = 1;

namespace choices
{
    inline juce::StringArray filterRouting() { return { "Input", "Sidechain", "Post" }; }
    inline juce::StringArray gateMode()      { return { "Gate", "Expander" }; }
    inline juce::StringArray gateAttack()    { return { "Fast", "Med", "Slow" }; }
    inline juce::StringArray eqRouting()     { return { "Pre", "Post", "Sidechain" }; }
    inline juce::StringArray stereoMode()    { return { "Analog", "Digital" }; }
    inline juce::StringArray meterPos()      { return { "Input", "Output" }; }
    inline juce::StringArray excFocus()      { return { "Low", "High" }; }
    inline juce::StringArray charSource()    { return { "Tape", "Vinyl", "Tube", "Radio", "Hum" }; }
    inline juce::StringArray charXfmr()      { return { "Steel", "Nickel", "Iron" }; }
    inline juce::StringArray anaPoint()      { return { "Pre", "Post" }; }
    inline juce::StringArray settingSlot()   { return { "A", "B", "C", "D" }; }
    inline juce::StringArray msSolo()        { return { "Off", "Mid", "Side" }; }
}

/** Assemble the full parameter layout for the APVTS. */
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace teal
