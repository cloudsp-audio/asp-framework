#include "TopBarGlyphs.h"

namespace analog::topbar {

namespace {

constexpr float sideChevronWidth = 4.0f;
constexpr float sideChevronHeight = 6.75f;
constexpr float downChevronWidth = 7.0f;
constexpr float downChevronHeight = 4.0f;
constexpr float hamburgerWidth = 20.0f;
constexpr float hamburgerSpacing = 5.0f;

juce::Path chevronPath(juce::Point<float> c, Direction direction) {
  juce::Path path;
  if (direction == Direction::down) {
    const float w = downChevronWidth / 2.0f, h = downChevronHeight / 2.0f;
    path.startNewSubPath(c.x - w, c.y - h);
    path.lineTo(c.x, c.y + h);
    path.lineTo(c.x + w, c.y - h);
    return path;
  }
  const float w = sideChevronWidth / 2.0f, h = sideChevronHeight / 2.0f;
  const float tip = direction == Direction::left ? -w : w;
  path.startNewSubPath(c.x - tip, c.y - h);
  path.lineTo(c.x + tip, c.y);
  path.lineTo(c.x - tip, c.y + h);
  return path;
}

} // namespace

void drawChevron(juce::Graphics &g, juce::Point<float> centre,
                 Direction direction, juce::Colour ink) {
  g.setColour(ink);
  g.strokePath(chevronPath(centre, direction),
               juce::PathStrokeType(metrics::chevronStroke,
                                    juce::PathStrokeType::curved,
                                    juce::PathStrokeType::rounded));
}

void drawHamburger(juce::Graphics &g, juce::Rectangle<float> box,
                   juce::Colour ink) {
  g.setColour(ink);
  const auto c = box.getCentre();
  for (const float offset : {-hamburgerSpacing, 0.0f, hamburgerSpacing})
    g.drawLine(c.x - hamburgerWidth / 2.0f, c.y + offset,
               c.x + hamburgerWidth / 2.0f, c.y + offset, metrics::hamburgerStroke);
}

void drawTextOnBaseline(juce::Graphics &g, const juce::Font &font,
                        const juce::String &text, float anchorX,
                        float baseline, bool centred, juce::Colour ink) {
  const float width = juce::GlyphArrangement::getStringWidth(font, text);
  juce::GlyphArrangement glyphs;
  glyphs.addLineOfText(font, text, centred ? anchorX - width / 2.0f : anchorX,
                       baseline);
  g.setColour(ink);
  glyphs.draw(g);
}

juce::String ellipsised(const juce::Font &font, juce::String text,
                        float maxWidth) {
  const auto width = [&](const juce::String &s) {
    return juce::GlyphArrangement::getStringWidth(font, s);
  };
  if (width(text) <= maxWidth)
    return text;
  while (text.isNotEmpty() && width(text + juce::String(juce::CharPointer_UTF8("\xe2\x80\xa6"))) > maxWidth)
    text = text.dropLastCharacters(1);
  return text + juce::String(juce::CharPointer_UTF8("\xe2\x80\xa6"));
}

} // namespace analog::topbar
