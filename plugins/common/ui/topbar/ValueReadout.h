#pragma once

#include "TopBarFonts.h"
#include "TopBarTheme.h"

namespace analog::topbar {

// Small dark tag showing a control's value in real units; never intercepts the
// mouse. Shared by every plugin's faceplate and top bar.
class ValueReadout : public juce::Component {
public:
  static constexpr int height = 20;

  explicit ValueReadout(const Theme &themeToUse) : theme(themeToUse) {
    setInterceptsMouseClicks(false, false);
  }
  // Repeated calls with the same bounds and text do nothing, so a drag does
  // not repaint or flicker.
  void show(juce::Rectangle<int> bounds, const juce::String &newText);
  void hide() { setVisible(false); }
  void paint(juce::Graphics &g) override;

private:
  const Theme &theme;
  juce::SharedResourcePointer<TopBarFonts> fonts;
  juce::String text;
};

} // namespace analog::topbar
