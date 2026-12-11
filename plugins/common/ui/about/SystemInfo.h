#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>

namespace analog::about {

struct SystemInfoSource {
  juce::AudioProcessor &processor;
  const juce::ValueTree &state;
  int uiScalePercent = 100;
  // Empty when the GPU Acceleration choice does not exist on this system.
  std::optional<bool> gpuAcceleration;
};

juce::String productVersion();
juce::String buildDate();
juce::String formatName(const juce::AudioProcessor &processor);
juce::String architectureName();

// Plain text, one fact per line; shown in Report a Problem and About.
juce::String buildSystemInfo(const SystemInfoSource &source);

} // namespace analog::about
