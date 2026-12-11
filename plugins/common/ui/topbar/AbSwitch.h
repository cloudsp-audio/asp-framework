#pragma once

#include <juce_events/juce_events.h>

namespace analog::topbar {

// What the bar needs from a plugin's A/B backend (message thread only). A
// plugin adapts its own backend to this; the bar never sees plugin types.
// Listeners are told after every switch and after a session restore.
class AbSwitch {
public:
  virtual ~AbSwitch() = default;

  // 0 = A, 1 = B.
  virtual int activeSlot() const = 0;
  virtual void select(int slot) = 0;
  virtual void copyAToB() = 0;
  virtual void addListener(juce::ChangeListener *listener) = 0;
  virtual void removeListener(juce::ChangeListener *listener) = 0;
};

} // namespace analog::topbar
