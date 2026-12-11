#include "TopBarFonts.h"

#include "TopBarFontData.h"

namespace analog::topbar {

namespace {

juce::Typeface::Ptr load(const char *data, int size) {
  return juce::Typeface::createSystemTypefaceFor(data,
                                                 static_cast<size_t>(size));
}

} // namespace

TopBarFonts::TopBarFonts()
    : regular(load(TopBarFontData::ManropeRegular_ttf,
                   TopBarFontData::ManropeRegular_ttfSize)),
      bold(load(TopBarFontData::ManropeBold_ttf,
                TopBarFontData::ManropeBold_ttfSize)) {}

juce::Font TopBarFonts::font(Weight weight, float size) const {
  if (weight == Weight::extraBold && extraBold == nullptr)
    extraBold = load(TopBarFontData::ManropeExtraBold_ttf,
                     TopBarFontData::ManropeExtraBold_ttfSize);
  const auto &face = weight == Weight::bold        ? bold
                     : weight == Weight::extraBold ? extraBold
                                                   : regular;
  return juce::Font(juce::FontOptions().withTypeface(face).withPointHeight(size));
}

float TopBarFonts::textWidth(Weight weight, float size,
                             const juce::String &text) const {
  return juce::GlyphArrangement::getStringWidth(font(weight, size), text);
}

} // namespace analog::topbar
