#include "ValueReadout.h"

#include "InputLog.h"

namespace analog::topbar {

void ValueReadout::show(juce::Rectangle<int> bounds, const juce::String &newText) {
  if (isVisible() && text == newText && getBounds() == bounds)
    return;
  ANALOG_UI_INPUT_LOG("readout box " + bounds.toString() + " text='" + newText + "'");
  text = newText;
  setBounds(bounds);
  setVisible(true);
  repaint();
}

void ValueReadout::paint(juce::Graphics &g) {
  g.fillAll(theme.readoutFill);
  g.setColour(theme.readoutText);
  g.setFont(fonts->font(Weight::regular, metrics::fontSize));
  g.drawText(text, getLocalBounds(), juce::Justification::centred);
}

} // namespace analog::topbar
