#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace analog::topbar {

enum class Weight { regular, bold, extraBold };

// Manrope compiled into the binary; created once per process through
// juce::SharedResourcePointer.
class TopBarFonts {
public:
  TopBarFonts();

  juce::Font font(Weight weight, float size) const;
  float textWidth(Weight weight, float size, const juce::String &text) const;

private:
  juce::Typeface::Ptr regular, bold;
  // Created on first use (only the About overlay and the selected preset need
  // it). Message thread only.
  mutable juce::Typeface::Ptr extraBold;
};

} // namespace analog::topbar
