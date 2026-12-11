#include "PresetLookAndFeel.h"

namespace analog::presets {

PresetLookAndFeel::PresetLookAndFeel(const topbar::Theme &themeToUse)
    : theme(themeToUse) {
  setColour(juce::TextEditor::backgroundColourId, theme.fieldBackground);
  setColour(juce::TextEditor::textColourId, theme.fieldText);
  setColour(juce::TextEditor::outlineColourId, theme.fieldOutline);
  setColour(juce::TextEditor::focusedOutlineColourId, theme.fieldOutlineFocused);
  setColour(juce::TextEditor::highlightColourId, theme.fieldSelection);
  setColour(juce::CaretComponent::caretColourId, theme.fieldCaret);
  setColour(juce::TextButton::buttonColourId, theme.buttonFill());
  setColour(juce::TextButton::textColourOffId, theme.buttonText);
  setColour(juce::TextButton::textColourOnId, theme.buttonText);
}

juce::Font PresetLookAndFeel::font(topbar::Weight weight, float size) {
  const juce::SharedResourcePointer<topbar::TopBarFonts> fonts;
  return fonts->font(weight, size);
}

juce::Font PresetLookAndFeel::rowFont(bool selected) {
  return font(selected ? topbar::Weight::extraBold : topbar::Weight::regular,
              topbar::metrics::fontSize);
}

int PresetLookAndFeel::idealRowWidth(const juce::String &text, bool selected,
                                     bool arrow) {
  return juce::GlyphArrangement::getStringWidthInt(rowFont(selected), text) +
         2 * rowPadding + tickWidth + (arrow ? arrowWidth : 0);
}

void PresetLookAndFeel::drawRow(juce::Graphics &g, juce::Rectangle<int> area,
                                const Row &row, const topbar::Theme &theme) {
  const bool hovered = row.highlighted && row.enabled;
  if (hovered || row.trail) {
    g.setColour(theme.rowHoverFill());
    g.fillRect(area.reduced(2, 0));
  }
  g.setColour(hovered ? theme.rowHoverText()
                      : row.enabled ? theme.rowText : theme.rowTextDisabled);

  auto inner = area.reduced(rowPadding, 0);
  const auto tickArea = inner.removeFromLeft(tickWidth);
  if (row.ticked)
    drawTick(g, tickArea);
  if (row.arrow)
    drawArrow(g, inner.removeFromRight(arrowWidth));
  g.setFont(rowFont(row.ticked));
  g.drawText(row.text, inner, juce::Justification::centredLeft, true);
}

void PresetLookAndFeel::drawTick(juce::Graphics &g, juce::Rectangle<int> area) {
  juce::Path tick;
  const auto c = area.toFloat().getCentre();
  tick.startNewSubPath(c.x - 4.0f, c.y);
  tick.lineTo(c.x - 1.0f, c.y + 3.5f);
  tick.lineTo(c.x + 4.5f, c.y - 3.5f);
  g.strokePath(tick, juce::PathStrokeType(1.8f));
}

void PresetLookAndFeel::drawArrow(juce::Graphics &g,
                                  juce::Rectangle<int> area) {
  juce::Path arrow;
  const auto c = area.toFloat().getCentre();
  arrow.startNewSubPath(c.x - 2.0f, c.y - 4.0f);
  arrow.lineTo(c.x + 2.5f, c.y);
  arrow.lineTo(c.x - 2.0f, c.y + 4.0f);
  g.strokePath(arrow, juce::PathStrokeType(1.6f));
}

void PresetLookAndFeel::drawSeparator(juce::Graphics &g,
                                      juce::Rectangle<int> area,
                                      const topbar::Theme &theme) {
  g.setColour(theme.rowSeparator);
  g.fillRect(area.getX() + rowPadding, area.getCentreY(),
             area.getWidth() - 2 * rowPadding, 1);
}

void PresetLookAndFeel::drawCard(juce::Graphics &g,
                                 juce::Rectangle<int> area,
                                 const topbar::Theme &theme) {
  g.setColour(theme.cardFill);
  g.fillRect(area);
  g.setColour(theme.cardEdge);
  g.drawRect(area, 1);
}

} // namespace analog::presets
