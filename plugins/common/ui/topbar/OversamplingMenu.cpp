#include "OversamplingMenu.h"

#include "oversampling/OversamplingState.h"

namespace analog::topbar {

namespace {

namespace os = analog::oversampling;
using analog::shared::OversamplingFactor;
using analog::shared::OversamplingPhase;

const juce::Identifier realtimeFactorKey{os::realtimeFactorKey};
const juce::Identifier offlineFactorKey{os::offlineFactorKey};
const juce::Identifier phaseKey{os::phaseKey};
const juce::Identifier offlinePhaseKey{os::offlinePhaseKey};

struct PhaseLabel {
  OversamplingPhase phase;
  const char *name;
  const char *shortName;
};
const PhaseLabel phaseLabels[] = {
    {OversamplingPhase::ZeroLatency, "Zero latency", "ZL"},
    {OversamplingPhase::LinearPhase, "Linear phase", "LP"},
};

bool storedLinearPhase(const juce::ValueTree &state, const juce::Identifier &key,
                       OversamplingPhase fallback) {
  return os::phaseFromToken(state.getProperty(key).toString()).value_or(fallback) ==
         OversamplingPhase::LinearPhase;
}

const PhaseLabel &phaseLabel(bool linearPhase) {
  return phaseLabels[linearPhase ? 1 : 0];
}

juce::String factorText(int factor) { return juce::String(factor) + "x"; }

int storedFactor(const juce::ValueTree &state, const juce::Identifier &key,
                 OversamplingFactor fallback) {
  return analog::shared::factorValue(
      os::factorFromNumber(state.getProperty(key)).value_or(fallback));
}

MenuSection factorSection(juce::AudioProcessorValueTreeState &state,
                          const char *title, const juce::Identifier &key,
                          bool realtime) {
  MenuSection section;
  section.title = title;
  section.horizontal = true;
  for (const auto value : analog::shared::allOversamplingFactors) {
    const int factor = analog::shared::factorValue(value);
    section.items.push_back(
        {factorText(factor),
         [&state, factor, realtime] {
           const auto settings = readOversamplingSettings(state.state);
           return (realtime ? settings.realtimeFactor : settings.offlineFactor) == factor;
         },
         [&state, key, factor] { state.state.setProperty(key, factor, nullptr); },
         false});
  }
  return section;
}

// The phase row drawn directly under its mode's factor row.
MenuSection phaseSection(juce::AudioProcessorValueTreeState &state,
                         const juce::Identifier &key, bool realtime) {
  MenuSection section;
  section.horizontal = true;
  section.continuesAbove = true;
  for (const bool linear : {false, true}) {
    const auto &label = phaseLabel(linear);
    section.items.push_back(
        {label.name,
         [&state, linear, realtime] {
           const auto settings = readOversamplingSettings(state.state);
           return (realtime ? settings.linearPhase : settings.offlineLinearPhase) == linear;
         },
         [&state, key, token = os::tokenOf(label.phase)] {
           state.state.setProperty(key, token, nullptr);
         },
         false});
  }
  return section;
}

juce::String latencyText(int samples, double sampleRate) {
  juce::String text = juce::String(samples) + " samples";
  if (sampleRate > 0.0)
    text << " (" << juce::String(1000.0 * samples / sampleRate, 2) << " ms)";
  return text;
}

juce::String diagnosticsText(const OversamplingDiagnosticsView &d,
                             double sampleRate) {
  juce::StringArray lines;
  if (d.offlineMode)
    lines.add("Rendering offline at " + factorText(d.activeFactor));
  lines.add("Latency: " + latencyText(d.reportedLatencySamples, sampleRate));
  if (d.hasOfflinePass && !d.offlinePassRunning)
    lines.add("Last offline render: " + juce::String(d.lastOfflinePassSeconds, 1) +
              " s at " + factorText(d.lastOfflinePassFactor));
  return lines.joinIntoString("\n");
}

} // namespace

OversamplingSettings readOversamplingSettings(const juce::ValueTree &state) {
  OversamplingSettings settings;
  settings.realtimeFactor =
      storedFactor(state, realtimeFactorKey, os::defaultRealtimeFactor);
  settings.offlineFactor =
      storedFactor(state, offlineFactorKey, os::defaultOfflineFactor);
  settings.linearPhase = storedLinearPhase(state, phaseKey, os::defaultPhase);
  settings.offlineLinearPhase =
      storedLinearPhase(state, offlinePhaseKey, os::defaultOfflinePhase);
  return settings;
}

juce::String phaseName(bool linearPhase) { return phaseLabel(linearPhase).name; }

juce::String oversamplingButtonLabel(const OversamplingSettings &settings) {
  return factorText(settings.realtimeFactor) + " " +
         phaseLabel(settings.linearPhase).shortName;
}

juce::StringArray oversamplingButtonLabelExtremes() {
  juce::StringArray texts;
  for (const bool linear : {false, true})
    texts.add(oversamplingButtonLabel(
        {analog::shared::factorValue(analog::shared::allOversamplingFactors.back()),
         1, linear}));
  return texts;
}

std::unique_ptr<TopBarMenu>
makeOversamplingMenu(const Theme &theme,
                     juce::AudioProcessorValueTreeState &state,
                     OversamplingDiagnosticsProvider diagnostics,
                     std::function<void()> requestClose) {
  MenuSection heading;
  heading.title = "Oversampling";

  std::vector<MenuSection> sections;
  sections.push_back(std::move(heading));
  sections.push_back(factorSection(state, "Real-time (playback and recording)",
                                   realtimeFactorKey, true));
  sections.push_back(phaseSection(state, phaseKey, true));
  sections.push_back(factorSection(state, "Offline (render and export)",
                                   offlineFactorKey, false));
  sections.push_back(phaseSection(state, offlinePhaseKey, false));
  auto menu = std::make_unique<TopBarMenu>(theme, std::move(sections),
                                           std::move(requestClose));
  if (diagnostics)
    menu->setFooter([&state, diagnostics] {
      return diagnosticsText(diagnostics(), state.processor.getSampleRate());
    });
  return menu;
}

} // namespace analog::topbar
