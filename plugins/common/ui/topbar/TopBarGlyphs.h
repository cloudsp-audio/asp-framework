#pragma once

#include "TopBarFonts.h"
#include "TopBarTheme.h"

namespace analog::topbar {

enum class Direction { left, right, down };

void drawChevron(juce::Graphics &g, juce::Point<float> centre,
                 Direction direction, juce::Colour ink);
void drawHamburger(juce::Graphics &g, juce::Rectangle<float> box,
                   juce::Colour ink);
void drawTextOnBaseline(juce::Graphics &g, const juce::Font &font,
                        const juce::String &text, float anchorX,
                        float baseline, bool centred, juce::Colour ink);
juce::String ellipsised(const juce::Font &font, juce::String text,
                        float maxWidth);

} // namespace analog::topbar
