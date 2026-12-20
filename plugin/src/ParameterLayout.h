#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace cs
{
// Crea il layout APVTS a partire dalla tabella di core/ (cs::allParams()).
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
} // namespace cs
