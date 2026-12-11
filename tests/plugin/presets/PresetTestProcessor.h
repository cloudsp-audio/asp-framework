// A small AudioProcessor with an APVTS for the preset manager tests: one parameter of each kind
// the shell uses (continuous, skewed, stepped, choice, bool, int) plus two excluded settings.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace analog_test::presets {

inline const juce::StringArray kSavedParameterIds{"gain", "freq", "mode", "on", "steps"};
inline const juce::StringArray kExcludedParameterIds{"x_quality", "x_os_phase"};
inline const juce::StringArray kExcludedStateKeys{"uiScale", "trimLink"};

inline juce::AudioProcessorValueTreeState::ParameterLayout makeTestLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;
    params.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{"gain", 1}, "Gain", NormalisableRange<float>(-24.0f, 24.0f, 0.1f), 0.0f));
    params.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{"freq", 1}, "Freq", NormalisableRange<float>(20.0f, 20000.0f, 0.0f, 0.25f),
        1000.0f));
    params.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"mode", 1}, "Mode", StringArray{"A", "B", "C", "D"}, 1));
    params.push_back(std::make_unique<AudioParameterBool>(ParameterID{"on", 1}, "On", true));
    params.push_back(std::make_unique<AudioParameterInt>(ParameterID{"steps", 1}, "Steps", 0, 10, 3));
    params.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID{"x_quality", 1}, "Quality", StringArray{"1x", "2x", "4x", "8x", "16x"}, 1));
    params.push_back(std::make_unique<AudioParameterBool>(ParameterID{"x_os_phase", 1}, "Phase", false));
    return {params.begin(), params.end()};
}

class PresetTestProcessor final : public juce::AudioProcessor
{
public:
    PresetTestProcessor()
        : AudioProcessor(BusesProperties()
                             .withInput("In", juce::AudioChannelSet::stereo(), true)
                             .withOutput("Out", juce::AudioChannelSet::stereo(), true)),
          apvts(*this, nullptr, "STATE", makeTestLayout())
    {
        apvts.state.setProperty("uiScale", 1.0, nullptr);
        apvts.state.setProperty("trimLink", false, nullptr);
    }

    const juce::String getName() const override { return "PresetTest"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

    juce::AudioProcessorValueTreeState apvts;
};

} // namespace analog_test::presets
