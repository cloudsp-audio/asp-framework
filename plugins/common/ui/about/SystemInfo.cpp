#include "SystemInfo.h"

#include "ui/topbar/OversamplingMenu.h"

namespace analog::about {

#ifdef ANALOG_PLUGIN_VERSION
juce::String productVersion() { return ANALOG_PLUGIN_VERSION; }
#else
juce::String productVersion() { return "dev"; }
#endif

juce::String buildDate() { return __DATE__; }

// The CLAP wrapper leaves wrapperType undefined; CLAP is the only such format built.
juce::String formatName(const juce::AudioProcessor &processor) {
  switch (processor.wrapperType) {
  case juce::AudioProcessor::wrapperType_VST3:
    return "VST3";
  case juce::AudioProcessor::wrapperType_Standalone:
    return "Standalone";
  case juce::AudioProcessor::wrapperType_AudioUnit:
  case juce::AudioProcessor::wrapperType_AudioUnitv3:
    return "AU";
  case juce::AudioProcessor::wrapperType_AAX:
    return "AAX";
  case juce::AudioProcessor::wrapperType_LV2:
    return "LV2";
  case juce::AudioProcessor::wrapperType_Undefined:
    return "CLAP";
  default:
    return juce::AudioProcessor::getWrapperTypeDescription(processor.wrapperType);
  }
}

juce::String architectureName() {
#if defined(__aarch64__) || defined(_M_ARM64)
  return "arm64";
#elif JUCE_64BIT
  return "x64";
#else
  return "x86";
#endif
}

juce::String buildSystemInfo(const SystemInfoSource &source) {
  const auto oversampling = topbar::readOversamplingSettings(source.state);
  const double sampleRate = source.processor.getSampleRate();
  juce::StringArray lines;
  lines.add("Plugin: " + source.processor.getName());
  lines.add("Version: " + productVersion());
  lines.add("Build date: " + buildDate());
  lines.add("Format: " + formatName(source.processor));
  lines.add("Architecture: " + architectureName());
  lines.add("OS: " + juce::SystemStats::getOperatingSystemName());
  lines.add(juce::String("Host: ") + juce::PluginHostType().getHostDescription());
  lines.add("Sample rate: " +
            (sampleRate > 0.0 ? juce::String(juce::roundToInt(sampleRate)) + " Hz"
                              : juce::String("not set yet")));
  const int blockSize = source.processor.getBlockSize();
  lines.add("Block size: " +
            (blockSize > 0 ? juce::String(blockSize) + " samples" : juce::String("not set yet")));
  lines.add("Real-time oversampling: " + juce::String(oversampling.realtimeFactor) + "x");
  lines.add("Offline oversampling: " + juce::String(oversampling.offlineFactor) + "x");
  lines.add("Real-time phase: " + topbar::phaseName(oversampling.linearPhase));
  lines.add("Offline phase: " + topbar::phaseName(oversampling.offlineLinearPhase));
  lines.add("UI scale: " + juce::String(source.uiScalePercent) + "%");
  if (source.gpuAcceleration.has_value())
    lines.add(juce::String("GPU Acceleration: ") + (*source.gpuAcceleration ? "On" : "Off"));
  return lines.joinIntoString("\n");
}

} // namespace analog::about
