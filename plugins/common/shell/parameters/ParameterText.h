#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <vector>

// One formatter and parser per value kind (D-072, naming inventory rule 15 and section 11).
// The host value text, the UI readout and the type-in box all go through these. The unit is part
// of the value text, so parameters built with these attributes leave the JUCE label empty.
// Parsers ignore case and spaces and return nullopt when the text is not understood; the
// attribute builders then fall back to the parameter's default value.
namespace analog::parameters {

juce::String dialText(float value);
std::optional<float> parseDial(const juce::String &text, float minimum, float maximum);

juce::String gainDbText(float valueDb);
std::optional<float> parseGainDb(const juce::String &text, float minimumDb, float maximumDb);

juce::String percentText(float percent);
std::optional<float> parsePercent(const juce::String &text, float minimum, float maximum);

juce::String frequencyText(double hz);
juce::StringArray frequencyLabels(const std::vector<double> &positionsHz);
std::optional<int> parseFrequencyChoice(const juce::String &text,
                                        const std::vector<double> &positionsHz);

std::optional<bool> parseSwitch(const juce::String &text, const juce::String &whenTrue,
                                const juce::String &whenFalse);

juce::AudioParameterFloatAttributes dialAttributes(float minimum, float maximum,
                                                   float defaultValue);
juce::AudioParameterFloatAttributes gainDbAttributes(float minimumDb, float maximumDb,
                                                     float defaultDb);
juce::AudioParameterFloatAttributes percentAttributes(float minimum, float maximum,
                                                      float defaultPercent);
juce::AudioParameterChoiceAttributes frequencyChoiceAttributes(std::vector<double> positionsHz,
                                                               int defaultIndex);
juce::AudioParameterBoolAttributes switchAttributes(juce::String whenTrue, juce::String whenFalse,
                                                    bool defaultValue);

} // namespace analog::parameters
