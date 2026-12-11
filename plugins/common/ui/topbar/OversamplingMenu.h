#pragma once

#include "OversamplingDiagnostics.h"
#include "TopBarMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace analog::topbar {

// The four oversampling settings. They are properties of the processor's
// state tree (x_os_realtime_factor, x_os_offline_factor, x_os_phase,
// x_os_offline_phase), not host parameters; the menu writes them with
// setProperty and the processor applies them.
struct OversamplingSettings {
  int realtimeFactor = 2;
  int offlineFactor = 8;
  bool linearPhase = false;
  bool offlineLinearPhase = false;
};

OversamplingSettings readOversamplingSettings(const juce::ValueTree &state);

// "Zero latency" or "Linear phase".
juce::String phaseName(bool linearPhase);

// Top bar button text: real-time factor and phase short label, e.g. "2x ZL".
juce::String oversamplingButtonLabel(const OversamplingSettings &settings);
// The widest text the button can show.
juce::StringArray oversamplingButtonLabelExtremes();

std::unique_ptr<TopBarMenu>
makeOversamplingMenu(const Theme &theme,
                     juce::AudioProcessorValueTreeState &state,
                     OversamplingDiagnosticsProvider diagnostics,
                     std::function<void()> requestClose);

} // namespace analog::topbar
