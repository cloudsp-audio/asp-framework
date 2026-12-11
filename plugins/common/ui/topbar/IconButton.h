#pragma once

#include "ControlMotion.h"
#include "TopBarTheme.h"

#include <functional>
#include <memory>

namespace analog::topbar {

// Clickable SVG icon (no box). The SVG's fill is recoloured in code: the
// active colour when on, the box-outline colour when off, +35 % on hover.
// On/off changes fade between the two colours.
class IconButton : public juce::Component {
public:
  IconButton(const Theme &theme, const char *svgData, int svgSize,
             float iconSize);

  void placeAt(juce::Point<float> centre);
  void setOn(bool isOn);
  bool isOn() const { return on; }

  std::function<void()> onClick;

  void paint(juce::Graphics &g) override;
  void mouseEnter(const juce::MouseEvent &) override { setHover(true); }
  void mouseExit(const juce::MouseEvent &) override { setHover(false); }
  void mouseUp(const juce::MouseEvent &event) override;

private:
  void setHover(bool hovered);
  void applyColour();
  juce::Colour wantedColour() const;

  const Theme &theme;
  std::unique_ptr<juce::Drawable> icon;
  juce::Colour currentColour;
  juce::Point<float> centre;
  float iconSize;
  bool on = false;
  bool hover = false;
  ControlMotion motion{*this, 0.0};
};

} // namespace analog::topbar
