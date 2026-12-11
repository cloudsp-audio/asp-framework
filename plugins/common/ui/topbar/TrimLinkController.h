#pragma once

#include "ArcKnob.h"
#include "IconButton.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace analog::topbar {

// Link between the IN and OUT trims (output = -input). The link flag lives on
// the state tree under a plugin-chosen key, so it is session state, not a
// parameter.
class TrimLinkController {
public:
  TrimLinkController(juce::AudioProcessorValueTreeState &state, ArcKnob &input,
                     ArcKnob &output, IconButton &linkButton,
                     juce::Identifier linkKey, bool linkedByDefault);

  // Picks up a flag changed by a project reload; called by the editor's timer.
  void refresh();

private:
  bool storedLink() const;
  void showLink(bool linked);
  void setLinked(bool linked);
  void wire(ArcKnob &source, ArcKnob &target, const char *targetId);
  void mirror(const ArcKnob &source, ArcKnob &target, const char *targetId);

  juce::AudioProcessorValueTreeState &apvts;
  ArcKnob &input;
  ArcKnob &output;
  IconButton &linkButton;
  juce::Identifier linkKey;
  bool linkedByDefault;
  bool mirroring = false;
  bool dragging = false;
};

} // namespace analog::topbar
