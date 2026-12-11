#pragma once

#include "ui/topbar/TopBarFonts.h"
#include "ui/topbar/TopBarTheme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace analog::presets {

// Flat dark cards for the preset bar, column menu and in-editor dialogs. Shared
// by every plugin; drawing helpers are static so custom components match.
class PresetLookAndFeel : public juce::LookAndFeel_V4 {
public:
  static constexpr int rowHeight = 24;
  static constexpr int separatorHeight = 9;
  static constexpr int rowPadding = 12;
  static constexpr int tickWidth = 18;
  static constexpr int arrowWidth = 18;

  struct Row {
    juce::String text;
    bool highlighted = false;
    bool trail = false;
    bool ticked = false;
    bool arrow = false;
    bool enabled = true;
  };

  explicit PresetLookAndFeel(const topbar::Theme &themeToUse);

  const topbar::Theme theme;

  // Regular for names, ExtraBold for the selected preset or folder.
  static juce::Font rowFont(bool selected);
  static juce::Font font(topbar::Weight weight, float size);
  static int idealRowWidth(const juce::String &text, bool selected, bool arrow);
  static void drawRow(juce::Graphics &g, juce::Rectangle<int> area,
                      const Row &row, const topbar::Theme &theme);
  // Stroke in the current colour, centred in the area.
  static void drawTick(juce::Graphics &g, juce::Rectangle<int> area);
  static void drawArrow(juce::Graphics &g, juce::Rectangle<int> area);
  static void drawSeparator(juce::Graphics &g, juce::Rectangle<int> area,
                            const topbar::Theme &theme);
  static void drawCard(juce::Graphics &g, juce::Rectangle<int> area,
                       const topbar::Theme &theme);
};

} // namespace analog::presets
