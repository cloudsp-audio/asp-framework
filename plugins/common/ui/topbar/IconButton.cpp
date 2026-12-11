#include "IconButton.h"

namespace analog::topbar {

IconButton::IconButton(const Theme &themeToUse, const char *svgData,
                       int svgSize, float size)
    : theme(themeToUse),
      icon(juce::Drawable::createFromImageData(svgData,
                                               static_cast<size_t>(svgSize))),
      currentColour(theme.iconSvgFill), iconSize(size) {
  setMouseCursor(juce::MouseCursor::PointingHandCursor);
  applyColour();
}

void IconButton::placeAt(juce::Point<float> newCentre) {
  centre = newCentre;
  const int side = static_cast<int>(metrics::boxHeight);
  setBounds(juce::roundToInt(centre.x) - side / 2,
            juce::roundToInt(centre.y) - side / 2, side, side);
}

juce::Colour IconButton::wantedColour() const {
  const auto onness = static_cast<float>(motion.drawn(on ? 1.0 : 0.0));
  if (onness <= 0.0f)
    return theme.pick(theme.iconOff, hover);
  if (onness >= 1.0f)
    return theme.pick(theme.iconOn, hover);
  return theme.pick(theme.iconOff, hover)
      .interpolatedWith(theme.pick(theme.iconOn, hover), onness);
}

void IconButton::applyColour() {
  if (icon == nullptr)
    return;
  const auto wanted = wantedColour();
  if (wanted == currentColour)
    return;
  icon->replaceColour(currentColour, wanted);
  currentColour = wanted;
}

void IconButton::setOn(bool isOn) {
  if (isOn == on)
    return;
  on = isOn;
  motion.fadeTo(on ? 1.0 : 0.0);
  applyColour();
  repaint();
}

void IconButton::setHover(bool hovered) {
  if (hovered == hover)
    return;
  hover = hovered;
  applyColour();
  repaint();
}

void IconButton::mouseUp(const juce::MouseEvent &event) {
  if (event.mods.isPopupMenu()) return;
  if (contains(event.getPosition()) && !event.mouseWasDraggedSinceMouseDown() &&
      onClick)
    onClick();
}

void IconButton::paint(juce::Graphics &g) {
  if (icon == nullptr)
    return;
  applyColour();
  const auto local = centre - getPosition().toFloat();
  icon->drawWithin(g,
                   juce::Rectangle<float>(iconSize, iconSize).withCentre(local),
                   juce::RectanglePlacement::centred, 1.0f);
}

} // namespace analog::topbar
